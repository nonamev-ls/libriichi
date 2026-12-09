#include "libriichi/tile.hpp"

#include <array>

namespace libriichi {

namespace {

constexpr std::array<std::string_view, tiles::kNumTileStrings> kMjaiPaiStrings = {
    "1m", "2m", "3m", "4m", "5m", "6m", "7m", "8m", "9m",
    "1p", "2p", "3p", "4p", "5p", "6p", "7p", "8p", "9p",
    "1s", "2s", "3s", "4s", "5s", "6s", "7s", "8s", "9s",
    "E", "S", "W", "N", "P", "F", "C",
    "5mr", "5pr", "5sr",
    "?",
};

constexpr std::array<std::uint8_t, tiles::kNumTileStrings> kDiscardPriorities = {
    6, 5, 4, 3, 2, 3, 4, 5, 6,
    6, 5, 4, 3, 2, 3, 4, 5, 6,
    6, 5, 4, 3, 2, 3, 4, 5, 6,
    7, 7, 7, 7, 7, 7, 7,
    1, 1, 1,
    0,
};

}  // namespace

std::optional<Tile> Tile::from_id(std::size_t id) noexcept {
    if (id >= tiles::kNumTileStrings) {
        return std::nullopt;
    }
    return Tile(static_cast<std::uint8_t>(id));
}

std::optional<Tile> Tile::from_string(std::string_view s) noexcept {
    if (s.size() == 1) {
        switch (s[0]) {
            case 'E': return Tile(tiles::kE);
            case 'S': return Tile(tiles::kS);
            case 'W': return Tile(tiles::kW);
            case 'N': return Tile(tiles::kN);
            case 'P': return Tile(tiles::kP);
            case 'F': return Tile(tiles::kF);
            case 'C': return Tile(tiles::kC);
            case '?': return Tile(tiles::kUnknown);
            default: return std::nullopt;
        }
    }
    if (s.size() == 2) {
        const char num = s[0];
        if (num < '1' || num > '9') return std::nullopt;
        const std::uint8_t offset = static_cast<std::uint8_t>(num - '1');
        switch (s[1]) {
            case 'm': return Tile(offset);
            case 'p': return Tile(static_cast<std::uint8_t>(9 + offset));
            case 's': return Tile(static_cast<std::uint8_t>(18 + offset));
            default: return std::nullopt;
        }
    }
    if (s.size() == 3 && s[0] == '5' && s[2] == 'r') {
        switch (s[1]) {
            case 'm': return Tile(tiles::k5mr);
            case 'p': return Tile(tiles::k5pr);
            case 's': return Tile(tiles::k5sr);
            default: return std::nullopt;
        }
    }
    return std::nullopt;
}

int Tile::cmp_discard_priority(Tile other) const noexcept {
    const std::uint8_t lp = kDiscardPriorities[id_];
    const std::uint8_t rp = kDiscardPriorities[other.id_];
    if (lp != rp) {
        return lp < rp ? -1 : 1;
    }
    if (other.id_ != id_) {
        return other.id_ < id_ ? -1 : 1;
    }
    return 0;
}

std::string_view Tile::to_string() const noexcept {
    if (id_ >= tiles::kNumTileStrings) {
        return "?";
    }
    return kMjaiPaiStrings[id_];
}

}  // namespace libriichi
