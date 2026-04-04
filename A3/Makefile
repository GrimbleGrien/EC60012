PVM_ROOT ?= /opt/pvm3
PVM_ARCH ?= $(shell $(PVM_ROOT)/lib/pvmgetarch)

CC ?= g++
CFLAGS ?= -I$(PVM_ROOT)/include
LDFLAGS ?= -L$(PVM_ROOT)/lib/$(PVM_ARCH) -lpvm3

.PHONY: all demo run clean

all: demo

demo: pvm_demo

pvm_demo: pvm_demo.c
	$(CC) pvm_demo.c -o pvm_demo $(CFLAGS) $(LDFLAGS)

run: demo
	rm -f /tmp/pvm_demo.master.lock
	./pvm_demo

clean:
	rm -f pvm_demo
