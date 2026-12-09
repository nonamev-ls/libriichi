#pragma once

#include <cstdint>
#include <string>

namespace libriichi::state {

struct ActionCandidate {
    bool can_discard = false;
    bool can_chi_low = false;
    bool can_chi_mid = false;
    bool can_chi_high = false;
    bool can_pon = false;
    bool can_daiminkan = false;
    bool can_kakan = false;
    bool can_ankan = false;
    bool can_riichi = false;
    bool can_tsumo_agari = false;
    bool can_ron_agari = false;
    bool can_ryukyoku = false;
    bool can_nukidora = false;
    std::uint8_t target_actor = 0;

    [[nodiscard]] constexpr bool can_chi() const noexcept {
        return can_chi_low || can_chi_mid || can_chi_high;
    }
    [[nodiscard]] constexpr bool can_kan() const noexcept {
        return can_daiminkan || can_kakan || can_ankan;
    }
    [[nodiscard]] constexpr bool can_agari() const noexcept {
        return can_tsumo_agari || can_ron_agari;
    }
    [[nodiscard]] constexpr bool can_pass() const noexcept {
        return can_chi() || can_pon || can_daiminkan || can_ron_agari;
    }
    template <typename Ruleset>
    [[nodiscard]] constexpr bool can_act() const noexcept {
        const bool base = can_discard || can_chi() || can_pon || can_kan() ||
                          can_riichi || can_agari() || can_ryukyoku;
        if constexpr (Ruleset::is_sanma) {
            return base || can_nukidora;
        } else {
            return base;
        }
    }

    template <typename Ruleset>
    [[nodiscard]] std::string repr() const {
        auto b = [](bool v) { return v ? "true" : "false"; };
        std::string s = "ActionCandidate { can_discard: ";
        s += b(can_discard);
        s += ", can_chi_low: "; s += b(can_chi_low);
        s += ", can_chi_mid: "; s += b(can_chi_mid);
        s += ", can_chi_high: "; s += b(can_chi_high);
        s += ", can_pon: "; s += b(can_pon);
        s += ", can_daiminkan: "; s += b(can_daiminkan);
        s += ", can_kakan: "; s += b(can_kakan);
        s += ", can_ankan: "; s += b(can_ankan);
        s += ", can_riichi: "; s += b(can_riichi);
        s += ", can_tsumo_agari: "; s += b(can_tsumo_agari);
        s += ", can_ron_agari: "; s += b(can_ron_agari);
        s += ", can_ryukyoku: "; s += b(can_ryukyoku);
        if constexpr (Ruleset::is_sanma) {
            s += ", can_nukidora: "; s += b(can_nukidora);
        }
        s += ", target_actor: "; s += std::to_string(target_actor);
        s += " }";
        return s;
    }
};

}  // namespace libriichi::state
