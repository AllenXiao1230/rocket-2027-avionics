#pragma once

#include <stdint.h>

#include <TelemetryV3.h>

namespace rocket {
namespace core {

using FcId = protocol::V3FcId;
using FlightState = protocol::V3FlightState;
using AuthorityState = protocol::V3AuthorityState;
using ChannelState = protocol::V3ChannelState;
using HeadingSource = protocol::V3HeadingSource;
using BuildSafetyMode = protocol::V3BuildSafetyMode;

// Enforce mutually exclusive compile-time safety tiers (default ObserveOnly).
#if (defined(BUILD_SAFETY_GROUND_TEST) && defined(BUILD_SAFETY_FLIGHT_LIVE)) || \
    (defined(BUILD_SAFETY_OBSERVE_ONLY) && defined(BUILD_SAFETY_GROUND_TEST)) || \
    (defined(BUILD_SAFETY_OBSERVE_ONLY) && defined(BUILD_SAFETY_FLIGHT_LIVE))
#error "Only one BUILD_SAFETY_* macro may be defined."
#endif

constexpr BuildSafetyMode kBuildSafetyMode =
#if defined(BUILD_SAFETY_FLIGHT_LIVE)
    BuildSafetyMode::kFlightLive;
#elif defined(BUILD_SAFETY_GROUND_TEST)
    BuildSafetyMode::kGroundTest;
#else
    BuildSafetyMode::kObserveOnly;
#endif

constexpr bool kIsObserveOnlyBuild =
    (kBuildSafetyMode == BuildSafetyMode::kObserveOnly);

inline uint32_t elapsedMs(uint32_t now_ms, uint32_t start_ms) {
  return static_cast<uint32_t>(now_ms - start_ms);
}

inline uint32_t elapsedUs(uint32_t now_us, uint32_t start_us) {
  return static_cast<uint32_t>(now_us - start_us);
}

}  // namespace core
}  // namespace rocket
