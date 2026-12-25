CXXFLAGS ?= -O2 -Wall -Wextra -Wpedantic
COMMON = src/cpu.cpp src/cpu.hpp src/board.hpp guest/hello.inc
.PHONY: all run test clean
all: build/psxns
build/psxns: src/main.cpp $(COMMON)
	mkdir -p build
	$(CXX) $(CXXFLAGS) -std=c++20 -Isrc src/main.cpp src/cpu.cpp -o $@
build/tests: tests/tests.cpp $(COMMON)
	mkdir -p build
	$(CXX) $(CXXFLAGS) -std=c++20 -Isrc tests/tests.cpp src/cpu.cpp -o $@
test: build/tests build/psxns
	./build/tests
	./build/psxns
run: build/psxns
	./build/psxns
clean:
	rm -rf build

.PHONY: verify
verify: test
	./build/psxns --trace 2>build/trace
	sha256sum --check tests/trace.sha256
