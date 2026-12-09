#include "libriichi/algo/shanten.hpp"
#include "libriichi/tile.hpp"

#include <algorithm>
#include <array>
#include <cassert>
#include <mutex>
#include <stdexcept>
#include <vector>

namespace libriichi::algo::shanten {

namespace {

using Entry = std::array<std::uint8_t, 10>;

std::vector<Entry> g_jihai_table;
std::vector<Entry> g_suhai_table;
std::once_flag g_init_flag;
bool g_initialized = false;

std::vector<Entry> unpack_table(std::span<const std::uint8_t> raw, std::size_t expected_entries) {
    if (raw.size() != expected_entries * 5) {
        throw std::runtime_error("unexpected shanten table byte size");
    }
    std::vector<Entry> out(expected_entries);
    for (std::size_t idx = 0; idx < expected_entries; ++idx) {
        const std::size_t base = idx * 5;
        Entry& e = out[idx];
        for (std::size_t k = 0; k < 5; ++k) {
            const std::uint8_t b = raw[base + k];
            e[k * 2] = static_cast<std::uint8_t>(b & 0x0F);
            e[k * 2 + 1] = static_cast<std::uint8_t>((b >> 4) & 0x0F);
        }
    }
    return out;
}

void add_suhai(Entry& lhs, std::size_t index, std::size_t m) noexcept {
    const Entry tab = index < g_suhai_table.size() ? g_suhai_table[index] : Entry{};

    for (std::size_t j = 5 + m;; --j) {
        std::uint8_t sht = static_cast<std::uint8_t>(
            std::min(lhs[j] + tab[0], lhs[0] + tab[j]));
        for (std::size_t k = 5; k < j; ++k) {
            sht = static_cast<std::uint8_t>(
                std::min<int>(sht, std::min(lhs[k] + tab[j - k], lhs[j - k] + tab[k])));
        }
        lhs[j] = sht;
        if (j == 5) break;
    }

    for (std::size_t j = m;; --j) {
        std::uint8_t sht = static_cast<std::uint8_t>(lhs[j] + tab[0]);
        for (std::size_t k = 0; k < j; ++k) {
            sht = static_cast<std::uint8_t>(std::min<int>(sht, lhs[k] + tab[j - k]));
        }
        lhs[j] = sht;
        if (j == 0) break;
    }
}

void add_jihai(Entry& lhs, std::size_t index, std::size_t m) noexcept {
    const Entry tab = index < g_jihai_table.size() ? g_jihai_table[index] : Entry{};
    const std::size_t j = m + 5;
    std::uint8_t sht = static_cast<std::uint8_t>(
        std::min(lhs[j] + tab[0], lhs[0] + tab[j]));
    for (std::size_t k = 5; k < j; ++k) {
        sht = static_cast<std::uint8_t>(
            std::min<int>(sht, std::min(lhs[k] + tab[j - k], lhs[j - k] + tab[k])));
    }
    lhs[j] = sht;
}

std::size_t sum_tiles(const std::uint8_t* ptr, std::size_t count) noexcept {
    std::size_t acc = 0;
    for (std::size_t i = 0; i < count; ++i) {
        acc = acc * 5 + ptr[i];
    }
    return acc;
}

}  // namespace

void init_tables(
    std::span<const std::uint8_t> raw_suhai_bytes,
    std::span<const std::uint8_t> raw_jihai_bytes) {
    std::call_once(g_init_flag, [&]() {
        g_suhai_table = unpack_table(raw_suhai_bytes, kSuhaiTableSize);
        g_jihai_table = unpack_table(raw_jihai_bytes, kJihaiTableSize);
        g_initialized = true;
    });
}

bool is_initialized() noexcept {
    return g_initialized;
}

std::int8_t calc_normal(const std::array<std::uint8_t, 34>& tiles, std::uint8_t len_div3) noexcept {
    assert(g_initialized);
    assert(len_div3 <= 4);
    const std::size_t m = len_div3;
    const std::size_t idx0 = sum_tiles(tiles.data(), 9);
    Entry ret = idx0 < g_suhai_table.size() ? g_suhai_table[idx0] : Entry{};
    add_suhai(ret, sum_tiles(tiles.data() + 9, 9), m);
    add_suhai(ret, sum_tiles(tiles.data() + 18, 9), m);
    add_jihai(ret, sum_tiles(tiles.data() + 27, 7), m);
    return static_cast<std::int8_t>(ret[5 + m]) - 1;
}

std::int8_t calc_chitoi(const std::array<std::uint8_t, 34>& tiles) noexcept {
    int pairs = 0;
    int kinds = 0;
    for (std::uint8_t c : tiles) {
        if (c > 0) {
            ++kinds;
            if (c >= 2) ++pairs;
        }
    }
    const int redunct = kinds < 7 ? (7 - kinds) : 0;
    return static_cast<std::int8_t>(7 - pairs + redunct - 1);
}

std::int8_t calc_kokushi(const std::array<std::uint8_t, 34>& tiles) noexcept {
    static constexpr std::array<std::uint8_t, 13> kYaokyuu = {
        tiles::k1m, tiles::k9m, tiles::k1p, tiles::k9p, tiles::k1s, tiles::k9s,
        tiles::kE, tiles::kS, tiles::kW, tiles::kN, tiles::kP, tiles::kF, tiles::kC,
    };
    int pairs = 0;
    int kinds = 0;
    for (std::uint8_t idx : kYaokyuu) {
        const std::uint8_t c = tiles[idx];
        if (c > 0) {
            ++kinds;
            if (c >= 2) ++pairs;
        }
    }
    const int redunct = pairs > 0 ? 1 : 0;
    return static_cast<std::int8_t>(14 - kinds - redunct - 1);
}

std::int8_t calc_all(const std::array<std::uint8_t, 34>& tiles, std::uint8_t len_div3) noexcept {
    std::int8_t s = calc_normal(tiles, len_div3);
    if (s <= 0 || len_div3 < 4) {
        return s;
    }
    s = std::min(s, calc_chitoi(tiles));
    if (s > 0) {
        s = std::min(s, calc_kokushi(tiles));
    }
    return s;
}

}  // namespace libriichi::algo::shanten
