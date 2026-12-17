#include "scenario_parser.h"

#include <yaml-cpp/exceptions.h>
#include <yaml-cpp/node/convert.h>
#include <yaml-cpp/node/detail/impl.h>
#include <yaml-cpp/node/node.h>
#include <yaml-cpp/node/parse.h>

#include <algorithm>
#include <charconv>  // for from_chars
#include <chrono>
#include <cstddef>
#include <cstdint>
#include <exception>
#include <expected>
#include <format>
#include <initializer_list>
#include <optional>
#include <string>
#include <string_view>
#include <system_error>
#include <unordered_set>
#include <utility>
#include <vector>

#include "fault.h"
#include "fault_params.h"
#include "injection.h"
#include "probability.h"
#include "scenario.h"
#include "timestamp.h"
#include "window.h"

using namespace std::chrono_literals;

namespace {

using namespace fxcore;

// Checks if a given string @p key exists in the YAML::Node @p node
bool contains(const YAML::Node& node, std::string_view key) {
  const YAML::Node value = node[key];
  return value && !value.IsNull();
}

void check_keys(
    const YAML::Node& map,
    const std::initializer_list<std::string_view>& acceptable_keys) {
  for (const auto& key : map) {
    if (std::ranges::find(acceptable_keys, key.first.as<std::string>()) ==
        acceptable_keys.end())
      throw YAML::InvalidNode(key.first.as<std::string>());
  }
}

Duration parse_duration(const YAML::Node& node, bool is_negative = false) {
  if (const auto duration{
          fxcore::parse_duration(node.as<std::string>(), is_negative)})
    return *duration;
  throw YAML::RepresentationException(node.Mark(), "invalid value");
}

const auto to_timestamp = [](const YAML::Node& node) -> Timestamp {
  return Timestamp{parse_duration(node)};
};
const auto to_duration = [](const YAML::Node& node) -> Duration {
  return parse_duration(node);
};
const auto to_time_offset = [](const YAML::Node& node) -> Duration {
  return parse_duration(node, true);
};

}  // namespace

namespace YAML {
template <>
struct convert<WindowStart> {
  static Node encode(const WindowStart& w [[maybe_unused]]) {
    // TODO
    Node node;
    return node;
  }

  static bool decode(const Node& node, WindowStart& win_start) {
    // Check that only one of "time"/{"event", "after"} is specified
    const bool is_at_time{contains(node, "time")};
    if (is_at_time) check_keys(node, {"time"});

    const bool is_after_event{contains(node, "event") &&
                              contains(node, "after")};
    if (is_after_event) check_keys(node, {"event", "after"});

    if (!node.IsMap() || !(is_at_time || is_after_event)) return false;

    if (is_at_time) {
      AtTime at_time;
      at_time.time = to_timestamp(node["time"]);
      win_start = at_time;
    }
    if (is_after_event) {
      AfterEvent after_event;
      after_event.event = node["event"].as<std::string>();
      after_event.after = to_duration(node["after"]);
      win_start = after_event;
    }
    return true;
  }
};

template <>
struct convert<WindowEnd> {
  static Node encode(const WindowEnd& w [[maybe_unused]]) {
    // TODO
    Node node;
    return node;
  }

  static bool decode(const Node& node, WindowEnd& win_end) {
    const bool is_at_time{contains(node, "time")};
    if (is_at_time) check_keys(node, {"time"});
    const bool is_for_duration{contains(node, "duration")};
    if (is_for_duration) check_keys(node, {"duration"});

    // nodes
    if (!node.IsMap() || !(is_at_time || is_for_duration)) return false;

    if (is_at_time) {
      AtTime at_time;
      at_time.time = to_timestamp(node["time"]);
      win_end = at_time;
    }
    if (is_for_duration) {
      ForDuration for_duration;
      for_duration.duration = to_duration(node["duration"]);
      win_end = for_duration;
    }
    return true;
  }
};

template <>
struct convert<Window> {
  static Node encode(const Window& w [[maybe_unused]]) {
    // TODO
    Node node;
    return node;
  }

  static bool decode(const Node& node, Window& win) {
    check_keys(node, {"start", "end"});
    if (!node.IsMap()) return false;

    // If no window.start is specified, default is from the beginning
    auto has_start{contains(node, "start")};
    win.start =
        has_start ? node["start"].as<WindowStart>() : AtTime(Timestamp{});

    // If no window.end is specified, default is to the end
    auto has_end{contains(node, "end")};
    win.end = has_end ? node["end"].as<WindowEnd>() : AtTime(Timestamp::max());

    return true;
  }
};

template <>
struct convert<Fault> {
  static Node encode(const Fault& f [[maybe_unused]]) {
    Node node;
    // TODO
    return node;
  }

  static bool decode(const Node& node, Fault& fault) {
    check_keys(node, {"id", "type", "params", "window"});
    // Since both 'start' and 'end' are optional in 'window', window can be
    // non-existant and it'd still be valid scenario file
    if (!node.IsMap() || !node["id"] || !node["params"]) return false;

    fault.id = node["id"].as<std::string>();

    fault.type = node["type"].as<std::string>();
    const auto& params{node["params"]};
    if (fault.type == "delay") {
      check_keys(params, {"mean", "jitter", "distribution"});
      DelayParams p;
      p.mean = to_duration(params["mean"]);
      p.jitter = to_duration(params["jitter"]);
      if (params["distribution"]) {
        p.distribution = params["distribution"].as<std::string>();
      } else {
        p.distribution = std::nullopt;
      }

      fault.params = p;
    } else if (fault.type == "drop") {
      check_keys(params, {"probability", "every_nth"});
      if (params["probability"] && params["every_nth"]) {
        throw YAML::InvalidNode(
            "Only one of 'probability' and 'every_nth' should be set.");
      }
      if (!params["probability"] && !params["every_nth"]) {
        throw YAML::InvalidNode(
            "One of 'probability' or 'every_nth' should be set.");
      }

      DropParams p;
      if (params["probability"]) {
        p.probability = Probability(params["probability"].as<double>());
      }
      if (params["every_nth"]) {
        p.every_nth = params["every_nth"].as<uint64_t>();
        if (p.every_nth == 0) {
          throw YAML::RepresentationException(node.Mark(),
                                              "Should be a positive integer.");
        }
      }
      fault.params = p;
    } else if (fault.type == "duplicate") {
      check_keys(params, {"probability", "spacing"});
      DuplicateParams p;
      p.probability = Probability(params["probability"].as<double>());
      p.spacing = to_duration(params["spacing"]);

      fault.params = p;
    } else if (fault.type == "reorder") {
      check_keys(params, {"window_size", "probability"});
      ReorderParams p;
      p.window_size = params["window_size"].as<size_t>();
      if (p.window_size < 2) {
        throw YAML::RepresentationException(
            node.Mark(), "Value should be greater than or equal to 2");
      }
      p.probability = Probability(params["probability"].as<double>());

      fault.params = p;
    } else if (fault.type == "clock_skew") {
      check_keys(params, {"offset"});
      ClockSkewParams p;
      p.offset = to_time_offset(params["offset"]);

      fault.params = p;
    } else {
      throw YAML::RepresentationException(
          node.Mark(),
          "Invalid fault type. Should be one of {delay, drop, duplicate, "
          "reorder, clock_skew}.");
    }

    if (!node["window"]) {
      fault.window.start = AtTime{Timestamp{}};
      // If no window.end is specified, default is to the end
      fault.window.end = AtTime{Timestamp::max()};
    } else {
      fault.window = node["window"].as<Window>();
    }
    return true;
  }
};

template <>
struct convert<Injection> {
  static Node encode(const Injection& inj) {
    Node node;
    node["topic"] = inj.topic;
    node["source"] = inj.source;
    node["faults"] = inj.faults;

    return node;
  }

  static bool decode(const Node& node, Injection& injection) {
    check_keys(node, {"topic", "source", "faults"});
    if (!node.IsMap() || !node["topic"] || !node["faults"]) return false;

    injection.topic = node["topic"].as<std::string>();
    injection.source = node["source"].as<std::string>(injection.topic + "_raw");
    if (injection.topic == injection.source) {
      throw YAML::RepresentationException(node.Mark(),
                                          "Source cannot be the same as topic");
    }
    if (node["faults"]) injection.faults = node["faults"].as<Faults>();

    return true;
  }
};
}  // namespace YAML

namespace {
std::expected<Scenario, std::string> parse_root(const YAML::Node& root) {
  try {
    // FIXME add "assert"
    // check_keys(root,{"name", "seed", "timeout", "injections", "record",
    // "assert"});
    check_keys(root, {"name", "seed", "timeout", "injections", "record"});
    Scenario scenario;
    scenario.name = root["name"].as<std::string>();
    scenario.seed = root["seed"].as<uint64_t>();
    scenario.timeout = to_duration(root["timeout"]);
    scenario.injections = root["injections"].as<Injections>();
    // Check if ids are unique
    std::unordered_set<std::string> ids;
    for (const auto& inj : scenario.injections) {
      for (const auto& fault : inj.faults) {
        if (ids.contains(fault.id)) {
          return std::unexpected(std::format(
              "fault id '{}' is already used. id must be unique.", fault.id));
        }
        ids.insert(fault.id);
      }
    }
    scenario.record = root["record"].as<std::vector<std::string>>();
    // FIXME missing YAML decoder for assertion
    // scenario.assert = root["assert"].as<Assertion>();
    return scenario;
  } catch (const YAML::Exception& e) {
    return std::unexpected(std::format("{}", e.what()));
  }
}
}  // namespace

std::expected<Scenario, std::string> fxcore::parse_scenario(
    std::string_view scenario_file) {
  try {
    YAML::Node root = YAML::LoadFile(std::string(scenario_file));

    return parse_root(root);
  } catch (const YAML::Exception& e) {
    return std::unexpected(std::format("{}", e.what()));
  } catch (const std::exception& e) {
    return std::unexpected(std::format("{}", e.what()));
  }
}

std::optional<Duration> fxcore::parse_duration(std::string_view str,
                                               bool allow_negative) {
  int64_t value{};
  static constexpr std::pair<std::string_view, int64_t> kUnits[]{
      {"min", 60'000'000'000},
      {"s", 1'000'000'000},
      {"ms", 1'000'000},
      {"us", 1'000},
      {"ns", 1}};
  static constexpr int64_t kMaxNs{
      std::chrono::nanoseconds{std::chrono::days{365}}.count()};
  const auto [unit_begin, ec] =
      std::from_chars(str.data(), str.data() + str.size(), value);
  const std::string_view unit{unit_begin, str.data() + str.size()};

  for (const auto& [u, factor] : kUnits) {
    if (unit == u && ec == std::errc() && (allow_negative || value >= 0) &&
        value <= kMaxNs / factor && value >= -kMaxNs / factor) {
      return Duration{value * factor};
    }
  }
  return std::nullopt;
}
