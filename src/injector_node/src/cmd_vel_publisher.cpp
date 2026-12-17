#include <injector_core/scenario_parser.h>
#include <yaml-cpp/yaml.h>

#include <algorithm>
#include <chrono>
#include <cstdint>
#include <cstdlib>
#include <memory>
#include <rclcpp/rclcpp.hpp>
#include <string>
#include <utility>
#include <vector>

#include "geometry_msgs/msg/twist.hpp"

using namespace std::chrono_literals;

namespace {

struct TimedTwist {
  std::chrono::nanoseconds t;
  geometry_msgs::msg::Twist twist;
};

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

  // TODO Sample, hard-coded commands. Move to and read from a file
  std::vector<TimedTwist> commands;
  geometry_msgs::msg::Twist msg;
  msg.linear.x = 2.;
  commands.emplace_back(1s, msg);
  msg.linear.x = 0.;
  msg.angular.z = 1.5708;
  commands.emplace_back(2s, msg);
  msg.linear.x = 2.;
  msg.angular.z = 0;
  commands.emplace_back(3s, msg);
  msg.linear.x = 0.;
  msg.angular.z = 0;
  commands.emplace_back(4s, msg);
  rclcpp::spin(std::make_shared<CmdVelPlayer>(std::move(commands)));
  rclcpp::shutdown();
  return EXIT_SUCCESS;
}
