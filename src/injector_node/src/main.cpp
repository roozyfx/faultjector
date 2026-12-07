#include <injector_core/scenario_parser.h>

#include <cstdlib>
#include <expected>
#include <memory>
#include <optional>
#include <rclcpp/executors/single_threaded_executor.hpp>
#include <rclcpp/logger.hpp>
#include <rclcpp/logging.hpp>
#include <rclcpp/utilities.hpp>
#include <string>
#include <vector>

#include "injector_node/fault_injector_node.h"
#include "injector_node/pass_through_node.h"

int main(int argc, char** argv) {
  rclcpp::init(argc, argv);
  rclcpp::executors::SingleThreadedExecutor exe;

  // Non-ROS arguments, argv[0] included.
  const std::vector<std::string> args{rclcpp::remove_ros_arguments(argc, argv)};
  bool pass_through{false};
  std::optional<std::string> scenario_file;
  for (std::size_t i = 1; i < args.size(); ++i) {
    if (args[i] == "--pass_through") {
      pass_through = true;
    } else if (!scenario_file) {
      scenario_file = args[i];
    } else {
      scenario_file.reset();
      break;
    }
  }

  if (!scenario_file) {
    RCLCPP_ERROR(rclcpp::get_logger("main"),
                 "Usage: ros2 run injector_node inject_fault "
                 "[--pass_through] scenario_file.yaml");
    rclcpp::shutdown();
    return EXIT_FAILURE;
  }

  auto scenario{fxcore::parse_scenario(*scenario_file)};
  if (!scenario) {
    rclcpp::shutdown();
    return EXIT_FAILURE;
  }

  if (pass_through) {
    auto lc_node = std::make_shared<PassThroughNode>(
        "fault_injector",
        std::make_shared<const fxcore::Scenario>(std::move(*scenario)), false);
    exe.add_node(lc_node->get_node_base_interface());
    exe.spin();
  } else {
    auto lc_node = std::make_shared<FaultInjectorNode>(
        "fault_injector", std::move(*scenario), false);
    exe.add_node(lc_node->get_node_base_interface());
    exe.spin();
  }

  rclcpp::shutdown();
  return EXIT_SUCCESS;
}
