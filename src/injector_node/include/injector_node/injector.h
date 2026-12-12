#ifndef INJECTOR_NODE_INCLUDE_INJECTOR_H_
#define INJECTOR_NODE_INCLUDE_INJECTOR_H_

#include <cstdint>
#include <memory>
#include <rclcpp/generic_publisher.hpp>
#include <rclcpp/generic_subscription.hpp>
#include <rclcpp/qos.hpp>
#include <rclcpp/serialized_message.hpp>
#include <rclcpp_lifecycle/lifecycle_node.hpp>
#include <rosbag2_cpp/writer.hpp>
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
  std::string pub_topic_name_;
  std::string sub_topic_name_;
  std::string topic_type_;
  std::shared_ptr<rosbag2_cpp::Writer> bag_writer_;
  rclcpp::GenericPublisher::SharedPtr publisher_;
  rclcpp::TimerBase::SharedPtr timer_;
  rclcpp::GenericSubscription::SharedPtr subscription_;

  static fxcore::Timestamp to_timestamp(const rclcpp::Time& t) {
    return fxcore::Timestamp(fxcore::Duration(t.nanoseconds()));
  }

  void drain(fxcore::Timestamp now) {
    for (auto const& emission : pipeline_.flush(now)) {
      publisher_->publish(*emission.payload);
      if (bag_writer_) {
        const auto send_timestamp{clock_->now().nanoseconds()};
        bag_writer_->write(emission.payload, pub_topic_name_, topic_type_,
                           send_timestamp, send_timestamp);
      }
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
    const auto clock_now{clock_->now()};
    const fxcore::Timestamp now{to_timestamp(clock_now)};
    fxcore::Message<Payload> message{
        .received_time = now,
        .sequence = seq_num_++,
        .payload = msg,
    };
    pipeline_.submit(message, events_);
    if (bag_writer_) {
      const auto recv_timestamp{clock_now.nanoseconds()};
      bag_writer_->write(msg, sub_topic_name_, topic_type_, recv_timestamp,
                         recv_timestamp);
    }

    drain(now);
    update_timer(now);
  };

 public:
  // TODO Take in fxcore::EventTimes events too
  Injector(rclcpp_lifecycle::LifecycleNode& node,
           const std::string& pub_topic_name, const std::string& sub_topic_name,
           const std::string& topic_type, const rclcpp::QoS& qos,
           const uint64_t seed, const fxcore::Faults& faults,
           std::shared_ptr<rosbag2_cpp::Writer> writer)
      : node_(node),
        clock_(node_.get_clock()),
        pipeline_(faults, seed),
        pub_topic_name_(pub_topic_name),
        sub_topic_name_(sub_topic_name),
        topic_type_(topic_type),
        bag_writer_(std::move(writer)) {
    // Create the publisher
    RCLCPP_INFO(node_.get_logger(), "Creating publisher for topic %s",
                pub_topic_name.c_str());
    publisher_ =
        node_.create_generic_publisher(pub_topic_name_, topic_type_, qos);

    if (bag_writer_) {
      for (const auto& topic : {sub_topic_name_, pub_topic_name_}) {
        bag_writer_->create_topic(
            rosbag2_storage::TopicMetadata{.name = topic,
                                           .type = topic_type,
                                           .serialization_format = "cdr",
                                           .offered_qos_profiles = {qos},
                                           .type_description_hash = ""});
      }
    }

    // Create the Subscriber.
    subscription_ = node_.create_generic_subscription(
        sub_topic_name_, topic_type_, qos,
        [this](const Payload& msg) { on_subscribe(msg); });
  }

  Injector(const Injector&) = delete;
  Injector& operator=(const Injector&) = delete;
  Injector(Injector&&) = delete;
  Injector& operator=(Injector&&) = delete;
  ~Injector() = default;
};

#endif  // INJECTOR_NODE_INCLUDE_INJECTOR_H_
