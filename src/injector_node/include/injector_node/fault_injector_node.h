#ifndef INJECTOR_NODE_INCLUDE_FAULT_INJECTOR_NODE_H_
#define INJECTOR_NODE_INCLUDE_FAULT_INJECTOR_NODE_H_

#include <chrono>
#include <memory>
#include <rclcpp/node_options.hpp>
#include <rclcpp/qos.hpp>
#include <rclcpp_lifecycle/lifecycle_node.hpp>
#include <rclcpp_lifecycle/node_interfaces/lifecycle_node_interface.hpp>
#include <rclcpp_lifecycle/state.hpp>
#include <string>
#include <unordered_map>

#include "injector.h"
#include "injector_core/fault.h"
#include "injector_core/scenario.h"

using namespace std::chrono_literals;
/**
Lifecycle Node for Fault Injector inheriting from
rclcpp_lifecycle::LifecycleNode, hence makes it possible to control the node's
states via lifecycle services.
For the state machine, check:
https://design.ros2.org/articles/node_lifecycle.html
*/
class FaultInjectorNode : public rclcpp_lifecycle::LifecycleNode {
  struct TopicInfo {
    std::string topic_name;
    std::string topic_type;
    rclcpp::QoS qos_profile;
    fxcore::Faults faults;
  };

  using Topic = std::string;
  std::unordered_map<Topic, TopicInfo> topic_infos_;
  fxcore::Scenario scenario_;
  std::chrono::milliseconds discovery_timeout_{300ms};

  std::shared_ptr<rosbag2_cpp::Writer> bag_writer_;
  using InjectorUPtr = std::unique_ptr<Injector>;
  std::unordered_map<Topic, InjectorUPtr> injectors_;

  using LifecycleCbReturn =
      rclcpp_lifecycle::node_interfaces::LifecycleNodeInterface::CallbackReturn;

  LifecycleCbReturn clear_injectors_and_return(LifecycleCbReturn return_state);
  LifecycleCbReturn cleanup_and_return(LifecycleCbReturn return_state);

  void open_bag();

 public:
  explicit FaultInjectorNode(
      const std::string& node_name, fxcore::Scenario scenario,
      bool intra_process_comms = false,
      std::chrono::milliseconds discovery_timeout = 300ms)
      : rclcpp_lifecycle::LifecycleNode(
            node_name,
            rclcpp::NodeOptions().use_intra_process_comms(intra_process_comms)),
        scenario_{std::move(scenario)},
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

#endif  // INJECTOR_NODE_INCLUDE_FAULT_INJECTOR_NODE_H_
