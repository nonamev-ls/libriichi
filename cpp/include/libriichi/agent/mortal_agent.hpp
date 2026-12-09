#pragma once

#include "libriichi/mjai/event.hpp"
#include "libriichi/ruleset.hpp"
#include "libriichi/state/player_state.hpp"
#include "libriichi/tile.hpp"

#include <algorithm>
#include <array>
#include <chrono>
#include <cstdint>
#include <limits>
#include <optional>
#include <stdexcept>
#include <string>
#include <vector>

namespace libriichi::agent {

struct EngineEvalRequest {
    std::vector<float> obs;
    std::size_t rows = 0;
    std::vector<std::uint8_t> mask;
};

struct EngineEvalResponse {
    std::vector<std::size_t> actions;
    std::vector<std::vector<float>> q_values;
    std::vector<std::vector<std::uint8_t>> masks;
    std::vector<bool> is_greedy;
    std::uint64_t eval_time_ns = 0;
};

template <typename Ruleset>
struct PreparedDecision {
    std::optional<mjai::Event<Ruleset>> quick_eval_reaction;
    std::vector<EngineEvalRequest> requests;
    std::optional<std::size_t> kan_idx;
    std::size_t action_idx = 0;
};

template <typename Ruleset>
class MortalDecisionLogic {
public:
    static PreparedDecision<Ruleset> prepare(
        const state::PlayerState<Ruleset>& st,
        std::uint8_t player_id,
        std::uint32_t version,
        bool enable_quick_eval) {
        PreparedDecision<Ruleset> prep;
        const auto& cans = st.last_cans();

        if (enable_quick_eval &&
            cans.can_discard &&
            !cans.can_riichi &&
            !cans.can_tsumo_agari &&
            !cans.can_ankan &&
            !cans.can_kakan &&
            !cans.can_ryukyoku) {
            const auto candidates = st.discard_candidates_aka();
            std::optional<std::size_t> only_candidate;
            bool multiple = false;
            for (std::size_t tid = 0; tid < candidates.size(); ++tid) {
                if (!candidates[tid]) continue;
                if (!only_candidate.has_value()) {
                    only_candidate = tid;
                } else {
                    multiple = true;
                    break;
                }
            }
            if (!multiple && only_candidate.has_value()) {
                const Tile pai(static_cast<std::uint8_t>(*only_candidate));
                const bool tsumogiri = st.last_self_tsumo().has_value() && *st.last_self_tsumo() == pai;
                mjai::Event<Ruleset> ev;
                ev.payload = typename mjai::Event<Ruleset>::DahaiData{player_id, pai, tsumogiri};
                prep.quick_eval_reaction = std::move(ev);
                return prep;
            }
        }

        const bool need_kan_select =
            (cans.can_ankan || cans.can_kakan) &&
            (!enable_quick_eval || (st.ankan_candidates().size() + st.kakan_candidates().size() > 1));

        const std::size_t obs_rows = Ruleset::obs_shape(version).first;
        if (need_kan_select) {
            auto [kan_obs, kan_mask] = st.encode_obs(version, true);
            prep.kan_idx = prep.requests.size();
            prep.requests.push_back(EngineEvalRequest{
                std::move(kan_obs),
                obs_rows,
                {kan_mask.begin(), kan_mask.end()},
            });
        }

        auto [obs, mask] = st.encode_obs(version, false);
        prep.action_idx = prep.requests.size();
        prep.requests.push_back(EngineEvalRequest{
            std::move(obs),
            obs_rows,
            {mask.begin(), mask.end()},
        });
        return prep;
    }

    static mjai::Metadata make_meta(
        const state::PlayerState<Ruleset>& st,
        const EngineEvalResponse& resp,
        std::size_t idx) {
        const auto& q_values = resp.q_values.at(idx);
        const auto& mask = resp.masks.at(idx);
        const bool is_greedy = resp.is_greedy.at(idx);

        std::uint64_t mask_bits = 0;
        std::vector<float> compact;
        for (std::size_t i = 0; i < Ruleset::action_space; ++i) {
            if (mask[i]) {
                mask_bits |= (1ull << i);
                compact.push_back(q_values[i]);
            }
        }

        mjai::Metadata m;
        m.q_values = std::move(compact);
        m.mask_bits = mask_bits;
        m.is_greedy = is_greedy;
        m.shanten = st.shanten();
        m.at_furiten = st.at_furiten();
        return m;
    }

    static mjai::EventExt<Ruleset> decode(
        const state::PlayerState<Ruleset>& st,
        std::uint8_t actor,
        bool enable_rule_based_agari_guard,
        const PreparedDecision<Ruleset>& prep,
        const EngineEvalResponse& resp) {
        const auto start = std::chrono::steady_clock::now();
        const auto& cans = st.last_cans();
        const auto& akas_in_hand = st.akas_in_hand();

        std::size_t action = resp.actions.at(prep.action_idx);
        if (enable_rule_based_agari_guard &&
            action == Ruleset::kActionAgari &&
            !st.rule_based_agari()) {
            auto q_copy = resp.q_values.at(prep.action_idx);
            q_copy[Ruleset::kActionAgari] = -std::numeric_limits<float>::max();
            action = static_cast<std::size_t>(
                std::max_element(q_copy.begin(), q_copy.end()) - q_copy.begin());
        }

        using Ev = mjai::Event<Ruleset>;
        Ev ev;

        if (action <= 36) {
            if (!cans.can_discard) throw std::runtime_error("failed discard check: " + st.brief_info());
            const Tile pai(static_cast<std::uint8_t>(action));
            const bool tsumogiri = st.last_self_tsumo().has_value() && *st.last_self_tsumo() == pai;
            ev.payload = typename Ev::DahaiData{actor, pai, tsumogiri};
        } else if (action == Ruleset::kActionRiichi) {
            if (!cans.can_riichi) throw std::runtime_error("failed riichi check: " + st.brief_info());
            ev.payload = typename Ev::ReachData{actor};
        } else if (action == Ruleset::kActionPon) {
            if (!cans.can_pon) throw std::runtime_error("failed pon check: " + st.brief_info());
            const auto pai_opt = st.last_kawa_tile();
            if (!pai_opt.has_value()) throw std::runtime_error("invalid state: no last kawa tile");
            const Tile pai = *pai_opt;
            bool can_akaize = false;
            if (pai.as_u8() == tiles::k5m) can_akaize = akas_in_hand[0];
            else if (pai.as_u8() == tiles::k5p) can_akaize = akas_in_hand[1];
            else if (pai.as_u8() == tiles::k5s) can_akaize = akas_in_hand[2];
            const std::array<Tile, 2> consumed = can_akaize
                ? std::array<Tile, 2>{pai.akaize(), pai.deaka()}
                : std::array<Tile, 2>{pai.deaka(), pai.deaka()};
            ev.payload = typename Ev::PonData{actor, cans.target_actor, pai, consumed};
        } else if (action == Ruleset::kActionKan) {
            if (!cans.can_daiminkan && !cans.can_ankan && !cans.can_kakan) {
                throw std::runtime_error("failed kan check: " + st.brief_info());
            }
            const auto ankan_cands = st.ankan_candidates();
            const auto kakan_cands = st.kakan_candidates();
            auto contains_tile = [](std::span<const Tile> s, Tile t) {
                return std::find(s.begin(), s.end(), t) != s.end();
            };

            Tile tile;
            if (prep.kan_idx.has_value()) {
                const auto k_act = resp.actions.at(*prep.kan_idx);
                if (k_act >= tiles::kNumTileStrings - 1) {
                    throw std::runtime_error("invalid kan tile action");
                }
                tile = Tile(static_cast<std::uint8_t>(k_act));
                if (!contains_tile(ankan_cands, tile) && !contains_tile(kakan_cands, tile)) {
                    throw std::runtime_error("kan choice not in kan candidates: " + st.brief_info());
                }
            } else if (cans.can_daiminkan) {
                if (!st.last_kawa_tile().has_value()) {
                    throw std::runtime_error("invalid state: no last kawa tile");
                }
                tile = *st.last_kawa_tile();
            } else if (cans.can_ankan) {
                tile = ankan_cands[0];
            } else {
                tile = kakan_cands[0];
            }

            if (cans.can_daiminkan) {
                const std::array<Tile, 3> consumed = tile.is_aka()
                    ? std::array<Tile, 3>{tile.deaka(), tile.deaka(), tile.deaka()}
                    : std::array<Tile, 3>{tile.akaize(), tile, tile};
                ev.payload = typename Ev::DaiminkanData{actor, cans.target_actor, tile, consumed};
            } else if (cans.can_ankan && contains_tile(ankan_cands, tile.deaka())) {
                ev.payload = typename Ev::AnkanData{actor, {tile.akaize(), tile, tile, tile}};
            } else {
                bool can_akaize_target = false;
                if (tile.as_u8() == tiles::k5m) can_akaize_target = akas_in_hand[0];
                else if (tile.as_u8() == tiles::k5p) can_akaize_target = akas_in_hand[1];
                else if (tile.as_u8() == tiles::k5s) can_akaize_target = akas_in_hand[2];
                if (can_akaize_target) {
                    ev.payload = typename Ev::KakanData{
                        actor, tile.akaize(), {tile.deaka(), tile.deaka(), tile.deaka()}};
                } else {
                    ev.payload = typename Ev::KakanData{
                        actor, tile.deaka(), {tile.akaize(), tile.deaka(), tile.deaka()}};
                }
            }
        } else if (action == Ruleset::kActionAgari) {
            if (!cans.can_agari()) throw std::runtime_error("failed hora check: " + st.brief_info());
            ev.payload = typename Ev::HoraData{actor, cans.target_actor, std::nullopt, std::nullopt};
        } else if (action == Ruleset::kActionRyukyoku) {
            if (!cans.can_ryukyoku) throw std::runtime_error("failed ryukyoku check: " + st.brief_info());
            ev.payload = typename Ev::RyukyokuData{std::nullopt};
        } else if constexpr (!Ruleset::is_sanma) {
            if (action == Ruleset::kActionChiLow) {
                if (!cans.can_chi_low) throw std::runtime_error("failed chi low check: " + st.brief_info());
                const Tile pai = st.last_kawa_tile().value();
                const Tile first = pai.next();
                bool can_aka = false;
                if (pai.as_u8() == tiles::k3m || pai.as_u8() == tiles::k4m) can_aka = akas_in_hand[0];
                else if (pai.as_u8() == tiles::k3p || pai.as_u8() == tiles::k4p) can_aka = akas_in_hand[1];
                else if (pai.as_u8() == tiles::k3s || pai.as_u8() == tiles::k4s) can_aka = akas_in_hand[2];
                const std::array<Tile, 2> consumed = can_aka
                    ? std::array<Tile, 2>{first.akaize(), first.next().akaize()}
                    : std::array<Tile, 2>{first, first.next()};
                ev.payload = typename Ev::ChiData{actor, cans.target_actor, pai, consumed};
            } else if (action == Ruleset::kActionChiMid) {
                if (!cans.can_chi_mid) throw std::runtime_error("failed chi mid check: " + st.brief_info());
                const Tile pai = st.last_kawa_tile().value();
                bool can_aka = false;
                if (pai.as_u8() == tiles::k4m || pai.as_u8() == tiles::k6m) can_aka = akas_in_hand[0];
                else if (pai.as_u8() == tiles::k4p || pai.as_u8() == tiles::k6p) can_aka = akas_in_hand[1];
                else if (pai.as_u8() == tiles::k4s || pai.as_u8() == tiles::k6s) can_aka = akas_in_hand[2];
                const std::array<Tile, 2> consumed = can_aka
                    ? std::array<Tile, 2>{pai.prev().akaize(), pai.next().akaize()}
                    : std::array<Tile, 2>{pai.prev(), pai.next()};
                ev.payload = typename Ev::ChiData{actor, cans.target_actor, pai, consumed};
            } else if (action == Ruleset::kActionChiHigh) {
                if (!cans.can_chi_high) throw std::runtime_error("failed chi high check: " + st.brief_info());
                const Tile pai = st.last_kawa_tile().value();
                const Tile last = pai.prev();
                bool can_aka = false;
                if (pai.as_u8() == tiles::k6m || pai.as_u8() == tiles::k7m) can_aka = akas_in_hand[0];
                else if (pai.as_u8() == tiles::k6p || pai.as_u8() == tiles::k7p) can_aka = akas_in_hand[1];
                else if (pai.as_u8() == tiles::k6s || pai.as_u8() == tiles::k7s) can_aka = akas_in_hand[2];
                const std::array<Tile, 2> consumed = can_aka
                    ? std::array<Tile, 2>{last.prev().akaize(), last.akaize()}
                    : std::array<Tile, 2>{last.prev(), last};
                ev.payload = typename Ev::ChiData{actor, cans.target_actor, pai, consumed};
            } else {
                ev.payload = typename Ev::NoneData{};
            }
        } else {
            if (action == Ruleset::kActionNukidora) {
                if (!cans.can_nukidora) throw std::runtime_error("failed nukidora check: " + st.brief_info());
                ev.payload = typename Ev::NukidoraData{actor, Tile(tiles::kN)};
            } else {
                ev.payload = typename Ev::NoneData{};
            }
        }

        mjai::Metadata meta = make_meta(st, resp, prep.action_idx);
        const auto decode_ns = static_cast<std::uint64_t>(
            std::chrono::duration_cast<std::chrono::nanoseconds>(
                std::chrono::steady_clock::now() - start).count());
        meta.eval_time_ns = resp.eval_time_ns + decode_ns;
        meta.batch_size = resp.actions.size();
        if (prep.kan_idx.has_value()) {
            meta.kan_select = std::make_unique<mjai::Metadata>(make_meta(st, resp, *prep.kan_idx));
        }
        return mjai::EventExt<Ruleset>{std::move(ev), std::move(meta)};
    }
};

}  // namespace libriichi::agent
