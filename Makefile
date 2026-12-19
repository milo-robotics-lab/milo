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


# Logger
LOGGER_SRC := common/logging/LoggerManager.cpp
LOGGER_HEADERS := $(wildcard common/logging/*.h common/errors/*.h)
LOGGER_OBJECTS := build/LoggerManager.o

SPDLOG_CPPFLAGS := $(shell pkg-config --cflags spdlog)
SPDLOG_LDLIBS := $(shell pkg-config --libs spdlog)

build/LoggerManager.o: $(LOGGER_SRC) $(LOGGER_HEADERS) | build
	$(CXX) $(CPPFLAGS) $(CXXFLAGS) -I. $(SPDLOG_CPPFLAGS) -c $< -o $@

# Logger tests
build/LoggerTest: common/logging/test/LoggerTest.cpp $(LOGGER_OBJECTS) core_systems/Subscription.cpp | build
	$(CXX) $(CPPFLAGS) $(CXXFLAGS) -I. \
	$(GTEST_CPPFLAGS) $(SPDLOG_CPPFLAGS) \
	$< $(LOGGER_OBJECTS) core_systems/Subscription.cpp \
	-o $@ $(GTEST_LDLIBS) $(SPDLOG_LDLIBS)

.PHONY: test-logger
test-logger: build/LoggerTest
	./build/LoggerTest

# Component integration tests
CORE_SRC := core_systems/ComponentManager.cpp core_systems/Subscription.cpp
MOBILE_SRC := mobile/MobileBridge.cpp

build/LoggerComponentTest: common/logging/test/LoggerComponentTest.cpp $(LOGGER_SRC) $(CORE_SRC) | build
	$(CXX) $(CPPFLAGS) $(CXXFLAGS) -I. \
	$(GTEST_CPPFLAGS) $(SPDLOG_CPPFLAGS) \
	$^ -o $@ $(GTEST_LDLIBS) $(SPDLOG_LDLIBS)

build/MobileBridgeTest: mobile/test/MobileBridgeTest.cpp $(MOBILE_SRC) $(CORE_SRC) | build
	$(CXX) $(CPPFLAGS) $(CXXFLAGS) -I. \
	$(GTEST_CPPFLAGS) \
	$^ -o $@ $(GTEST_LDLIBS)

build/LoggerBusIntegrationTest: common/logging/test/LoggerBusIntegrationTest.cpp $(LOGGER_SRC) $(MOBILE_SRC) $(CORE_SRC) | build
	$(CXX) $(CPPFLAGS) $(CXXFLAGS) -I. \
	$(GTEST_CPPFLAGS) $(SPDLOG_CPPFLAGS) \
	$^ -o $@ $(GTEST_LDLIBS) $(SPDLOG_LDLIBS)

.PHONY: test-components
test-components: build/LoggerComponentTest build/MobileBridgeTest build/LoggerBusIntegrationTest
	./build/LoggerComponentTest
	./build/MobileBridgeTest
	./build/LoggerBusIntegrationTest
