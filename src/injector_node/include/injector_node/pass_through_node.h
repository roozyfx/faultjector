#ifndef INJECTOR_NODE_INCLUDE_PASS_THROUGH_NODE_H_
#define INJECTOR_NODE_INCLUDE_PASS_THROUGH_NODE_H_

#include <chrono>
#include <memory>
#include <rclcpp/node_options.hpp>
#include <rclcpp/qos.hpp>
#include <rclcpp_lifecycle/lifecycle_node.hpp>
#include <rclcpp_lifecycle/node_interfaces/lifecycle_node_interface.hpp>
#include <rclcpp_lifecycle/state.hpp>
#include <string>
#include <string_view>
#include <unordered_map>

#include "injector_core/scenario.h"
#include "pass_through.h"

using namespace std::chrono_literals;
/**
Passthrough Lifecycle Node, inheriting from rclcpp_lifecycle::LifecycleNode,
hence makes it possible to control the node's states via lifecycle services.
Forthe state machine, check:
https://design.ros2.org/articles/node_lifecycle.html
 */
class PassThroughNode : public rclcpp_lifecycle::LifecycleNode {
  struct TopicInfo {
    std::string topic_name;
    std::string topic_type;
    rclcpp::QoS qos_profile;
  };

  using Topic = std::string;
  std::unordered_map<Topic, TopicInfo> topic_infos_;
  const fxcore::Scenario& scenario_;
  std::chrono::milliseconds discovery_timeout_{300ms};

  using PassThroughUPtr = std::unique_ptr<PassThrough>;
  std::unordered_map<Topic, PassThroughUPtr> pass_throughs_;

  using LifecycleCbReturn =
      rclcpp_lifecycle::node_interfaces::LifecycleNodeInterface::CallbackReturn;
  LifecycleCbReturn cleanup_and_return(LifecycleCbReturn return_state);

 public:
  explicit PassThroughNode(std::string_view node_name,
                           const fxcore::Scenario& scenario,
                           bool intra_process_comms = false,
                           std::chrono::milliseconds discovery_timeout = 300ms)
      : rclcpp_lifecycle::LifecycleNode(
            std::string(node_name),
            rclcpp::NodeOptions().use_intra_process_comms(intra_process_comms)),
        scenario_{scenario},
        discovery_timeout_{discovery_timeout} {}

  // Transition callback for state configuring
  LifecycleCbReturn on_configure(const rclcpp_lifecycle::State& state) final;

  // Transition callback for state activating
  LifecycleCbReturn on_activate(const rclcpp_lifecycle::State& state) final;

  // Transition callback for state deactivating
  LifecycleCbReturn on_deactivate(const rclcpp_lifecycle::State& state) final;

  // Transition callback for state cleaningup
  LifecycleCbReturn on_cleanup(const rclcpp_lifecycle::State& state) final;

  // Transition callback for state shutting down
  LifecycleCbReturn on_shutdown(const rclcpp_lifecycle::State& state) final;
};

#endif  // INJECTOR_NODE_INCLUDE_PASS_THROUGH_NODE_H_
