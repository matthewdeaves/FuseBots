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
# The layer check, the code health check (needs lizard) and the art tests
# (need Pillow) are Python. See `check` below for what a missing tool does.

CC     ?= cc
CFLAGS  = -std=c89 -Wall -Wextra -Wno-unused-function $(SAN) \
          -DBT_HOST_TEST -I. -I../include

# Each test and the core sources it exercises.
BINS = test_movement test_raycast test_net_wire test_blit1 test_blit8 test_frameplan test_sim test_powerups test_anim test_input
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

test_anim: test_anim.c ../src/anim.c ../src/poses.c
	$(CC) $(CFLAGS) -o $@ test_anim.c ../src/anim.c ../src/poses.c

# A classic file as it is, over the Toolbox stand-ins in toolbox/.
test_input: test_input.c ../src/input.c ../include/input_order.h
	$(CC) $(CFLAGS) -Itoolbox -o $@ test_input.c ../src/input.c

# A suite that cannot run here is named in the last line, which then never says
# that all passed. With CI or REQUIRE_ALL set, a skipped suite is a failure.
# (The Python tests exit 77 when a module they need is missing.)
PYTHON ?= python3

check: $(BINS)
	@fail=0; skipped=""; \
	run() { "$$@"; rc=$$?; \
	  if [ $$rc -eq 77 ]; then skipped="$$skipped $$suite"; \
	  elif [ $$rc -ne 0 ]; then fail=1; fi; }; \
	for t in $(BINS); do \
	  ./$$t || fail=1; \
	done; \
	if command -v $(PYTHON) >/dev/null 2>&1; then \
	  suite=check_layers.py; run $(PYTHON) check_layers.py; \
	  if $(PYTHON) -c 'import lizard' >/dev/null 2>&1; then \
	    suite=code_health.py; run $(PYTHON) ../tools/code_health.py; \
	  else \
	    echo "skipping code_health.py (needs lizard)"; \
	    skipped="$$skipped code_health.py"; \
	  fi; \
	  for suite in test_png2pict.py test_art_resources.py; do \
	    run $(PYTHON) $$suite; \
	  done; \
	else \
	  echo "skipping the Python suites (needs python3)"; \
	  skipped=" check_layers.py code_health.py test_png2pict.py test_art_resources.py"; \
	fi; \
	if [ $$fail -ne 0 ]; then \
	  echo "HOST TESTS FAILED"; exit 1; \
	elif [ -z "$$skipped" ]; then \
	  echo "ALL HOST TESTS PASSED"; \
	elif [ -n "$$CI$(REQUIRE_ALL)" ]; then \
	  echo "HOST TESTS FAILED: not run:$$skipped"; exit 1; \
	else \
	  echo "HOST TESTS PASSED, BUT NOT RUN:$$skipped"; \
	fi

clean:
	rm -f $(BINS) balance_sim lag

.PHONY: all check soak balance clean
