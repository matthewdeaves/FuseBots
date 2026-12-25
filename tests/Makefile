# The tests by their old names. CMake builds them (cmake/host.cmake) and ctest
# runs them; the game's own folders are beside this one.
#
#   make check   # the tests, then the health checks if their tools are here
#   make check SAN="-fsanitize=address,undefined -g"   # under sanitizers
#   make check JOBS=8   # with as many processes; 2 if not said
#   make soak    # test_sim with 20000 seeds and 3000000 fuzzed messages
#   make balance # how rounds between bots go, per level, map and player count
#   make skill   # rounds between bots of different skill and habit
#   make lag     # how late each machine shows the others' players
#
# CLOG_DIR, PEERTALK_DIR and GAMEKIT_DIR as in tools/build-sdl.sh.

ROOT := $(abspath ..)
BUILD ?= $(ROOT)/build-tests
# beside this folder if they are there; CMake fetches them if not
ifneq ($(wildcard $(ROOT)/../clog/CMakeLists.txt),)
export CLOG_DIR ?= $(ROOT)/../clog
endif
ifneq ($(wildcard $(ROOT)/../peertalk/CMakeLists.txt),)
export PEERTALK_DIR ?= $(ROOT)/../peertalk
endif
ifneq ($(wildcard $(ROOT)/../gamekit/CMakeLists.txt),)
export GAMEKIT_DIR ?= $(ROOT)/../gamekit
endif
JOBS ?= 2
TOOLS = lizard cppcheck jscpd shellcheck clang-tidy ruff

all: check

$(BUILD)/built: FORCE
	cmake -S $(ROOT) -B $(BUILD) -DCMAKE_C_FLAGS="$(SAN)" > /dev/null

# With CI or REQUIRE_ALL set, a missing tool is a failure.
check: $(BUILD)/built
	cmake --build $(BUILD) -j $(JOBS)
	ctest --test-dir $(BUILD) --output-on-failure -j $(JOBS)
	@missing=; for t in $(TOOLS); do \
	  command -v $$t > /dev/null || missing="$$missing $$t"; done; \
	if [ -z "$$missing" ] || [ -n "$$CI$(REQUIRE_ALL)" ]; then \
	  cmake --build $(BUILD) --target health; \
	else \
	  echo "HEALTH NOT CHECKED, not here:$$missing"; \
	fi

soak: $(BUILD)/built
	cmake --build $(BUILD) -j $(JOBS) --target test_sim
	SIM_SEEDS=20000 SIM_FUZZ=3000000 $(BUILD)/test_sim

balance skill lag: $(BUILD)/built
	cmake --build $(BUILD) -j $(JOBS) --target $@
	$(BUILD)/$@

clean:
	cmake -E rm -rf $(BUILD)

FORCE:
.PHONY: all check soak balance skill lag clean FORCE
