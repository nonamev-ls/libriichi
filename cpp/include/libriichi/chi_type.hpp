#pragma once

#include "libriichi/tile.hpp"

#include <algorithm>
#include <array>

namespace libriichi {

enum class ChiType { Low, Mid, High };

[[nodiscard]] inline ChiType classify_chi(const std::array<Tile, 2>& consumed, Tile tile) noexcept {
    const std::uint8_t a = consumed[0].deaka().as_u8();
    const std::uint8_t b = consumed[1].deaka().as_u8();
    const std::uint8_t mn = std::min(a, b);
    const std::uint8_t mx = std::max(a, b);
    const std::uint8_t tid = tile.deaka().as_u8();
    if (tid < mn) return ChiType::Low;
    if (tid < mx) return ChiType::Mid;
    return ChiType::High;
}

}  // namespace libriichi
