#include "injector_node/fault_injector_node.h"

#include <chrono>
#include <exception>
#include <memory>
#include <print>
#include <rclcpp/exceptions/exceptions.hpp>
#include <rclcpp/logging.hpp>
#include <rclcpp/qos.hpp>
#include <rclcpp_lifecycle/lifecycle_node.hpp>
#include <rclcpp_lifecycle/node_interfaces/lifecycle_node_interface.hpp>
#include <rclcpp_lifecycle/state.hpp>
#include <span>
#include <stdexcept>
#include <string>
#include <vector>

#include "injector_core/fault.h"
#include "injector_node/injector.h"

using LifecycleCbReturn =
    rclcpp_lifecycle::node_interfaces::LifecycleNodeInterface::CallbackReturn;

// Transition callback for state configuring
LifecycleCbReturn FaultInjectorNode::on_configure(
    const rclcpp_lifecycle::State& state) {
  LifecycleNode::on_configure(state);
  RCLCPP_INFO(get_logger(), "on_configure() is called.");

  try {
    for (const auto& injection : scenario_.injections) {
      std::vector<rclcpp::TopicEndpointInfo> topic_infos{
          get_publishers_info_by_topic(injection.source)};
      auto tic = std::chrono::steady_clock::now();
      // TODO do-while instead
      while (std::chrono::steady_clock::now() - tic < discovery_timeout_ &&
             topic_infos.empty()) {
        topic_infos = get_publishers_info_by_topic(injection.source);
      }
      if (topic_infos.empty()) {
        RCLCPP_ERROR(get_logger(),
                     "Topic %s not found. Check if the node is running.",
                     injection.source.c_str());
        return cleanup_and_return(LifecycleCbReturn::FAILURE);
      }
      if (topic_infos.size() > 1) {  // There are multiple Nodes
                                     // publishing to the same topic
        const auto& front{topic_infos.front()};
        // Check if all have the same topic type and qos profile. If not,
        // that's an error.
        for (const auto& el :
             std::span(topic_infos.cbegin() + 1, topic_infos.cend())) {
          if (front.qos_profile() != el.qos_profile() ||
              front.topic_type() != el.topic_type()) {
            RCLCPP_ERROR(get_logger(), "QoS profile or topic type mismatch");
            return cleanup_and_return(LifecycleCbReturn::FAILURE);
          }
        }
      }
      // At this point, whether there is only 1 node publishing to the
      // (remapped) topic, or multiple nodes that all have the same QoS/Topic
      // type, so we're safe to adopt one.
      const auto& entry{topic_infos.front()};
      auto qos{rclcpp::QoS(entry.qos_profile())};
      // Write keep_last, since it is not recorded by
      // get_publishers_info_by_topic.
      qos.keep_last(10);  // TODO hard-coded 10
      if (topic_infos_.contains(injection.source)) {
        RCLCPP_ERROR(
            get_logger(),
            "%s already exists, check your scenario file for correctness.",
            injection.source.c_str());
        return cleanup_and_return(LifecycleCbReturn::FAILURE);
      }
      // TODO Add and fill in event times
      topic_infos_.insert(
          {injection.source, TopicInfo{.topic_name = injection.topic,
                                       .topic_type = entry.topic_type(),
                                       .qos_profile = qos,
                                       .faults = injection.faults}});

      RCLCPP_INFO(get_logger(), "node: %s%s", entry.node_namespace().c_str(),
                  entry.node_name().c_str());
      RCLCPP_INFO(get_logger(), "topic_type: %s", entry.topic_type().c_str());
    }
    // TODO Clean up, just for debugging
    for (const auto& [src, info] : topic_infos_) {
      std::println("{}: ({} ⮊➸⟹ {})", src, info.topic_name, info.topic_type);
    }
  } catch (const rclcpp::exceptions::InvalidTopicNameError& e) {
    RCLCPP_ERROR(get_logger(), "Invalid topic name: %s", e.what());
    return cleanup_and_return(LifecycleCbReturn::ERROR);
  } catch (const std::runtime_error& e) {
    RCLCPP_ERROR(get_logger(), "runtime error: %s", e.what());
    return cleanup_and_return(LifecycleCbReturn::ERROR);
  } catch (const std::exception& e) {
    RCLCPP_ERROR(get_logger(), "exception error: %s", e.what());
    return cleanup_and_return(LifecycleCbReturn::ERROR);
  }
  return LifecycleCbReturn::SUCCESS;
}

// Transition callback for state activating
LifecycleCbReturn FaultInjectorNode::on_activate(
    const rclcpp_lifecycle::State& state) {
  LifecycleNode::on_activate(state);

  RCLCPP_INFO(get_logger(), "on_activate() is called.");
  try {
    if (!scenario_.record.empty()) open_bag();
    for (const auto& [src_topic, info] : topic_infos_) {
      RCLCPP_INFO(get_logger(), "Injecting into topic %s", src_topic.c_str());
      RCLCPP_INFO(get_logger(), "Faults count: %zu", info.faults.size());
      const bool record{std::find(scenario_.record.cbegin(),
                                  scenario_.record.cend(),
                                  info.topic_name) != scenario_.record.end()};
      injectors_[src_topic] = std::make_unique<Injector>(
          *this, info.topic_name, src_topic, info.topic_type, info.qos_profile,
          scenario_.seed, info.faults, record ? bag_writer_ : nullptr);
    }
  }
  // to catch invalid topic names during publishing
  catch (const rclcpp::exceptions::InvalidTopicNameError& e) {
    RCLCPP_ERROR(get_logger(), "Invalid topic name: %s", e.what());
    return clear_injectors_and_return(LifecycleCbReturn::FAILURE);
  } catch (const std::runtime_error& e) {
    RCLCPP_ERROR(get_logger(), "OnActivate: runtime error: %s", e.what());
    return clear_injectors_and_return(LifecycleCbReturn::FAILURE);
  } catch (const std::exception& e) {
    RCLCPP_ERROR(get_logger(), "exception error: %s", e.what());
    return clear_injectors_and_return(LifecycleCbReturn::FAILURE);
  }

  return LifecycleCbReturn::SUCCESS;
}

// Transition callback for state deactivating
LifecycleCbReturn FaultInjectorNode::on_deactivate(
    const rclcpp_lifecycle::State& state) {
  LifecycleNode::on_deactivate(state);
  RCLCPP_INFO(get_logger(), "on_deactivate() is called.");

  try {
    return clear_injectors_and_return(LifecycleCbReturn::SUCCESS);
  } catch (const std::exception& e) {
    RCLCPP_ERROR(get_logger(), "OnDeactivate: runtime error: %s", e.what());
    return clear_injectors_and_return(LifecycleCbReturn::ERROR);
  }
}

// Transition callback for state cleaningup
LifecycleCbReturn FaultInjectorNode::on_cleanup(
    const rclcpp_lifecycle::State&) {
  RCLCPP_INFO(get_logger(), "on cleanup is called.");

  return cleanup_and_return(LifecycleCbReturn::SUCCESS);
}

// Transition callback for state shutting down
LifecycleCbReturn FaultInjectorNode::on_shutdown(
    const rclcpp_lifecycle::State& state) {
  RCLCPP_INFO(get_logger(), "on shutdown is called from state %s.",
              state.label().c_str());

  return cleanup_and_return(LifecycleCbReturn::SUCCESS);
}

LifecycleCbReturn FaultInjectorNode::clear_injectors_and_return(
    LifecycleCbReturn return_state) {
  injectors_.clear();
  bag_writer_.reset();
  return return_state;
}

LifecycleCbReturn FaultInjectorNode::cleanup_and_return(
    LifecycleCbReturn return_state) {
  clear_injectors_and_return(return_state);
  topic_infos_.clear();
  return return_state;
}

void FaultInjectorNode::open_bag() {
  bag_writer_ = std::make_shared<rosbag2_cpp::Writer>();
  rosbag2_storage::StorageOptions options;
  // Make each activation unique, since rosbag2 won't overwrite an existing
  // directory
  options.uri = std::format("records/{}_{:%F_%T}", scenario_.name,
                            std::chrono::system_clock::now());
  bag_writer_->open(options);
  RCLCPP_INFO(get_logger(), "Recording to %s", options.uri.c_str());
}
