#ifndef LIBRIICHI_ALGO_POINT_HPP_
#define LIBRIICHI_ALGO_POINT_HPP_

#include <cstdint>

#include "libriichi/ruleset.hpp"

namespace libriichi::algo {

struct Point {
  std::int32_t ron = 0;
  std::int32_t tsumo_ko = 0;
  std::int32_t tsumo_oya = 0;

  [[nodiscard]] static Point calc(bool is_oya, std::uint8_t fu,
                                  std::uint8_t han);
  [[nodiscard]] static constexpr Point yakuman(bool is_oya,
                                               std::int32_t count) noexcept {
    if (is_oya) {
      return Point{48000 * count, 16000 * count, 0};
    }
    return Point{32000 * count, 8000 * count, 16000 * count};
  }

  template <typename Ruleset>
  [[nodiscard]] constexpr std::int32_t tsumo_total(bool is_oya) const noexcept {
    if constexpr (Ruleset::kIsSanma) {
      return is_oya ? tsumo_ko * 2 : tsumo_ko + tsumo_oya;
    } else {
      return is_oya ? tsumo_ko * 3 : tsumo_ko * 2 + tsumo_oya;
    }
  }

  [[nodiscard]] constexpr bool operator==(const Point&) const noexcept =
      default;
};

}  // namespace libriichi::algo

#endif  // LIBRIICHI_ALGO_POINT_HPP_
