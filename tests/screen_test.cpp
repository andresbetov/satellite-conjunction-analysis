#include "conjunction/screening/screen.hpp"

#include <cstdlib>

// Links screening only. No catalog refresh and no reference fetch.

int main() {
  const conjunction::OperatorConfiguration configuration{};
  const conjunction::screening::ScreeningResult result = conjunction::screening::screen(
      configuration, {}, {}, {}, {});

  if (!result.close_approaches.empty() || !result.alert_list.empty() ||
      !result.transitions.empty()) {
    return EXIT_FAILURE;
  }
  return EXIT_SUCCESS;
}
