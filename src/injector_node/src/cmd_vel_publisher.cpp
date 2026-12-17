// Read geometry_msgs/Twist commands from a YAML file and publish them with a
// timestamp relative to the start.
// Main purpose is to have fixed messages for turtle_teleop_key, so testing
// fault injection is simpler.
//
// Usage: ros2 run faultjector cmd_vel_player commands.yaml
//            [--ros-args -p topic:=/turtle1/cmd_vel -p wait_for_subscribers:=1]
//
// 'commands.yaml' file format:
// (t: time since playback start.
// missing linear/angular components are the default 0):
//   messages:
//     - { t: 0s,     linear: { x: 2.0 } }
//     - { t: 120ms, linear: { x: 2.0 }, angular: { z: -1.57 } }
//     - { t: 3s }    # all zero: stop
//
// Publishgin starts once the topic has `wait_for_subscribers` subscriptions
// (default 1). With the injector in between, that is the injector's
// subscription, created when it activates.

#include <injector_core/scenario_parser.h>
#include <yaml-cpp/yaml.h>

#include <algorithm>
#include <chrono>
#include <cstdint>
#include <cstdlib>
#include <expected>
#include <format>
#include <memory>
#include <rclcpp/rclcpp.hpp>
#include <string>
#include <utility>
#include <vector>

#include "geometry_msgs/msg/twist.hpp"

using namespace std::chrono_literals;
using Twist = geometry_msgs::msg::Twist;

namespace {

struct TimedTwist {
  std::chrono::nanoseconds t;
  Twist twist;
};

geometry_msgs::msg::Vector3 to_vector3(const YAML::Node& node) {
  geometry_msgs::msg::Vector3 v;
  if (!node) return v;
  if (!node.IsMap())
    throw YAML::RepresentationException(node.Mark(), " is not a map");
  for (const auto& el : node) {
    const auto key{el.first.as<std::string>()};
    const auto value{el.second.as<double>()};
    if (key == "x")
      v.x = value;
    else if (key == "y")
      v.y = value;
    else if (key == "z")
      v.z = value;
    else
      throw YAML::InvalidNode(key);
  }
  return v;
}

std::expected<std::vector<TimedTwist>, std::string> load_commands(
    const std::string& file) {
  try {
    const YAML::Node messages{YAML::LoadFile(file)["messages"]};
    if (!messages || !messages.IsSequence() || messages.size() == 0)
      return std::unexpected("'messages' must not be empty");

    std::vector<TimedTwist> commands;
    for (const auto& message : messages) {
      const auto index{commands.size()};
      if (!message.IsMap() || !message["t"])
        return std::unexpected(std::format("message {} has no 't'", index));
      for (const auto& el : message) {
        const auto key{el.first.as<std::string>()};
        if (key != "t" && key != "linear" && key != "angular")
          return std::unexpected(
              std::format("message {} has invalid key '{}'", index, key));
      }
      const auto t{fxcore::parse_duration(message["t"].as<std::string>())};
      if (!t)
        return std::unexpected(std::format("message {} has invalid t '{}'",
                                           index,
                                           message["t"].as<std::string>()));
      if (!commands.empty() && *t < commands.back().t)
        return std::unexpected(
            std::format("message {}'s time goes backwards", index));
      Twist twist;
      twist.linear = to_vector3(message["linear"]);
      twist.angular = to_vector3(message["angular"]);
      commands.push_back({*t, twist});
    }
    return commands;
  } catch (const YAML::Exception& e) {
    return std::unexpected(e.what());
  }
}

class CmdVelPlayer : public rclcpp::Node {
  std::vector<TimedTwist> commands_;
  std::size_t next_{0};
  std::size_t wait_for_subscribers_;
  rclcpp::Time start_;
  rclcpp::Publisher<geometry_msgs::msg::Twist>::SharedPtr publisher_;
  rclcpp::TimerBase::SharedPtr timer_;

  void start_with_suscription() {
    if (publisher_->get_subscription_count() < wait_for_subscribers_) return;
    start_ = now();
    publish_commands();
  }

  // Publishes every message that is due, then sleeps until the next one.
  void publish_commands() {
    timer_->cancel();
    const std::chrono::nanoseconds elapsed{(now() - start_).nanoseconds()};
    for (; next_ < commands_.size() && commands_[next_].t <= elapsed; ++next_) {
      const auto& [t, twist]{commands_[next_]};
      publisher_->publish(twist);
      RCLCPP_INFO(
          get_logger(),
          "t=%.3fs linear=(%.2f, %.2f, %.2f) angular=(%.2f, %.2f, %.2f)",
          std::chrono::duration<double>(t).count(), twist.linear.x,
          twist.linear.y, twist.linear.z, twist.angular.x, twist.angular.y,
          twist.angular.z);
    }
    if (next_ == commands_.size()) {
      RCLCPP_INFO(get_logger(), "Published all commands.");
      return;
    }
    timer_ = create_timer(commands_[next_].t - elapsed,
                          [this] { publish_commands(); });
  }

 public:
  explicit CmdVelPlayer(std::vector<TimedTwist>&& commands)
      : Node("cmd_vel_publisher"),
        commands_{std::move(commands)} {
    const auto topic{
        declare_parameter<std::string>("topic", "/turtle1/cmd_vel")};
    const auto wait_for{declare_parameter<int64_t>("wait_for_subscribers", 1)};

    wait_for_subscribers_ =
        static_cast<std::size_t>(std::max<int64_t>(wait_for, 0));
    start_ = now();

    publisher_ = create_publisher<geometry_msgs::msg::Twist>(topic, 10);
    timer_ = create_timer(100ms, [this] { start_with_suscription(); });
  }
};

}  // namespace

int main(int argc, char** argv) {
  rclcpp::init(argc, argv);
  const std::vector<std::string> args{rclcpp::remove_ros_arguments(argc, argv)};
  if (args.size() != 2) {
    RCLCPP_ERROR(rclcpp::get_logger("cmd_vel_player"),
                 "Usage: ros2 run faultjector cmd_vel_player commands.yaml");
    rclcpp::shutdown();
    return EXIT_FAILURE;
  }
  auto commands{load_commands(args[1])};
  if (!commands) {
    RCLCPP_ERROR(rclcpp::get_logger("cmd_vel_player"), "%s: %s",
                 args[1].c_str(), commands.error().c_str());
    rclcpp::shutdown();
    return EXIT_FAILURE;
  }
  rclcpp::spin(std::make_shared<CmdVelPlayer>(std::move(*commands)));
  rclcpp::shutdown();
  return EXIT_SUCCESS;
}
