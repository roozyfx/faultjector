#ifndef INJECTOR_NODE_INCLUDE_INJECTOR_H_
#define INJECTOR_NODE_INCLUDE_INJECTOR_H_

#include <cstdint>
#include <memory>
#include <rclcpp/generic_publisher.hpp>
#include <rclcpp/generic_subscription.hpp>
#include <rclcpp/qos.hpp>
#include <rclcpp/serialized_message.hpp>
#include <rclcpp_lifecycle/lifecycle_node.hpp>
#include <string>

#include "injector_core/fault.h"
#include "injector_core/fault_pipe.h"
#include "injector_core/message.h"
#include "injector_core/timestamp.h"
/*

 */
class Injector {
  rclcpp_lifecycle::LifecycleNode& node_;
  rclcpp::Clock::SharedPtr clock_;
  uint64_t seq_num_{0};
  fxcore::EventTimes events_;
  using Payload = std::shared_ptr<rclcpp::SerializedMessage>;
  fxcore::FaultPipe<Payload> pipeline_;
  rclcpp::GenericPublisher::SharedPtr publisher_;
  rclcpp::TimerBase::SharedPtr timer_;
  rclcpp::GenericSubscription::SharedPtr subscription_;

  static fxcore::Timestamp to_timestamp(const rclcpp::Time& t) {
    return fxcore::Timestamp(fxcore::Duration(t.nanoseconds()));
  }

  void drain(fxcore::Timestamp now) {
    for (auto const& emission : pipeline_.flush(now)) {
      publisher_->publish(*emission.payload);
    }
  }

  void update_timer(const fxcore::Timestamp& now) {
    if (pipeline_.next_due()) {
      const auto period{*pipeline_.next_due() - now};
      if (period <= fxcore::zero_duration) {
        timer_->cancel();
        return;
      }
      timer_ = node_.create_timer(period, [this] { on_timer(); });
    } else {
      if (timer_) timer_->cancel();
    }
  }

  void on_timer() {
    auto now{to_timestamp(clock_->now())};
    drain(now);
    update_timer(now);
  }

  void on_subscribe(const Payload& msg) {
    const fxcore::Timestamp now{to_timestamp(clock_->now())};
    fxcore::Message<Payload> message{
        .received_time = now,
        .sequence = seq_num_++,
        .payload = msg,
    };
    pipeline_.submit(message, events_);

    drain(now);
    update_timer(now);
  };

 public:
  // TODO Take in fxcore::EventTimes events too
  Injector(rclcpp_lifecycle::LifecycleNode& node,
           const std::string& pub_topic_name, const std::string& sub_topic_name,
           const std::string& topic_type, const rclcpp::QoS& qos,
           const uint64_t seed, const fxcore::Faults& faults)
      : node_(node),
        clock_(node_.get_clock()),
        pipeline_(faults, seed) {
    // Create the publisher
    RCLCPP_INFO(node_.get_logger(), "Creating publisher for topic %s",
                pub_topic_name.c_str());
    publisher_ =
        node_.create_generic_publisher(pub_topic_name, topic_type, qos);

    // Create the Subscriber
    subscription_ = node_.create_generic_subscription(
        sub_topic_name, topic_type, qos,
        [this](const Payload& msg) { on_subscribe(msg); });
  }

  Injector(const Injector&) = delete;
  Injector& operator=(const Injector&) = delete;
  Injector(Injector&&) = delete;
  Injector& operator=(Injector&&) = delete;
  ~Injector() = default;
};

#endif  // INJECTOR_NODE_INCLUDE_INJECTOR_H_
