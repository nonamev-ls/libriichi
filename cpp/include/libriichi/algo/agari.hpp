#ifndef LIBRIICHI_ALGO_AGARI_HPP_
#define LIBRIICHI_ALGO_AGARI_HPP_

#include <array>
#include <cstdint>
#include <optional>
#include <span>

#include "libriichi/algo/point.hpp"
#include "libriichi/ruleset.hpp"
#include "libriichi/tile.hpp"

namespace libriichi::algo::agari {

inline constexpr std::size_t kAgariTableSize = 9'362;

void init_table(std::span<const std::uint8_t> raw_agari_bytes);
[[nodiscard]] bool is_initialized() noexcept;

struct Agari {
  bool is_yakuman = false;
  std::uint8_t fu = 0;
  std::uint8_t han = 0;
  std::uint8_t yakuman_count = 0;

  static constexpr Agari normal(std::uint8_t fu_val,
                                std::uint8_t han_val) noexcept {
    return Agari{false, fu_val, han_val, 0};
  }
  static constexpr Agari yakuman(std::uint8_t count) noexcept {
    return Agari{true, 0, 0, count};
  }

  [[nodiscard]] Point point(bool is_oya) const {
    if (is_yakuman) {
      return Point::yakuman(is_oya, yakuman_count);
    }
    return Point::calc(is_oya, fu, han);
  }

  [[nodiscard]] constexpr bool operator==(const Agari& other) const noexcept {
    if (is_yakuman != other.is_yakuman) return false;
    if (is_yakuman) return yakuman_count == other.yakuman_count;
    return fu == other.fu && han == other.han;
  }

  [[nodiscard]] constexpr bool operator<(const Agari& other) const noexcept {
    if (is_yakuman != other.is_yakuman) return !is_yakuman;
    if (is_yakuman) return yakuman_count < other.yakuman_count;
    if (han != other.han) return han < other.han;
    return fu < other.fu;
  }
};

struct AgariCalculator {
  const std::array<std::uint8_t, 34>* tehai = nullptr;
  bool is_menzen = true;
  std::span<const std::uint8_t> chis{};
  std::span<const std::uint8_t> pons{};
  std::span<const std::uint8_t> minkans{};
  std::span<const std::uint8_t> ankans{};
  std::uint8_t bakaze = tiles::kE;
  std::uint8_t jikaze = tiles::kE;
  std::uint8_t winning_tile = tiles::k1m;
  bool is_ron = false;

  [[nodiscard]] bool has_yaku() const;
  [[nodiscard]] std::optional<Agari> search_yakus() const;
  [[nodiscard]] std::optional<Agari> agari(std::uint8_t additional_hans,
                                           std::uint8_t doras) const;
};

[[nodiscard]] std::optional<std::uint8_t> max_fu_for_test(
    const AgariCalculator& calc);

[[nodiscard]] bool check_ankan_after_riichi(
    const std::array<std::uint8_t, 34>& tehai, std::uint8_t len_div3, Tile tile,
    bool strict);

}  // namespace libriichi::algo::agari

#endif  // LIBRIICHI_ALGO_AGARI_HPP_
