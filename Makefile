CPPFLAGS += -Icore_systems
CXXFLAGS += -std=c++17 -Wall -Wextra -Wpedantic -pthread
HEADERS := $(wildcard core_systems/*.h)
CORE_OBJECTS := build/Subscription.o build/ComponentManager.o

.PHONY: test
test: build/BusTest build/LifecycleTest build/SubscriptionTest
	./build/BusTest
	./build/LifecycleTest
	./build/SubscriptionTest

ifeq ($(shell uname -s),Darwin)
GTEST_PREFIX ?= $(shell command -v brew >/dev/null && brew --prefix googletest)
endif
GTEST_CPPFLAGS = $(if $(GTEST_PREFIX),-I$(GTEST_PREFIX)/include)
GTEST_LDLIBS = $(if $(GTEST_PREFIX),-L$(GTEST_PREFIX)/lib) -lgtest_main -lgtest

build/%Test: core_systems/test/%Test.cpp $(CORE_OBJECTS) $(HEADERS) | build
	$(CXX) $(CPPFLAGS) $(CXXFLAGS) $(GTEST_CPPFLAGS) $< $(CORE_OBJECTS) $(GTEST_LDLIBS) -o $@

build/%.o: core_systems/%.cpp $(HEADERS) | build
	$(CXX) $(CPPFLAGS) $(CXXFLAGS) -c $< -o $@

build:
	mkdir -p $@

.PHONY: demo
demo: build/SubscriptionTest
	./build/SubscriptionTest
