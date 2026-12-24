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


# Camera integration test
CAMERA_SRC := perception/camera/CameraCapture.cpp \
              perception/camera/CameraComponent.cpp

LOGGER_SRC := common/logging/LoggerManager.cpp
CORE_SRC := core_systems/Subscription.cpp \
            core_systems/ComponentManager.cpp

OPENCV_CPPFLAGS := $(shell pkg-config --cflags opencv4)
OPENCV_LDLIBS := $(shell pkg-config --libs opencv4)

SPDLOG_CPPFLAGS := $(shell pkg-config --cflags spdlog)
SPDLOG_LDLIBS := $(shell pkg-config --libs spdlog)

TEST_VIDEO := perception/camera/test/test.mp4

build/CameraTest: perception/camera/test/CameraTest.cpp $(CAMERA_SRC) $(LOGGER_SRC) $(CORE_SRC) | build
	$(CXX) $(CPPFLAGS) $(CXXFLAGS) -I. \
		$(GTEST_CPPFLAGS) $(SPDLOG_CPPFLAGS) $(OPENCV_CPPFLAGS) \
		$^ -o $@ \
		$(GTEST_LDLIBS) $(SPDLOG_LDLIBS) $(OPENCV_LDLIBS)

.PHONY: test-camera
test-camera: build/CameraTest
	MILO_TEST_VIDEO="$(abspath $(TEST_VIDEO))" ./build/CameraTest

