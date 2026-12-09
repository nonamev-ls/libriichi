#pragma once

#include "libriichi/ruleset.hpp"
#include "libriichi/tile.hpp"

#include <array>
#include <optional>
#include <string>

namespace libriichi::state {

struct Sutehai {
    Tile tile;
    bool is_dora = false;
    bool is_tedashi = false;
    bool is_riichi = false;

    [[nodiscard]] std::string to_string() const {
        std::string s(tile.to_string());
        if (is_dora) s.push_back('!');
        if (!is_tedashi) s.push_back('^');
        if (is_riichi) s.push_back('|');
        return s;
    }
};

struct ChiPon {
    std::array<Tile, 2> consumed{};
    Tile target_tile;

    [[nodiscard]] std::string to_string() const {
        std::string s("(");
        s += consumed[0].to_string();
        s += consumed[1].to_string();
        s.push_back('+');
        s += target_tile.to_string();
        s.push_back(')');
        return s;
    }
};

struct KawaItem {
    std::optional<ChiPon> chi_pon;
    SmallVec<Tile, 4> kan;
    Sutehai sutehai;

    [[nodiscard]] std::string to_string() const {
        std::string s;
        if (!kan.empty()) {
            s.push_back('{');
            for (Tile t : kan) s += t.to_string();
            s.push_back('}');
        }
        if (chi_pon.has_value()) {
            s += chi_pon->to_string();
        }
        s += sutehai.to_string();
        return s;
    }
};

}  // namespace libriichi::state
