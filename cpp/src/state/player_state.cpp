#include "libriichi/state/player_state.hpp"
#include "libriichi/algo/agari.hpp"
#include "libriichi/algo/shanten.hpp"
#include "libriichi/chi_type.hpp"
#include "libriichi/hand.hpp"
#include "libriichi/rankings.hpp"
#include "libriichi/state/obs_encoder.hpp"

#include <algorithm>
#include <cassert>
#include <sstream>
#include <stdexcept>

namespace libriichi::state {

template <typename Ruleset>
PlayerState<Ruleset>::PlayerState(std::uint8_t player_id) : player_id_(player_id) {
    if (player_id >= N) {
        throw std::invalid_argument(
            std::to_string(player_id) + " is not in range [0, " + std::to_string(N - 1) + "]");
    }
}

template <typename Ruleset>
ActionCandidate PlayerState<Ruleset>::update(const mjai::Event<Ruleset>& event) {
    return update_with_keep_cans(event, false);
}

template <typename Ruleset>
ActionCandidate PlayerState<Ruleset>::update_json(std::string_view mjai_json) {
    const auto ev = mjai::Event<Ruleset>::from_json(mjai_json);
    return update(ev);
}

template <typename Ruleset>
ActionCandidate PlayerState<Ruleset>::update_with_keep_cans(
    const mjai::Event<Ruleset>& event,
    bool keep_cans_on_announce) {
    try {
        if (!keep_cans_on_announce || !event.is_in_game_announce()) {
            last_cans_ = ActionCandidate{};
            last_cans_.target_actor = event.actor().value_or(player_id_);
            ankan_candidates_.clear();
            kakan_candidates_.clear();
        }

        if (to_mark_same_cycle_furiten_) {
            to_mark_same_cycle_furiten_ = false;
            at_furiten_ = true;
        }
        if (chankan_chance_) {
            chankan_chance_ = false;
            at_ippatsu_ = false;
        }

        using Ev = mjai::Event<Ruleset>;
        switch (event.type()) {
            case mjai::EventType::StartKyoku:
                start_kyoku(std::get<typename Ev::StartKyokuData>(event.payload));
                break;
            case mjai::EventType::Tsumo: {
                const auto& d = std::get<typename Ev::TsumoData>(event.payload);
                tsumo(d.actor, d.pai);
                break;
            }
            case mjai::EventType::Dahai: {
                const auto& d = std::get<typename Ev::DahaiData>(event.payload);
                dahai(d.actor, d.pai, d.tsumogiri);
                break;
            }
            case mjai::EventType::Chi: {
                const auto& d = std::get<typename Ev::ChiData>(event.payload);
                chi(d.actor, d.pai, d.consumed);
                break;
            }
            case mjai::EventType::Pon: {
                const auto& d = std::get<typename Ev::PonData>(event.payload);
                pon(d.actor, d.target, d.pai, d.consumed);
                break;
            }
            case mjai::EventType::Daiminkan: {
                const auto& d = std::get<typename Ev::DaiminkanData>(event.payload);
                daiminkan(d.actor, d.target, d.pai, d.consumed);
                break;
            }
            case mjai::EventType::Kakan: {
                const auto& d = std::get<typename Ev::KakanData>(event.payload);
                kakan(d.actor, d.pai);
                break;
            }
            case mjai::EventType::Ankan: {
                const auto& d = std::get<typename Ev::AnkanData>(event.payload);
                ankan(d.actor, d.consumed);
                break;
            }
            case mjai::EventType::Dora: {
                const auto& d = std::get<typename Ev::DoraData>(event.payload);
                add_dora_indicator(d.dora_marker);
                break;
            }
            case mjai::EventType::Reach: {
                const auto& d = std::get<typename Ev::ReachData>(event.payload);
                reach(d.actor);
                break;
            }
            case mjai::EventType::ReachAccepted: {
                const auto& d = std::get<typename Ev::ReachAcceptedData>(event.payload);
                reach_accepted(d.actor);
                break;
            }
            case mjai::EventType::Nukidora: {
                if constexpr (Ruleset::is_sanma) {
                    const auto& d = std::get<typename Ev::NukidoraData>(event.payload);
                    nukidora(d.actor, d.pai);
                }
                break;
            }
            default:
                break;
        }
        return last_cans_;
    } catch (const std::exception& exc) {
        throw std::runtime_error(std::string(exc.what()) + " (on event " + event.debug_string() + ")");
    }
}

template <typename Ruleset>
void PlayerState<Ruleset>::start_kyoku(const typename mjai::Event<Ruleset>::StartKyokuData& d) {
    tehai_.fill(0);
    waits_.fill(false);
    dora_factor_.fill(0);
    tiles_seen_.fill(0);
    akas_seen_.fill(false);
    keep_shanten_discards_.fill(false);
    next_shanten_discards_.fill(false);
    forbidden_tiles_.fill(false);
    discarded_tiles_.fill(false);

    bakaze_ = d.bakaze;
    honba_ = d.honba;
    kyotaku_ = d.kyotaku;
    oya_ = static_cast<std::uint8_t>(rel(d.oya));
    jikaze_ = Tile(static_cast<std::uint8_t>(tiles::kE + (N - oya_) % N));
    kyoku_ = static_cast<std::uint8_t>(d.kyoku - 1);
    if (bakaze_.as_u8() == tiles::kE) {
        is_all_last_ = false;
    } else if (bakaze_.as_u8() == tiles::kS) {
        is_all_last_ = (kyoku_ == Ruleset::all_last_south_kyoku);
    } else {
        is_all_last_ = true;
    }

    scores_ = d.scores;
    std::rotate(scores_.begin(), scores_.begin() + player_id_, scores_.end());

    dora_indicators_.clear();
    doras_owned_.fill(0);
    doras_seen_ = 0;
    akas_in_hand_.fill(false);

    ankan_candidates_.clear();
    kakan_candidates_.clear();
    chankan_chance_ = false;

    at_ippatsu_ = false;
    at_rinshan_ = false;
    at_furiten_ = false;
    to_mark_same_cycle_furiten_ = false;

    is_menzen_ = true;
    can_w_riichi_ = true;
    is_w_riichi_ = false;
    chis_.clear();
    pons_.clear();
    minkans_.clear();
    ankans_.clear();

    kans_on_board_ = 0;
    tehai_len_div3_ = 4;
    has_next_shanten_discard_ = false;
    tiles_left_ = Ruleset::initial_tiles_left;
    at_turn_ = 0;

    for (auto& k : kawa_) k.clear();
    last_tedashis_.fill(std::nullopt);
    for (auto& k : kawa_overview_) k.clear();
    for (auto& f : fuuro_overview_) f.clear();
    for (auto& a : ankan_overview_) a.clear();
    intermediate_kan_.clear();
    intermediate_chi_pon_.reset();

    riichi_declared_.fill(false);
    riichi_accepted_.fill(false);
    riichi_sutehais_.fill(std::nullopt);

    last_self_tsumo_.reset();
    last_kawa_tile_.reset();

    update_rank();
    add_dora_indicator(d.dora_marker);
    for (Tile t : d.tehais[player_id_]) {
        witness_tile(t);
        move_tile(t, MoveType::Tsumo);
    }
    update_shanten();
    update_waits_and_furiten();
    pad_kawa_at_start();
}

template <typename Ruleset>
void PlayerState<Ruleset>::tsumo(std::uint8_t actor, Tile pai) {
    if (tiles_left_ == 0) {
        throw std::runtime_error("rule violation: attempt to tsumo from exhausted yama");
    }
    tiles_left_ -= 1;
    if (actor != player_id_) {
        return;
    }
    at_turn_ += 1;

    last_cans_.can_discard = true;
    last_self_tsumo_ = pai;
    witness_tile(pai);
    move_tile(pai, MoveType::Tsumo);

    if (can_w_riichi_) {
        last_cans_.can_ryukyoku = (yaokyuu_kind_count() >= 9);
    }

    if (!riichi_accepted_[0]) {
        update_shanten_discards();
    }

    if (waits_[pai.deaka().as_usize()]) {
        if (is_menzen_ || riichi_accepted_[0] || tiles_left_ == 0 || at_rinshan_ || can_w_riichi_) {
            last_cans_.can_tsumo_agari = true;
        } else {
            algo::agari::AgariCalculator agari_calc{
                &tehai_,
                is_menzen_,
                chis(),
                pons(),
                minkans(),
                ankans(),
                bakaze_.as_u8(),
                jikaze_.as_u8(),
                pai.deaka().as_u8(),
                false,
            };
            last_cans_.can_tsumo_agari = agari_calc.has_yaku();
        }
    }

    if (tiles_left_ == 0) {
        return;
    }

    if (riichi_accepted_[0]) {
        if (kans_on_board_ < 4) {
            last_cans_.can_ankan =
                algo::agari::check_ankan_after_riichi(tehai_, tehai_len_div3_, pai, false);
            if (last_cans_.can_ankan) {
                ankan_candidates_.push_back(pai.deaka());
            }
        }
        if constexpr (Ruleset::is_sanma) {
            last_cans_.can_nukidora =
                (tehai_[tiles::kN] > 0 && tiles_left_ > 0 && kans_on_board_ < 4);
        }
        return;
    }

    if (kans_on_board_ < 4) {
        for (std::size_t tid = 0; tid < 34; ++tid) {
            const std::uint8_t count = tehai_[tid];
            if (count == 0) continue;
            const Tile tile(static_cast<std::uint8_t>(tid));
            if (count == 4) {
                last_cans_.can_ankan = true;
                ankan_candidates_.push_back(tile);
            } else if (pons_.contains(static_cast<std::uint8_t>(tid))) {
                last_cans_.can_kakan = true;
                kakan_candidates_.push_back(tile);
            }
        }
    }

    last_cans_.can_riichi = is_menzen_ &&
                            tiles_left_ >= 4 &&
                            scores_[0] >= 1000 &&
                            (shanten_ == 0 || (shanten_ == 1 && has_next_shanten_discard_));

    if constexpr (Ruleset::is_sanma) {
        last_cans_.can_nukidora =
            (tehai_[tiles::kN] > 0 && tiles_left_ > 0 && kans_on_board_ < 4);
    }
}

template <typename Ruleset>
void PlayerState<Ruleset>::dahai(std::uint8_t actor, Tile pai, bool tsumogiri) {
    const std::size_t actor_rel = rel(actor);
    if (actor_rel == 0) {
        move_tile(pai, MoveType::Discard);
    } else {
        witness_tile(pai);
    }

    const bool is_riichi = riichi_declared_[actor_rel] && !riichi_accepted_[actor_rel];
    const Sutehai sutehai{
        pai,
        dora_factor_[pai.deaka().as_usize()] > 0,
        !tsumogiri,
        is_riichi,
    };
    KawaItem kawa_item;
    kawa_item.kan = intermediate_kan_;
    intermediate_kan_.clear();
    kawa_item.chi_pon = intermediate_chi_pon_;
    intermediate_chi_pon_.reset();
    kawa_item.sutehai = sutehai;

    kawa_[actor_rel].push_back(std::move(kawa_item));
    kawa_overview_[actor_rel].push_back(pai);
    last_kawa_tile_ = pai;

    if (!tsumogiri) {
        last_tedashis_[actor_rel] = sutehai;
    }
    if (is_riichi) {
        riichi_sutehais_[actor_rel] = sutehai;
    }

    if (actor_rel == 0) {
        forbidden_tiles_.fill(false);
        at_rinshan_ = false;
        at_ippatsu_ = false;
        can_w_riichi_ = false;
        discarded_tiles_[pai.deaka().as_usize()] = true;

        if (!riichi_accepted_[0]) {
            const std::size_t tid = pai.deaka().as_usize();
            if (next_shanten_discards_[tid]) {
                shanten_ -= 1;
            } else if (!keep_shanten_discards_[tid]) {
                update_shanten();
            }
            update_waits_and_furiten();
        } else if (!at_furiten_ && waits_[pai.deaka().as_usize()]) {
            at_furiten_ = true;
        }
        return;
    }

    if (!at_furiten_ && waits_[pai.deaka().as_usize()]) {
        if (riichi_accepted_[0] || tiles_left_ == 0) {
            last_cans_.can_ron_agari = true;
        } else {
            auto tehai_with_win = tehai_;
            tehai_with_win[pai.deaka().as_usize()] += 1;
            algo::agari::AgariCalculator agari_calc{
                &tehai_with_win,
                is_menzen_,
                chis(),
                pons(),
                minkans(),
                ankans(),
                bakaze_.as_u8(),
                jikaze_.as_u8(),
                pai.deaka().as_u8(),
                true,
            };
            last_cans_.can_ron_agari = agari_calc.has_yaku();
        }

        if (last_cans_.can_ron_agari) {
            to_mark_same_cycle_furiten_ = true;
        } else {
            at_furiten_ = true;
        }
    }

    if (riichi_accepted_[0] || tiles_left_ == 0) {
        return;
    }

    if constexpr (!Ruleset::is_sanma) {
        if (actor_rel == 3 && !pai.is_jihai() && tehai_len_div3_ > 0) {
            set_can_chi_from_tile(pai);
        }
    }
    last_cans_.can_pon = (tehai_[pai.deaka().as_usize()] >= 2);
    last_cans_.can_daiminkan = (kans_on_board_ < 4 && tehai_[pai.deaka().as_usize()] == 3);
}

template <typename Ruleset>
void PlayerState<Ruleset>::chi(std::uint8_t actor, Tile pai, const std::array<Tile, 2>& consumed) {
    const std::size_t actor_rel = rel(actor);
    SmallVec<Tile, 4> full_set;
    full_set.push_back(consumed[0]);
    full_set.push_back(consumed[1]);
    full_set.push_back(pai);
    fuuro_overview_[actor_rel].push_back(full_set);
    intermediate_chi_pon_ = ChiPon{consumed, pai};

    if (actor_rel != 0) {
        for (Tile t : consumed) witness_tile(t);
        for (Tile t : full_set) update_doras_owned(actor_rel, t);
        can_w_riichi_ = false;
        at_ippatsu_ = false;
        return;
    }

    last_cans_.can_discard = true;
    is_menzen_ = false;
    tehai_len_div3_ -= 1;
    last_self_tsumo_.reset();

    update_doras_owned(0, pai);
    for (Tile t : consumed) move_tile(t, MoveType::FuuroConsume);

    const std::size_t a = consumed[0].deaka().as_usize();
    const std::size_t b = consumed[1].deaka().as_usize();
    const std::size_t mn = std::min(a, b);
    const std::size_t mx = std::max(a, b);
    const std::size_t deaka_tid = pai.deaka().as_usize();
    chis_.push_back(static_cast<std::uint8_t>(std::min(mn, deaka_tid)));

    if (tehai_[deaka_tid] > 0) {
        forbidden_tiles_[deaka_tid] = true;
    }
    if (deaka_tid < mn) {
        if (mx % 9 < 8) {
            const std::size_t bigger = mx + 1;
            if (tehai_[bigger] > 0) forbidden_tiles_[bigger] = true;
        }
    } else if (deaka_tid > mx && (mn % 9) != 0) {
        const std::size_t smaller = mn - 1;
        if (tehai_[smaller] > 0) forbidden_tiles_[smaller] = true;
    }

    update_shanten();
    update_shanten_discards();
}

template <typename Ruleset>
void PlayerState<Ruleset>::pon(
    std::uint8_t actor,
    std::uint8_t target,
    Tile pai,
    const std::array<Tile, 2>& consumed) {
    const std::size_t actor_rel = rel(actor);
    SmallVec<Tile, 4> full_set;
    full_set.push_back(consumed[0]);
    full_set.push_back(consumed[1]);
    full_set.push_back(pai);
    fuuro_overview_[actor_rel].push_back(full_set);
    intermediate_chi_pon_ = ChiPon{consumed, pai};
    pad_kawa_for_pon_or_daiminkan(actor, target);

    if (actor_rel != 0) {
        for (Tile t : consumed) witness_tile(t);
        for (Tile t : full_set) update_doras_owned(actor_rel, t);
        can_w_riichi_ = false;
        at_ippatsu_ = false;
        return;
    }

    last_cans_.can_discard = true;
    is_menzen_ = false;
    tehai_len_div3_ -= 1;
    last_self_tsumo_.reset();

    update_doras_owned(0, pai);
    for (Tile t : consumed) move_tile(t, MoveType::FuuroConsume);
    pons_.push_back(pai.deaka().as_u8());

    if (tehai_[pai.deaka().as_usize()] > 0) {
        forbidden_tiles_[pai.deaka().as_usize()] = true;
    }

    update_shanten();
    update_shanten_discards();
}

template <typename Ruleset>
void PlayerState<Ruleset>::daiminkan(
    std::uint8_t actor,
    std::uint8_t target,
    Tile pai,
    const std::array<Tile, 3>& consumed) {
    const std::size_t actor_rel = rel(actor);
    SmallVec<Tile, 4> full_set;
    for (Tile t : consumed) full_set.push_back(t);
    full_set.push_back(pai);
    fuuro_overview_[actor_rel].push_back(full_set);
    intermediate_kan_.push_back(pai);
    pad_kawa_for_pon_or_daiminkan(actor, target);
    kans_on_board_ += 1;

    if (actor_rel != 0) {
        for (Tile t : consumed) witness_tile(t);
        for (Tile t : full_set) update_doras_owned(actor_rel, t);
        can_w_riichi_ = false;
        at_ippatsu_ = false;
        return;
    }

    at_rinshan_ = true;
    is_menzen_ = false;
    tehai_len_div3_ -= 1;

    update_doras_owned(0, pai);
    for (Tile t : consumed) move_tile(t, MoveType::FuuroConsume);
    minkans_.push_back(pai.deaka().as_u8());

    update_shanten();
    update_waits_and_furiten();
}

template <typename Ruleset>
void PlayerState<Ruleset>::kakan(std::uint8_t actor, Tile pai) {
    const std::size_t actor_rel = rel(actor);
    for (auto& fuuro : fuuro_overview_[actor_rel]) {
        if (fuuro[0].deaka() == pai.deaka()) {
            fuuro.push_back(pai);
            break;
        }
    }
    intermediate_kan_.push_back(pai);
    kans_on_board_ += 1;

    if (actor_rel != 0) {
        witness_tile(pai);
        update_doras_owned(actor_rel, pai);
        last_kawa_tile_ = pai;

        if (!at_furiten_ && waits_[pai.deaka().as_usize()]) {
            last_cans_.can_ron_agari = true;
            to_mark_same_cycle_furiten_ = true;
            chankan_chance_ = true;
        } else {
            at_ippatsu_ = false;
        }
        return;
    }

    at_rinshan_ = true;
    move_tile(pai, MoveType::FuuroConsume);
    pons_.erase_value(pai.deaka().as_u8());
    minkans_.push_back(pai.deaka().as_u8());

    const std::size_t tid = pai.deaka().as_usize();
    if (next_shanten_discards_[tid]) {
        shanten_ -= 1;
    } else if (!keep_shanten_discards_[tid]) {
        update_shanten();
    }
    update_waits_and_furiten();
}

template <typename Ruleset>
void PlayerState<Ruleset>::ankan(std::uint8_t actor, const std::array<Tile, 4>& consumed) {
    const std::size_t actor_rel = rel(actor);
    const Tile tile = consumed[0].deaka();
    ankan_overview_[actor_rel].push_back(tile);
    intermediate_kan_.push_back(tile);
    kans_on_board_ += 1;

    can_w_riichi_ = false;
    at_ippatsu_ = false;

    if (actor_rel != 0) {
        for (Tile t : consumed) {
            witness_tile(t);
            update_doras_owned(actor_rel, t);
        }
        return;
    }

    at_rinshan_ = true;
    tehai_len_div3_ -= 1;
    for (Tile t : consumed) move_tile(t, MoveType::FuuroConsume);
    ankans_.push_back(tile.as_u8());

    if (!riichi_accepted_[0]) {
        update_shanten();
        update_waits_and_furiten();
    }
}

template <typename Ruleset>
void PlayerState<Ruleset>::reach(std::uint8_t actor) noexcept {
    const std::size_t actor_rel = rel(actor);
    riichi_declared_[actor_rel] = true;
    if (actor_rel == 0) {
        is_w_riichi_ = can_w_riichi_;
        last_cans_.can_discard = true;
    }
}

template <typename Ruleset>
void PlayerState<Ruleset>::reach_accepted(std::uint8_t actor) {
    const std::size_t actor_rel = rel(actor);
    riichi_accepted_[actor_rel] = true;
    scores_[actor_rel] -= 1000;
    kyotaku_ += 1;
    update_rank();
    if (actor_rel == 0) {
        at_ippatsu_ = true;
    }
}

template <typename Ruleset>
void PlayerState<Ruleset>::nukidora(std::uint8_t actor, Tile pai) {
    const std::size_t actor_rel = rel(actor);
    if (actor_rel == 0) {
        move_tile(pai, MoveType::FuuroConsume);
        at_rinshan_ = true;
        doras_owned_[0] += 1;
        if (!riichi_accepted_[0]) {
            update_shanten();
            update_waits_and_furiten();
        }
    } else {
        witness_tile(pai);
        update_doras_owned(actor_rel, pai);
    }
    kans_on_board_ += 1;
    can_w_riichi_ = false;
}

template <typename Ruleset>
void PlayerState<Ruleset>::witness_tile(Tile tile) {
    if (tile.is_unknown()) {
        throw std::runtime_error("rule violation: attempt to witness an unknown tile");
    }
    const std::size_t tid = tile.deaka().as_usize();
    if (tiles_seen_[tid] >= 4) {
        throw std::runtime_error("rule violation: attempt to witness the fifth " + std::string(tile.to_string()));
    }
    tiles_seen_[tid] += 1;

    doras_seen_ = static_cast<std::uint8_t>(doras_seen_ + dora_factor_[tid]);
    switch (tile.as_u8()) {
        case tiles::k5mr:
            akas_seen_[0] = true;
            doras_seen_ += 1;
            break;
        case tiles::k5pr:
            akas_seen_[1] = true;
            doras_seen_ += 1;
            break;
        case tiles::k5sr:
            akas_seen_[2] = true;
            doras_seen_ += 1;
            break;
        default:
            break;
    }
}

template <typename Ruleset>
void PlayerState<Ruleset>::move_tile(Tile tile, MoveType move_type) {
    const std::size_t tid = tile.deaka().as_usize();
    std::uint8_t& count = tehai_[tid];
    switch (move_type) {
        case MoveType::Tsumo:
            count += 1;
            doras_owned_[0] = static_cast<std::uint8_t>(doras_owned_[0] + dora_factor_[tid]);
            break;
        case MoveType::Discard:
            if (count == 0) {
                throw std::runtime_error("rule violation: attempt to discard " + std::string(tile.to_string()) + " from void");
            }
            count -= 1;
            doras_owned_[0] = static_cast<std::uint8_t>(doras_owned_[0] - dora_factor_[tid]);
            break;
        case MoveType::FuuroConsume:
            if (count == 0) {
                throw std::runtime_error("rule violation: attempt to consume " + std::string(tile.to_string()) + " from void");
            }
            count -= 1;
            break;
    }

    if (tile.is_aka()) {
        const std::size_t aka_id = tile.as_usize() - tiles::k5mr;
        switch (move_type) {
            case MoveType::Tsumo:
                akas_in_hand_[aka_id] = true;
                doras_owned_[0] += 1;
                break;
            case MoveType::Discard:
                akas_in_hand_[aka_id] = false;
                doras_owned_[0] -= 1;
                break;
            case MoveType::FuuroConsume:
                akas_in_hand_[aka_id] = false;
                break;
        }
    }
}

template <typename Ruleset>
void PlayerState<Ruleset>::add_dora_indicator(Tile tile) {
    dora_indicators_.push_back(tile);
    witness_tile(tile);

    const Tile next = tile.next();
    dora_factor_[next.as_usize()] += 1;

    doras_owned_[0] = static_cast<std::uint8_t>(doras_owned_[0] + tehai_[next.as_usize()]);

    for (std::size_t i = 0; i < N; ++i) {
        for (const auto& fuuro : fuuro_overview_[i]) {
            for (Tile t : fuuro) {
                if (t.deaka() == next) doras_owned_[i] += 1;
            }
        }
        if (ankan_overview_[i].contains(next)) {
            doras_owned_[i] += 4;
        }
    }

    doras_seen_ = static_cast<std::uint8_t>(doras_seen_ + tiles_seen_[next.as_usize()]);
}

template <typename Ruleset>
void PlayerState<Ruleset>::pad_kawa_for_pon_or_daiminkan(std::uint8_t abs_actor, std::uint8_t abs_target) {
    std::uint8_t i = static_cast<std::uint8_t>((abs_target + 1) % N);
    while (i != abs_actor) {
        kawa_[rel(i)].push_back(std::nullopt);
        i = static_cast<std::uint8_t>((i + 1) % N);
    }
}

template <typename Ruleset>
void PlayerState<Ruleset>::pad_kawa_at_start() {
    for (std::size_t i = 0; i < oya_; ++i) {
        kawa_[i].push_back(std::nullopt);
    }
}

template <typename Ruleset>
void PlayerState<Ruleset>::set_can_chi_from_tile(Tile tile) {
    last_cans_.can_chi_low = false;
    last_cans_.can_chi_mid = false;
    last_cans_.can_chi_high = false;

    const std::size_t tid = tile.deaka().as_usize();
    const std::size_t literal_num = tid % 9 + 1;

    auto has_any = [](const std::array<std::uint8_t, 34>& arr) {
        return std::any_of(arr.begin(), arr.end(), [](std::uint8_t c) { return c > 0; });
    };

    if (literal_num <= 7 && tehai_[tid + 1] > 0 && tehai_[tid + 2] > 0) {
        auto after = tehai_;
        after[tid] = 0;
        after[tid + 1] -= 1;
        after[tid + 2] -= 1;
        if (literal_num < 7) after[tid + 3] = 0;
        last_cans_.can_chi_low = has_any(after);
    }
    if (literal_num >= 2 && literal_num <= 8 && tehai_[tid - 1] > 0 && tehai_[tid + 1] > 0) {
        auto after = tehai_;
        after[tid] = 0;
        after[tid - 1] -= 1;
        after[tid + 1] -= 1;
        last_cans_.can_chi_mid = has_any(after);
    }
    if (literal_num >= 3 && tehai_[tid - 2] > 0 && tehai_[tid - 1] > 0) {
        auto after = tehai_;
        after[tid] = 0;
        after[tid - 2] -= 1;
        after[tid - 1] -= 1;
        if (literal_num > 3) after[tid - 3] = 0;
        last_cans_.can_chi_high = has_any(after);
    }
}

template <typename Ruleset>
void PlayerState<Ruleset>::update_shanten() noexcept {
    shanten_ = std::max<std::int8_t>(algo::shanten::calc_all(tehai_, tehai_len_div3_), 0);
}

template <typename Ruleset>
void PlayerState<Ruleset>::update_shanten_discards() {
    assert(last_cans_.can_discard);
    next_shanten_discards_.fill(false);
    keep_shanten_discards_.fill(false);
    has_next_shanten_discard_ = false;

    auto tmp = tehai_;
    for (std::size_t tid = 0; tid < 34; ++tid) {
        if (tehai_[tid] == 0) continue;
        tmp[tid] -= 1;
        const std::int8_t after = algo::shanten::calc_all(tmp, tehai_len_div3_);
        tmp[tid] += 1;
        if (after < shanten_) {
            next_shanten_discards_[tid] = true;
            has_next_shanten_discard_ = true;
        } else if (after == shanten_) {
            keep_shanten_discards_[tid] = true;
        }
    }
}

template <typename Ruleset>
void PlayerState<Ruleset>::update_waits_and_furiten() noexcept {
    assert(!last_cans_.can_discard);
    at_furiten_ = false;
    waits_.fill(false);

    if (shanten_ > 0) return;

    for (std::size_t t = 0; t < 34; ++t) {
        if (tehai_[t] == 4) continue;
        auto after = tehai_;
        after[t] += 1;
        if (algo::shanten::calc_all(after, tehai_len_div3_) == -1) {
            if (discarded_tiles_[t]) {
                at_furiten_ = true;
            }
            waits_[t] = (tiles_seen_[t] < 4);
        }
    }
}

template <typename Ruleset>
void PlayerState<Ruleset>::update_doras_owned(std::size_t actor_rel, Tile tile) noexcept {
    doras_owned_[actor_rel] = static_cast<std::uint8_t>(
        doras_owned_[actor_rel] + dora_factor_[tile.deaka().as_usize()]);
    if (tile.is_aka()) {
        doras_owned_[actor_rel] += 1;
    }
}

template <typename Ruleset>
void PlayerState<Ruleset>::update_rank() noexcept {
    rank_ = get_rank(scores_);
}

template <typename Ruleset>
std::uint8_t PlayerState<Ruleset>::get_rank(std::array<std::int32_t, N> scores_rel) const noexcept {
    std::rotate(scores_rel.rbegin(), scores_rel.rbegin() + player_id_, scores_rel.rend());
    return Rankings<N>::compute(scores_rel).rank_by_player[player_id_];
}

template <typename Ruleset>
void PlayerState<Ruleset>::validate_reaction_json(std::string_view mjai_json) const {
    const auto action = mjai::Event<Ruleset>::from_json(mjai_json);
    validate_reaction(action);
}

template <typename Ruleset>
void PlayerState<Ruleset>::validate_reaction(const mjai::Event<Ruleset>& action) const {
    const ActionCandidate& cans = last_cans_;
    using Ev = mjai::Event<Ruleset>;

    if (action.type() == mjai::EventType::Ryukyoku) {
        if (!cans.can_ryukyoku) throw std::runtime_error("cannot ryukyoku");
        return;
    }
    if (action.type() == mjai::EventType::None) {
        return;
    }

    const auto act = action.actor();
    if (!act.has_value()) {
        throw std::runtime_error("action does not have actor and is not ryukyoku");
    }
    if (*act != player_id_) {
        throw std::runtime_error(
            "actor is " + std::to_string(*act) + ", not self (" + std::to_string(player_id_) + ")");
    }

    switch (action.type()) {
        case mjai::EventType::Dahai: {
            const auto& d = std::get<typename Ev::DahaiData>(action.payload);
            if (!cans.can_discard) throw std::runtime_error("cannot discard");
            ensure_tiles_in_hand({&d.pai, 1});
            if (d.tsumogiri) {
                if (!last_self_tsumo_.has_value()) {
                    throw std::runtime_error("tsumogiri but the player has not dealt any tile yet");
                }
                if (*last_self_tsumo_ != d.pai) {
                    throw std::runtime_error("cannot tsumogiri");
                }
            }
            break;
        }
        case mjai::EventType::Reach:
            if (!cans.can_riichi) throw std::runtime_error("cannot riichi");
            break;
        case mjai::EventType::Chi: {
            const auto& d = std::get<typename Ev::ChiData>(action.payload);
            if ((d.target + 1) % N != d.actor) throw std::runtime_error("chi from non-kamicha");
            if (!last_kawa_tile_.has_value() || *last_kawa_tile_ != d.pai) {
                throw std::runtime_error("chi target is not the last kawa tile");
            }
            ensure_tiles_in_hand(d.consumed);
            switch (classify_chi(d.consumed, d.pai)) {
                case ChiType::Low:
                    if (!cans.can_chi_low) throw std::runtime_error("cannot chi low");
                    break;
                case ChiType::Mid:
                    if (!cans.can_chi_mid) throw std::runtime_error("cannot chi mid");
                    break;
                case ChiType::High:
                    if (!cans.can_chi_high) throw std::runtime_error("cannot chi high");
                    break;
            }
            break;
        }
        case mjai::EventType::Pon: {
            const auto& d = std::get<typename Ev::PonData>(action.payload);
            if (d.target == d.actor) throw std::runtime_error("pon from itself");
            if (!last_kawa_tile_.has_value() || *last_kawa_tile_ != d.pai) {
                throw std::runtime_error("pon target is not the last kawa tile");
            }
            if (!cans.can_pon) throw std::runtime_error("cannot pon");
            ensure_tiles_in_hand(d.consumed);
            break;
        }
        case mjai::EventType::Daiminkan: {
            const auto& d = std::get<typename Ev::DaiminkanData>(action.payload);
            if (d.target == d.actor) throw std::runtime_error("daiminkan from itself");
            if (!last_kawa_tile_.has_value() || *last_kawa_tile_ != d.pai) {
                throw std::runtime_error("daiminkan target is not the last kawa tile");
            }
            if (!cans.can_daiminkan) throw std::runtime_error("cannot daiminkan");
            ensure_tiles_in_hand(d.consumed);
            break;
        }
        case mjai::EventType::Kakan: {
            const auto& d = std::get<typename Ev::KakanData>(action.payload);
            if (!cans.can_kakan) throw std::runtime_error("cannot kakan");
            if (!kakan_candidates_.contains(d.pai.deaka())) {
                throw std::runtime_error("cannot kakan " + std::string(d.pai.to_string()));
            }
            ensure_tiles_in_hand({&d.pai, 1});
            break;
        }
        case mjai::EventType::Ankan: {
            const auto& d = std::get<typename Ev::AnkanData>(action.payload);
            if (!cans.can_ankan) throw std::runtime_error("cannot ankan");
            const Tile tile = d.consumed[0].deaka();
            if (!ankan_candidates_.contains(tile)) {
                throw std::runtime_error("cannot ankan " + std::string(tile.to_string()));
            }
            ensure_tiles_in_hand(d.consumed);
            break;
        }
        case mjai::EventType::Hora: {
            const auto& d = std::get<typename Ev::HoraData>(action.payload);
            if (d.target == player_id_) {
                if (!cans.can_tsumo_agari) throw std::runtime_error("cannot tsumo agari");
            } else {
                if (!cans.can_ron_agari) throw std::runtime_error("cannot ron agari");
            }
            break;
        }
        case mjai::EventType::Nukidora: {
            if constexpr (!Ruleset::is_sanma) {
                throw std::runtime_error("unexpected action nukidora");
            } else {
                const auto& d = std::get<typename Ev::NukidoraData>(action.payload);
                if (!cans.can_nukidora) throw std::runtime_error("cannot nukidora");
                ensure_tiles_in_hand({&d.pai, 1});
                break;
            }
        }
        default:
            throw std::runtime_error("unexpected action " + action.debug_string());
    }
}

template <typename Ruleset>
void PlayerState<Ruleset>::ensure_tiles_in_hand(std::span<const Tile> tiles) const {
    for (Tile tile : tiles) {
        if (tehai_[tile.deaka().as_usize()] == 0) {
            throw std::runtime_error(std::string(tile.to_string()) + " is not in hand");
        }
        if (tile.is_aka() && !akas_in_hand_[tile.as_usize() - tiles::k5mr]) {
            throw std::runtime_error(std::string(tile.to_string()) + " is not in hand");
        }
    }
}

template <typename Ruleset>
std::array<bool, 34> PlayerState<Ruleset>::discard_candidates() const {
    const auto full = discard_candidates_aka();
    std::array<bool, 34> ret{};
    std::copy_n(full.begin(), 34, ret.begin());
    ret[tiles::k5m] = ret[tiles::k5m] || full[tiles::k5mr];
    ret[tiles::k5s] = ret[tiles::k5s] || full[tiles::k5sr];
    ret[tiles::k5p] = ret[tiles::k5p] || full[tiles::k5pr];
    return ret;
}

template <typename Ruleset>
std::array<bool, 37> PlayerState<Ruleset>::discard_candidates_aka() const {
    if (!last_cans_.can_discard) {
        throw std::runtime_error("tehai is not 3n+2");
    }
    std::array<bool, 37> ret{};

    if (riichi_accepted_[0]) {
        if (!last_self_tsumo_.has_value()) {
            throw std::runtime_error("riichi accepted without last self tsumo");
        }
        ret[last_self_tsumo_->as_usize()] = true;
        return ret;
    }

    for (std::size_t i = 0; i < 34; ++i) {
        if (tehai_[i] == 0) continue;
        if (riichi_declared_[0]) {
            ret[i] = (shanten_ == 1) ? next_shanten_discards_[i] : keep_shanten_discards_[i];
        } else {
            ret[i] = !forbidden_tiles_[i];
        }
    }

    if (ret[tiles::k5m] && akas_in_hand_[0]) {
        ret[tiles::k5mr] = true;
        ret[tiles::k5m] = (tehai_[tiles::k5m] > 1);
    }
    if (ret[tiles::k5p] && akas_in_hand_[1]) {
        ret[tiles::k5pr] = true;
        ret[tiles::k5p] = (tehai_[tiles::k5p] > 1);
    }
    if (ret[tiles::k5s] && akas_in_hand_[2]) {
        ret[tiles::k5sr] = true;
        ret[tiles::k5s] = (tehai_[tiles::k5s] > 1);
    }
    return ret;
}

template <typename Ruleset>
std::array<bool, 34> PlayerState<Ruleset>::discard_candidates_with_unconditional_tenpai() const {
    const auto full = discard_candidates_with_unconditional_tenpai_aka();
    std::array<bool, 34> ret{};
    std::copy_n(full.begin(), 34, ret.begin());
    ret[tiles::k5m] = ret[tiles::k5m] || full[tiles::k5mr];
    ret[tiles::k5s] = ret[tiles::k5s] || full[tiles::k5sr];
    ret[tiles::k5p] = ret[tiles::k5p] || full[tiles::k5pr];
    return ret;
}

template <typename Ruleset>
std::array<bool, 37> PlayerState<Ruleset>::discard_candidates_with_unconditional_tenpai_aka() const {
    if (!last_cans_.can_discard) {
        throw std::runtime_error("tehai is not 3n+2");
    }
    std::array<bool, 37> ret{};

    if (tiles_left_ == 0 || shanten_ > 1 || (shanten_ == 1 && !has_next_shanten_discard_)) {
        return ret;
    }

    if (last_self_tsumo_.has_value()) {
        if (waits_[last_self_tsumo_->deaka().as_usize()]) {
            return ret;
        }
        if (riichi_accepted_[0]) {
            if (!at_furiten_) {
                ret[last_self_tsumo_->as_usize()] = true;
            }
            return ret;
        }
    } else if (algo::shanten::calc_all(tehai_, tehai_len_div3_) == -1) {
        return ret;
    }

    const auto& tenpai_discards = (shanten_ == 1) ? next_shanten_discards_ : keep_shanten_discards_;
    for (std::size_t discard = 0; discard < 34; ++discard) {
        if (!tenpai_discards[discard] || forbidden_tiles_[discard]) continue;

        auto tehai_3n1 = tehai_;
        tehai_3n1[discard] -= 1;

        for (std::size_t tsumo_tid = 0; tsumo_tid < 34; ++tsumo_tid) {
            if (tsumo_tid == discard || tehai_3n1[tsumo_tid] == 4) continue;
            auto tehai_3n2 = tehai_3n1;
            tehai_3n2[tsumo_tid] += 1;
            if (algo::shanten::calc_all(tehai_3n2, tehai_len_div3_) > -1) continue;

            if (discarded_tiles_[tsumo_tid]) {
                ret[discard] = false;
                break;
            }
            if (tiles_seen_[tsumo_tid] == 4 || ret[discard]) continue;

            algo::agari::AgariCalculator agari_calc{
                &tehai_3n2,
                is_menzen_,
                chis(),
                pons(),
                minkans(),
                ankans(),
                bakaze_.as_u8(),
                jikaze_.as_u8(),
                static_cast<std::uint8_t>(tsumo_tid),
                true,
            };
            ret[discard] = agari_calc.has_yaku();
        }
    }

    if (ret[tiles::k5m] && akas_in_hand_[0]) {
        ret[tiles::k5mr] = true;
        ret[tiles::k5m] = (tehai_[tiles::k5m] > 1);
    }
    if (ret[tiles::k5p] && akas_in_hand_[1]) {
        ret[tiles::k5pr] = true;
        ret[tiles::k5p] = (tehai_[tiles::k5p] > 1);
    }
    if (ret[tiles::k5s] && akas_in_hand_[2]) {
        ret[tiles::k5sr] = true;
        ret[tiles::k5s] = (tehai_[tiles::k5s] > 1);
    }
    return ret;
}

template <typename Ruleset>
std::uint8_t PlayerState<Ruleset>::yaokyuu_kind_count() const noexcept {
    static constexpr std::array<std::uint8_t, 13> kYaokyuu = {
        tiles::k1m, tiles::k9m, tiles::k1p, tiles::k9p, tiles::k1s, tiles::k9s,
        tiles::kE, tiles::kS, tiles::kW, tiles::kN, tiles::kP, tiles::kF, tiles::kC,
    };
    std::uint8_t sum = 0;
    for (std::uint8_t idx : kYaokyuu) {
        if (tehai_[idx] > 0) ++sum;
    }
    return sum;
}

template <typename Ruleset>
bool PlayerState<Ruleset>::rule_based_ryukyoku() const {
    if (!last_cans_.can_ryukyoku) return false;
    return rule_based_ryukyoku_slow();
}

template <typename Ruleset>
bool PlayerState<Ruleset>::rule_based_ryukyoku_slow() const {
    if (algo::shanten::calc_all(tehai_, tehai_len_div3_) <= 2) return false;
    if (bakaze_.as_u8() == tiles::kW) return true;

    if (is_all_last_) {
        if (oya_ == 0 || rank_ < 3) return true;
        std::array<std::int32_t, N> d_scores{};
        d_scores.fill(-3000 - static_cast<std::int32_t>(honba_) * 300);
        d_scores[0] = 12000 + static_cast<std::int32_t>(kyotaku_) * 1000 + static_cast<std::int32_t>(honba_) * 300;
        d_scores[oya_] = -6000 - static_cast<std::int32_t>(honba_) * 300;
        for (std::size_t i = 0; i < N; ++i) d_scores[i] += scores_[i];
        return get_rank(d_scores) < 3;
    }

    if (yaokyuu_kind_count() >= 10) return false;
    bool all_jihai = true;
    for (std::size_t i = 27; i < 34; ++i) {
        if (tehai_[i] == 0) {
            all_jihai = false;
            break;
        }
    }
    if (all_jihai) return false;
    return true;
}

template <typename Ruleset>
bool PlayerState<Ruleset>::rule_based_agari() const {
    if (!last_cans_.can_agari()) return false;
    return rule_based_agari_slow(last_cans_.can_ron_agari, rel(last_cans_.target_actor));
}

template <typename Ruleset>
bool PlayerState<Ruleset>::rule_based_agari_slow(bool is_ron, std::size_t target_rel) const {
    if (!is_all_last_ || oya_ == 0 || rank_ < 3) return true;

    if (bakaze_.as_u8() == tiles::kW) {
        if (kyoku_ < 3) return true;
    } else if (std::all_of(scores_.begin(), scores_.end(), [](std::int32_t s) { return s < 30000; })) {
        return true;
    }

    algo::Point max_win_point{};
    if (riichi_accepted_[0]) {
        auto tehai_full = tehai_;
        for (Tile t : ankan_overview_[0]) {
            tehai_full[t.as_usize()] += 4;
        }
        std::vector<std::pair<std::size_t, std::uint8_t>> ordered;
        for (std::size_t t = 0; t < 34; ++t) {
            if (tehai_full[t] > 0) ordered.emplace_back(t, tehai_full[t]);
        }
        std::sort(ordered.begin(), ordered.end(), [](const auto& l, const auto& r) {
            return l.second > r.second;
        });

        auto seen = tiles_seen_;
        SmallVec<Tile, 5> ura_indicators;
        for (const auto& [t, _] : ordered) {
            const Tile ura_ind = Tile(static_cast<std::uint8_t>(t)).prev();
            while (ura_indicators.size() < dora_indicators_.size()) {
                if (seen[ura_ind.as_usize()] >= 4) break;
                ura_indicators.push_back(ura_ind);
                seen[ura_ind.as_usize()] += 1;
            }
            if (ura_indicators.size() >= dora_indicators_.size()) break;
        }
        max_win_point = agari_points(is_ron, {ura_indicators.begin(), ura_indicators.size()});
    } else {
        max_win_point = agari_points(is_ron, {});
    }

    auto exp_scores = scores_;
    if (is_ron) {
        exp_scores[0] += max_win_point.ron +
                         static_cast<std::int32_t>(kyotaku_) * 1000 +
                         static_cast<std::int32_t>(honba_) * 300;
        exp_scores[target_rel] -= max_win_point.ron + static_cast<std::int32_t>(honba_) * 300;
    } else {
        exp_scores[0] += max_win_point.template tsumo_total<Ruleset>(false) +
                         static_cast<std::int32_t>(kyotaku_) * 1000 +
                         static_cast<std::int32_t>(honba_) * 300;
        const std::int32_t honba_per_opp =
            static_cast<std::int32_t>(honba_) * (Ruleset::is_sanma ? 150 : 100);
        for (std::size_t idx = 1; idx < N; ++idx) {
            if (idx == oya_) {
                exp_scores[idx] -= max_win_point.tsumo_oya + honba_per_opp;
            } else {
                exp_scores[idx] -= max_win_point.tsumo_ko + honba_per_opp;
            }
        }
    }

    if (std::all_of(exp_scores.begin(), exp_scores.end(), [](std::int32_t s) { return s < 30000; })) {
        return true;
    }
    return get_rank(exp_scores) < 3;
}

template <typename Ruleset>
algo::Point PlayerState<Ruleset>::agari_points(bool is_ron, std::span<const Tile> ura_indicators) const {
    if (!((is_ron && last_cans_.can_ron_agari) || last_cans_.can_tsumo_agari)) {
        throw std::runtime_error("cannot agari");
    }

    if (!is_ron && can_w_riichi_) {
        return algo::Point::yakuman(oya_ == 0, 1);
    }

    const std::optional<Tile> win_opt = is_ron ? last_kawa_tile_ : last_self_tsumo_;
    if (!win_opt.has_value()) {
        throw std::runtime_error("cannot find the winning tile");
    }
    const Tile winning_tile = *win_opt;

    std::uint8_t additional_hans = 0;
    if (is_ron) {
        if (riichi_accepted_[0]) ++additional_hans;
        if (is_w_riichi_) ++additional_hans;
        if (at_ippatsu_) ++additional_hans;
        if (tiles_left_ == 0) ++additional_hans;
        if (chankan_chance_) ++additional_hans;
    } else {
        if (riichi_accepted_[0]) ++additional_hans;
        if (is_w_riichi_) ++additional_hans;
        if (at_ippatsu_) ++additional_hans;
        if (is_menzen_) ++additional_hans;
        if (tiles_left_ == 0 && !at_rinshan_) ++additional_hans;
        if (at_rinshan_) ++additional_hans;
    }

    auto tehai_copy = tehai_;
    std::uint8_t final_doras_owned = doras_owned_[0];
    if (is_ron) {
        const std::size_t tid = winning_tile.deaka().as_usize();
        tehai_copy[tid] += 1;
        final_doras_owned = static_cast<std::uint8_t>(final_doras_owned + dora_factor_[tid]);
        if (winning_tile.is_aka()) {
            final_doras_owned += 1;
        }
    }
    if (riichi_accepted_[0]) {
        for (Tile ura : ura_indicators) {
            const Tile next = ura.next();
            std::uint8_t c = tehai_copy[next.as_usize()];
            if (ankan_overview_[0].contains(next)) {
                c += 4;
            }
            final_doras_owned = static_cast<std::uint8_t>(final_doras_owned + c);
        }
    }

    algo::agari::AgariCalculator agari_calc{
        &tehai_copy,
        is_menzen_,
        chis(),
        pons(),
        minkans(),
        ankans(),
        bakaze_.as_u8(),
        jikaze_.as_u8(),
        winning_tile.deaka().as_u8(),
        is_ron,
    };
    const auto agari_res = agari_calc.agari(additional_hans, final_doras_owned);
    if (!agari_res.has_value()) {
        throw std::runtime_error("not a hora hand");
    }
    return agari_res->point(oya_ == 0);
}

template <typename Ruleset>
std::int8_t PlayerState<Ruleset>::real_time_shanten() const noexcept {
    if (!last_cans_.can_discard) {
        return shanten_;
    }
    if (shanten_ > 0) {
        return has_next_shanten_discard_ ? static_cast<std::int8_t>(shanten_ - 1) : shanten_;
    }
    if (last_self_tsumo_.has_value()) {
        return waits_[last_self_tsumo_->deaka().as_usize()] ? -1 : 0;
    }
    return algo::shanten::calc_all(tehai_, tehai_len_div3_);
}

template <typename Ruleset>
std::optional<SinglePlayerTables<Ruleset>> PlayerState<Ruleset>::single_player_tables() const {
    if (tiles_left_ < 4) return std::nullopt;

    const std::int8_t cur_shanten = real_time_shanten();
    if (cur_shanten < 0) return std::nullopt;

    bool can_discard = last_cans_.can_discard;
    std::uint8_t tsumos_left = 0;
    bool calc_haitei = false;
    if (can_discard) {
        tsumos_left = static_cast<std::uint8_t>(tiles_left_ / 4);
        calc_haitei = (tiles_left_ % 4 == 0);
    } else {
        const std::uint8_t target = static_cast<std::uint8_t>(rel(last_cans_.target_actor));
        const std::uint8_t sub = static_cast<std::uint8_t>(4 - target);
        const std::uint8_t left_next = tiles_left_ >= sub ? static_cast<std::uint8_t>(tiles_left_ - sub) : 0;
        tsumos_left = static_cast<std::uint8_t>(left_next / 4);
        calc_haitei = (left_next % 4 == 0);
    }
    if (tsumos_left < 1) return std::nullopt;

    std::uint8_t num_doras_in_fuuro = 0;
    if (!(is_menzen_ && ankan_overview_[0].empty())) {
        std::uint8_t num_doras_in_tehai = 0;
        for (Tile ind : dora_indicators_) {
            num_doras_in_tehai = static_cast<std::uint8_t>(num_doras_in_tehai + tehai_[ind.next().as_usize()]);
        }
        std::uint8_t num_akas = 0;
        for (bool b : akas_in_hand_) {
            if (b) ++num_akas;
        }
        num_doras_in_fuuro = static_cast<std::uint8_t>(doras_owned_[0] - num_doras_in_tehai - num_akas);
    }

    const bool prefer_riichi = (scores_[0] >= 1000);
    const bool calc_double_riichi = can_discard && can_w_riichi_;

    auto tehai_copy = tehai_;
    auto akas_copy = akas_in_hand_;
    const bool is_discard_after_riichi = can_discard && riichi_accepted_[0];
    if (is_discard_after_riichi) {
        const Tile last_tsumo = *last_self_tsumo_;
        tehai_copy[last_tsumo.deaka().as_usize()] -= 1;
        switch (last_tsumo.as_u8()) {
            case tiles::k5mr: akas_copy[0] = false; break;
            case tiles::k5pr: akas_copy[1] = false; break;
            case tiles::k5sr: akas_copy[2] = false; break;
            default: break;
        }
        can_discard = false;
    }

    algo::sp::InitState init_state{
        tehai_copy,
        akas_copy,
        tiles_seen_,
        akas_seen_,
    };
    algo::sp::SPCalculator<Ruleset> sp_calc{
        tehai_len_div3_,
        chis(),
        pons(),
        minkans(),
        ankans(),
        bakaze_.as_u8(),
        jikaze_.as_u8(),
        is_menzen_,
        num_doras_in_fuuro,
        {dora_indicators_.begin(), dora_indicators_.size()},
        calc_double_riichi,
        calc_haitei,
        prefer_riichi,
        true,
        false,
        false,
        false,
    };

    auto max_ev_table = sp_calc.calc(init_state, can_discard, tsumos_left, cur_shanten);
    if (is_discard_after_riichi && !max_ev_table.empty()) {
        max_ev_table[0].tile = *last_self_tsumo_;
    }
    return SinglePlayerTables<Ruleset>{std::move(max_ev_table)};
}

template <typename Ruleset>
std::string PlayerState<Ruleset>::brief_info() const {
    std::ostringstream oss;
    oss << "player (abs): " << static_cast<int>(player_id_) << "\n"
        << "oya (rel): " << static_cast<int>(oya_) << "\n"
        << "kyoku: " << bakaze_.to_string() << static_cast<int>(kyoku_ + 1) << "-" << static_cast<int>(honba_) << "\n"
        << "turn: " << static_cast<int>(at_turn_) << "\n"
        << "jikaze: " << jikaze_.to_string() << "\n"
        << "score (rel): [";
    for (std::size_t i = 0; i < N; ++i) {
        if (i > 0) oss << ", ";
        oss << scores_[i];
    }
    oss << "]\n"
        << "tehai: " << tiles_to_string(tehai_, akas_in_hand_) << "\n"
        << "tehai len: " << static_cast<int>(tehai_len_div3_) << "\n"
        << "shanten: " << static_cast<int>(shanten_) << " (actual: " << static_cast<int>(real_time_shanten()) << ")\n"
        << "furiten: " << (at_furiten_ ? "true" : "false") << "\n"
        << "waits: [";
    bool first_w = true;
    for (std::size_t i = 0; i < 34; ++i) {
        if (waits_[i]) {
            if (!first_w) oss << ", ";
            first_w = false;
            oss << Tile(static_cast<std::uint8_t>(i)).to_string();
        }
    }
    oss << "]\n"
        << "doras seen: " << static_cast<int>(doras_seen_) << "\n"
        << "action candidates: " << last_cans_.template repr<Ruleset>() << "\n"
        << "last self tsumo: " << (last_self_tsumo_ ? last_self_tsumo_->to_string() : "None") << "\n"
        << "last kawa tile: " << (last_kawa_tile_ ? last_kawa_tile_->to_string() : "None") << "\n"
        << "tiles left: " << static_cast<int>(tiles_left_);
    return oss.str();
}

template <typename Ruleset>
std::pair<std::vector<float>, std::array<std::uint8_t, Ruleset::action_space>>
PlayerState<Ruleset>::encode_obs(std::uint32_t version, bool at_kan_select) const {
    return ObsEncoder<Ruleset>::encode(*this, version, at_kan_select);
}

template class PlayerState<FourPlayer>;
template class PlayerState<ThreePlayer>;

}  // namespace libriichi::state
