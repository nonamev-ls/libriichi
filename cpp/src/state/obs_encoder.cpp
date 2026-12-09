#include "libriichi/state/obs_encoder.hpp"
#include "libriichi/algo/sp.hpp"

#include <algorithm>
#include <cassert>
#include <cmath>
#include <stdexcept>

namespace libriichi::state {

namespace {

constexpr std::size_t kSelfKawaItemChannels = 4;
constexpr std::size_t kKawaItemChannels = 8;
constexpr std::size_t kMaxNumTurns = 17;

class Simple2DArray {
public:
    explicit Simple2DArray(std::size_t rows) : rows_(rows), data_(rows * 34, 0.0f) {}

    [[nodiscard]] std::size_t rows() const noexcept { return rows_; }

    void assign(std::size_t row, std::size_t col, float val) noexcept {
        assert(row < rows_ && col < 34);
        data_[row * 34 + col] = val;
    }

    [[nodiscard]] float get(std::size_t row, std::size_t col) const noexcept {
        assert(row < rows_ && col < 34);
        return data_[row * 34 + col];
    }

    void fill(std::size_t row, float val) noexcept {
        assert(row < rows_);
        std::fill_n(&data_[row * 34], 34, val);
    }

    void fill_rows(std::size_t row, std::size_t count, float val) noexcept {
        assert(row + count <= rows_);
        std::fill_n(&data_[row * 34], count * 34, val);
    }

    void assign_rows(std::size_t row, std::size_t col, std::size_t count, float val) noexcept {
        assert(row + count <= rows_ && col < 34);
        for (std::size_t r = 0; r < count; ++r) {
            data_[(row + r) * 34 + col] = val;
        }
    }

    std::vector<float> take() noexcept { return std::move(data_); }

private:
    std::size_t rows_;
    std::vector<float> data_;
};

}  // namespace

template <typename Ruleset>
struct ObsEncoder<Ruleset>::Context {
    const PlayerState<Ruleset>& state;
    Simple2DArray arr;
    std::array<std::uint8_t, Ruleset::action_space> mask{};
    std::size_t idx = 0;
    bool at_kan_select = false;
    std::uint32_t version = 4;

    Context(const PlayerState<Ruleset>& st, std::uint32_t ver, bool kan_sel)
        : state(st),
          arr(Ruleset::obs_shape(ver).first),
          at_kan_select(kan_sel),
          version(ver) {}

    void encode_int(std::size_t raw_n, std::size_t cap, bool one_hot, bool rescale, std::size_t rbf_intervals) {
        const std::size_t n = std::min(raw_n, cap);
        if (version == 1) {
            arr.fill_rows(idx, n, 1.0f);
            idx += cap;
        } else if (version == 2 || version == 3) {
            if (one_hot) {
                arr.fill(idx + n, 1.0f);
                idx += cap + 1;
            }
            if (rescale) {
                arr.fill(idx, static_cast<float>(n) / static_cast<float>(cap));
                idx += 1;
            }
            if (rbf_intervals > 0) {
                const float interval_size = static_cast<float>(cap) / static_cast<float>(rbf_intervals);
                for (std::size_t i = 1; i < rbf_intervals; ++i) {
                    const float x = static_cast<float>(raw_n);
                    const float mu = static_cast<float>(i) * interval_size;
                    const float sigma = interval_size;
                    const float d = x - mu;
                    const float v = std::exp(-(d * d) / (2.0f * sigma * sigma));
                    arr.fill(idx + i - 1, v);
                }
                idx += rbf_intervals - 1;
            }
        } else {
            if (one_hot) {
                arr.fill(idx + n, 1.0f);
                idx += cap + 1;
            }
            if (rescale) {
                arr.fill(idx, static_cast<float>(n) / static_cast<float>(cap));
                idx += 1;
            }
        }
    }

    template <typename Range>
    void encode_tile_set(const Range& tiles) {
        std::array<std::size_t, 34> counts{};
        for (Tile tile : tiles) {
            const std::size_t tid = tile.deaka().as_usize();
            std::size_t& c = counts[tid];
            arr.assign(idx + c, tid, 1.0f);
            ++c;
            if (tile.is_aka()) {
                arr.fill(idx + 4 + (tile.as_usize() - tiles::k5mr), 1.0f);
            }
        }
        idx += 7;
    }

    void encode_self_kawa(const std::optional<KawaItem>& item) {
        if (item.has_value()) {
            for (Tile kan : item->kan) {
                arr.assign(idx, kan.deaka().as_usize(), 1.0f);
            }
            const Sutehai& s = item->sutehai;
            arr.assign(idx + 1, s.tile.deaka().as_usize(), 1.0f);
            if (s.tile.is_aka()) arr.fill(idx + 2, 1.0f);
            if (s.is_dora) arr.fill(idx + 3, 1.0f);
        }
        idx += kSelfKawaItemChannels;
    }

    void encode_kawa(const std::optional<KawaItem>& item) {
        if (item.has_value()) {
            if (item->chi_pon.has_value()) {
                const std::size_t a = item->chi_pon->consumed[0].deaka().as_usize();
                const std::size_t b = item->chi_pon->consumed[1].deaka().as_usize();
                arr.assign(idx, std::min(a, b), 1.0f);
                arr.assign(idx + 1, std::max(a, b), 1.0f);
            }
            for (Tile kan : item->kan) {
                arr.assign(idx + 2, kan.deaka().as_usize(), 1.0f);
            }
            const Sutehai& s = item->sutehai;
            arr.assign(idx + 3, s.tile.deaka().as_usize(), 1.0f);
            if (s.tile.is_aka()) arr.fill(idx + 4, 1.0f);
            if (s.is_dora) arr.fill(idx + 5, 1.0f);
            if (s.is_tedashi) arr.fill(idx + 6, 1.0f);
            if (s.is_riichi) arr.fill(idx + 7, 1.0f);
        }
        idx += kKawaItemChannels;
    }

    void encode_ev(float value) {
        arr.fill(idx, std::clamp(value, 0.0f, 100'000.0f) / 100'000.0f);
        arr.fill(idx + 1, std::clamp(value, 0.0f, 30'000.0f) / 30'000.0f);
        idx += 2;
    }

    void encode_sp_table(const std::vector<algo::sp::Candidate>& candidates, bool can_discard, float ev_scale) {
        if (candidates.empty() ||
            candidates[0].tenpai_probs.empty() ||
            !(candidates[0].tenpai_probs[0] > 0.0f)) {
            idx += 3 * kMaxNumTurns;
            return;
        }
        if (can_discard) {
            for (const auto& cand : candidates) {
                const std::size_t tid = cand.tile.deaka().as_usize();
                for (std::size_t turn = 0; turn < cand.tenpai_probs.size(); ++turn) {
                    const float tp = cand.tenpai_probs[turn];
                    if (!(tp > 0.0f)) break;
                    const float wp = cand.win_probs[turn];
                    const float ev = cand.exp_values[turn];
                    std::size_t r = idx + turn;
                    arr.assign(r, tid, tp);
                    r += kMaxNumTurns;
                    arr.assign(r, tid, wp);
                    r += kMaxNumTurns;
                    arr.assign(r, tid, std::min(ev * ev_scale, 1.0f));
                }
            }
        } else {
            const auto& first = candidates[0];
            for (std::size_t turn = 0; turn < first.tenpai_probs.size(); ++turn) {
                const float tp = first.tenpai_probs[turn];
                if (!(tp > 0.0f)) break;
                const float wp = first.win_probs[turn];
                const float ev = first.exp_values[turn];
                std::size_t r = idx + turn;
                arr.fill(r, tp);
                r += kMaxNumTurns;
                arr.fill(r, wp);
                r += kMaxNumTurns;
                arr.fill(r, std::min(ev * ev_scale, 1.0f));
            }
        }
        idx += 3 * kMaxNumTurns;
    }

    std::pair<std::vector<float>, std::array<std::uint8_t, Ruleset::action_space>> run() {
        const auto& cans = state.last_cans_;

        for (std::size_t tid = 0; tid < 34; ++tid) {
            if (state.tehai_[tid] > 0) {
                arr.assign_rows(idx, tid, state.tehai_[tid], 1.0f);
            }
        }
        idx += 4;

        for (std::size_t i = 0; i < 3; ++i) {
            if (state.akas_in_hand_[i]) arr.fill(idx + i, 1.0f);
        }
        idx += 3;

        for (std::int32_t score : state.scores_) {
            const float v = static_cast<float>(std::clamp<std::int32_t>(score, 0, 100'000)) / 100'000.0f;
            arr.fill(idx, v);
            idx += 1;

            if (version == 2 || version == 3) {
                const std::size_t n = static_cast<std::size_t>(static_cast<std::int64_t>(score)) / 100;
                encode_int(n, 500, false, false, 10);
            } else if (version == 4 || version == 5) {
                const float v30 = static_cast<float>(std::clamp<std::int32_t>(score, 0, 30'000)) / 30'000.0f;
                arr.fill(idx, v30);
                idx += 1;
            }
        }

        arr.fill(idx + state.rank_, 1.0f);
        idx += 4;

        if (version == 1) {
            arr.fill_rows(idx, state.kyoku_, 1.0f);
        } else {
            arr.fill(idx + state.kyoku_, 1.0f);
        }
        idx += 4;

        const std::size_t cap = (version == 2 || version == 3) ? 6 : 10;
        encode_int(state.honba_, cap, false, (version == 4 || version == 5), 3);
        encode_int(state.kyotaku_, cap, false, (version == 4 || version == 5), 3);

        arr.assign(idx, state.bakaze_.as_usize(), 1.0f);
        arr.assign(idx + 1, state.jikaze_.as_usize(), 1.0f);
        idx += 2;

        if (version >= 2) {
            const std::size_t bakaze_diff = state.bakaze_.as_u8() - tiles::kE;
            const std::size_t grand_kyoku = std::min<std::size_t>(bakaze_diff, 1) * 4 + state.kyoku_;
            encode_int(grand_kyoku, 7, false, true, 0);
        }

        encode_tile_set(state.dora_indicators_);

        {
            const auto& sk = state.kawa_[0];
            const std::size_t first6 = std::min<std::size_t>(sk.size(), 6);
            for (std::size_t i = 0; i < first6; ++i) encode_self_kawa(sk[i]);
            idx += (6 - first6) * kSelfKawaItemChannels;

            const std::size_t last18 = std::min<std::size_t>(sk.size(), 18);
            for (std::size_t i = 0; i < last18; ++i) encode_self_kawa(sk[sk.size() - 1 - i]);
            idx += (18 - last18) * kSelfKawaItemChannels;
        }

        std::size_t max_kawa_len = 0;
        for (const auto& pk : state.kawa_) {
            max_kawa_len = std::max(max_kawa_len, pk.size());
        }

        if (version >= 3) {
            const auto& sk = state.kawa_[0];
            for (std::size_t turn = 0; turn < sk.size(); ++turn) {
                if (sk[turn].has_value()) {
                    const std::size_t tid = sk[turn]->sutehai.tile.deaka().as_usize();
                    const float v = std::exp(-0.2f * static_cast<float>(max_kawa_len - 1 - turn));
                    arr.assign(idx, tid, v);
                }
            }
            idx += 1;
        }

        for (std::size_t p = 1; p < Ruleset::num_players; ++p) {
            const auto& pk = state.kawa_[p];
            const std::size_t first6 = std::min<std::size_t>(pk.size(), 6);
            for (std::size_t i = 0; i < first6; ++i) encode_kawa(pk[i]);
            idx += (6 - first6) * kKawaItemChannels;

            const std::size_t last18 = std::min<std::size_t>(pk.size(), 18);
            for (std::size_t i = 0; i < last18; ++i) encode_kawa(pk[pk.size() - 1 - i]);
            idx += (18 - last18) * kKawaItemChannels;

            if (version == 2) {
                std::size_t turn = 0;
                for (const auto& opt_item : pk) {
                    if (!opt_item.has_value()) continue;
                    const std::size_t row = std::min<std::size_t>(turn / 6, 2);
                    const std::size_t tid = opt_item->sutehai.tile.deaka().as_usize();
                    arr.assign(idx + row, tid, 1.0f);
                    if (opt_item->sutehai.is_tedashi) {
                        arr.assign(idx + 3 + row, tid, 1.0f);
                    }
                    ++turn;
                }
                idx += 6;
            } else if (version >= 3) {
                for (std::size_t turn = 0; turn < pk.size(); ++turn) {
                    if (!pk[turn].has_value()) continue;
                    const Sutehai& s = pk[turn]->sutehai;
                    const std::size_t tid = s.tile.deaka().as_usize();
                    const float v = std::exp(-0.2f * static_cast<float>(max_kawa_len - 1 - turn));
                    arr.assign(idx, tid, v);
                    if (s.is_tedashi) arr.assign(idx + 1, tid, v);
                    if (s.is_riichi) arr.assign(idx + 2, tid, v);
                }
                idx += 3;
            }
        }

        arr.fill(idx, static_cast<float>(state.tiles_left_) / Ruleset::tiles_left_denom);
        idx += 1;

        for (std::uint8_t count : state.doras_owned_) {
            encode_int(count, 12, false, true, 3);
        }

        const std::size_t doras_unseen =
            state.dora_indicators_.size() * 4 + 3 - state.doras_seen_;
        encode_int(doras_unseen, 5 * 4 + 3, false, true, 4);

        for (const auto& ko : state.kawa_overview_) {
            encode_tile_set(ko);
        }

        for (const auto& pf : state.fuuro_overview_) {
            for (const auto& f : pf) {
                for (Tile tile : f) {
                    const std::size_t tid = tile.deaka().as_usize();
                    for (std::size_t i = 0; i < 4; ++i) {
                        if (arr.get(idx + i, tid) == 0.0f) {
                            arr.assign(idx + i, tid, 1.0f);
                            break;
                        }
                    }
                    if (tile.is_aka()) {
                        arr.fill(idx + 4, 1.0f);
                    }
                }
                idx += 5;
            }
            idx += (4 - pf.size()) * 5;
        }

        for (const auto& pa : state.ankan_overview_) {
            for (Tile tile : pa) {
                arr.assign(idx, tile.as_usize(), 1.0f);
            }
            idx += 1;
        }

        if (version >= 2) {
            for (std::size_t tid = 0; tid < 34; ++tid) {
                arr.assign(idx, tid, static_cast<float>(state.tiles_seen_[tid]) / 4.0f);
            }
            idx += 1;

            for (std::size_t p = 1; p < Ruleset::num_players; ++p) {
                if (state.last_tedashis_[p].has_value()) {
                    const Sutehai& s = *state.last_tedashis_[p];
                    arr.assign(idx, s.tile.deaka().as_usize(), 1.0f);
                    if (s.tile.is_aka()) arr.fill(idx + 1, 1.0f);
                    if (s.is_dora) arr.fill(idx + 2, 1.0f);
                }
                idx += 3;
            }
            for (std::size_t p = 1; p < Ruleset::num_players; ++p) {
                if (state.riichi_sutehais_[p].has_value()) {
                    const Sutehai& s = *state.riichi_sutehais_[p];
                    arr.assign(idx, s.tile.deaka().as_usize(), 1.0f);
                    if (s.tile.is_aka()) arr.fill(idx + 1, 1.0f);
                    if (s.is_dora) arr.fill(idx + 2, 1.0f);
                }
                idx += 3;
            }
        }

        for (std::size_t p = 1; p < Ruleset::num_players; ++p) {
            if (state.riichi_declared_[p]) arr.fill(idx + (p - 1), 1.0f);
        }
        idx += 3;

        for (std::size_t p = 1; p < Ruleset::num_players; ++p) {
            if (state.riichi_accepted_[p]) arr.fill(idx + (p - 1), 1.0f);
        }
        idx += 3;

        for (std::size_t t = 0; t < 34; ++t) {
            if (state.waits_[t]) arr.assign(idx, t, 1.0f);
        }
        idx += 1;

        if (state.at_furiten_) arr.fill(idx, 1.0f);
        idx += 1;

        encode_int(static_cast<std::size_t>(state.shanten_), 6, true, false, 0);

        if (state.riichi_accepted_[0]) arr.fill(idx, 1.0f);
        idx += 1;

        if (at_kan_select) arr.fill(idx, 1.0f);
        idx += 1;

        if (cans.can_pass()) {
            const Tile tile = *state.last_kawa_tile_;
            const std::size_t tid = tile.deaka().as_usize();
            arr.assign(idx, tid, 1.0f);
            if (tile.is_aka()) arr.fill(idx + 1, 1.0f);
            if (state.dora_factor_[tid] > 0) arr.fill(idx + 2, 1.0f);

            if (!at_kan_select) {
                mask[Ruleset::kActionPass] = 1;
            } else if (cans.can_daiminkan) {
                mask[tid] = 1;
            }
        }
        idx += 3;

        if (cans.can_discard) {
            const auto disc = state.discard_candidates_aka();
            for (std::size_t t = 0; t < 37; ++t) {
                if (!disc[t]) continue;
                std::size_t deaka_t = t;
                if (t == tiles::k5mr) deaka_t = tiles::k5m;
                else if (t == tiles::k5pr) deaka_t = tiles::k5p;
                else if (t == tiles::k5sr) deaka_t = tiles::k5s;
                arr.assign(idx, deaka_t, 1.0f);
                if (!at_kan_select) {
                    mask[t] = 1;
                }
            }
            for (std::size_t t = 0; t < 34; ++t) {
                if (state.keep_shanten_discards_[t]) arr.assign(idx + 1, t, 1.0f);
                if (state.next_shanten_discards_[t]) arr.assign(idx + 2, t, 1.0f);
            }
            if (state.shanten_ <= 1) {
                const auto uncond = state.discard_candidates_with_unconditional_tenpai();
                for (std::size_t t = 0; t < 34; ++t) {
                    if (uncond[t]) arr.assign(idx + 3, t, 1.0f);
                }
            }
            if (state.riichi_declared_[0]) {
                arr.fill(idx + 4, 1.0f);
            }
        }
        idx += 5;

        if (cans.can_riichi) {
            arr.fill(idx, 1.0f);
            if (!at_kan_select) mask[Ruleset::kActionRiichi] = 1;
        }
        idx += 1;

        if constexpr (Ruleset::is_sanma) {
            if (cans.can_nukidora) {
                arr.fill(idx, 1.0f);
                if (!at_kan_select) mask[Ruleset::kActionNukidora] = 1;
            }
            idx += 3;
        } else {
            if (cans.can_chi_low) {
                arr.fill(idx, 1.0f);
                if (!at_kan_select) mask[Ruleset::kActionChiLow] = 1;
            }
            if (cans.can_chi_mid) {
                arr.fill(idx + 1, 1.0f);
                if (!at_kan_select) mask[Ruleset::kActionChiMid] = 1;
            }
            if (cans.can_chi_high) {
                arr.fill(idx + 2, 1.0f);
                if (!at_kan_select) mask[Ruleset::kActionChiHigh] = 1;
            }
            idx += 3;
        }

        if (cans.can_pon) {
            arr.fill(idx, 1.0f);
            if (!at_kan_select) mask[Ruleset::kActionPon] = 1;
        }
        idx += 1;

        if (cans.can_daiminkan) {
            arr.fill(idx, 1.0f);
            if (!at_kan_select) mask[Ruleset::kActionKan] = 1;
        }
        idx += 1;

        if (cans.can_ankan) {
            for (Tile tile : state.ankan_candidates_) {
                arr.assign(idx, tile.as_usize(), 1.0f);
                if (at_kan_select) mask[tile.as_usize()] = 1;
            }
            if (!at_kan_select) mask[Ruleset::kActionKan] = 1;
        }
        idx += 1;

        if (cans.can_kakan) {
            for (Tile tile : state.kakan_candidates_) {
                arr.assign(idx, tile.as_usize(), 1.0f);
                if (at_kan_select) mask[tile.as_usize()] = 1;
            }
            if (!at_kan_select) mask[Ruleset::kActionKan] = 1;
        }
        idx += 1;

        if (cans.can_agari()) {
            arr.fill(idx, 1.0f);
            if (!at_kan_select) mask[Ruleset::kActionAgari] = 1;
        }
        idx += 1;

        if (cans.can_ryukyoku) {
            arr.fill(idx, 1.0f);
            if (!at_kan_select) mask[Ruleset::kActionRyukyoku] = 1;
        }
        idx += 1;

        if (version >= 4) {
            if (auto tables = state.single_player_tables()) {
                auto& max_ev_table = tables->max_ev_table;
                const float max_ev = (!max_ev_table.empty() && !max_ev_table[0].exp_values.empty())
                    ? max_ev_table[0].exp_values[0]
                    : 0.0f;
                encode_ev(max_ev);

                if (cans.can_discard) {
                    if constexpr (Ruleset::is_sanma) {
                        if (!max_ev_table.empty()) {
                            for (const auto& cand : max_ev_table) {
                                const std::size_t dtid = cand.tile.deaka().as_usize();
                                for (const auto& r : cand.required_tiles) {
                                    const std::size_t rtid = r.tile.deaka().as_usize();
                                    arr.assign(idx + (cand.shanten_down ? 34 : 0) + dtid, rtid, 1.0f);
                                }
                            }
                            const auto best_it = std::max_element(
                                max_ev_table.begin(),
                                max_ev_table.end(),
                                [](const algo::sp::Candidate& l, const algo::sp::Candidate& r) {
                                    return l.cmp(r, algo::sp::CandidateColumn::NotShantenDown) < 0;
                                });
                            // Preserve mortal-sanma's exact row offset (`idx`, before `idx += 2 * 34 + 2`).
                            arr.assign(idx, best_it->tile.deaka().as_usize(), 1.0f);
                        }
                        idx += 2 * 34 + 2;
                    } else {
                        for (const auto& cand : max_ev_table) {
                            const std::size_t dtid = cand.tile.deaka().as_usize();
                            for (const auto& r : cand.required_tiles) {
                                const std::size_t rtid = r.tile.deaka().as_usize();
                                arr.assign(idx + (cand.shanten_down ? 34 : 0) + dtid, rtid, 1.0f);
                            }
                        }
                        idx += 2 * 34;

                        if (!max_ev_table.empty()) {
                            const auto best_it = std::max_element(
                                max_ev_table.begin(),
                                max_ev_table.end(),
                                [](const algo::sp::Candidate& l, const algo::sp::Candidate& r) {
                                    return l.cmp(r, algo::sp::CandidateColumn::NotShantenDown) < 0;
                                });
                            arr.assign(idx, best_it->tile.deaka().as_usize(), 1.0f);
                        }
                        idx += 2;
                    }
                } else {
                    idx += 2 * 34 + 1;
                    if (!max_ev_table.empty()) {
                        for (const auto& r : max_ev_table[0].required_tiles) {
                            arr.assign(idx, r.tile.deaka().as_usize(), 1.0f);
                        }
                    }
                    idx += 1;
                }

                const float ev_scale = (max_ev < 1.0f) ? 0.0f : (1.0f / max_ev);
                encode_sp_table(max_ev_table, cans.can_discard, ev_scale);
            } else {
                float min_tsumo_agari = 0.0f;
                try {
                    const auto p = state.agari_points(cans.can_ron_agari, {});
                    min_tsumo_agari = static_cast<float>(p.template tsumo_total<Ruleset>(state.is_oya()));
                } catch (...) {
                    min_tsumo_agari = 0.0f;
                }
                encode_ev(min_tsumo_agari);
                idx += 2 * 34 + 2 + 3 * kMaxNumTurns;
            }
        }

        if (idx != arr.rows()) {
            throw std::logic_error(
                "ObsEncoder row count mismatch: encoded " + std::to_string(idx) +
                ", expected " + std::to_string(arr.rows()));
        }
        return {arr.take(), mask};
    }
};

template <typename Ruleset>
std::pair<std::vector<float>, std::array<std::uint8_t, Ruleset::action_space>>
ObsEncoder<Ruleset>::encode(const PlayerState<Ruleset>& state, std::uint32_t version, bool at_kan_select) {
    if (version < 1 || version > Ruleset::max_version) {
        throw std::invalid_argument("unsupported obs version: " + std::to_string(version));
    }
    return Context(state, version, at_kan_select).run();
}

template class ObsEncoder<FourPlayer>;
template class ObsEncoder<ThreePlayer>;

}  // namespace libriichi::state
