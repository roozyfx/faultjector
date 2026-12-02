#include <injector_core/scenario_parser.h>

#include <expected>
#include <memory>

#include "injector_node/fault_injector_node.h"
#include "rclcpp/executors/single_threaded_executor.hpp"

int main(int argc, char **argv) {
  rclcpp::init(argc, argv);
  rclcpp::executors::SingleThreadedExecutor exe;

  if (argc != 2) {
    RCLCPP_ERROR(
        rclcpp::get_logger("main"),
        "Usage: ros2 run injector_node fault_injector scenario_file.yaml");
    return EXIT_FAILURE;
  }
  const auto scenario{fxcore::parse_scenario(argv[1])};
  if (!scenario) return EXIT_FAILURE;

  std::shared_ptr<FaultInjectorNode> lc_node =
      std::make_shared<FaultInjectorNode>("fault_injector", *scenario, false);

  exe.add_node(lc_node->get_node_base_interface());

  exe.spin();

  rclcpp::shutdown();
  return 0;
}
