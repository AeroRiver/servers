CXX ?= g++
CXXFLAGS ?= -O2 -Wall -Wextra -Wpedantic
CPPFLAGS += -Iinclude
STANDARD := -std=c++17
HEADERS := $(wildcard include/telemetry/*.hpp)
SOURCES := $(wildcard src/*.cpp)

.PHONY: all install-deps build run clean unit integration test
all: build

install-deps:
	sudo apt-get update
	sudo apt-get install -y g++ nlohmann-json3-dev python3

build: server

server: server.cpp $(SOURCES) $(HEADERS)
	$(CXX) $(CPPFLAGS) $(CXXFLAGS) $(STANDARD) server.cpp $(SOURCES) $(LDFLAGS) $(LDLIBS) -o $@

run: build
	./server

unit-tests: tests/unit/test_contract.cpp src/contract.cpp $(HEADERS)
	$(CXX) $(CPPFLAGS) $(CXXFLAGS) $(STANDARD) tests/unit/test_contract.cpp src/contract.cpp $(LDFLAGS) $(LDLIBS) -o $@

unit: unit-tests
	./unit-tests
	python3 -m unittest discover -s tests/unit -v

integration: build
	timeout 100 python3 -m unittest discover -s tests/integration -v

test: unit integration

clean:
	$(RM) server unit-tests
