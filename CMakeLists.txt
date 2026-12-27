cmake_minimum_required(VERSION 3.20)
project(Milo LANGUAGES CXX)

set(CMAKE_CXX_STANDARD 17)
set(CMAKE_CXX_STANDARD_REQUIRED ON)
set(CMAKE_CXX_EXTENSIONS OFF)
if(CMAKE_CXX_COMPILER_ID MATCHES "GNU|Clang")
    add_compile_options(-Wall -Wextra -Wpedantic)
endif()

find_package(Threads REQUIRED)
find_package(SDL2 REQUIRED)
find_package(spdlog REQUIRED)
find_path(MAGIC_ENUM_INCLUDE_DIR magic_enum/magic_enum.hpp REQUIRED)

add_library(CoreSystems core_systems/ComponentManager.cpp core_systems/Subscription.cpp)
target_include_directories(CoreSystems PUBLIC core_systems)
target_link_libraries(CoreSystems PUBLIC Threads::Threads)

add_library(SensorDrivers
    sensor_drivers/CameraAssembler.cpp
    sensor_drivers/LoopbackSocket.cpp
    sensor_drivers/UdpCameraReceiver.cpp
    sensor_drivers/UdpImuReceiver.cpp
    sensor_drivers/UdpLidarReceiver.cpp)
target_include_directories(SensorDrivers PUBLIC sensor_drivers)
target_link_libraries(SensorDrivers PUBLIC CoreSystems)

add_library(Viewer viewer/CameraDisplay.cpp viewer/SdlDriveInput.cpp)
target_include_directories(Viewer PUBLIC viewer)
target_link_libraries(Viewer PUBLIC SensorDrivers SDL2::SDL2)

add_library(Logger common/logging/LoggerManager.cpp)
target_include_directories(Logger PUBLIC . ${MAGIC_ENUM_INCLUDE_DIR})
target_link_libraries(Logger PUBLIC spdlog::spdlog)

# The drive arbiter has no ROS dependencies.
add_library(DriveArbiter ros2/drive/DriveArbiter.cpp)
target_include_directories(DriveArbiter PUBLIC ros2/drive PRIVATE .)
target_link_libraries(DriveArbiter PUBLIC CoreSystems)

include(CTest)
if(BUILD_TESTING)
    find_package(GTest REQUIRED)

    function(milo_test suite directory)
        add_executable(${suite} ${directory}/${suite}.cpp)
        target_link_libraries(${suite} PRIVATE GTest::gtest_main ${ARGN})
        add_test(NAME ${suite} COMMAND ${suite})
    endfunction()

    milo_test(BusTest core_systems/test CoreSystems)
    milo_test(LifecycleTest core_systems/test CoreSystems)
    milo_test(SubscriptionTest core_systems/test CoreSystems)
    milo_test(CameraAssemblerTest sensor_drivers/test SensorDrivers)
    milo_test(UdpCameraReceiverTest sensor_drivers/test SensorDrivers)
    milo_test(UdpImuReceiverTest sensor_drivers/test SensorDrivers)
    milo_test(UdpLidarReceiverTest sensor_drivers/test SensorDrivers)
    milo_test(SdlDriveInputTest viewer/test Viewer)
    milo_test(LoggerTest common/logging/test Logger)
    milo_test(DriveArbiterTest ros2/drive/test DriveArbiter)
endif()

option(BUILD_ROS2 "Build the ROS 2 applications and integration tests" ON)
if(BUILD_ROS2)
    enable_language(C)
    add_subdirectory(ros2)
endif()
