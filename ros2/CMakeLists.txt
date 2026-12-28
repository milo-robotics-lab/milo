find_package(ament_cmake REQUIRED)
find_package(rclcpp REQUIRED)
find_package(sensor_msgs REQUIRED)
find_package(nav_msgs REQUIRED)
find_package(rosgraph_msgs REQUIRED)
find_package(geometry_msgs REQUIRED)
find_package(tf2 REQUIRED)
find_package(tf2_ros REQUIRED)
find_package(controller_manager REQUIRED)
find_package(diff_drive_controller REQUIRED)

add_library(Ros2Bridge Ros2Bridge.cpp)
target_include_directories(Ros2Bridge PUBLIC .)
target_link_libraries(Ros2Bridge PUBLIC SensorDrivers)
ament_target_dependencies(Ros2Bridge PUBLIC rclcpp sensor_msgs nav_msgs geometry_msgs)

add_executable(MiloCoreSystems ../core_systems/Main.cpp)
target_link_libraries(MiloCoreSystems PRIVATE Viewer Ros2Bridge)

add_library(DriveSetup drive/DriveSetup.cpp drive/DriveArbiterController.cpp
    drive/IsaacWheelSystem.cpp)
target_include_directories(DriveSetup PUBLIC drive)
target_link_libraries(DriveSetup PUBLIC DriveArbiter controller_manager::controller_manager)
ament_target_dependencies(DriveSetup PUBLIC geometry_msgs)

add_library(IsaacDrive drive/IsaacDrive.cpp)
target_include_directories(IsaacDrive PUBLIC drive)
target_link_libraries(IsaacDrive PUBLIC SensorDrivers)
ament_target_dependencies(IsaacDrive PUBLIC rclcpp rosgraph_msgs)

find_package(robot_localization REQUIRED)
find_package(std_srvs REQUIRED)
find_package(nav2_msgs REQUIRED)
find_package(rclcpp_action REQUIRED)
add_library(RosRuntime RosRuntime.cpp drive/NavigationGoalManager.cpp)
target_include_directories(RosRuntime PUBLIC .)
# Jazzy exports rl_lib through the legacy library list alongside its interface targets.
target_link_libraries(RosRuntime PUBLIC DriveSetup IsaacDrive ${robot_localization_LIBRARIES})
ament_target_dependencies(RosRuntime PUBLIC robot_localization nav_msgs sensor_msgs tf2_ros std_srvs nav2_msgs rclcpp_action)

add_executable(MiloRos Main.cpp MiloStaticTransforms.cpp)
target_link_libraries(MiloRos PRIVATE RosRuntime)
ament_target_dependencies(MiloRos PUBLIC rclcpp geometry_msgs tf2 tf2_ros)

if(BUILD_TESTING)
    find_package(tf2_msgs REQUIRED)
    milo_test(DriveSetupTest drive/test DriveSetup)
    ament_target_dependencies(DriveSetupTest PUBLIC rosgraph_msgs)
    milo_test(MiloDrivePipelineTest drive/test RosRuntime Ros2Bridge)
    ament_target_dependencies(MiloDrivePipelineTest PUBLIC tf2_ros tf2_msgs)
    # Both suites publish /clock on the same ROS domain.
    set_tests_properties(DriveSetupTest MiloDrivePipelineTest PROPERTIES RESOURCE_LOCK ros_domain_97)

    # These checks need external publishers or a live scene. Run them explicitly.
    find_package(action_msgs REQUIRED)
    add_executable(NavigationTest test/NavigationTest.cpp)
    target_link_libraries(NavigationTest PRIVATE GTest::gtest_main)
    ament_target_dependencies(NavigationTest PUBLIC rclcpp action_msgs geometry_msgs nav_msgs)

    add_executable(Ros2DeliveryTest test/Ros2DeliveryTest.cpp)
    target_link_libraries(Ros2DeliveryTest PRIVATE GTest::gtest_main)
    ament_target_dependencies(Ros2DeliveryTest PUBLIC rclcpp sensor_msgs nav_msgs rosgraph_msgs)

    add_executable(MiloFramesTest test/MiloFramesTest.cpp)
    target_link_libraries(MiloFramesTest PRIVATE GTest::gtest_main)
    ament_target_dependencies(MiloFramesTest PUBLIC rclcpp tf2 tf2_msgs tf2_ros)

    add_executable(IsaacSteeringTest drive/test/IsaacSteeringTest.cpp)
    target_link_libraries(IsaacSteeringTest PRIVATE Ros2Bridge Viewer GTest::gtest_main)

    foreach(suite RoomScanTest SimulatedSensorsTest)
        add_executable(${suite} test/${suite}.cpp)
        target_link_libraries(${suite} PRIVATE Ros2Bridge GTest::gtest_main)
    endforeach()
endif()
