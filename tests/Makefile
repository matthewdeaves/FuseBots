# Host unit tests for the FuseBots portable core.
#
# Native gcc, no cross toolchain, no dependencies. Compiles the pure core
# units with -DBT_HOST_TEST (which swaps the Toolbox types for host shims in
# host_mac_types.h) and links each test_*.c into its own executable.
#
#   make check   # build + run all tests, non-zero exit on any failure
#   make check SAN="-fsanitize=address,undefined -g"   # same, under sanitizers
#   make clean
#
# test_png2pict.py is the odd one out: the asset pipeline's PICT writer is
# Python, so its tests are too. They skip when python3 or Pillow is
# missing rather than failing the suite.

CC     ?= cc
CFLAGS  = -std=c89 -Wall -Wextra -Wno-unused-function $(SAN) \
          -DBT_HOST_TEST -I. -I../include

# Each test and the core sources it exercises.
BINS = test_movement test_raycast test_net_wire test_blit1 test_blit8 test_frameplan test_sim test_powerups test_anim
RULES = ../src/session.c ../src/round.c ../src/bot.c ../src/tilemap.c \
        ../src/raycast.c ../src/movement.c ../src/net_wire.c

all: check

test_movement: test_movement.c ../src/movement.c
	$(CC) $(CFLAGS) -o $@ test_movement.c ../src/movement.c

test_raycast: test_raycast.c ../src/raycast.c
	$(CC) $(CFLAGS) -o $@ test_raycast.c ../src/raycast.c

test_net_wire: test_net_wire.c ../src/net_wire.c
	$(CC) $(CFLAGS) -o $@ test_net_wire.c ../src/net_wire.c

test_sim: test_sim.c $(RULES) ../include/core.h
	$(CC) $(CFLAGS) -O2 -o $@ test_sim.c $(RULES)

test_powerups: test_powerups.c $(RULES) ../include/core.h
	$(CC) $(CFLAGS) -o $@ test_powerups.c $(RULES)

# Long run of the simulator (not part of check).
soak: test_sim
	SIM_SEEDS=20000 SIM_FUZZ=3000000 ./test_sim

# How late each machine shows the others' players (not in check).
lag: lag.c test_sim.c $(RULES) ../include/core.h
	$(CC) $(CFLAGS) -O2 -o $@ lag.c $(RULES)

# How rounds between bots go, per level, map and player count (not in check).
balance: balance_sim
	./balance_sim

balance_sim: balance.c $(RULES) ../include/core.h
	$(CC) $(CFLAGS) -O2 -o $@ balance.c $(RULES)

test_frameplan: test_frameplan.c ../src/frameplan.c ../include/frameplan.h
	$(CC) $(CFLAGS) -o $@ test_frameplan.c ../src/frameplan.c

test_blit8: test_blit8.c ../src/blit8.c
	$(CC) $(CFLAGS) -o $@ test_blit8.c ../src/blit8.c

test_blit1: test_blit1.c ../src/blit1.c ../src/frameplan.c ../src/sndres.c
	$(CC) $(CFLAGS) -o $@ test_blit1.c ../src/blit1.c ../src/frameplan.c ../src/sndres.c

test_anim: test_anim.c ../src/anim.c
	$(CC) $(CFLAGS) -o $@ test_anim.c ../src/anim.c

check: $(BINS)
	@fail=0; \
	for t in $(BINS); do \
	  ./$$t || fail=1; \
	done; \
	if command -v python3 >/dev/null 2>&1; then \
	  python3 check_layers.py || fail=1; \
	else \
	  echo "skipping check_layers.py (needs python3)"; \
	fi; \
	if python3 -c 'import lizard' >/dev/null 2>&1; then \
	  python3 ../tools/code_health.py || fail=1; \
	else \
	  echo "skipping code_health.py (needs python3 with lizard)"; \
	fi; \
	if command -v python3 >/dev/null 2>&1; then \
	  python3 test_png2pict.py || fail=1; python3 test_art_resources.py || fail=1; \
	else \
	  echo "skipping the art tests (needs python3)"; \
	fi; \
	if [ $$fail -eq 0 ]; then \
	  echo "ALL HOST TESTS PASSED"; \
	else \
	  echo "HOST TESTS FAILED"; exit 1; \
	fi

clean:
	rm -f $(BINS) balance_sim lag

.PHONY: all check soak balance clean
