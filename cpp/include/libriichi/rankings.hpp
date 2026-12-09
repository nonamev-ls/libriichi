#ifndef LIBRIICHI_RANKINGS_HPP_
#define LIBRIICHI_RANKINGS_HPP_

#include <algorithm>
#include <array>
#include <cstddef>
#include <cstdint>

namespace libriichi {

template <std::size_t N>
struct Rankings {
  std::array<std::uint8_t, N> player_by_rank{};
  std::array<std::uint8_t, N> rank_by_player{};

  static Rankings compute(const std::array<std::int32_t, N>& scores) noexcept {
    Rankings r;
    for (std::size_t i = 0; i < N; ++i) {
      r.player_by_rank[i] = static_cast<std::uint8_t>(i);
    }
    std::stable_sort(r.player_by_rank.begin(), r.player_by_rank.end(),
                     [&scores](std::uint8_t lhs, std::uint8_t rhs) {
                       return scores[lhs] > scores[rhs];
                     });
    for (std::size_t rank = 0; rank < N; ++rank) {
      r.rank_by_player[r.player_by_rank[rank]] =
          static_cast<std::uint8_t>(rank);
    }
    return r;
  }
};

}  // namespace libriichi

#endif  // LIBRIICHI_RANKINGS_HPP_
