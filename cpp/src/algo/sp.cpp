#include "libriichi/algo/sp.hpp"
#include "libriichi/algo/agari.hpp"
#include "libriichi/algo/point.hpp"
#include "libriichi/algo/shanten.hpp"

#include <algorithm>
#include <array>
#include <cfloat>
#include <cstdint>
#include <cstdio>
#include <cstring>
#include <memory>
#include <optional>
#include <stdexcept>
#include <unordered_map>

namespace libriichi::algo::sp {

namespace {

constexpr std::int8_t kShantenThres = 3;
constexpr std::size_t kMaxTilesLeft = 34 * 4 - 1 - 13;  // 122

constexpr float kUradoraProbTable[5][13] = {
    {0.639485f, 0.327801f, 0.0327134f, 0.f, 0.f, 0.f, 0.f, 0.f, 0.f, 0.f, 0.f, 0.f, 0.f},
    {0.406736f, 0.42281f, 0.147966f, 0.021674f, 0.0008142f, 0.f, 0.f, 0.f, 0.f, 0.f, 0.f, 0.f, 0.f},
    {0.257516f, 0.406819f, 0.246851f, 0.0757724f, 0.0122266f, 0.0008004f, 1.43e-5f, 0.f, 0.f, 0.f, 0.f, 0.f, 0.f},
    {0.162199f, 0.346513f, 0.301539f, 0.142396f, 0.0401276f, 0.0066491f, 0.0005575f, 1.85e-5f, 0.f, 0.f, 0.f, 0.f, 0.f},
    {0.101768f, 0.275319f, 0.313742f, 0.20189f, 0.081774f, 0.0215394f, 0.0035918f, 0.0003607f, 1.52e-5f, 3e-7f, 0.f, 0.f, 0.f},
};

int total_cmp_f32(float a, float b) noexcept {
    if (a < b) return -1;
    if (a > b) return 1;
    return 0;
}

struct DiscardTile {
    Tile tile;
    std::int8_t shanten_diff = 0;
};

struct DrawTile {
    Tile tile;
    std::uint8_t count = 0;
    std::int8_t shanten_diff = 0;
};

struct State {
    std::array<std::uint8_t, 34> tehai{};
    std::array<bool, 3> akas_in_hand{};
    std::array<std::uint8_t, 34> tiles_in_wall{};
    std::array<bool, 3> akas_in_wall{};
    std::uint8_t n_extra_tsumo = 0;

    static State from_init(const InitState& init) noexcept {
        State s;
        s.tehai = init.tehai;
        s.akas_in_hand = init.akas_in_hand;
        for (std::size_t i = 0; i < 34; ++i) {
            s.tiles_in_wall[i] = static_cast<std::uint8_t>(4 - init.tiles_seen[i]);
        }
        for (std::size_t i = 0; i < 3; ++i) {
            s.akas_in_wall[i] = !init.akas_seen[i];
        }
        return s;
    }

    bool operator==(const State& other) const noexcept {
        return tehai == other.tehai &&
               akas_in_hand == other.akas_in_hand &&
               tiles_in_wall == other.tiles_in_wall &&
               akas_in_wall == other.akas_in_wall &&
               n_extra_tsumo == other.n_extra_tsumo;
    }

    void discard(Tile tile) noexcept {
        tehai[tile.deaka().as_usize()] -= 1;
        switch (tile.as_u8()) {
            case tiles::k5mr: akas_in_hand[0] = false; break;
            case tiles::k5pr: akas_in_hand[1] = false; break;
            case tiles::k5sr: akas_in_hand[2] = false; break;
            default: break;
        }
    }

    void undo_discard(Tile tile) noexcept {
        tehai[tile.deaka().as_usize()] += 1;
        switch (tile.as_u8()) {
            case tiles::k5mr: akas_in_hand[0] = true; break;
            case tiles::k5pr: akas_in_hand[1] = true; break;
            case tiles::k5sr: akas_in_hand[2] = true; break;
            default: break;
        }
    }

    void deal(Tile tile) noexcept {
        tiles_in_wall[tile.deaka().as_usize()] -= 1;
        switch (tile.as_u8()) {
            case tiles::k5mr: akas_in_wall[0] = false; break;
            case tiles::k5pr: akas_in_wall[1] = false; break;
            case tiles::k5sr: akas_in_wall[2] = false; break;
            default: break;
        }
        undo_discard(tile);
    }

    void undo_deal(Tile tile) noexcept {
        discard(tile);
        tiles_in_wall[tile.deaka().as_usize()] += 1;
        switch (tile.as_u8()) {
            case tiles::k5mr: akas_in_wall[0] = true; break;
            case tiles::k5pr: akas_in_wall[1] = true; break;
            case tiles::k5sr: akas_in_wall[2] = true; break;
            default: break;
        }
    }

    SmallVec<DiscardTile, 14> get_discard_tiles(std::int8_t cur_shanten, std::uint8_t tehai_len_div3) const {
        SmallVec<DiscardTile, 14> discard_tiles;
        auto tmp = tehai;
        for (std::size_t tid = 0; tid < 34; ++tid) {
            if (tmp[tid] == 0) continue;
            tmp[tid] -= 1;
            const std::int8_t shanten_after = shanten::calc_all(tmp, tehai_len_div3);
            tmp[tid] += 1;
            const std::int8_t shanten_diff = static_cast<std::int8_t>(shanten_after - cur_shanten);

            Tile tile(static_cast<std::uint8_t>(tid));
            if (tid == tiles::k5m && akas_in_hand[0] && tmp[tid] == 1) tile = Tile(tiles::k5mr);
            else if (tid == tiles::k5p && akas_in_hand[1] && tmp[tid] == 1) tile = Tile(tiles::k5pr);
            else if (tid == tiles::k5s && akas_in_hand[2] && tmp[tid] == 1) tile = Tile(tiles::k5sr);

            discard_tiles.push_back(DiscardTile{tile, shanten_diff});
        }
        return discard_tiles;
    }

    SmallVec<DrawTile, 37> get_draw_tiles(std::int8_t cur_shanten, std::uint8_t tehai_len_div3) const {
        SmallVec<DrawTile, 37> draw_tiles;
        auto tmp = tehai;
        for (std::size_t tid = 0; tid < 34; ++tid) {
            const std::uint8_t count = tiles_in_wall[tid];
            if (count == 0) continue;
            tmp[tid] += 1;
            const std::int8_t shanten_after = shanten::calc_all(tmp, tehai_len_div3);
            tmp[tid] -= 1;
            const std::int8_t shanten_diff = static_cast<std::int8_t>(shanten_after - cur_shanten);

            const Tile tile(static_cast<std::uint8_t>(tid));
            const bool has_aka_in_wall =
                (tid == tiles::k5m && akas_in_wall[0]) ||
                (tid == tiles::k5p && akas_in_wall[1]) ||
                (tid == tiles::k5s && akas_in_wall[2]);
            if (has_aka_in_wall) {
                if (count >= 2) {
                    draw_tiles.push_back(DrawTile{tile, static_cast<std::uint8_t>(count - 1), shanten_diff});
                }
                draw_tiles.push_back(DrawTile{tile.akaize(), 1, shanten_diff});
            } else {
                draw_tiles.push_back(DrawTile{tile, count, shanten_diff});
            }
        }
        return draw_tiles;
    }

    SmallVec<RequiredTile, 34> get_required_tiles(std::uint8_t tehai_len_div3) const {
        auto tmp = tehai;
        const std::int8_t cur_shanten = shanten::calc_all(tmp, tehai_len_div3);
        SmallVec<RequiredTile, 34> required_tiles;
        for (std::size_t tid = 0; tid < 34; ++tid) {
            const std::uint8_t count = tiles_in_wall[tid];
            if (count == 0) continue;
            tmp[tid] += 1;
            const std::int8_t shanten_after = shanten::calc_all(tmp, tehai_len_div3);
            tmp[tid] -= 1;
            if (shanten_after < cur_shanten) {
                required_tiles.push_back(RequiredTile{Tile(static_cast<std::uint8_t>(tid)), count});
            }
        }
        return required_tiles;
    }

    std::uint8_t sum_left_tiles() const noexcept {
        std::uint8_t sum = 0;
        for (std::uint8_t v : tiles_in_wall) sum = static_cast<std::uint8_t>(sum + v);
        return sum;
    }
};

struct StateHash {
    std::size_t operator()(const State& s) const noexcept {
        // FNV-1a over the fixed-size POD bytes of State fields
        std::uint64_t h = 14695981039346656037ull;
        auto mix = [&](const void* p, std::size_t n) {
            const auto* bytes = static_cast<const std::uint8_t*>(p);
            for (std::size_t i = 0; i < n; ++i) {
                h ^= bytes[i];
                h *= 1099511628211ull;
            }
        };
        mix(s.tehai.data(), s.tehai.size());
        mix(s.akas_in_hand.data(), s.akas_in_hand.size());
        mix(s.tiles_in_wall.data(), s.tiles_in_wall.size());
        mix(s.akas_in_wall.data(), s.akas_in_wall.size());
        mix(&s.n_extra_tsumo, 1);
        return static_cast<std::size_t>(h);
    }
};

Candidate make_candidate(
    Tile tile,
    const float* tenpai_probs,
    const float* win_probs,
    const float* exp_values,
    std::size_t len,
    const SmallVec<RequiredTile, 34>& required_tiles,
    bool shanten_down) {
    Candidate c;
    c.tile = tile;
    c.required_tiles = required_tiles;
    std::uint8_t total = 0;
    for (const auto& r : required_tiles) {
        total = static_cast<std::uint8_t>(total + r.count);
    }
    c.num_required_tiles = total;
    c.shanten_down = shanten_down;
    for (std::size_t i = 0; i < len; ++i) {
        c.tenpai_probs.push_back(std::clamp(tenpai_probs[i], 0.0f, 1.0f));
        c.win_probs.push_back(std::clamp(win_probs[i], 0.0f, 1.0f));
        c.exp_values.push_back(std::max(exp_values[i], 0.0f));
    }
    return c;
}

template <std::size_t MaxTsumo>
struct Values {
    std::array<float, MaxTsumo> tenpai_probs{};
    std::array<float, MaxTsumo> win_probs{};
    std::array<float, MaxTsumo> exp_values{};
};

template <std::size_t MaxTsumo>
using StateCache = std::array<
    std::unordered_map<State, std::shared_ptr<const Values<MaxTsumo>>, StateHash>,
    static_cast<std::size_t>(kShantenThres) + 1>;

template <std::size_t MaxTsumo>
std::array<std::array<float, MaxTsumo>, 4> build_tsumo_prob_table(std::size_t n_left_tiles) {
    std::array<std::array<float, MaxTsumo>, 4> table{};
    for (std::size_t i = 0; i < 4; ++i) {
        for (std::size_t j = 0; j < MaxTsumo; ++j) {
            table[i][j] = static_cast<float>(i + 1) / static_cast<float>(n_left_tiles - j);
        }
    }
    return table;
}

template <std::size_t MaxTsumo>
std::array<std::array<float, MaxTsumo>, kMaxTilesLeft + 1> build_not_tsumo_prob_table(std::size_t n_left_tiles) {
    std::array<std::array<float, MaxTsumo>, kMaxTilesLeft + 1> table{};
    for (std::size_t i = 0; i <= n_left_tiles; ++i) {
        table[i][0] = 1.0f;
        const std::size_t limit = std::min(MaxTsumo - 1, n_left_tiles - i);
        for (std::size_t j = 0; j < limit; ++j) {
            table[i][j + 1] = table[i][j] *
                              static_cast<float>(n_left_tiles - i - j) /
                              static_cast<float>(n_left_tiles - j);
        }
    }
    return table;
}

template <typename Ruleset, std::size_t MaxTsumo>
class SPCalculatorState {
public:
    SPCalculatorState(
        const SPCalculator<Ruleset>& sup,
        const State& init_state,
        const std::array<std::array<float, MaxTsumo>, 4>& tsumo_prob_table,
        const std::array<std::array<float, MaxTsumo>, kMaxTilesLeft + 1>& not_tsumo_prob_table)
        : sup_(sup),
          state_(init_state),
          tsumo_prob_table_(tsumo_prob_table),
          not_tsumo_prob_table_(not_tsumo_prob_table) {}

    std::vector<Candidate> calc(bool can_discard, std::int8_t cur_shanten) {
        if (cur_shanten <= kShantenThres) {
            auto candidates = can_discard
                ? analyze_discard(cur_shanten)
                : analyze_draw(cur_shanten);
            if (sup_.sort_result && !candidates.empty()) {
                const auto by = sup_.maximize_win_prob ? CandidateColumn::WinProb : CandidateColumn::EV;
                std::sort(candidates.begin(), candidates.end(), [by](const Candidate& l, const Candidate& r) {
                    return r.cmp(l, by) < 0;
                });
            }
            return candidates;
        }
        auto candidates = can_discard
            ? analyze_discard_simple(cur_shanten)
            : analyze_draw_simple();
        if (sup_.sort_result && !candidates.empty()) {
            std::sort(candidates.begin(), candidates.end(), [](const Candidate& l, const Candidate& r) {
                return r.cmp(l, CandidateColumn::NotShantenDown) < 0;
            });
        }
        return candidates;
    }

private:
    std::vector<Candidate> analyze_discard(std::int8_t shanten) {
        const auto discard_tiles = state_.get_discard_tiles(shanten, sup_.tehai_len_div3);
        std::vector<Candidate> candidates;
        candidates.reserve(discard_tiles.size());

        for (const auto& [tile, shanten_diff] : discard_tiles) {
            if (shanten_diff == 0) {
                state_.discard(tile);
                const auto required_tiles = state_.get_required_tiles(sup_.tehai_len_div3);
                const auto values = draw(shanten);
                state_.undo_discard(tile);

                auto tenpai_probs = values->tenpai_probs;
                if (shanten == 0) {
                    tenpai_probs.fill(1.0f);
                }
                candidates.push_back(make_candidate(
                    tile,
                    tenpai_probs.data(),
                    values->win_probs.data(),
                    values->exp_values.data(),
                    MaxTsumo,
                    required_tiles,
                    false));
            } else if (sup_.calc_shanten_down && shanten_diff == 1 && shanten < kShantenThres) {
                state_.discard(tile);
                const auto required_tiles = state_.get_required_tiles(sup_.tehai_len_div3);
                state_.n_extra_tsumo += 1;
                const auto values = draw(static_cast<std::int8_t>(shanten + 1));
                state_.n_extra_tsumo -= 1;
                state_.undo_discard(tile);

                candidates.push_back(make_candidate(
                    tile,
                    values->tenpai_probs.data(),
                    values->win_probs.data(),
                    values->exp_values.data(),
                    MaxTsumo,
                    required_tiles,
                    true));
            }
        }
        return candidates;
    }

    std::vector<Candidate> analyze_draw(std::int8_t shanten) {
        const auto required_tiles = state_.get_required_tiles(sup_.tehai_len_div3);
        const auto values = draw(shanten);
        auto tenpai_probs = values->tenpai_probs;
        if (shanten == 0) {
            tenpai_probs.fill(1.0f);
        }
        std::vector<Candidate> out;
        out.push_back(make_candidate(
            Tile(tiles::kUnknown),
            tenpai_probs.data(),
            values->win_probs.data(),
            values->exp_values.data(),
            MaxTsumo,
            required_tiles,
            false));
        return out;
    }

    std::vector<Candidate> analyze_discard_simple(std::int8_t shanten) {
        const auto discard_tiles = state_.get_discard_tiles(shanten, sup_.tehai_len_div3);
        std::vector<Candidate> out;
        out.reserve(discard_tiles.size());
        for (const auto& [tile, shanten_diff] : discard_tiles) {
            state_.discard(tile);
            const auto required_tiles = state_.get_required_tiles(sup_.tehai_len_div3);
            state_.undo_discard(tile);
            out.push_back(make_candidate(
                tile, nullptr, nullptr, nullptr, 0, required_tiles, shanten_diff == 1));
        }
        return out;
    }

    std::vector<Candidate> analyze_draw_simple() {
        const auto required_tiles = state_.get_required_tiles(sup_.tehai_len_div3);
        std::vector<Candidate> out;
        out.push_back(make_candidate(
            Tile(tiles::kUnknown), nullptr, nullptr, nullptr, 0, required_tiles, false));
        return out;
    }

    std::shared_ptr<const Values<MaxTsumo>> draw(std::int8_t shanten) {
        if (sup_.calc_tegawari && state_.n_extra_tsumo == 0) {
            return draw_with_tegawari(shanten);
        }
        return draw_without_tegawari(shanten);
    }

    std::shared_ptr<const Values<MaxTsumo>> draw_with_tegawari(std::int8_t shanten) {
        auto& cache = draw_cache_[static_cast<std::size_t>(shanten)];
        if (auto it = cache.find(state_); it != cache.end()) {
            return it->second;
        }
        auto values = std::make_shared<Values<MaxTsumo>>();
        const auto draw_tiles = state_.get_draw_tiles(shanten, sup_.tehai_len_div3);
        const std::uint8_t sum_left_tiles = state_.sum_left_tiles();

        for (const auto& [tile, count, shanten_diff] : draw_tiles) {
            if (shanten_diff != -1) continue;

            state_.deal(tile);
            std::optional<std::array<float, 4>> scores;
            std::shared_ptr<const Values<MaxTsumo>> next_values;
            if (shanten > 0) {
                next_values = discard(static_cast<std::int8_t>(shanten - 1));
            } else {
                scores = get_score(tile);
                if (!scores.has_value()) {
                    state_.undo_deal(tile);
                    continue;
                }
            }
            state_.undo_deal(tile);

            const float tump_prob = static_cast<float>(count) / static_cast<float>(sum_left_tiles);
            for (std::size_t i = 0; i < MaxTsumo; ++i) {
                if (scores.has_value()) {
                    const bool assume_riichi = sup_.is_menzen && sup_.prefer_riichi;
                    const bool win_double_riichi = assume_riichi && sup_.calc_double_riichi && i == 0;
                    const bool win_ippatsu = assume_riichi;
                    const bool win_haitei = sup_.calc_haitei && i == MaxTsumo - 1;
                    const std::size_t han_plus =
                        (win_double_riichi ? 1u : 0u) +
                        (win_ippatsu ? 1u : 0u) +
                        (win_haitei ? 1u : 0u);
                    values->win_probs[i] += tump_prob;
                    values->exp_values[i] += tump_prob * (*scores)[han_plus];
                } else {
                    if (shanten == 1) {
                        values->tenpai_probs[i] += tump_prob;
                    }
                    if (i < MaxTsumo - 1) {
                        if (shanten > 1) {
                            values->tenpai_probs[i] += tump_prob * next_values->tenpai_probs[i + 1];
                        }
                        values->win_probs[i] += tump_prob * next_values->win_probs[i + 1];
                        values->exp_values[i] += tump_prob * next_values->exp_values[i + 1];
                    }
                }
            }
        }

        for (const auto& [tile, count, shanten_diff] : draw_tiles) {
            if (shanten_diff != 0) continue;
            state_.deal(tile);
            state_.n_extra_tsumo += 1;
            const auto next_values = discard(shanten);
            state_.n_extra_tsumo -= 1;
            state_.undo_deal(tile);

            const float tump_prob = static_cast<float>(count) / static_cast<float>(sum_left_tiles);
            for (std::size_t i = 0; i + 1 < MaxTsumo; ++i) {
                values->tenpai_probs[i] += tump_prob * next_values->tenpai_probs[i + 1];
                values->win_probs[i] += tump_prob * next_values->win_probs[i + 1];
                values->exp_values[i] += tump_prob * next_values->exp_values[i + 1];
            }
        }

        cache.emplace(state_, values);
        return values;
    }

    std::shared_ptr<const Values<MaxTsumo>> draw_without_tegawari(std::int8_t shanten) {
        auto& cache = draw_cache_[static_cast<std::size_t>(shanten)];
        if (auto it = cache.find(state_); it != cache.end()) {
            return it->second;
        }
        auto values = std::make_shared<Values<MaxTsumo>>();
        const auto draw_tiles = state_.get_draw_tiles(shanten, sup_.tehai_len_div3);

        std::size_t sum_required_tiles = 0;
        for (const auto& d : draw_tiles) {
            if (d.shanten_diff == -1) sum_required_tiles += d.count;
        }
        const auto& not_tsumo_probs = not_tsumo_prob_table_[sum_required_tiles];

        for (const auto& [tile, count, shanten_diff] : draw_tiles) {
            if (shanten_diff != -1) continue;

            state_.deal(tile);
            std::optional<std::array<float, 4>> scores;
            std::shared_ptr<const Values<MaxTsumo>> next_values;
            if (shanten > 0) {
                next_values = discard(static_cast<std::int8_t>(shanten - 1));
            } else {
                scores = get_score(tile);
                if (!scores.has_value()) {
                    state_.undo_deal(tile);
                    continue;
                }
            }
            state_.undo_deal(tile);

            const auto& tsumo_probs = tsumo_prob_table_[count - 1];
            for (std::size_t i = 0; i < MaxTsumo; ++i) {
                const float m = not_tsumo_probs[i];
                if (m == 0.0f) break;

                for (std::size_t j = i; j < MaxTsumo; ++j) {
                    const float n = not_tsumo_probs[j];
                    if (n == 0.0f) break;
                    const float prob = tsumo_probs[j] * n / m;

                    if (scores.has_value()) {
                        const bool assume_riichi = sup_.is_menzen && sup_.prefer_riichi;
                        const bool win_double_riichi = assume_riichi && sup_.calc_double_riichi && i == 0;
                        const bool win_ippatsu = assume_riichi && j == i;
                        const bool win_haitei = sup_.calc_haitei && j == MaxTsumo - 1;
                        const std::size_t han_plus =
                            (win_double_riichi ? 1u : 0u) +
                            (win_ippatsu ? 1u : 0u) +
                            (win_haitei ? 1u : 0u);
                        values->win_probs[i] += prob;
                        values->exp_values[i] += prob * (*scores)[han_plus];
                    } else {
                        if (shanten == 1) {
                            values->tenpai_probs[i] += prob;
                        }
                        if (j < MaxTsumo - 1) {
                            if (shanten > 1) {
                                values->tenpai_probs[i] += prob * next_values->tenpai_probs[j + 1];
                            }
                            values->win_probs[i] += prob * next_values->win_probs[j + 1];
                            values->exp_values[i] += prob * next_values->exp_values[j + 1];
                        }
                    }
                }
            }
        }

        cache.emplace(state_, values);
        return values;
    }

    std::shared_ptr<const Values<MaxTsumo>> discard(std::int8_t shanten) {
        auto& cache = discard_cache_[static_cast<std::size_t>(shanten)];
        if (auto it = cache.find(state_); it != cache.end()) {
            return it->second;
        }
        const auto discard_tiles = state_.get_discard_tiles(shanten, sup_.tehai_len_div3);

        auto max_vals = std::make_shared<Values<MaxTsumo>>();
        max_vals->tenpai_probs.fill(-FLT_MAX);
        max_vals->win_probs.fill(-FLT_MAX);
        max_vals->exp_values.fill(-FLT_MAX);

        std::array<Tile, MaxTsumo> max_tiles{};
        std::array<std::int32_t, MaxTsumo> max_values{};
        max_values.fill(INT32_MIN);

        for (const auto& [tile, shanten_diff] : discard_tiles) {
            std::shared_ptr<const Values<MaxTsumo>> vals;
            if (shanten_diff == 0) {
                state_.discard(tile);
                vals = draw(shanten);
                state_.undo_discard(tile);
            } else if (sup_.calc_shanten_down &&
                       state_.n_extra_tsumo == 0 &&
                       shanten_diff == 1 &&
                       shanten < kShantenThres) {
                state_.discard(tile);
                state_.n_extra_tsumo += 1;
                vals = draw(static_cast<std::int8_t>(shanten + 1));
                state_.n_extra_tsumo -= 1;
                state_.undo_discard(tile);
            } else {
                continue;
            }

            for (std::size_t i = 0; i < MaxTsumo; ++i) {
                const float raw_val = sup_.maximize_win_prob
                    ? vals->win_probs[i] * 1e5f
                    : vals->exp_values[i];
                const std::int32_t value = static_cast<std::int32_t>(raw_val);
                const std::int32_t max_value = max_values[i];
                const Tile max_tile = max_tiles[i];

                if (value > max_value ||
                    (value == max_value && tile.cmp_discard_priority(max_tile) > 0)) {
                    max_vals->tenpai_probs[i] = vals->tenpai_probs[i];
                    max_vals->win_probs[i] = vals->win_probs[i];
                    max_vals->exp_values[i] = vals->exp_values[i];
                    max_values[i] = value;
                    max_tiles[i] = tile;
                }
            }
        }

        cache.emplace(state_, max_vals);
        return max_vals;
    }

    std::optional<std::array<float, 4>> get_score(Tile win_tile) const {
        agari::AgariCalculator calc{
            &state_.tehai,
            sup_.is_menzen,
            sup_.chis,
            sup_.pons,
            sup_.minkans,
            sup_.ankans,
            sup_.bakaze,
            sup_.jikaze,
            win_tile.deaka().as_u8(),
            false,
        };
        const bool is_oya = (sup_.jikaze == tiles::kE);
        const std::uint8_t additional_yakus =
            sup_.is_menzen ? (sup_.prefer_riichi ? 2 : 1) : 0;

        std::uint8_t num_doras = sup_.num_doras_in_fuuro;
        for (Tile ind : sup_.dora_indicators) {
            num_doras = static_cast<std::uint8_t>(num_doras + state_.tehai[ind.next().as_usize()]);
        }
        for (bool has_aka : state_.akas_in_hand) {
            if (has_aka) ++num_doras;
        }

        const auto agari_res = calc.agari(additional_yakus, num_doras);
        if (!agari_res.has_value()) {
            return std::nullopt;
        }
        if (agari_res->is_yakuman) {
            const float total = static_cast<float>(agari_res->point(is_oya).template tsumo_total<Ruleset>(is_oya));
            return std::array<float, 4>{total, total, total, total};
        }

        const std::uint8_t fu = agari_res->fu;
        const std::uint8_t han = agari_res->han;
        std::array<float, 4> scores{};

        const bool assume_riichi = sup_.is_menzen && sup_.prefer_riichi;
        if (assume_riichi && sup_.dora_indicators.size() == 1) {
            std::array<std::uint8_t, 5> n_indicators{};
            std::uint8_t sum_indicators = 0;
            for (std::size_t tid = 0; tid < 34; ++tid) {
                const std::uint8_t count = state_.tehai[tid];
                if (count == 0) continue;
                const std::uint8_t ind_count = state_.tiles_in_wall[Tile(static_cast<std::uint8_t>(tid)).prev().as_usize()];
                n_indicators[count] = static_cast<std::uint8_t>(n_indicators[count] + ind_count);
                sum_indicators = static_cast<std::uint8_t>(sum_indicators + ind_count);
            }

            std::array<float, 5> uradora_probs{};
            const std::uint8_t n_left_tiles = state_.sum_left_tiles();
            uradora_probs[0] = static_cast<float>(n_left_tiles - sum_indicators) / static_cast<float>(n_left_tiles);
            for (std::size_t i = 1; i < 5; ++i) {
                uradora_probs[i] = static_cast<float>(n_indicators[i]) / static_cast<float>(n_left_tiles);
            }

            for (std::size_t i = 0; i < 4; ++i) {
                for (std::size_t j = 0; j < 5; ++j) {
                    const float p = uradora_probs[j];
                    if (p == 0.0f) continue;
                    const auto a = agari::Agari::normal(fu, static_cast<std::uint8_t>(han + i + j));
                    scores[i] += static_cast<float>(a.point(is_oya).template tsumo_total<Ruleset>(is_oya)) * p;
                }
            }
        } else if (assume_riichi && sup_.dora_indicators.size() > 1) {
            const auto& row = kUradoraProbTable[sup_.dora_indicators.size() - 1];
            for (std::size_t i = 0; i < 4; ++i) {
                for (std::size_t j = 0; j < 13; ++j) {
                    const float p = row[j];
                    if (p == 0.0f) continue;
                    const auto a = agari::Agari::normal(fu, static_cast<std::uint8_t>(han + i + j));
                    scores[i] += static_cast<float>(a.point(is_oya).template tsumo_total<Ruleset>(is_oya)) * p;
                }
            }
        } else {
            for (std::size_t i = 0; i < 4; ++i) {
                const auto a = agari::Agari::normal(fu, static_cast<std::uint8_t>(han + i));
                scores[i] = static_cast<float>(a.point(is_oya).template tsumo_total<Ruleset>(is_oya));
            }
        }

        return scores;
    }

    const SPCalculator<Ruleset>& sup_;
    State state_;
    const std::array<std::array<float, MaxTsumo>, 4>& tsumo_prob_table_;
    const std::array<std::array<float, MaxTsumo>, kMaxTilesLeft + 1>& not_tsumo_prob_table_;
    StateCache<MaxTsumo> discard_cache_;
    StateCache<MaxTsumo> draw_cache_;
};

template <typename Ruleset, std::size_t MaxTsumo>
std::vector<Candidate> run_sp_specialized(
    const SPCalculator<Ruleset>& sup,
    const State& state,
    std::size_t n_left_tiles,
    bool can_discard,
    std::int8_t cur_shanten) {
    const auto tsumo_prob_table = build_tsumo_prob_table<MaxTsumo>(n_left_tiles);
    const auto not_tsumo_prob_table = build_not_tsumo_prob_table<MaxTsumo>(n_left_tiles);
    SPCalculatorState<Ruleset, MaxTsumo> calc_state(
        sup, state, tsumo_prob_table, not_tsumo_prob_table);
    return calc_state.calc(can_discard, cur_shanten);
}

}  // namespace

int Candidate::cmp(const Candidate& other, CandidateColumn by) const noexcept {
    if (tile == other.tile) return 0;
    switch (by) {
        case CandidateColumn::EV: {
            const int c = total_cmp_f32(exp_values[0], other.exp_values[0]);
            return c != 0 ? c : cmp(other, CandidateColumn::WinProb);
        }
        case CandidateColumn::WinProb: {
            const int c = total_cmp_f32(win_probs[0], other.win_probs[0]);
            return c != 0 ? c : cmp(other, CandidateColumn::TenpaiProb);
        }
        case CandidateColumn::TenpaiProb: {
            const int c = total_cmp_f32(tenpai_probs[0], other.tenpai_probs[0]);
            return c != 0 ? c : cmp(other, CandidateColumn::NotShantenDown);
        }
        case CandidateColumn::NotShantenDown: {
            if (!shanten_down && other.shanten_down) return 1;
            if (shanten_down && !other.shanten_down) return -1;
            return cmp(other, CandidateColumn::NumRequiredTiles);
        }
        case CandidateColumn::NumRequiredTiles: {
            if (num_required_tiles != other.num_required_tiles) {
                return num_required_tiles < other.num_required_tiles ? -1 : 1;
            }
            return cmp(other, CandidateColumn::DiscardPriority);
        }
        case CandidateColumn::DiscardPriority:
            return tile.cmp_discard_priority(other.tile);
    }
    return 0;
}

std::vector<std::string> Candidate::csv_header(bool can_discard) {
    if (can_discard) {
        return {"Tile", "EV", "Win prob", "Tenpai prob", "Shanten down?", "Kinds", "Sum", "Required tiles"};
    }
    return {"EV", "Win prob", "Tenpai prob", "Kinds", "Sum", "Required tiles"};
}

std::vector<std::string> Candidate::csv_row(bool can_discard) const {
    std::string req;
    for (std::size_t i = 0; i < required_tiles.size(); ++i) {
        if (i > 0) req.push_back(',');
        req += required_tiles[i].tile.to_string();
        req.push_back('@');
        req += std::to_string(required_tiles[i].count);
    }
    auto fmt3 = [](float v) {
        char buf[32];
        std::snprintf(buf, sizeof(buf), "%.03f", static_cast<double>(v));
        return std::string(buf);
    };
    const float ev = exp_values.empty() ? 0.0f : exp_values[0];
    const float wp = win_probs.empty() ? 0.0f : win_probs[0] * 100.0f;
    const float tp = tenpai_probs.empty() ? 0.0f : tenpai_probs[0] * 100.0f;

    if (can_discard) {
        return {
            std::string(tile.to_string()),
            fmt3(ev),
            fmt3(wp),
            fmt3(tp),
            shanten_down ? "Yes" : "No",
            std::to_string(required_tiles.size()),
            std::to_string(num_required_tiles),
            req,
        };
    }
    return {
        fmt3(ev),
        fmt3(wp),
        fmt3(tp),
        std::to_string(required_tiles.size()),
        std::to_string(num_required_tiles),
        req,
    };
}

template <typename Ruleset>
std::vector<Candidate> SPCalculator<Ruleset>::calc(
    const InitState& init_state,
    bool can_discard,
    std::uint8_t tsumos_left,
    std::int8_t cur_shanten) const {
    if (cur_shanten < 0) {
        throw std::runtime_error("can't calculate an agari hand");
    }
    if (tsumos_left < 1 || tsumos_left > kMaxTsumosLeft) {
        throw std::runtime_error("tsumos_left must be within [1, 17]");
    }

    const State state = State::from_init(init_state);
    const std::size_t n_left_tiles = state.sum_left_tiles();

    switch (tsumos_left) {
        case 1:  return run_sp_specialized<Ruleset, 1>(*this, state, n_left_tiles, can_discard, cur_shanten);
        case 2:  return run_sp_specialized<Ruleset, 2>(*this, state, n_left_tiles, can_discard, cur_shanten);
        case 3:  return run_sp_specialized<Ruleset, 3>(*this, state, n_left_tiles, can_discard, cur_shanten);
        case 4:  return run_sp_specialized<Ruleset, 4>(*this, state, n_left_tiles, can_discard, cur_shanten);
        case 5:  return run_sp_specialized<Ruleset, 5>(*this, state, n_left_tiles, can_discard, cur_shanten);
        case 6:  return run_sp_specialized<Ruleset, 6>(*this, state, n_left_tiles, can_discard, cur_shanten);
        case 7:  return run_sp_specialized<Ruleset, 7>(*this, state, n_left_tiles, can_discard, cur_shanten);
        case 8:  return run_sp_specialized<Ruleset, 8>(*this, state, n_left_tiles, can_discard, cur_shanten);
        case 9:  return run_sp_specialized<Ruleset, 9>(*this, state, n_left_tiles, can_discard, cur_shanten);
        case 10: return run_sp_specialized<Ruleset, 10>(*this, state, n_left_tiles, can_discard, cur_shanten);
        case 11: return run_sp_specialized<Ruleset, 11>(*this, state, n_left_tiles, can_discard, cur_shanten);
        case 12: return run_sp_specialized<Ruleset, 12>(*this, state, n_left_tiles, can_discard, cur_shanten);
        case 13: return run_sp_specialized<Ruleset, 13>(*this, state, n_left_tiles, can_discard, cur_shanten);
        case 14: return run_sp_specialized<Ruleset, 14>(*this, state, n_left_tiles, can_discard, cur_shanten);
        case 15: return run_sp_specialized<Ruleset, 15>(*this, state, n_left_tiles, can_discard, cur_shanten);
        case 16: return run_sp_specialized<Ruleset, 16>(*this, state, n_left_tiles, can_discard, cur_shanten);
        case 17: return run_sp_specialized<Ruleset, 17>(*this, state, n_left_tiles, can_discard, cur_shanten);
        default: throw std::runtime_error("unreachable tsumos_left");
    }
}

template struct SPCalculator<FourPlayer>;
template struct SPCalculator<ThreePlayer>;

}  // namespace libriichi::algo::sp
