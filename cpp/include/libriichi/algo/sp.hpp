#ifndef LIBRIICHI_ALGO_SP_HPP_
#define LIBRIICHI_ALGO_SP_HPP_

#include <array>
#include <cstdint>
#include <span>
#include <string>
#include <vector>

#include "libriichi/ruleset.hpp"
#include "libriichi/tile.hpp"

namespace libriichi::algo::sp {

inline constexpr std::size_t kMaxTsumosLeft = 17;

struct RequiredTile {
  Tile tile;
  std::uint8_t count = 0;
};

struct InitState {
  std::array<std::uint8_t, 34> tehai{};
  std::array<bool, 3> akas_in_hand{};
  std::array<std::uint8_t, 34> tiles_seen{};
  std::array<bool, 3> akas_seen{};
};

enum class CandidateColumn {
  kEv,
  kWinProb,
  kTenpaiProb,
  kNotShantenDown,
  kNumRequiredTiles,
  kDiscardPriority,
};

struct Candidate {
  Tile tile;
  SmallVec<float, kMaxTsumosLeft> tenpai_probs;
  SmallVec<float, kMaxTsumosLeft> win_probs;
  SmallVec<float, kMaxTsumosLeft> exp_values;
  SmallVec<RequiredTile, 34> required_tiles;
  std::uint8_t num_required_tiles = 0;
  bool shanten_down = false;

  [[nodiscard]] int cmp(const Candidate& other,
                        CandidateColumn by) const noexcept;
  [[nodiscard]] static std::vector<std::string> csv_header(bool can_discard);
  [[nodiscard]] std::vector<std::string> csv_row(bool can_discard) const;
};

template <typename Ruleset>
struct SPCalculator {
  std::uint8_t tehai_len_div3 = 4;
  std::span<const std::uint8_t> chis{};
  std::span<const std::uint8_t> pons{};
  std::span<const std::uint8_t> minkans{};
  std::span<const std::uint8_t> ankans{};
  std::uint8_t bakaze = tiles::kE;
  std::uint8_t jikaze = tiles::kE;
  bool is_menzen = true;

  std::uint8_t num_doras_in_fuuro = 0;
  std::span<const Tile> dora_indicators{};
  bool calc_double_riichi = false;
  bool calc_haitei = false;
  bool prefer_riichi = true;
  bool sort_result = true;

  bool maximize_win_prob = false;
  bool calc_tegawari = false;
  bool calc_shanten_down = false;

  [[nodiscard]] std::vector<Candidate> calc(const InitState& init_state,
                                            bool can_discard,
                                            std::uint8_t tsumos_left,
                                            std::int8_t cur_shanten) const;
};

extern template struct SPCalculator<FourPlayer>;
extern template struct SPCalculator<ThreePlayer>;

}  // namespace libriichi::algo::sp

#endif  // LIBRIICHI_ALGO_SP_HPP_
