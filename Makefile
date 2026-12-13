# Convenience wrapper around CMake.
#   make         build everything
#   make test    build and run all tests
#   make asan    build and test with AddressSanitizer and UBSan
#   make format  apply clang-format
#   make run     run the scripted demo session
BUILD ?= build

all:
	cmake -S . -B $(BUILD) -DCMAKE_BUILD_TYPE=Debug
	cmake --build $(BUILD) -j

test: all
	ctest --test-dir $(BUILD) --output-on-failure

asan:
	cmake -S . -B build-asan -DCMAKE_BUILD_TYPE=Debug -DMWC_SANITIZERS=ON
	cmake --build build-asan -j
	ctest --test-dir build-asan --output-on-failure

run: all
	$(BUILD)/mwc_sim < tests/sessions/basic.txt

format:
	clang-format -i firmware/src/* firmware/sim/* tests/*.cpp tests/*.h

clean:
	rm -rf $(BUILD) build-asan

.PHONY: all test asan run format clean
