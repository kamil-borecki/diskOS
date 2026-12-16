# SPDX-License-Identifier: GPL-3.0-or-later
# Copyright (C) 2026 diskOS contributors
# Off-device host tests for diskOS pure-logic modules (arch#5 harness).
# Native x86-64 build with sanitizers + CFG_* paths pointed at a temp dir. Does NOT touch the
# device build (separate dir, separate Makefile). Run: make -C tests run
CC ?= cc
CFLAGS := -g -O1 -Wall -Wextra -fsanitize=address,undefined -fno-sanitize-recover=all -fno-omit-frame-pointer
TDIR := /tmp/diskos_cfgtest
DEFS := -DCFG_PATH='"$(TDIR)/diskos.conf"' -DCFG_DIR='"$(TDIR)"' \
        -DLEGACY_CONF='"$(TDIR)/nolegacy1"' -DLEGACY_SWIPE='"$(TDIR)/nolegacy2"'

config_test: ../config.c config_test.c ../config.h
	$(CC) $(CFLAGS) $(DEFS) -I.. ../config.c config_test.c -o $@

playstate_test: ../playstate.c playstate_test.c ../playstate.h
	$(CC) $(CFLAGS) -I.. ../playstate.c playstate_test.c -o $@

# SQLite is compiled once, WITHOUT sanitizers (it is third-party and large); enginedb.c links it from later tasks.
SQLITE_DEFS := -DSQLITE_THREADSAFE=1 -DSQLITE_OMIT_LOAD_EXTENSION -DSQLITE_DQS=0
sqlite3_host.o: ../sqlite3.c ../sqlite3.h
	$(CC) -O1 -w $(SQLITE_DEFS) -c ../sqlite3.c -o $@

enginedb_test: ../enginedb.c ../enginedb.h enginedb_test.c sqlite3_host.o
	$(CC) $(CFLAGS) -DED_TEST -I.. ../enginedb.c enginedb_test.c sqlite3_host.o -lpthread -ldl -lm -o $@

engineplaylists_test: ../engineplaylists.c ../engineplaylists.h ../enginedb.c engineplaylists_test.c sqlite3_host.o
	$(CC) $(CFLAGS) -DED_TEST -I.. ../engineplaylists.c ../enginedb.c engineplaylists_test.c sqlite3_host.o -lpthread -ldl -lm -o $@

.PHONY: run clean
run: config_test playstate_test enginedb_test engineplaylists_test
	./config_test
	@echo "--- playstate ---"
	./playstate_test
	@echo "--- enginedb ---"
	./enginedb_test
	@echo "--- engineplaylists ---"
	./engineplaylists_test

clean:
	rm -f config_test playstate_test enginedb_test engineplaylists_test sqlite3_host.o
