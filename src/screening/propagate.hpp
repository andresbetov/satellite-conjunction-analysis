#pragma once

#include "conjunction/types.hpp"

#include <vector>

extern "C" {
#include "third_party/sgp4.h"
}

namespace conjunction::screening {

struct Trajectory {
  const ElementSet* elements{};
  bool decayed_before_window{};
  bool failed{};
  std::vector<EphemerisSample> samples{};
  sgp4_state_t model{};
  bool model_ready{};
};

Trajectory propagate_trajectory(const ElementSet& element, UtcTime run_start);

bool gcrf_at(const Trajectory& trajectory, double unix_seconds, Vec3& position_km,
             Vec3& velocity_km_s);

double unix_seconds_of(UtcTime time);

}  // namespace conjunction::screening
