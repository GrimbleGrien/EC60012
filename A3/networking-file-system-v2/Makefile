CC=gcc

BASE_CFLAGS=-Wall -Wextra -O2 -Iinclude -pthread
CFLAGS=$(BASE_CFLAGS)
LIBS=

ifeq ($(OS),Windows_NT)
	CFLAGS += -static
	LIBS += -lws2_32
endif

COMMON_SRC=src/util.c src/config.c src/pvm_agent.c
NM_SRC=src/nm.c src/state_store.c src/lock_manager.c
SS_SRC=src/ss.c
CLIENT_SRC=src/client.c

all: nm ss client tests

nm:
	$(CC) $(CFLAGS) -o bin/nm $(COMMON_SRC) $(NM_SRC) $(LIBS)

ss:
	$(CC) $(CFLAGS) -o bin/ss $(COMMON_SRC) $(SS_SRC) $(LIBS)

client:
	$(CC) $(CFLAGS) -o bin/client $(COMMON_SRC) $(CLIENT_SRC) $(LIBS)

tests:
	$(CC) $(CFLAGS) -o bin/test_lock tests/test_lock.c src/lock_manager.c src/util.c $(LIBS)
	$(CC) $(CFLAGS) -o bin/test_config tests/test_config.c src/config.c
	$(CC) $(CFLAGS) -o bin/test_state tests/test_state.c src/state_store.c src/config.c

RM_CMD=rm -f
ifeq ($(OS),Windows_NT)
	RM_CMD=del /Q
endif

clean:
	$(RM_CMD) bin/nm.exe bin/ss.exe bin/client.exe bin/test_lock.exe bin/test_config.exe bin/test_state.exe 2>/dev/null || $(RM_CMD) bin/nm bin/ss bin/client bin/test_lock bin/test_config bin/test_state

.PHONY: all nm ss client tests clean
