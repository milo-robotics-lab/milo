CPPFLAGS += -Iviewer -Icore_systems -Idrive -Isensor_drivers
DRIVE_TESTS := $(patsubst drive/test/%.cpp,build/%,$(wildcard drive/test/*Test.cpp))
DRIVER_TESTS := $(patsubst sensor_drivers/test/%.cpp,build/%,$(wildcard sensor_drivers/test/*Test.cpp))
CXXFLAGS += -std=c++17 -Wall -Wextra -Wpedantic -pthread
HEADERS := $(wildcard core_systems/*.h)
CORE_OBJECTS := build/Subscription.o build/ComponentManager.o

.PHONY: test
test: build/SdlDriveInputTest $(DRIVE_TESTS) $(DRIVER_TESTS) build/BusTest build/LifecycleTest build/SubscriptionTest
	@for suite in build/SdlDriveInputTest $(DRIVE_TESTS) $(DRIVER_TESTS); do ./$$suite || exit 1; done
	./build/BusTest
	./build/LifecycleTest
	./build/SubscriptionTest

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

ROBOT_OBJECTS := $(patsubst %.cpp,build/%.o,$(wildcard drive/*.cpp sensor_drivers/*.cpp))
ROBOT_HEADERS := $(wildcard drive/*.h sensor_drivers/*.h) $(HEADERS)

build/%.o: %.cpp $(ROBOT_HEADERS) | build
	mkdir -p $(dir $@)
	$(CXX) $(CPPFLAGS) $(CXXFLAGS) -O2 -c $< -o $@

build/SdlDriveInputTest: viewer/test/SdlDriveInputTest.cpp viewer/SdlDriveInput.cpp viewer/SdlDriveInput.h $(ROBOT_OBJECTS) $(ROBOT_HEADERS) $(CORE_OBJECTS) | build
	$(CXX) $(CPPFLAGS) $(SDL2_CPPFLAGS) $(CXXFLAGS) $(GTEST_CPPFLAGS) $(filter %.cpp %.o,$^) $(GTEST_LDLIBS) $(SDL2_LDLIBS) -o $@

build/CameraViewer: $(wildcard viewer/*.cpp viewer/*.h) $(ROBOT_OBJECTS) $(ROBOT_HEADERS) $(CORE_OBJECTS) | build
	$(CXX) $(CPPFLAGS) $(SDL2_CPPFLAGS) $(CXXFLAGS) -O2 $(filter %.cpp %.o,$^) $(SDL2_LDLIBS) -o $@

build/%Test: sensor_drivers/test/%Test.cpp $(ROBOT_OBJECTS) $(ROBOT_HEADERS) $(CORE_OBJECTS) | build
	$(CXX) $(CPPFLAGS) $(CXXFLAGS) $(GTEST_CPPFLAGS) $(filter %.cpp %.o,$^) $(GTEST_LDLIBS) -o $@

build/%Test: drive/test/%Test.cpp $(ROBOT_OBJECTS) $(ROBOT_HEADERS) $(CORE_OBJECTS) | build
	$(CXX) $(CPPFLAGS) $(CXXFLAGS) $(GTEST_CPPFLAGS) $(filter %.cpp %.o,$^) $(GTEST_LDLIBS) -o $@
