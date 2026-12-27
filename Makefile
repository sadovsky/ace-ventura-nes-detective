# make: builds build/detective-core, the part that needs speed. make test: the tests, no game files needed.
CXX ?= g++
CXXFLAGS ?= -O3 -march=native
MULTITAP = third_party/multitap/src
PATCHES = $(wildcard patches/*.patch)

build/detective-core: $(wildcard src/*) build/multitap/ready
	$(CXX) $(CXXFLAGS) -std=c++17 -Wall -Wextra -Wno-unused-function -isystem build/multitap src/main.cpp build/multitap/cart.cpp -o $@

# A copy of multitap's core with our patches. The submodule itself stays as it is.
build/multitap/ready: $(MULTITAP)/emu.h $(PATCHES)
	rm -rf build/multitap
	mkdir -p build/multitap
	cp $(MULTITAP)/*.h $(MULTITAP)/optab.inc $(MULTITAP)/cart.cpp build/multitap
	for p in $(PATCHES); do patch -d build/multitap -p1 < $$p || exit 1; done
	touch $@

$(MULTITAP)/emu.h:
	git submodule update --init

test: build/detective-core
	python3 tests/test.py

clean:
	rm -rf build

.PHONY: test clean
