#include <stdexcept>
#include <string>

#include "libriichi/algo/point.hpp"

namespace libriichi::algo {

Point Point::calc(bool is_oya, std::uint8_t fu, std::uint8_t han) {
  if (han >= 13)
    return is_oya ? Point{48000, 16000, 0} : Point{32000, 8000, 16000};
  if (han >= 11)
    return is_oya ? Point{36000, 12000, 0} : Point{24000, 6000, 12000};
  if (han >= 8)
    return is_oya ? Point{24000, 8000, 0} : Point{16000, 4000, 8000};
  if (han >= 6)
    return is_oya ? Point{18000, 6000, 0} : Point{12000, 3000, 6000};
  if (han == 5 || (han == 4 && fu >= 40) || (han == 3 && fu >= 70)) {
    return is_oya ? Point{12000, 4000, 0} : Point{8000, 2000, 4000};
  }

  if (is_oya) {
    if ((fu == 20 && han == 2) || (fu == 40 && han == 1)) return {2000, 700, 0};
    if ((fu == 20 && han == 3) || (fu == 40 && han == 2) ||
        (fu == 80 && han == 1))
      return {3900, 1300, 0};
    if ((fu == 20 && han == 4) || (fu == 40 && han == 3) ||
        (fu == 80 && han == 2))
      return {7700, 2600, 0};
    if ((fu == 25 && han == 2) || (fu == 50 && han == 1)) return {2400, 800, 0};
    if ((fu == 25 && han == 3) || (fu == 50 && han == 2) ||
        (fu == 100 && han == 1))
      return {4800, 1600, 0};
    if ((fu == 25 && han == 4) || (fu == 50 && han == 3) ||
        (fu == 100 && han == 2))
      return {9600, 3200, 0};
    if (fu == 30 && han == 1) return {1500, 500, 0};
    if ((fu == 30 && han == 2) || (fu == 60 && han == 1))
      return {2900, 1000, 0};
    if ((fu == 30 && han == 3) || (fu == 60 && han == 2))
      return {5800, 2000, 0};
    if ((fu == 30 && han == 4) || (fu == 60 && han == 3))
      return {11600, 3900, 0};
    if (fu == 70 && han == 1) return {3400, 1200, 0};
    if (fu == 70 && han == 2) return {6800, 2300, 0};
    if (fu == 90 && han == 1) return {4400, 1500, 0};
    if (fu == 90 && han == 2) return {8700, 2900, 0};
    if (fu == 110 && han == 1) return {5300, 1800, 0};
    if (fu == 110 && han == 2) return {10600, 3600, 0};
  } else {
    if ((fu == 20 && han == 2) || (fu == 40 && han == 1))
      return {1300, 400, 700};
    if ((fu == 20 && han == 3) || (fu == 40 && han == 2) ||
        (fu == 80 && han == 1))
      return {2600, 700, 1300};
    if ((fu == 20 && han == 4) || (fu == 40 && han == 3) ||
        (fu == 80 && han == 2))
      return {5200, 1300, 2600};
    if ((fu == 25 && han == 2) || (fu == 50 && han == 1))
      return {1600, 400, 800};
    if ((fu == 25 && han == 3) || (fu == 50 && han == 2) ||
        (fu == 100 && han == 1))
      return {3200, 800, 1600};
    if ((fu == 25 && han == 4) || (fu == 50 && han == 3) ||
        (fu == 100 && han == 2))
      return {6400, 1600, 3200};
    if (fu == 30 && han == 1) return {1000, 300, 500};
    if ((fu == 30 && han == 2) || (fu == 60 && han == 1))
      return {2000, 500, 1000};
    if ((fu == 30 && han == 3) || (fu == 60 && han == 2))
      return {3900, 1000, 2000};
    if ((fu == 30 && han == 4) || (fu == 60 && han == 3))
      return {7700, 2000, 3900};
    if (fu == 70 && han == 1) return {2300, 600, 1200};
    if (fu == 70 && han == 2) return {4500, 1200, 2300};
    if (fu == 90 && han == 1) return {2900, 800, 1500};
    if (fu == 90 && han == 2) return {5800, 1500, 2900};
    if (fu == 110 && han == 1) return {3600, 900, 1800};
    if (fu == 110 && han == 2) return {7100, 1800, 3600};
  }

  throw std::runtime_error("impossible combination of " + std::to_string(fu) +
                           " fu and " + std::to_string(han) + " han");
}

}  // namespace libriichi::algo
