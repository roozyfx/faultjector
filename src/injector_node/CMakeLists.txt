cmake_minimum_required(VERSION 3.28...4.4.2)
project(faultjector)

if(CMAKE_COMPILER_IS_GNUCXX OR CMAKE_CXX_COMPILER_ID MATCHES "Clang")
  add_compile_options(-Wall -Wextra -Wpedantic)
endif()

# find dependencies
find_package(ament_cmake REQUIRED)
find_package(rclcpp REQUIRED)
find_package(rclcpp_lifecycle REQUIRED)
find_package(rosbag2_cpp REQUIRED)
find_package(injector_core REQUIRED)
find_package(geometry_msgs REQUIRED)
find_package(yaml-cpp REQUIRED)

set (SRC
      src/main.cpp
      src/fault_injector_node.cpp
      src/pass_through_node.cpp
      )

add_executable(injector_node ${SRC})
target_link_libraries(injector_node PRIVATE
  injector_core::injector_core
  ${rclcpp_TARGETS}
  ${rclcpp_lifecycle_TARGETS}
  ${rosbag2_cpp_TARGETS})

target_include_directories(injector_node PUBLIC
  $<BUILD_INTERFACE:${CMAKE_CURRENT_SOURCE_DIR}/include/>
  $<INSTALL_INTERFACE:include/${PROJECT_NAME}>)
target_compile_features(injector_node PUBLIC c_std_99 cxx_std_23) # Require C99 and C++23

# Publishes Twist commands read from a file, for repeatable turtlesim tests
add_executable(cmd_vel_publisher src/cmd_vel_publisher.cpp)
target_link_libraries(cmd_vel_publisher PRIVATE
  injector_core::injector_core
  yaml-cpp::yaml-cpp
  ${rclcpp_TARGETS}
  ${geometry_msgs_TARGETS})
target_compile_features(cmd_vel_publisher PUBLIC cxx_std_23)

install(TARGETS injector_node cmd_vel_publisher
  DESTINATION lib/${PROJECT_NAME})

install(DIRECTORY launch config
  DESTINATION share/${PROJECT_NAME})

# if(BUILD_TESTING)
#   find_package(ament_lint_auto REQUIRED)
#   # the following line skips the linter which checks for copyrights
#   # comment the line when a copyright and license is added to all source files
#   set(ament_cmake_copyright_FOUND TRUE)
#   # the following line skips cpplint (only works in a git repo)
#   # comment the line when this package is in a git repo and when
#   # a copyright and license is added to all source files
#   set(ament_cmake_cpplint_FOUND TRUE)
#   ament_lint_auto_find_test_dependencies()
# endif()

ament_package()
