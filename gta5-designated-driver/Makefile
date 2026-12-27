# Cross-build with MinGW-w64 (apt install g++-mingw-w64-x86-64), or run the tests natively.
# The native bridge and basic types are shared with ../gta5-combat-overhaul.
CROSS ?= x86_64-w64-mingw32-
SHARED = ../gta5-combat-overhaul
FLAGS = -std=c++17 -O2 -Wall -Wextra -Isrc -I$(SHARED)/src
CORE = $(filter-out src/platform_win.cpp,$(wildcard src/*.cpp))
HEADERS = $(wildcard src/*.h) $(wildcard tests/*.h) $(SHARED)/src/core.h $(SHARED)/src/invoke.h

all: dist/DesignatedDriver.asi

dist/DesignatedDriver.asi: $(CORE) src/platform_win.cpp $(HEADERS) $(SHARED)/tools/ScriptHookV.def
	@mkdir -p build dist
	$(CROSS)dlltool -d $(SHARED)/tools/ScriptHookV.def -l build/libshv.a
	$(CROSS)g++ $(FLAGS) -DNDEBUG -DWIN32_LEAN_AND_MEAN -DNOMINMAX -fno-exceptions -fno-rtti -shared -static -s \
	  -Wl,--no-insert-timestamp -Wl,--exclude-all-symbols -o $@ $(CORE) src/platform_win.cpp build/libshv.a

PARTS = accuracy missions traffic rules calm cut control trouble craft plane trevor land1 land2 land3 land4 menu busy1 busy2 busy3 busy4 dense1 dense2 dense3 dense4
test: build/sim   # the parts are independent, so they run side by side
	@rm -f build/*.cov; printf '%s\n' $(PARTS) | xargs -P $$(nproc) -I{} sh -c './build/sim {} > build/{}.txt 2>&1'; r=$$?; \
	for p in $(PARTS); do cat build/$$p.txt; done; ./build/sim coverage build/*.cov && exit $$r

build/sim: $(CORE) tests/sim.cpp $(HEADERS)
	@mkdir -p build
	printf '%s\n' $(CORE) tests/sim.cpp | xargs -P $$(nproc) -I{} sh -c 'g++ $(FLAGS) -g -fsanitize=address,undefined -c {} -o build/$$(basename {}).o'
	g++ -fsanitize=address,undefined -o $@ $(patsubst src/%,build/%.o,$(CORE)) build/sim.cpp.o

clean:
	rm -rf build
.PHONY: all test clean
