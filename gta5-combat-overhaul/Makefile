# Cross-build with MinGW-w64 (apt install g++-mingw-w64-x86-64), or run the logic tests natively.
CROSS ?= x86_64-w64-mingw32-
CXXFLAGS_COMMON = -std=c++17 -O2 -Wall -Wextra
CORE = $(filter-out src/platform_win.cpp,$(wildcard src/*.cpp))
HEADERS = $(wildcard src/*.h) $(wildcard tests/*.h)

all: dist/BlacktopCombat.asi

dist/BlacktopCombat.asi: $(CORE) src/platform_win.cpp $(HEADERS) tools/ScriptHookV.def
	@mkdir -p build dist
	$(CROSS)dlltool -d tools/ScriptHookV.def -l build/libshv.a
	$(CROSS)g++ $(CXXFLAGS_COMMON) -DNDEBUG -DWIN32_LEAN_AND_MEAN -DNOMINMAX -fno-exceptions -fno-rtti -shared -static -s \
	  -Wl,--no-insert-timestamp -Wl,--exclude-all-symbols -o $@ $(CORE) src/platform_win.cpp build/libshv.a -lwinmm

test: build/sim
	./build/sim

build/sim: $(CORE) tests/sim.cpp $(HEADERS)
	@mkdir -p build
	g++ $(CXXFLAGS_COMMON) -g -fsanitize=address,undefined -Isrc -o $@ $(CORE) tests/sim.cpp

clean:
	rm -rf build
.PHONY: all test clean
