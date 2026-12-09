obj-m := pyd1_handoff.o
pyd1_handoff-y := pyd1_handoff_main.o go_stub.o
KDIR ?= /work/linux-5.4.225

all:
	$(MAKE) -C $(KDIR) M=$(CURDIR) ARCH=arm64 CROSS_COMPILE=aarch64-linux-gnu- modules

clean:
	$(MAKE) -C $(KDIR) M=$(CURDIR) clean
