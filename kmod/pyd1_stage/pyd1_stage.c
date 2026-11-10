#include <linux/module.h>
#include <linux/moduleparam.h>
#include <linux/kernel.h>
#include <linux/vermagic.h>
#include <linux/proc_fs.h>
#include <linux/seq_file.h>
#include <linux/mm.h>
#include <linux/kallsyms.h>

#define CHUNK_ORDER 10
#define MAX_CHUNKS  24

static int max_chunks = 24;
module_param(max_chunks, int, 0444);
MODULE_PARM_DESC(max_chunks, "Maximum 4 MiB contiguous chunks to allocate (1..24)");

static void *chunks[MAX_CHUNKS];
static unsigned long chunk_pa[MAX_CHUNKS];
static int nchunks;
static unsigned long run_pa, run_size, run_va;
static unsigned long sym_psci_ops;
static unsigned long sym_psci_cpu_off;
static struct proc_dir_entry *stage_pde;

static u32 crc32_le_simple(u32 crc, const void *p, size_t len)
{
	const u8 *b = p;
	int i;

	while (len--) {
		crc ^= *b++;
		for (i = 0; i < 8; i++)
			crc = (crc >> 1) ^ (0xEDB88320u & -(crc & 1));
	}
	return crc;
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

	seq_printf(m, "vermagic       : %s\n", VERMAGIC_STRING);
	seq_printf(m, "chunks         : %d x %lu MiB\n",
		   nchunks, (PAGE_SIZE << CHUNK_ORDER) >> 20);
	seq_printf(m, "run_phys       : 0x%lx\n", run_pa);
	seq_printf(m, "run_size       : 0x%lx (%lu MiB)\n", run_size, run_size >> 20);
	seq_printf(m, "run_va         : 0x%lx\n", run_va);
	seq_printf(m, "psci_ops       : 0x%lx\n", sym_psci_ops);
	seq_printf(m, "psci_cpu_off   : 0x%lx\n", sym_psci_cpu_off);
	for (i = 0; i < nchunks; i++)
		seq_printf(m, "  chunk[%02d] pa=0x%lx\n", i, chunk_pa[i]);
	if (run_va) {
		const u8 *p = (const u8 *)run_va;

		seq_printf(m, "run_crc32      : 0x%08x\n",
			   ~crc32_le_simple(~0u, p, run_size));
	}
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

static void release_chunks(void)
{
	int i;

	for (i = 0; i < nchunks; i++) {
		if (chunks[i]) {
			free_pages((unsigned long)chunks[i], CHUNK_ORDER);
			chunks[i] = NULL;
		}
	}
	nchunks = 0;
	run_pa = 0;
	run_size = 0;
	run_va = 0;
}

static int __init pyd1_stage_init(void)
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
	if (!nchunks) {
		pr_err("PYD1-STAGE: failed to allocate any contiguous chunks\n");
		return -ENOMEM;
	}
	find_contiguous_run();
	sym_psci_ops = kallsyms_lookup_name("psci_ops");
	sym_psci_cpu_off = kallsyms_lookup_name("psci_cpu_off");
	stage_pde = proc_create("pyd1_stage", 0444, NULL, &stage_fops);
	if (!stage_pde) {
		pr_err("PYD1-STAGE: proc_create failed\n");
		release_chunks();
		return -ENOMEM;
	}
	pr_info("PYD1-STAGE: pa=0x%lx size=0x%lx chunks=%d psci_ops=0x%lx psci_cpu_off=0x%lx\n",
		run_pa, run_size, nchunks, sym_psci_ops, sym_psci_cpu_off);
	return 0;
}

static void __exit pyd1_stage_exit(void)
{
	int count = nchunks;

	if (stage_pde) {
		remove_proc_entry("pyd1_stage", NULL);
		stage_pde = NULL;
	}
	release_chunks();
	pr_info("PYD1-STAGE: released %d chunks\n", count);
}

module_init(pyd1_stage_init);
module_exit(pyd1_stage_exit);
MODULE_LICENSE("GPL");
MODULE_DESCRIPTION("PYD1 Stage B read-only contiguous RAM staging module");
