#include "propagate.hpp"

#include <chrono>
#include <cmath>
#include <cstddef>

namespace conjunction::screening {
namespace {

constexpr double k_pi = 3.14159265358979323846;
constexpr double k_arcsec = k_pi / (180.0 * 3600.0);
constexpr double k_j2000_jd = 2451545.0;
constexpr double k_unix_jd = 2440587.5;

struct NutTerm {
  int n1;
  int n2;
  int n3;
  int n4;
  int n5;
  double psi_a;
  double psi_b;
  double eps_a;
  double eps_b;
};

constexpr NutTerm k_nutation[] = {
    {0, 0, 0, 0, 1, -171996, -174.2, 92025, 8.9},
    {0, 0, 2, -2, 2, -13187, -1.6, 5736, -3.1},
    {0, 0, 2, 0, 2, -2274, -0.2, 977, -0.5},
    {0, 0, 0, 0, 2, 2062, 0.2, -895, 0.5},
    {0, 1, 0, 0, 0, 1426, -3.4, 54, -0.1},
    {1, 0, 0, 0, 0, 712, 0.1, -7, 0},
    {0, 1, 2, -2, 2, -517, 1.2, 224, -0.6},
    {0, 0, 2, 0, 1, -386, -0.4, 200, 0},
    {1, 0, 2, 0, 2, -301, 0, 129, -0.1},
    {0, -1, 2, -2, 2, 217, -0.5, -95, 0.3},
    {1, 0, 0, -2, 0, -158, 0, -1, 0},
    {0, 0, 2, -2, 1, 129, 0.1, -70, 0},
    {-1, 0, 2, 0, 2, 123, 0, -53, 0},
    {1, 0, 0, 0, 1, 63, 0.1, -33, 0},
    {0, 0, 0, 2, 0, 63, 0, -2, 0},
    {-1, 0, 2, 2, 2, -59, 0, 26, 0},
    {-1, 0, 0, 0, 1, -58, -0.1, 32, 0},
    {1, 0, 2, 0, 1, -51, 0, 27, 0},
    {2, 0, 0, -2, 0, 48, 0, 1, 0},
    {-2, 0, 2, 0, 1, 46, 0, -24, 0},
    {0, 0, 2, 2, 2, -38, 0, 16, 0},
    {2, 0, 2, 0, 2, -31, 0, 13, 0},
    {2, 0, 0, 0, 0, 29, 0, -1, 0},
    {1, 0, 2, -2, 2, 29, 0, -12, 0},
    {0, 0, 2, 0, 0, 26, 0, -1, 0},
    {0, 0, 2, -2, 0, -22, 0, 0, 0},
    {-1, 0, 2, 0, 1, 21, 0, -10, 0},
    {0, 2, 0, 0, 0, 17, -0.1, 0, 0},
    {0, 2, 2, -2, 2, -16, 0.1, 7, 0},
    {-1, 0, 0, 2, 1, 16, 0, -8, 0},
    {0, 1, 0, 0, 1, -15, 0, 9, 0},
    {1, 0, 0, -2, 1, -13, 0, 7, 0},
    {0, -1, 0, 0, 1, -12, 0, 6, 0},
    {2, 0, -2, 0, 0, 11, 0, 0, 0},
    {-1, 0, 2, 2, 1, -10, 0, 5, 0},
    {1, 0, 2, 2, 2, -8, 0, 3, 0},
    {0, -1, 2, 0, 2, -7, 0, 3, 0},
    {0, 0, 2, 2, 1, -7, 0, 3, 0},
    {1, 1, 0, -2, 0, -7, 0, 0, 0},
    {0, 1, 2, 0, 2, 7, 0, -3, 0},
    {-2, 0, 0, 2, 1, -6, 0, 3, 0},
    {0, 0, 0, 2, 1, -6, 0, 3, 0},
    {2, 0, 2, -2, 2, 6, 0, -3, 0},
    {1, 0, 0, 2, 0, 6, 0, 0, 0},
    {1, 0, 2, -2, 1, 6, 0, -3, 0},
    {0, 0, 0, -2, 1, -5, 0, 3, 0},
    {0, -1, 2, -2, 1, -5, 0, 3, 0},
    {2, 0, 2, 0, 1, -5, 0, 3, 0},
    {1, -1, 0, 0, 0, 5, 0, 0, 0},
    {1, 0, 0, -1, 0, -4, 0, 0, 0},
    {0, 0, 0, 1, 0, -4, 0, 0, 0},
    {0, 1, 0, -2, 0, -4, 0, 0, 0},
    {1, 0, -2, 0, 0, 4, 0, 0, 0},
    {2, 0, 0, -2, 1, 4, 0, -2, 0},
    {0, 1, 2, -2, 1, 4, 0, -2, 0},
    {1, 1, 0, 0, 0, -3, 0, 0, 0},
    {1, -1, 0, -1, 0, -3, 0, 0, 0},
    {-1, -1, 2, 2, 2, -3, 0, 1, 0},
    {0, -1, 2, 2, 2, -3, 0, 1, 0},
    {1, -1, 2, 0, 2, -3, 0, 1, 0},
    {3, 0, 2, 0, 2, -3, 0, 1, 0},
    {-2, 0, 2, 0, 2, -3, 0, 1, 0},
    {1, 0, 2, 0, 0, 3, 0, 0, 0},
    {-1, 0, 2, 4, 2, -2, 0, 1, 0},
    {1, 0, 0, 0, 2, -2, 0, 1, 0},
    {-1, 0, 2, -2, 1, -2, 0, 1, 0},
    {0, -2, 2, -2, 1, -2, 0, 1, 0},
    {-2, 0, 0, 0, 1, -2, 0, 1, 0},
    {2, 0, 0, 0, 1, 2, 0, -1, 0},
    {3, 0, 0, 0, 0, 2, 0, 0, 0},
    {1, 1, 2, 0, 2, 2, 0, -1, 0},
    {0, 0, 2, 1, 2, 2, 0, -1, 0},
    {1, 0, 0, 2, 1, -1, 0, 0, 0},
    {1, 0, 2, 2, 1, -1, 0, 1, 0},
    {1, 1, 0, -2, 1, -1, 0, 0, 0},
    {0, 1, 0, 2, 0, -1, 0, 0, 0},
    {0, 1, 2, -2, 0, -1, 0, 0, 0},
    {0, 1, -2, 2, 0, -1, 0, 0, 0},
    {1, 0, -2, 2, 0, -1, 0, 0, 0},
    {1, 0, -2, -2, 0, -1, 0, 0, 0},
    {1, 0, 2, -2, 0, -1, 0, 0, 0},
    {1, 0, 0, -4, 0, -1, 0, 0, 0},
    {2, 0, 0, -4, 0, -1, 0, 0, 0},
    {0, 0, 2, 4, 2, -1, 0, 0, 0},
    {0, 0, 2, -1, 2, -1, 0, 0, 0},
    {-2, 0, 2, 4, 2, -1, 0, 1, 0},
    {2, 0, 2, 2, 2, -1, 0, 0, 0},
    {0, -1, 2, 0, 1, -1, 0, 0, 0},
    {0, 0, -2, 0, 1, -1, 0, 0, 0},
    {0, 0, 4, -2, 2, 1, 0, 0, 0},
    {0, 1, 0, 0, 2, 1, 0, 0, 0},
    {1, 1, 2, -2, 2, 1, 0, -1, 0},
    {3, 0, 2, -2, 2, 1, 0, 0, 0},
    {-2, 0, 2, 2, 2, 1, 0, -1, 0},
    {-1, 0, 0, 0, 2, 1, 0, -1, 0},
    {0, 0, -2, 2, 1, 1, 0, 0, 0},
    {0, 1, 2, 0, 1, 1, 0, 0, 0},
    {-1, 0, 4, 0, 2, 1, 0, 0, 0},
    {2, 1, 0, -2, 0, 1, 0, 0, 0},
    {2, 0, 0, 2, 0, 1, 0, 0, 0},
    {2, 0, 2, -2, 1, 1, 0, -1, 0},
    {2, 0, -2, 0, 1, 1, 0, 0, 0},
    {1, -1, 0, -2, 0, 1, 0, 0, 0},
    {-1, 0, 0, 1, 1, 1, 0, 0, 0},
    {-1, -1, 0, 2, 1, 1, 0, 0, 0},
    {0, 1, 0, 1, 0, 1, 0, 0, 0},
};

struct Mat3 {
  double m[3][3]{};
};

Mat3 mul(const Mat3& a, const Mat3& b) {
  Mat3 out;
  for (int row = 0; row < 3; ++row) {
    for (int col = 0; col < 3; ++col) {
      out.m[row][col] = a.m[row][0] * b.m[0][col] + a.m[row][1] * b.m[1][col] +
                        a.m[row][2] * b.m[2][col];
    }
  }
  return out;
}

Vec3 apply(const Mat3& a, Vec3 v) {
  return {a.m[0][0] * v.x + a.m[0][1] * v.y + a.m[0][2] * v.z,
          a.m[1][0] * v.x + a.m[1][1] * v.y + a.m[1][2] * v.z,
          a.m[2][0] * v.x + a.m[2][1] * v.y + a.m[2][2] * v.z};
}

double wrap_deg(double degrees) {
  double wrapped = std::fmod(degrees, 360.0);
  if (wrapped < 0.0) {
    wrapped += 360.0;
  }
  return wrapped * (k_pi / 180.0);
}

double fundamental(double degrees, double c1, double c2, double c3, double c4, double centuries) {
  const double t2 = centuries * centuries;
  const double t3 = t2 * centuries;
  const double t4 = t2 * t2;
  return wrap_deg(degrees + (c1 * centuries + c2 * t2 + c3 * t3 + c4 * t4) / 3600.0);
}

Mat3 teme_to_gcrf_matrix(double julian_date) {
  const double centuries = (julian_date - k_j2000_jd) / 36525.0;
  const double t2 = centuries * centuries;
  const double t3 = t2 * centuries;

  const double zeta = (2306.2181 * centuries + 0.30188 * t2 + 0.017998 * t3) * k_arcsec;
  const double theta = (2004.3109 * centuries - 0.42665 * t2 - 0.041833 * t3) * k_arcsec;
  const double zed = (2306.2181 * centuries + 1.09468 * t2 + 0.018203 * t3) * k_arcsec;
  const double cz = std::cos(zeta);
  const double sz = std::sin(zeta);
  const double ct = std::cos(theta);
  const double st = std::sin(theta);
  const double cu = std::cos(zed);
  const double su = std::sin(zed);

  Mat3 prec;
  prec.m[0][0] = cz * ct * cu - sz * su;
  prec.m[0][1] = cz * ct * su + sz * cu;
  prec.m[0][2] = cz * st;
  prec.m[1][0] = -sz * ct * cu - cz * su;
  prec.m[1][1] = -sz * ct * su + cz * cu;
  prec.m[1][2] = -sz * st;
  prec.m[2][0] = -st * cu;
  prec.m[2][1] = -st * su;
  prec.m[2][2] = ct;

  const double moon = fundamental(134.96340251, 1717915923.2178, 31.8792, 0.051635, -0.00024470, centuries);
  const double sun = fundamental(357.52910918, 129596581.0481, -0.5532, -0.000136, -0.00001149, centuries);
  const double lat = fundamental(93.27209062, 1739527262.8478, -12.7512, 0.001037, 0.00000417, centuries);
  const double elong = fundamental(297.85019547, 1602961601.2090, -6.3706, 0.006593, -0.00003169, centuries);
  const double node = fundamental(125.04455501, -6962890.2665, 7.4722, 0.007702, -0.00005939, centuries);

  double delta_psi = 0.0;
  double delta_eps = 0.0;
  constexpr double k_coef = 0.0001 * k_arcsec;
  for (const NutTerm& term : k_nutation) {
    const double arg = term.n1 * moon + term.n2 * sun + term.n3 * lat + term.n4 * elong + term.n5 * node;
    delta_psi += (term.psi_a + term.psi_b * centuries) * k_coef * std::sin(arg);
    delta_eps += (term.eps_a + term.eps_b * centuries) * k_coef * std::cos(arg);
  }

  const double mean_eps = (84381.448 - 46.8150 * centuries - 0.00059 * t2 + 0.001813 * t3) * k_arcsec;
  const double true_eps = mean_eps + delta_eps;
  const double cp = std::cos(delta_psi);
  const double sp = std::sin(delta_psi);
  const double ce = std::cos(mean_eps);
  const double se = std::sin(mean_eps);
  const double ctrue = std::cos(true_eps);
  const double strue = std::sin(true_eps);

  Mat3 nut;
  nut.m[0][0] = cp;
  nut.m[0][1] = ctrue * sp;
  nut.m[0][2] = strue * sp;
  nut.m[1][0] = -ce * sp;
  nut.m[1][1] = ctrue * ce * cp + strue * se;
  nut.m[1][2] = strue * ce * cp - se * ctrue;
  nut.m[2][0] = -se * sp;
  nut.m[2][1] = ctrue * se * cp - strue * ce;
  nut.m[2][2] = strue * se * cp + ctrue * ce;

  double equinox = delta_psi * ce;
  if (julian_date > 2450449.5) {
    equinox += 0.00264 * k_arcsec * std::sin(node) + 0.000063 * k_arcsec * std::sin(2.0 * node);
  }
  const double cq = std::cos(equinox);
  const double sq = std::sin(equinox);
  Mat3 spin;
  spin.m[0][0] = cq;
  spin.m[0][1] = -sq;
  spin.m[1][0] = sq;
  spin.m[1][1] = cq;
  spin.m[2][2] = 1.0;
  return mul(prec, mul(nut, spin));
}

bool finite_vec(Vec3 v) {
  return std::isfinite(v.x) && std::isfinite(v.y) && std::isfinite(v.z);
}

}  // namespace

double unix_seconds_of(UtcTime time) {
  return std::chrono::duration<double>(time.instant.time_since_epoch()).count();
}

bool gcrf_at(const Trajectory& trajectory, double unix_seconds, Vec3& position_km,
             Vec3& velocity_km_s) {
  if (!trajectory.model_ready || trajectory.elements == nullptr) {
    return false;
  }
  const double epoch = unix_seconds_of(trajectory.elements->epoch);
  sgp4_result_t result{};
  const sgp4_error_t err = sgp4_propagate(&trajectory.model, (unix_seconds - epoch) / 60.0, &result);
  if (err != SGP4_SUCCESS) {
    return false;
  }
  const Mat3 frame = teme_to_gcrf_matrix(k_unix_jd + unix_seconds / 86400.0);
  position_km = apply(frame, Vec3{result.r[0], result.r[1], result.r[2]});
  velocity_km_s = apply(frame, Vec3{result.v[0], result.v[1], result.v[2]});
  return finite_vec(position_km) && finite_vec(velocity_km_s);
}

Trajectory propagate_trajectory(const ElementSet& element, UtcTime run_start) {
  Trajectory trajectory;
  trajectory.elements = &element;
  if (element.decay_epoch && element.decay_epoch->instant <= run_start.instant) {
    trajectory.decayed_before_window = true;
    return trajectory;
  }

  const double epoch_unix = unix_seconds_of(element.epoch);
  sgp4_elements_t elements{};
  elements.epoch_jd = k_unix_jd + epoch_unix / 86400.0;
  elements.bstar = element.bstar;
  elements.inclination = element.inclination_rad;
  elements.raan = element.raan_rad;
  elements.eccentricity = element.eccentricity;
  elements.arg_perigee = element.arg_of_perigee_rad;
  elements.mean_anomaly = element.mean_anomaly_rad;
  elements.mean_motion = element.mean_motion_rev_per_day * (2.0 * k_pi) / 1440.0;
  if (!(elements.mean_motion > 0.0) || !std::isfinite(elements.mean_motion)) {
    trajectory.failed = true;
    return trajectory;
  }

  trajectory.model = {};
  trajectory.model.force_method = element.propagator == Propagator::sdp4 ? 'd' : 'n';
  if (sgp4_init(&trajectory.model, &elements) != SGP4_SUCCESS) {
    trajectory.failed = true;
    return trajectory;
  }
  trajectory.model_ready = true;

  const auto window_end = run_start.instant + std::chrono::days{7};
  for (auto sample = run_start.instant; sample <= window_end; sample += std::chrono::seconds{60}) {
    if (element.decay_epoch && sample >= element.decay_epoch->instant) {
      break;
    }
    EphemerisSample state;
    state.time = UtcTime{sample};
    if (!gcrf_at(trajectory, unix_seconds_of(state.time), state.position_km, state.velocity_km_s)) {
      trajectory.failed = true;
      trajectory.samples.clear();
      trajectory.model_ready = false;
      return trajectory;
    }
    trajectory.samples.push_back(state);
  }
  return trajectory;
}

}  // namespace conjunction::screening
