#include <linux/module.h>
#include <linux/moduleparam.h>
#include <linux/kernel.h>
#include <linux/vermagic.h>
#include <linux/proc_fs.h>
#include <linux/seq_file.h>
#include <linux/mm.h>
#include <linux/mutex.h>
#include <linux/uaccess.h>
#include <linux/kallsyms.h>
#include <asm/memory.h>

#define CHUNK_ORDER 10
#define MAX_CHUNKS  24
#define RW_CHUNK    (64 * 1024)
#define PSCI_CPU_ON_SMC64   0xC4000003UL
#define PSCI_AFFINITY_INFO  0xC4000004UL
#define PSCI_CPU_OFF_SMC32  0x84000002UL

extern unsigned char jh_go_stub_start[], jh_go_stub_end[], jh_go_target[];

static int max_chunks = 24;
module_param(max_chunks, int, 0444);
MODULE_PARM_DESC(max_chunks, "Maximum 4 MiB contiguous chunks to allocate (1..24)");

/*
 * Default OFF. The previous trial powered off CPU0 after firing CPU_ON by
 * calling the kernel's internal psci_cpu_off() directly via a raw
 * kallsyms-resolved function pointer -- outside the hotplug machinery that
 * function assumes is already set up (RCU state, per-cpu bookkeeping, this
 * being a *secondary* core going through the normal cpu_down() path). That
 * is almost certainly where the last attempt hung: silently, with IRQs
 * already disabled and the other three cores already dead, so nothing was
 * left to feed the watchdog either. The kernel-internal call path has been
 * removed outright (see go_write()); this flag only controls whether CPU0
 * additionally attempts the *raw PSCI SMC* CPU_OFF afterward at all. Leave
 * it 0 for the next trial: isolate CPU_ON (which is exactly what Linux's
 * own normal multi-core boot already relies on) from CPU0's own shutdown,
 * which is unproven here. CPU0 always parks in WFI either way.
 */
static int park_cpu0_off;
module_param(park_cpu0_off, int, 0644);
MODULE_PARM_DESC(park_cpu0_off, "Attempt raw PSCI CPU_OFF SMC on CPU0 after firing CPU_ON (default: off, just park in WFI)");

static void *chunks[MAX_CHUNKS];
static unsigned long chunk_pa[MAX_CHUNKS];
static int nchunks;
static unsigned long run_pa, run_size, run_va;
static void *stub_page;
static unsigned long sym_psci_cpu_off;
static struct proc_dir_entry *stage_pde;
static struct proc_dir_entry *stage_mem_pde;
static struct proc_dir_entry *go_pde;
static DEFINE_MUTEX(stage_lock);
static int mem_open_busy;

static long psci_smc(u64 fn, u64 a1, u64 a2, u64 a3)
{
	register u64 x0 asm("x0") = fn;
	register u64 x1 asm("x1") = a1;
	register u64 x2 asm("x2") = a2;
	register u64 x3 asm("x3") = a3;

	asm volatile("smc #0"
		: "+r"(x0)
		: "r"(x1), "r"(x2), "r"(x3)
		: "x4", "x5", "x6", "x7", "x8", "x9", "x10", "x11",
		  "x12", "x13", "x14", "x15", "x16", "x17", "memory");
	return (long)x0;
}

static void dc_flush_clean_inv(void *va, unsigned long len)
{
	unsigned long a = (unsigned long)va & ~63UL;
	unsigned long e = ((unsigned long)va + len + 63UL) & ~63UL;

	for (; a < e; a += 64)
		asm volatile("dc civac, %0" :: "r"(a) : "memory");
	asm volatile("dsb sy" ::: "memory");
}

static void dc_invalidate(void *va, unsigned long len)
{
	unsigned long a = (unsigned long)va & ~63UL;
	unsigned long e = ((unsigned long)va + len + 63UL) & ~63UL;

	for (; a < e; a += 64)
		asm volatile("dc ivac, %0" :: "r"(a) : "memory");
	asm volatile("dsb sy" ::: "memory");
}

static void find_contiguous_run(void)
{
	int idx[MAX_CHUNKS], i, j;
	unsigned long bestlen = 0;

	for (i = 0; i < nchunks; i++)
		idx[i] = i;
	for (i = 0; i < nchunks; i++) {
		for (j = i + 1; j < nchunks; j++) {
			if (chunk_pa[idx[j]] < chunk_pa[idx[i]]) {
				int t = idx[i];
				idx[i] = idx[j];
				idx[j] = t;
			}
		}
	}
	for (i = 0; i < nchunks; ) {
		unsigned long start = chunk_pa[idx[i]];
		unsigned long len = PAGE_SIZE << CHUNK_ORDER;

		j = i + 1;
		while (j < nchunks && chunk_pa[idx[j]] == start + len) {
			len += PAGE_SIZE << CHUNK_ORDER;
			j++;
		}
		if (len > bestlen) {
			bestlen = len;
			run_pa = start;
			run_size = len;
			run_va = (unsigned long)chunks[idx[i]];
		}
		i = j;
	}
}

static int stage_show(struct seq_file *m, void *v)
{
	int i;

	mutex_lock(&stage_lock);
	seq_printf(m, "vermagic       : %s\n", VERMAGIC_STRING);
	seq_printf(m, "chunks         : %d x %lu MiB\n",
		   nchunks, (PAGE_SIZE << CHUNK_ORDER) >> 20);
	seq_printf(m, "run_phys       : 0x%lx\n", run_pa);
	seq_printf(m, "run_size       : 0x%lx (%lu MiB)\n", run_size, run_size >> 20);
	seq_printf(m, "run_va         : 0x%lx\n", run_va);
	seq_printf(m, "stub_pa        : 0x%lx\n",
		   stub_page ? (unsigned long)virt_to_phys(stub_page) : 0UL);
	seq_printf(m, "psci_cpu_off   : 0x%lx\n", sym_psci_cpu_off);
	for (i = 0; i < nchunks; i++)
		seq_printf(m, "  chunk[%02d] pa=0x%lx\n", i, chunk_pa[i]);
	mutex_unlock(&stage_lock);
	return 0;
}

static int stage_open(struct inode *inode, struct file *file)
{
	return single_open(file, stage_show, NULL);
}

static const struct file_operations stage_fops = {
	.owner = THIS_MODULE,
	.open = stage_open,
	.read = seq_read,
	.llseek = seq_lseek,
	.release = single_release,
};

static int stage_mem_open(struct inode *inode, struct file *file)
{
	mutex_lock(&stage_lock);
	if (!run_va || !run_size) {
		mutex_unlock(&stage_lock);
		return -ENODEV;
	}
	if (mem_open_busy) {
		mutex_unlock(&stage_lock);
		return -EBUSY;
	}
	mem_open_busy = 1;
	mutex_unlock(&stage_lock);
	return 0;
}

static int stage_mem_release(struct inode *inode, struct file *file)
{
	mutex_lock(&stage_lock);
	mem_open_busy = 0;
	mutex_unlock(&stage_lock);
	return 0;
}

static loff_t stage_mem_llseek(struct file *file, loff_t offset, int whence)
{
	loff_t newpos;

	mutex_lock(&stage_lock);
	switch (whence) {
	case SEEK_SET:
		newpos = offset;
		break;
	case SEEK_CUR:
		newpos = file->f_pos + offset;
		break;
	case SEEK_END:
		newpos = (loff_t)run_size + offset;
		break;
	default:
		mutex_unlock(&stage_lock);
		return -EINVAL;
	}
	if (newpos < 0 || (u64)newpos > run_size) {
		mutex_unlock(&stage_lock);
		return -EINVAL;
	}
	file->f_pos = newpos;
	mutex_unlock(&stage_lock);
	return newpos;
}

static ssize_t stage_mem_read(struct file *file, char __user *ubuf,
			      size_t count, loff_t *ppos)
{
	u64 pos;
	size_t avail, todo, done = 0;

	if (*ppos < 0)
		return -EINVAL;
	pos = (u64)*ppos;
	mutex_lock(&stage_lock);
	if (!run_va || pos > run_size) {
		mutex_unlock(&stage_lock);
		return -EINVAL;
	}
	if (pos == run_size || count == 0) {
		mutex_unlock(&stage_lock);
		return 0;
	}
	avail = run_size - pos;
	if (count > avail)
		count = avail;
	while (done < count) {
		todo = count - done;
		if (todo > RW_CHUNK)
			todo = RW_CHUNK;
		if (copy_to_user(ubuf + done, (const void *)(run_va + pos + done), todo)) {
			mutex_unlock(&stage_lock);
			return done ? (ssize_t)done : -EFAULT;
		}
		done += todo;
	}
	*ppos = (loff_t)(pos + done);
	mutex_unlock(&stage_lock);
	return (ssize_t)done;
}

static ssize_t stage_mem_write(struct file *file, const char __user *ubuf,
			       size_t count, loff_t *ppos)
{
	u64 pos;
	size_t avail, done = 0;

	if (*ppos < 0)
		return -EINVAL;
	pos = (u64)*ppos;
	mutex_lock(&stage_lock);
	if (!run_va || pos >= run_size) {
		mutex_unlock(&stage_lock);
		return -ENOSPC;
	}
	avail = run_size - pos;
	if (count > avail) {
		mutex_unlock(&stage_lock);
		return -ENOSPC;
	}
	while (done < count) {
		size_t todo = count - done;

		if (todo > RW_CHUNK)
			todo = RW_CHUNK;
		if (copy_from_user((void *)(run_va + pos + done), ubuf + done, todo)) {
			mutex_unlock(&stage_lock);
			return done ? (ssize_t)done : -EFAULT;
		}
		done += todo;
	}
	*ppos = (loff_t)(pos + done);
	mutex_unlock(&stage_lock);
	return (ssize_t)done;
}

static const struct file_operations stage_mem_fops = {
	.owner = THIS_MODULE,
	.open = stage_mem_open,
	.release = stage_mem_release,
	.llseek = stage_mem_llseek,
	.read = stage_mem_read,
	.write = stage_mem_write,
};

static ssize_t go_write(struct file *file, const char __user *ubuf,
			size_t count, loff_t *ppos)
{
	char cmd[128];
	unsigned long cpu = 0, image_pa = 0, dtb_pa = 0, len = 0;
	unsigned long dtb_off, dtb_tot;
	const u8 *img, *dtb;
	u64 *target;
	long rc;

	if (count == 0 || count >= sizeof(cmd))
		return -EINVAL;
	if (copy_from_user(cmd, ubuf, count))
		return -EFAULT;
	cmd[count] = '\0';
	if (sscanf(cmd, "go %lu %lx %lx %lx", &cpu, &image_pa, &dtb_pa, &len) != 4)
		return -EINVAL;
	pr_emerg("PYD1-HANDOFF: go_write entry cpu=%lu image_pa=0x%lx dtb_pa=0x%lx len=0x%lx\n",
		 cpu, image_pa, dtb_pa, len);
	if (cpu != 3) {
		pr_err("PYD1-HANDOFF: refusing cpu=%lu (expected 3)\n", cpu);
		return -EINVAL;
	}

	mutex_lock(&stage_lock);
	if (!run_pa || !run_va || !stub_page) {
		mutex_unlock(&stage_lock);
		return -ENODEV;
	}
	if (mem_open_busy) {
		mutex_unlock(&stage_lock);
		return -EBUSY;
	}
	if (image_pa != run_pa || len < 64 || len > run_size) {
		mutex_unlock(&stage_lock);
		return -ERANGE;
	}
	if (dtb_pa < run_pa || (dtb_pa - run_pa) > run_size - 40) {
		mutex_unlock(&stage_lock);
		return -ERANGE;
	}
	dtb_off = dtb_pa - run_pa;
	if (dtb_off > len || len - dtb_off < 40) {
		mutex_unlock(&stage_lock);
		return -ERANGE;
	}

	img = (const u8 *)run_va;
	dtb = (const u8 *)(run_va + dtb_off);
	dc_invalidate((void *)img, 64);
	dc_invalidate((void *)dtb, 40);
	if (img[56] != 'A' || img[57] != 'R' || img[58] != 'M' || img[59] != 'd') {
		mutex_unlock(&stage_lock);
		pr_err("PYD1-HANDOFF: missing arm64 Image magic\n");
		return -EINVAL;
	}
	if (!(dtb[0] == 0xd0 && dtb[1] == 0x0d && dtb[2] == 0xfe && dtb[3] == 0xed)) {
		mutex_unlock(&stage_lock);
		pr_err("PYD1-HANDOFF: missing DTB magic\n");
		return -EINVAL;
	}
	dtb_tot = ((unsigned long)dtb[4] << 24) | ((unsigned long)dtb[5] << 16) |
		  ((unsigned long)dtb[6] << 8) | (unsigned long)dtb[7];
	if (dtb_tot < 40 || dtb_tot > len - dtb_off) {
		mutex_unlock(&stage_lock);
		pr_err("PYD1-HANDOFF: DTB totalsize=0x%lx exceeds staged len\n", dtb_tot);
		return -EINVAL;
	}
	pr_emerg("PYD1-HANDOFF: image/dtb magic and size validation passed\n");

	rc = psci_smc(PSCI_AFFINITY_INFO, 0x80000000UL | cpu, 0, 0);
	if (rc != 1) {
		mutex_unlock(&stage_lock);
		pr_err("PYD1-HANDOFF: cpu%lu not OFF (affinity_info=%ld)\n", cpu, rc);
		return -EBUSY;
	}
	pr_emerg("PYD1-HANDOFF: cpu%lu confirmed OFF before firing\n", cpu);

	pr_emerg("PYD1-HANDOFF: flushing payload (0x%lx+0x%lx) and linear RAM\n", run_va, len);
	dc_flush_clean_inv((void *)run_va, len);
	dc_flush_clean_inv(phys_to_virt(0x40000000UL), 0x02ff0000UL);
	dc_flush_clean_inv(phys_to_virt(0x43040000UL), 0x0cbc0000UL);
	dc_flush_clean_inv(phys_to_virt(0x4ffc0000UL), 0x10040000UL);

	memcpy(stub_page, jh_go_stub_start, jh_go_stub_end - jh_go_stub_start);
	target = (u64 *)((unsigned long)stub_page + (jh_go_target - jh_go_stub_start));
	*target = image_pa;
	dc_flush_clean_inv(stub_page, PAGE_SIZE);

	{
		const u32 *sw = (const u32 *)stub_page;
		pr_emerg("PYD1-HANDOFF: stub[0..5]=%08x %08x %08x %08x %08x %08x target=0x%llx\n",
			 sw[0], sw[1], sw[2], sw[3], sw[4], sw[5], (unsigned long long)*target);
	}
	pr_emerg("PYD1-HANDOFF: CPU_ON cpu=%lu stub=0x%lx image=0x%lx dtb=0x%lx\n",
		 cpu, (unsigned long)virt_to_phys(stub_page), image_pa, dtb_pa);
	rc = psci_smc(PSCI_CPU_ON_SMC64, cpu, virt_to_phys(stub_page), dtb_pa);
	/*
	 * Log the return explicitly on BOTH outcomes. The previous trial only
	 * logged failure, so its one real trial left this ambiguous: the
	 * recovered pstore log ended right after the call with no record of
	 * whether it actually returned 0. Per the PSCI spec CPU_ON is
	 * synchronous and always returns to the caller (success means the
	 * target core has begun executing at the given entry point; it does
	 * not mean that core's own further execution is observed yet). This
	 * line is deliberately before the branch so it is emitted either way.
	 */
	pr_emerg("PYD1-HANDOFF: CPU_ON returned rc=%ld (0=target entered stub)\n", rc);
	if (rc) {
		mutex_unlock(&stage_lock);
		pr_err("PYD1-HANDOFF: CPU_ON failed rc=%ld\n", rc);
		return -EIO;
	}

	/*
	 * Deliberately NOT calling the kernel's internal psci_cpu_off() here
	 * (see park_cpu0_off comment above) -- that call path has been
	 * removed outright, not just deprioritized, because it is the prime
	 * suspect for the previous silent hang. CPU0 either attempts a raw
	 * PSCI SMC CPU_OFF (no kernel internals involved) if explicitly
	 * requested via park_cpu0_off, or just parks directly. Either way
	 * this log line is the last thing CPU0 itself will ever emit.
	 */
	local_irq_disable();
	if (park_cpu0_off) {
		pr_emerg("PYD1-HANDOFF: park_cpu0_off set; attempting raw PSCI CPU_OFF SMC\n");
		rc = psci_smc(PSCI_CPU_OFF_SMC32, 0x10000, 0, 0);
		pr_emerg("PYD1-HANDOFF: raw CPU_OFF SMC returned rc=%ld; parking in WFI\n", rc);
	} else {
		pr_emerg("PYD1-HANDOFF: park_cpu0_off not set; parking CPU0 in WFI without attempting CPU_OFF\n");
	}
	for (;;)
		asm volatile("wfi");
	return (ssize_t)count;
}

static const struct file_operations go_fops = {
	.owner = THIS_MODULE,
	.write = go_write,
	.llseek = noop_llseek,
};

static void release_resources(void)
{
	int i;

	if (go_pde) { remove_proc_entry("pyd1_go", NULL); go_pde = NULL; }
	if (stage_mem_pde) { remove_proc_entry("pyd1_stage_mem", NULL); stage_mem_pde = NULL; }
	if (stage_pde) { remove_proc_entry("pyd1_stage", NULL); stage_pde = NULL; }
	if (stub_page) { free_page((unsigned long)stub_page); stub_page = NULL; }
	for (i = 0; i < nchunks; i++) {
		if (chunks[i]) {
			memset(chunks[i], 0, PAGE_SIZE << CHUNK_ORDER);
			free_pages((unsigned long)chunks[i], CHUNK_ORDER);
			chunks[i] = NULL;
		}
	}
	nchunks = 0;
	run_pa = 0;
	run_size = 0;
	run_va = 0;
}

static int __init pyd1_handoff_init(void)
{
	int i;
	int limit = max_chunks;

	if (limit < 1 || limit > MAX_CHUNKS)
		return -EINVAL;
	for (i = 0; i < limit; i++) {
		void *p = (void *)__get_free_pages(
			GFP_KERNEL | __GFP_ZERO | __GFP_NOWARN | __GFP_RETRY_MAYFAIL,
			CHUNK_ORDER);

		if (!p)
			break;
		chunks[i] = p;
		chunk_pa[i] = virt_to_phys(p);
	}
	nchunks = i;
	if (!nchunks)
		return -ENOMEM;
	find_contiguous_run();
	if (!run_va || !run_size) {
		release_resources();
		return -ENOMEM;
	}
	stub_page = (void *)__get_free_page(GFP_KERNEL | __GFP_ZERO);
	if (!stub_page) {
		release_resources();
		return -ENOMEM;
	}
	sym_psci_cpu_off = kallsyms_lookup_name("psci_cpu_off");
	stage_pde = proc_create("pyd1_stage", 0600, NULL, &stage_fops);
	stage_mem_pde = proc_create("pyd1_stage_mem", 0600, NULL, &stage_mem_fops);
	go_pde = proc_create("pyd1_go", 0200, NULL, &go_fops);
	if (!stage_pde || !stage_mem_pde || !go_pde) {
		release_resources();
		return -ENOMEM;
	}
	pr_info("PYD1-HANDOFF: pa=0x%lx size=0x%lx stub_pa=0x%lx\n",
		run_pa, run_size, (unsigned long)virt_to_phys(stub_page));
	return 0;
}

static void __exit pyd1_handoff_exit(void)
{
	int count = nchunks;

	mutex_lock(&stage_lock);
	release_resources();
	mutex_unlock(&stage_lock);
	pr_info("PYD1-HANDOFF: released %d chunks\n", count);
}

module_init(pyd1_handoff_init);
module_exit(pyd1_handoff_exit);
MODULE_LICENSE("GPL");
MODULE_DESCRIPTION("PYD1 Stage E hardened PSCI kernel handoff module");
