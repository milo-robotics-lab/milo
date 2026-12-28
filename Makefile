CPPFLAGS += -I. -Icore_systems -Isensor_drivers
DRIVER_TESTS := $(patsubst sensor_drivers/test/%.cpp,build/%,$(wildcard sensor_drivers/test/*Test.cpp))
CXXFLAGS += -std=c++17 -Wall -Wextra -Wpedantic -pthread
HEADERS := $(wildcard core_systems/*.h)
CORE_OBJECTS := build/Subscription.o build/ComponentManager.o

.PHONY: test
test: build/BusTest build/LifecycleTest build/SubscriptionTest build/LoggerTest build/CameraTest
	./build/BusTest
	./build/LifecycleTest
	./build/SubscriptionTest
	./build/LoggerTest
	MILO_TEST_VIDEO="$(abspath $(TEST_VIDEO))" ./build/CameraTest

ifeq ($(shell uname -s),Darwin)
SDL2_PREFIX ?= $(shell command -v brew >/dev/null && brew --prefix sdl2)
GTEST_PREFIX ?= $(shell command -v brew >/dev/null && brew --prefix googletest)
endif
SDL2_CPPFLAGS = $(if $(SDL2_PREFIX),-I$(SDL2_PREFIX)/include)
SDL2_LDLIBS = $(if $(SDL2_PREFIX),-L$(SDL2_PREFIX)/lib) -lSDL2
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

ROBOT_OBJECTS := $(patsubst %.cpp,build/%.o,$(wildcard sensor_drivers/*.cpp))
ROBOT_HEADERS := $(wildcard sensor_drivers/*.h) $(HEADERS)

build/%.o: %.cpp $(ROBOT_HEADERS) | build
	mkdir -p $(dir $@)
	$(CXX) $(CPPFLAGS) $(CXXFLAGS) -O2 -c $< -o $@

build/%Test: sensor_drivers/test/%Test.cpp $(ROBOT_OBJECTS) $(ROBOT_HEADERS) $(CORE_OBJECTS) | build
	$(CXX) $(CPPFLAGS) $(CXXFLAGS) $(GTEST_CPPFLAGS) $(filter %.cpp %.o,$^) $(GTEST_LDLIBS) -o $@

# Logger
LOGGER_SRC := common/logging/LoggerManager.cpp
LOGGER_HEADERS := $(wildcard common/logging/*.h common/errors/*.h)
LOGGER_OBJECTS := build/LoggerManager.o

# Camera
CAMERA_SRC := perception/camera/CameraCapture.cpp \
              perception/camera/CameraComponent.cpp

CORE_SRC := core_systems/Subscription.cpp \
            core_systems/ComponentManager.cpp

# Dependencies
SPDLOG_CPPFLAGS := $(shell pkg-config --cflags spdlog)
SPDLOG_LDLIBS := $(shell pkg-config --libs spdlog)

OPENCV_CPPFLAGS := $(shell pkg-config --cflags opencv4)
OPENCV_LDLIBS := $(shell pkg-config --libs opencv4)

# Logger object
build/LoggerManager.o: $(LOGGER_SRC) $(LOGGER_HEADERS) | build
	$(CXX) $(CPPFLAGS) $(CXXFLAGS) -I. $(SPDLOG_CPPFLAGS) -c $< -o $@

# Logger tests
build/LoggerTest: common/logging/test/LoggerTest.cpp $(LOGGER_OBJECTS) $(LOGGER_HEADERS) | build
	$(CXX) $(CPPFLAGS) $(CXXFLAGS) -I. \
		$(GTEST_CPPFLAGS) $(SPDLOG_CPPFLAGS) \
		$< $(LOGGER_OBJECTS) \
		-o $@ $(GTEST_LDLIBS) $(SPDLOG_LDLIBS)

.PHONY: test-logger
test-logger: build/LoggerTest
	./build/LoggerTest

# Camera integration test
TEST_VIDEO := perception/camera/test/test.mp4

build/CameraTest: perception/camera/test/CameraTest.cpp $(CAMERA_SRC) $(LOGGER_SRC) $(CORE_SRC) | build
	$(CXX) $(CPPFLAGS) $(CXXFLAGS) -I. \
		$(GTEST_CPPFLAGS) $(SPDLOG_CPPFLAGS) $(OPENCV_CPPFLAGS) \
		$^ -o $@ \
		$(GTEST_LDLIBS) $(SPDLOG_LDLIBS) $(OPENCV_LDLIBS)

.PHONY: test-camera
test-camera: build/CameraTest
	MILO_TEST_VIDEO="$(abspath $(TEST_VIDEO))" ./build/CameraTest
