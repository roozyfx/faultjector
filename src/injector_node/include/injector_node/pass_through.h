#ifndef INJECTOR_NODE_INCLUDE_PASS_THROUGH_H_
#define INJECTOR_NODE_INCLUDE_PASS_THROUGH_H_

#include <memory>
#include <string_view>

#include "rclcpp/generic_publisher.hpp"
#include "rclcpp/generic_subscription.hpp"
#include "rclcpp_lifecycle/lifecycle_node.hpp"

/*
 Pass-through class, to test the pipeline out.
 As name implies, it passes through messages from one topic to another.
 */
class PassThrough {
 public:
  PassThrough(rclcpp_lifecycle::LifecycleNode& node,
              std::string_view pub_topic_name, std::string_view sub_topic_name,
              std::string_view topic_type, const rclcpp::QoS& qos) {
    // Create the publisher
    publisher_ = node.create_generic_publisher(pub_topic_name.data(),
                                               topic_type.data(), qos);

    auto subscriber_cb =
        [publisher = publisher_](
            const std::shared_ptr<rclcpp::SerializedMessage>& msg) {
          // Pass the message through
          publisher->publish(*msg);
        };

    // Create the Subscriber
    subscription_ = node.create_generic_subscription(
        sub_topic_name.data(), topic_type.data(), qos, subscriber_cb);
  }

 private:
  rclcpp::GenericPublisher::SharedPtr publisher_;
  rclcpp::GenericSubscription::SharedPtr subscription_;
};

#endif  // INJECTOR_NODE_INCLUDE_PASS_THROUGH_H_
