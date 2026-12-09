#ifndef LIBRIICHI_ALGO_SHANTEN_HPP_
#define LIBRIICHI_ALGO_SHANTEN_HPP_

#include <array>
#include <cstdint>
#include <span>

namespace libriichi::algo::shanten {

inline constexpr std::size_t kJihaiTableSize = 78'032;
inline constexpr std::size_t kSuhaiTableSize = 1'940'777;

// Unpacks decompressed shanten lookup tables. Thread-safe (runs at most once).
void init_tables(std::span<const std::uint8_t> raw_suhai_bytes,
                 std::span<const std::uint8_t> raw_jihai_bytes);

[[nodiscard]] bool is_initialized() noexcept;

// `len_div3` must be within [0, 4].
[[nodiscard]] std::int8_t calc_normal(const std::array<std::uint8_t, 34>& tiles,
                                      std::uint8_t len_div3) noexcept;
[[nodiscard]] std::int8_t calc_chitoi(
    const std::array<std::uint8_t, 34>& tiles) noexcept;
[[nodiscard]] std::int8_t calc_kokushi(
    const std::array<std::uint8_t, 34>& tiles) noexcept;
[[nodiscard]] std::int8_t calc_all(const std::array<std::uint8_t, 34>& tiles,
                                   std::uint8_t len_div3) noexcept;

}  // namespace libriichi::algo::shanten

#endif  // LIBRIICHI_ALGO_SHANTEN_HPP_
