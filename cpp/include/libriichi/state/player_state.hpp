#ifndef LIBRIICHI_STATE_PLAYER_STATE_HPP_
#define LIBRIICHI_STATE_PLAYER_STATE_HPP_

#include <array>
#include <cstdint>
#include <optional>
#include <span>
#include <string>
#include <string_view>
#include <vector>

#include "libriichi/algo/point.hpp"
#include "libriichi/algo/sp.hpp"
#include "libriichi/mjai/event.hpp"
#include "libriichi/ruleset.hpp"
#include "libriichi/state/action.hpp"
#include "libriichi/state/item.hpp"
#include "libriichi/tile.hpp"

namespace libriichi::state {

template <typename Ruleset>
class ObsEncoder;

template <typename Ruleset>
struct SinglePlayerTables {
  std::vector<algo::sp::Candidate> max_ev_table;
};

template <typename Ruleset>
class PlayerState {
 public:
  static constexpr std::size_t kNumPlayers = Ruleset::kNumPlayers;

  explicit PlayerState(std::uint8_t player_id = 0);

  ActionCandidate update(const mjai::Event<Ruleset>& event);
  ActionCandidate update_with_keep_cans(const mjai::Event<Ruleset>& event,
                                        bool keep_cans_on_announce);
  ActionCandidate update_json(std::string_view mjai_json);

  void validate_reaction(const mjai::Event<Ruleset>& action) const;
  void validate_reaction_json(std::string_view mjai_json) const;

  // Python getters / helpers
  [[nodiscard]] std::uint8_t player_id() const noexcept { return player_id_; }
  [[nodiscard]] std::uint8_t kyoku() const noexcept { return kyoku_; }
  [[nodiscard]] std::uint8_t honba() const noexcept { return honba_; }
  [[nodiscard]] std::uint8_t kyotaku() const noexcept { return kyotaku_; }
  [[nodiscard]] bool is_oya() const noexcept { return oya_ == 0; }
  [[nodiscard]] const std::array<std::uint8_t, 34>& tehai() const noexcept {
    return tehai_;
  }
  [[nodiscard]] const std::array<bool, 3>& akas_in_hand() const noexcept {
    return akas_in_hand_;
  }
  [[nodiscard]] std::span<const std::uint8_t> chis() const noexcept {
    return {chis_.begin(), chis_.size()};
  }
  [[nodiscard]] std::span<const std::uint8_t> pons() const noexcept {
    return {pons_.begin(), pons_.size()};
  }
  [[nodiscard]] std::span<const std::uint8_t> minkans() const noexcept {
    return {minkans_.begin(), minkans_.size()};
  }
  [[nodiscard]] std::span<const std::uint8_t> ankans() const noexcept {
    return {ankans_.begin(), ankans_.size()};
  }
  [[nodiscard]] std::uint8_t at_turn() const noexcept { return at_turn_; }
  [[nodiscard]] std::int8_t shanten() const noexcept { return shanten_; }
  [[nodiscard]] const std::array<bool, 34>& waits() const noexcept {
    return waits_;
  }
  [[nodiscard]] std::optional<Tile> last_self_tsumo() const noexcept {
    return last_self_tsumo_;
  }
  [[nodiscard]] std::optional<Tile> last_kawa_tile() const noexcept {
    return last_kawa_tile_;
  }
  [[nodiscard]] const ActionCandidate& last_cans() const noexcept {
    return last_cans_;
  }
  [[nodiscard]] std::span<const Tile> ankan_candidates() const noexcept {
    return {ankan_candidates_.begin(), ankan_candidates_.size()};
  }
  [[nodiscard]] std::span<const Tile> kakan_candidates() const noexcept {
    return {kakan_candidates_.begin(), kakan_candidates_.size()};
  }
  [[nodiscard]] bool can_w_riichi() const noexcept { return can_w_riichi_; }
  [[nodiscard]] bool self_riichi_declared() const noexcept {
    return riichi_declared_[0];
  }
  [[nodiscard]] bool self_riichi_accepted() const noexcept {
    return riichi_accepted_[0];
  }
  [[nodiscard]] bool at_furiten() const noexcept { return at_furiten_; }

  // Agent helpers
  [[nodiscard]] std::size_t kans_count() const noexcept {
    return minkans_.size() + ankans_.size();
  }
  [[nodiscard]] std::array<bool, 34> discard_candidates() const;
  [[nodiscard]] std::array<bool, 37> discard_candidates_aka() const;
  [[nodiscard]] std::array<bool, 34>
  discard_candidates_with_unconditional_tenpai() const;
  [[nodiscard]] std::array<bool, 37>
  discard_candidates_with_unconditional_tenpai_aka() const;
  [[nodiscard]] std::uint8_t yaokyuu_kind_count() const noexcept;
  [[nodiscard]] bool rule_based_ryukyoku() const;
  [[nodiscard]] bool rule_based_agari() const;
  [[nodiscard]] algo::Point agari_points(
      bool is_ron, std::span<const Tile> ura_indicators) const;
  [[nodiscard]] std::int8_t real_time_shanten() const noexcept;
  [[nodiscard]] std::optional<SinglePlayerTables<Ruleset>>
  single_player_tables() const;
  [[nodiscard]] std::string brief_info() const;

  [[nodiscard]] std::pair<std::vector<float>,
                          std::array<std::uint8_t, Ruleset::kActionSpace>>
  encode_obs(std::uint32_t version, bool at_kan_select) const;

 private:
  friend class ObsEncoder<Ruleset>;

  enum class MoveType { kTsumo, kDiscard, kFuuroConsume };

  void start_kyoku(const typename mjai::Event<Ruleset>::StartKyokuData& d);
  void tsumo(std::uint8_t actor, Tile pai);
  void dahai(std::uint8_t actor, Tile pai, bool tsumogiri);
  void chi(std::uint8_t actor, Tile pai, const std::array<Tile, 2>& consumed);
  void pon(std::uint8_t actor, std::uint8_t target, Tile pai,
           const std::array<Tile, 2>& consumed);
  void daiminkan(std::uint8_t actor, std::uint8_t target, Tile pai,
                 const std::array<Tile, 3>& consumed);
  void kakan(std::uint8_t actor, Tile pai);
  void ankan(std::uint8_t actor, const std::array<Tile, 4>& consumed);
  void reach(std::uint8_t actor) noexcept;
  void reach_accepted(std::uint8_t actor);
  void nukidora(std::uint8_t actor, Tile pai);

  [[nodiscard]] constexpr std::size_t rel(std::uint8_t actor) const noexcept {
    return static_cast<std::size_t>((actor + kNumPlayers - player_id_) %
                                    kNumPlayers);
  }

  void witness_tile(Tile tile);
  void move_tile(Tile tile, MoveType move_type);
  void add_dora_indicator(Tile tile);
  void pad_kawa_for_pon_or_daiminkan(std::uint8_t abs_actor,
                                     std::uint8_t abs_target);
  void pad_kawa_at_start();
  void set_can_chi_from_tile(Tile tile);
  void update_shanten() noexcept;
  void update_shanten_discards();
  void update_waits_and_furiten() noexcept;
  void update_doras_owned(std::size_t actor_rel, Tile tile) noexcept;
  void update_rank() noexcept;
  [[nodiscard]] std::uint8_t get_rank(
      std::array<std::int32_t, kNumPlayers> scores_rel) const noexcept;
  void ensure_tiles_in_hand(std::span<const Tile> tiles) const;
  [[nodiscard]] bool rule_based_ryukyoku_slow() const;
  [[nodiscard]] bool rule_based_agari_slow(bool is_ron,
                                           std::size_t target_rel) const;

  std::uint8_t player_id_ = 0;

  std::array<std::uint8_t, 34> tehai_{};
  std::array<bool, 34> waits_{};
  std::array<std::uint8_t, 34> dora_factor_{};
  std::array<std::uint8_t, 34> tiles_seen_{};
  std::array<bool, 3> akas_seen_{};
  std::array<bool, 34> keep_shanten_discards_{};
  std::array<bool, 34> next_shanten_discards_{};
  std::array<bool, 34> forbidden_tiles_{};
  std::array<bool, 34> discarded_tiles_{};

  Tile bakaze_;
  Tile jikaze_;
  std::uint8_t kyoku_ = 0;
  std::uint8_t honba_ = 0;
  std::uint8_t kyotaku_ = 0;
  std::array<std::int32_t, kNumPlayers> scores_{};
  std::uint8_t rank_ = 0;
  std::uint8_t oya_ = 0;
  bool is_all_last_ = false;
  SmallVec<Tile, 5> dora_indicators_;

  std::array<std::vector<std::optional<KawaItem>>, kNumPlayers> kawa_;
  std::array<std::optional<Sutehai>, kNumPlayers> last_tedashis_;
  std::array<std::optional<Sutehai>, kNumPlayers> riichi_sutehais_;

  std::array<SmallVec<Tile, 24>, kNumPlayers> kawa_overview_;
  std::array<SmallVec<SmallVec<Tile, 4>, 4>, kNumPlayers> fuuro_overview_;
  std::array<SmallVec<Tile, 4>, kNumPlayers> ankan_overview_;

  std::array<bool, kNumPlayers> riichi_declared_{};
  std::array<bool, kNumPlayers> riichi_accepted_{};

  std::uint8_t at_turn_ = 0;
  std::uint8_t tiles_left_ = 0;
  SmallVec<Tile, 4> intermediate_kan_;
  std::optional<ChiPon> intermediate_chi_pon_;

  std::int8_t shanten_ = 0;

  std::optional<Tile> last_self_tsumo_;
  std::optional<Tile> last_kawa_tile_;
  ActionCandidate last_cans_{};

  SmallVec<Tile, 3> ankan_candidates_;
  SmallVec<Tile, 3> kakan_candidates_;
  bool chankan_chance_ = false;

  bool can_w_riichi_ = false;
  bool is_w_riichi_ = false;
  bool at_rinshan_ = false;
  bool at_ippatsu_ = false;
  bool at_furiten_ = false;
  bool to_mark_same_cycle_furiten_ = false;

  std::uint8_t kans_on_board_ = 0;

  bool is_menzen_ = false;
  SmallVec<std::uint8_t, 4> chis_;
  SmallVec<std::uint8_t, 4> pons_;
  SmallVec<std::uint8_t, 4> minkans_;
  SmallVec<std::uint8_t, 4> ankans_;

  std::array<std::uint8_t, kNumPlayers> doras_owned_{};
  std::uint8_t doras_seen_ = 0;
  std::array<bool, 3> akas_in_hand_{};
  std::uint8_t tehai_len_div3_ = 0;
  bool has_next_shanten_discard_ = false;
};

extern template class PlayerState<FourPlayer>;
extern template class PlayerState<ThreePlayer>;

}  // namespace libriichi::state

#endif  // LIBRIICHI_STATE_PLAYER_STATE_HPP_
