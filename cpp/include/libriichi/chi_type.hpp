#ifndef LIBRIICHI_CHI_TYPE_HPP_
#define LIBRIICHI_CHI_TYPE_HPP_

#include <algorithm>
#include <array>

#include "libriichi/tile.hpp"

namespace libriichi {

enum class ChiType { kLow, kMid, kHigh };

[[nodiscard]] inline ChiType classify_chi(const std::array<Tile, 2>& consumed,
                                          Tile tile) noexcept {
  const std::uint8_t a = consumed[0].deaka().as_u8();
  const std::uint8_t b = consumed[1].deaka().as_u8();
  const std::uint8_t mn = std::min(a, b);
  const std::uint8_t mx = std::max(a, b);
  const std::uint8_t tid = tile.deaka().as_u8();
  if (tid < mn) return ChiType::kLow;
  if (tid < mx) return ChiType::kMid;
  return ChiType::kHigh;
}

}  // namespace libriichi

#endif  // LIBRIICHI_CHI_TYPE_HPP_
