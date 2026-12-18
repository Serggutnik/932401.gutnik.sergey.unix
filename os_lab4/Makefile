obj-m += tsulab.o

#KDIR ?= /lib/modules/$(shell uname -r)/build
KDIR ?= /lib/modules/6.12.58-gentoo-dist/build

PWD := $(shell pwd)

all:
	$(MAKE) -C $(KDIR) M=$(PWD) modules

clean:
	$(MAKE) -C $(KDIR) M=$(PWD) clean
