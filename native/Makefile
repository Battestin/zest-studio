# Atalho para Linux sem CMake: make test
CXX ?= g++
CXXFLAGS ?= -std=c++17 -O3 -Wall -Wextra -Wpedantic
CORE = src/engine.cpp src/effects.cpp src/routing.cpp src/demo.cpp
HEADERS = $(wildcard include/zest/*.hpp)

all: build/zest_tests build/zest_render

build/zest_tests: tests/test_engine.cpp $(CORE) $(HEADERS)
	@mkdir -p build
	$(CXX) $(CXXFLAGS) -Iinclude tests/test_engine.cpp $(CORE) -o $@

build/zest_render: tools/render.cpp $(CORE) $(HEADERS)
	@mkdir -p build
	$(CXX) $(CXXFLAGS) -Iinclude tools/render.cpp $(CORE) -o $@

test: build/zest_tests
	./build/zest_tests

clean:
	rm -rf build
.PHONY: all test clean
