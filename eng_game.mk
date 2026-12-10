# ENG RACER: builds against the engine simulator next door (ENGSIM). One translation unit, like the
# simulator: eng_game.cpp includes the simulator's src/ and engines/ and the game's game/*.hpp.
ENGSIM   ?= ../engine_simulator
CXX      ?= g++
CXXFLAGS ?= -std=c++20 -O2 -Wall -Wextra -Wno-unused-parameter -Wno-unused-function
LDLIBS   += -lsfml-audio -lsfml-graphics -lsfml-window -lsfml-system

ifeq ($(shell uname -s),Darwin)
SFML     ?= /opt/homebrew
CPPFLAGS += -DGL_SILENCE_DEPRECATION
LDLIBS   += -framework OpenGL
else
SFML     ?= /usr/local
LDLIBS   += -lGL
endif

CPPFLAGS += -DGL_GLEXT_PROTOTYPES -I$(ENGSIM) -I$(SFML)/include
LDFLAGS  += -L$(SFML)/lib -Wl,-rpath,$(SFML)/lib

HEADERS = $(wildcard game/*.hpp) $(wildcard $(ENGSIM)/src/*.hpp) $(filter-out $(ENGSIM)/engines/_%,$(wildcard $(ENGSIM)/engines/*/*.hpp))

all: eng_game

# the simulator's generated engines/all.hpp comes from its own Makefile (its meshes too: build the
# simulator once with `make -C $(ENGSIM)` before playing)
engsim:
	@$(MAKE) --no-print-directory -C $(ENGSIM) engines/all.hpp

eng_game: eng_game.cpp $(HEADERS) | engsim
	$(CXX) $(CXXFLAGS) $(CPPFLAGS) $< -o $@ $(LDFLAGS) $(LDLIBS)

run: eng_game
	./eng_game --engsim $(ENGSIM)

# unit tests for the vehicle-to-vehicle collision physics (game/rigid.hpp: no simulator needed)
tests/rigid_test: tests/rigid_test.cpp game/rigid.hpp
	$(CXX) $(CXXFLAGS) $< -o $@

test-rigid: tests/rigid_test
	./tests/rigid_test

# headless checks: the collision unit tests, then the autopilot drives a car and a bike in every
# mode, traffic rules are checked
test: eng_game test-rigid
	@fail=0; \
	for run in "lfa endless" "inline4 twoway" "s1000rr endless" "mxking timetrial" "road-glide free" "ca2006 twoway" "agera-r endless"; do \
		set -- $$run; printf '%-11s %-9s ' $$1 $$2; \
		out=$$(./eng_game --engsim $(ENGSIM) --vehicle $$1 --mode $$2 --test 60 --seed 7); rc=$$?; \
		printf '%s\n' "$$out" | grep -E '^(result|average)' ; printf '%s\n' "$$out" | tail -1; \
		if [ $$rc -ne 0 ]; then fail=1; fi; \
	done; exit $$fail

clean:
	rm -f eng_game tests/rigid_test

.PHONY: all engsim run test test-rigid clean
