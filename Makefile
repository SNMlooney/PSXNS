CXXFLAGS ?= -O2 -Wall -Wextra -Wpedantic
COMMON = src/cpu.cpp src/cpu.hpp src/mmu.hpp guest/mmu.inc guest/mmu_low.inc src/board.hpp src/timer.hpp guest/hello.inc guest/timer.inc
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
	./build/psxns --timer
	./build/psxns --mmu
	./build/psxns --mmu-low
	./build/psxns
run: build/psxns
	./build/psxns
clean:
	rm -rf build

.PHONY: verify
verify: test
	./build/psxns --trace 2>build/trace
	./build/psxns --timer --trace 2>build/timer.trace
	./build/psxns --mmu --trace 2>build/mmu.trace
	./build/psxns --mmu-low --trace 2>build/mmu_low.trace
	sha256sum --check tests/trace.sha256

PYTHON ?= python3
.PHONY: verify-unicorn verify-qemu
verify-unicorn: verify
	$(PYTHON) tools/reference.py
verify-qemu: verify
	$(PYTHON) tools/qemu_check.py
