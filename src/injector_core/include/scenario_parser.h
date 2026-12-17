#ifndef INJECTOR_CORE_INCLUDE_SCENARIO_PARSER_H_
#define INJECTOR_CORE_INCLUDE_SCENARIO_PARSER_H_

#include <expected>
#include <optional>
#include <string>
#include <string_view>

#include "scenario.h"
#include "timestamp.h"

namespace fxcore {

// Parses yaml scenario file @scenario_file.
// Sample:
// name: odom_lag_during_navigation
// seed: 20260907
// timeout: 120s

// injections:
//   - topic: /odom            # republished under this name
//     source: /odom_raw       # subscribed here; default is <topic>_raw
//     faults:
//       - id: odom_lag        # names this fault in logs, reports and
//       assertions
// # type should be one of {delay, drop, duplicate, reorder, clock_skew}
//         type: delay
// Check README for full explanation of each type and its parameters
//         params: { mean: 200ms, jitter: 20ms }
//         window:
//           start: { event: goal_accepted, after: 5s }
//           end:   { duration: 15s }

// # List of topics to record with rosbag2
// record: [/odom, /scan, /tf, /cmd_vel, /plan]
// TODO Not implemented yet
// assert:
//   - goal_reached:          { within: 90s }
//   - max_cross_track_error: { below: 0.30m, during: odom_lag }
//   - max_cross_track_error: { below: 0.10m, after: odom_lag, settle: 5s }
std::expected<Scenario, std::string> parse_scenario(
    std::string_view scenario_file);

// Parses a duration. Units can only be one of: ns, us, ms, s, min.
// A negative value is accepted only if @p allow_negative.
// Returns std::nullopt for anything else, or for a magnitude above 365 days.
std::optional<Duration> parse_duration(std::string_view str,
                                       bool allow_negative = false);
}  // namespace fxcore

#endif  // INJECTOR_CORE_INCLUDE_SCENARIO_PARSER_H_
