cmake_minimum_required(VERSION 3.16)
project(milo_ros2 LANGUAGES C CXX)
set(CMAKE_CXX_STANDARD 17)
find_package(ament_cmake REQUIRED)
find_package(rclcpp REQUIRED)
find_package(sensor_msgs REQUIRED)
find_package(nav_msgs REQUIRED)
find_package(rosgraph_msgs REQUIRED)
find_package(geometry_msgs REQUIRED)
find_package(tf2 REQUIRED)
find_package(tf2_msgs REQUIRED)
find_package(tf2_ros REQUIRED)
find_package(SDL2 REQUIRED)
find_package(GTest REQUIRED)

file(GLOB sources CONFIGURE_DEPENDS ../viewer/*.cpp)
add_library(Ros2Bridge Ros2Bridge.cpp ../core_systems/Subscription.cpp)
target_include_directories(Ros2Bridge PUBLIC . ../core_systems ../sensor_drivers)
ament_target_dependencies(Ros2Bridge rclcpp sensor_msgs nav_msgs geometry_msgs)
add_library(SensorReceivers ../sensor_drivers/LoopbackSocket.cpp
    ../sensor_drivers/UdpImuReceiver.cpp ../sensor_drivers/UdpLidarReceiver.cpp)
target_include_directories(SensorReceivers PUBLIC ../sensor_drivers ../core_systems)
add_executable(MiloCoreSystems ../core_systems/Main.cpp ${sources} ../core_systems/ComponentManager.cpp
    ../sensor_drivers/CameraAssembler.cpp ../sensor_drivers/UdpCameraReceiver.cpp)
target_include_directories(MiloCoreSystems PRIVATE . ../viewer ../core_systems ../sensor_drivers)
target_link_libraries(MiloCoreSystems SDL2::SDL2 SensorReceivers Ros2Bridge)

# Deliberately link no Milo code into the independent ROS subscriber.
add_executable(Ros2DeliveryTest test/Ros2DeliveryTest.cpp)
target_link_libraries(Ros2DeliveryTest GTest::gtest_main)
ament_target_dependencies(Ros2DeliveryTest rclcpp sensor_msgs nav_msgs rosgraph_msgs)

add_executable(MiloFramesTest test/MiloFramesTest.cpp)
target_link_libraries(MiloFramesTest GTest::gtest_main)
ament_target_dependencies(MiloFramesTest rclcpp tf2 tf2_msgs tf2_ros)

find_package(controller_manager REQUIRED)
find_package(diff_drive_controller REQUIRED)
add_library(DriveSetup drive/DriveSetup.cpp drive/DriveArbiterController.cpp
    drive/IsaacWheelSystem.cpp drive/DriveArbiter.cpp)
target_include_directories(DriveSetup PUBLIC drive ../core_systems PRIVATE ..)
target_link_libraries(DriveSetup PUBLIC controller_manager::controller_manager)
ament_target_dependencies(DriveSetup PUBLIC geometry_msgs)
add_executable(DriveSetupTest drive/test/DriveSetupTest.cpp)
target_link_libraries(DriveSetupTest DriveSetup GTest::gtest_main)
ament_target_dependencies(DriveSetupTest rosgraph_msgs)

add_library(IsaacDrive drive/IsaacDrive.cpp ../sensor_drivers/LoopbackSocket.cpp)
target_include_directories(IsaacDrive PUBLIC drive ../sensor_drivers)
ament_target_dependencies(IsaacDrive rclcpp rosgraph_msgs)

add_library(RosRuntime RosRuntime.cpp)
target_include_directories(RosRuntime PUBLIC .)
target_link_libraries(RosRuntime PUBLIC DriveSetup IsaacDrive)

add_executable(MiloRos Main.cpp MiloStaticTransforms.cpp)
target_link_libraries(MiloRos RosRuntime)
ament_target_dependencies(MiloRos rclcpp geometry_msgs tf2 tf2_ros)

add_executable(MiloDrivePipelineTest drive/test/MiloDrivePipelineTest.cpp)
target_link_libraries(MiloDrivePipelineTest RosRuntime Ros2Bridge GTest::gtest_main)

add_executable(IsaacSteeringTest drive/test/IsaacSteeringTest.cpp ../viewer/SdlDriveInput.cpp)
target_include_directories(IsaacSteeringTest PRIVATE ../viewer)
target_link_libraries(IsaacSteeringTest Ros2Bridge SDL2::SDL2 GTest::gtest_main)

foreach(suite RoomScanTest SimulatedSensorsTest)
    add_executable(${suite} test/${suite}.cpp)
    target_link_libraries(${suite} SensorReceivers Ros2Bridge GTest::gtest_main)
endforeach()
