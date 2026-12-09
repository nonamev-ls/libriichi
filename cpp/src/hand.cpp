#include "libriichi/hand.hpp"
#include "libriichi/tile.hpp"

#include <stdexcept>
#include <vector>

namespace libriichi {

std::array<std::uint8_t, 37> hand_with_aka(std::string_view s) {
    for (unsigned char c : s) {
        if (c >= 0x80) {
            throw std::runtime_error("hand contains non-ascii content");
        }
    }

    std::array<std::uint8_t, 37> ret{};
    std::vector<std::size_t> stack;
    for (char c : s) {
        if (c >= '0' && c <= '9') {
            stack.push_back(static_cast<std::size_t>(c - '0'));
        } else if (c == 'm' || c == 'p' || c == 's' || c == 'z') {
            for (std::size_t t : stack) {
                std::size_t idx = 0;
                if (t == 0) {
                    if (c == 'm') idx = tiles::k5mr;
                    else if (c == 'p') idx = tiles::k5pr;
                    else if (c == 's') idx = tiles::k5sr;
                    else throw std::runtime_error("unexpected 0z in hand");
                } else {
                    std::size_t kind = 0;
                    if (c == 'm') kind = 0;
                    else if (c == 'p') kind = 1;
                    else if (c == 's') kind = 2;
                    else kind = 3;
                    if (kind == 3 && t > 7) {
                        throw std::runtime_error("invalid honor tile in hand");
                    }
                    idx = kind * 9 + (t - 1);
                }
                ret[idx] += 1;
            }
            stack.clear();
        } else if (c == ' ' || c == '\t' || c == '\n' || c == '\r') {
            continue;
        } else {
            throw std::runtime_error(std::string("unexpected byte in hand: ") + c);
        }
    }
    return ret;
}

std::array<std::uint8_t, 34> hand(std::string_view s) {
    auto full = hand_with_aka(s);
    std::array<std::uint8_t, 34> ret{};
    for (std::size_t i = 0; i < 34; ++i) {
        ret[i] = full[i];
    }
    ret[tiles::k5m] += full[tiles::k5mr];
    ret[tiles::k5p] += full[tiles::k5pr];
    ret[tiles::k5s] += full[tiles::k5sr];
    return ret;
}

std::string tiles_to_string(
    const std::array<std::uint8_t, 34>& tiles,
    const std::array<bool, 3>& akas) {
    static constexpr char kSuits[3] = {'m', 'p', 's'};
    std::string suhai;
    for (std::size_t kind = 0; kind < 3; ++kind) {
        std::string partial;
        for (std::size_t num = 0; num < 9; ++num) {
            const std::uint8_t count = tiles[kind * 9 + num];
            if (count == 0) continue;
            const char digit = static_cast<char>('1' + num);
            if (num == 4 && akas[kind]) {
                partial.push_back('0');
                partial.append(static_cast<std::size_t>(count - 1), digit);
            } else {
                partial.append(static_cast<std::size_t>(count), digit);
            }
        }
        if (!partial.empty()) {
            partial.push_back(kSuits[kind]);
            if (!suhai.empty()) suhai.push_back(' ');
            suhai += partial;
        }
    }

    std::string jihai;
    for (std::size_t num = 0; num < 7; ++num) {
        const std::uint8_t count = tiles[27 + num];
        if (count > 0) {
            jihai.append(static_cast<std::size_t>(count), static_cast<char>('1' + num));
        }
    }

    if (jihai.empty()) {
        return suhai;
    }
    if (suhai.empty()) {
        return jihai + "z";
    }
    return suhai + " " + jihai + "z";
}

}  // namespace libriichi
