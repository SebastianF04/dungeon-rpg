# make        build the game        make test   run the logic tests (no window)
# make run    build and play        make clean  delete build output
# Paths are relative on purpose: make cannot handle spaces in absolute paths.

# Oldest macOS the game runs on. Otherwise it would need this Mac's version.
export MACOSX_DEPLOYMENT_TARGET := 12.0

CXX      := clang++
WARN     := -Wall -Wextra -Wpedantic -Wshadow -Wconversion
CXXFLAGS := -std=c++20 -O2 -g $(WARN) -MMD -MP
SAN      := -fsanitize=address,undefined -fno-omit-frame-pointer
RAYLIB   := third_party/raylib
FRAMEWORKS := -framework Cocoa -framework IOKit -framework CoreVideo \
              -framework CoreAudio -framework AudioToolbox -framework OpenGL \
              -framework QuartzCore

# Game logic must not include raylib. Add new logic files here and they are
# linked into both the game and the tests.
LOGIC := TileMap Collision Navigation Player Enemy World Campaign Sounds
APP   := main Game

GAME_OBJS := $(patsubst %,build/game/%.o,$(LOGIC) $(APP))
TEST_OBJS := $(patsubst %,build/test/%.o,$(LOGIC) tests)

.PHONY: all run test clean
all: build/dungeon

run: build/dungeon
	./build/dungeon

test: build/tests
	./build/tests

build/dungeon: $(GAME_OBJS)
	$(CXX) $^ $(RAYLIB)/lib/libraylib.a $(FRAMEWORKS) -o $@

build/tests: $(TEST_OBJS)
	$(CXX) $(SAN) $^ -o $@

build/game/%.o: src/%.cpp | $(RAYLIB)/include/raylib.h
	@mkdir -p $(@D)
	$(CXX) $(CXXFLAGS) -isystem $(RAYLIB)/include -c $< -o $@

build/test/%.o: src/%.cpp
	@mkdir -p $(@D)
	$(CXX) $(CXXFLAGS) $(SAN) -c $< -o $@

build/test/%.o: tests/%.cpp
	@mkdir -p $(@D)
	$(CXX) $(CXXFLAGS) $(SAN) -Isrc -c $< -o $@

$(RAYLIB)/include/raylib.h:
	./scripts/fetch_raylib.sh

clean:
	rm -rf build

-include $(GAME_OBJS:.o=.d) $(TEST_OBJS:.o=.d)
