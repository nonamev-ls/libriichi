#include "libriichi/algo/agari.hpp"
#include "libriichi/algo/shanten.hpp"

#include <algorithm>
#include <cassert>
#include <mutex>
#include <stdexcept>
#include <vector>

namespace libriichi::algo::agari {

namespace {

struct Div {
    std::uint8_t pair_idx = 0;
    SmallVec<std::uint8_t, 4> kotsu_idxs;
    SmallVec<std::uint8_t, 4> shuntsu_idxs;
    bool has_chitoi = false;
    bool has_chuuren = false;
    bool has_ittsuu = false;
    bool has_ryanpeikou = false;
    bool has_ipeikou = false;

    static Div from_u32(std::uint32_t v) {
        Div d;
        d.pair_idx = static_cast<std::uint8_t>((v >> 6) & 0b1111);
        const std::uint32_t kotsu_count = v & 0b111;
        for (std::uint32_t i = 0; i < kotsu_count; ++i) {
            d.kotsu_idxs.push_back(static_cast<std::uint8_t>((v >> (10 + i * 4)) & 0b1111));
        }
        const std::uint32_t shuntsu_count = (v >> 3) & 0b111;
        for (std::uint32_t i = kotsu_count; i < kotsu_count + shuntsu_count; ++i) {
            d.shuntsu_idxs.push_back(static_cast<std::uint8_t>((v >> (10 + i * 4)) & 0b1111));
        }
        d.has_chitoi = ((v >> 26) & 0b1) == 1;
        d.has_chuuren = ((v >> 27) & 0b1) == 1;
        d.has_ittsuu = ((v >> 28) & 0b1) == 1;
        d.has_ryanpeikou = ((v >> 29) & 0b1) == 1;
        d.has_ipeikou = ((v >> 30) & 0b1) == 1;
        return d;
    }
};

using DivList = SmallVec<Div, 4>;

struct HashSlot {
    std::uint32_t key = 0;
    DivList divs;
    bool occupied = false;
};

constexpr std::size_t kTableSlots = 32768;  // power of 2 > 9362 * 3
std::vector<HashSlot> g_table;
std::once_flag g_init_flag;
bool g_initialized = false;

inline std::size_t hash_key(std::uint32_t k) noexcept {
    std::uint32_t h = k * 2654435761u;
    h ^= h >> 16;
    return static_cast<std::size_t>(h) & (kTableSlots - 1);
}

const DivList* lookup_divs(std::uint32_t key) noexcept {
    assert(g_initialized);
    std::size_t slot = hash_key(key);
    while (g_table[slot].occupied) {
        if (g_table[slot].key == key) {
            return &g_table[slot].divs;
        }
        slot = (slot + 1) & (kTableSlots - 1);
    }
    return nullptr;
}

std::uint32_t read_u32_le(std::span<const std::uint8_t> data, std::size_t& pos) {
    if (pos + 4 > data.size()) {
        throw std::runtime_error("truncated agari table");
    }
    const std::uint32_t v =
        static_cast<std::uint32_t>(data[pos]) |
        (static_cast<std::uint32_t>(data[pos + 1]) << 8) |
        (static_cast<std::uint32_t>(data[pos + 2]) << 16) |
        (static_cast<std::uint32_t>(data[pos + 3]) << 24);
    pos += 4;
    return v;
}

std::pair<std::array<std::uint8_t, 14>, std::uint32_t> get_tile14_and_key(
    const std::array<std::uint8_t, 34>& tiles) noexcept {
    std::array<std::uint8_t, 14> tile14{};
    std::size_t tile14_idx = 0;
    std::uint32_t key = 0;
    int bit_idx = -1;
    bool prev_in_hand = false;

    for (std::size_t kind = 0; kind < 3; ++kind) {
        for (std::size_t num = 0; num < 9; ++num) {
            const std::uint8_t c = tiles[kind * 9 + num];
            if (c > 0) {
                prev_in_hand = true;
                tile14[tile14_idx++] = static_cast<std::uint8_t>(kind * 9 + num);
                bit_idx += 1;
                if (c == 2) {
                    key |= (0b11u << bit_idx);
                    bit_idx += 2;
                } else if (c == 3) {
                    key |= (0b1111u << bit_idx);
                    bit_idx += 4;
                } else if (c == 4) {
                    key |= (0b111111u << bit_idx);
                    bit_idx += 6;
                }
            } else if (prev_in_hand) {
                prev_in_hand = false;
                key |= (0b1u << bit_idx);
                bit_idx += 1;
            }
        }
        if (prev_in_hand) {
            prev_in_hand = false;
            key |= (0b1u << bit_idx);
            bit_idx += 1;
        }
    }

    for (std::size_t tid = 27; tid < 34; ++tid) {
        const std::uint8_t c = tiles[tid];
        if (c > 0) {
            tile14[tile14_idx++] = static_cast<std::uint8_t>(tid);
            bit_idx += 1;
            if (c == 2) {
                key |= (0b11u << bit_idx);
                bit_idx += 2;
            } else if (c == 3) {
                key |= (0b1111u << bit_idx);
                bit_idx += 4;
            } else if (c == 4) {
                key |= (0b111111u << bit_idx);
                bit_idx += 6;
            }
            key |= (0b1u << bit_idx);
            bit_idx += 1;
        }
    }

    return {tile14, key};
}

class DivWorker {
public:
    DivWorker(const AgariCalculator& calc, const std::array<std::uint8_t, 14>& tile14, const Div& div)
        : sup_(calc),
          tile14_(tile14),
          div_(div),
          pair_tile_(tile14[div.pair_idx]) {
        for (std::uint8_t idx : div.kotsu_idxs) {
            menzen_kotsu_.push_back(tile14[idx]);
        }
        for (std::uint8_t idx : div.shuntsu_idxs) {
            menzen_shuntsu_.push_back(tile14[idx]);
        }
        winning_tile_makes_minkou_ = compute_winning_tile_makes_minkou();
    }

    std::uint8_t calc_fu(bool has_pinfu) const noexcept {
        if (div_.has_chitoi) {
            return 25;
        }
        int fu = 20;

        for (std::uint8_t t : menzen_kotsu_) {
            const bool is_minkou = winning_tile_makes_minkou_ && t == sup_.winning_tile;
            const bool yaokyuu = Tile(t).is_yaokyuu();
            if (!is_minkou && yaokyuu) fu += 8;
            else if (!is_minkou || yaokyuu) fu += 4;
            else fu += 2;
        }
        for (std::uint8_t t : sup_.pons) {
            fu += Tile(t).is_yaokyuu() ? 4 : 2;
        }
        for (std::uint8_t t : sup_.ankans) {
            fu += Tile(t).is_yaokyuu() ? 32 : 16;
        }
        for (std::uint8_t t : sup_.minkans) {
            fu += Tile(t).is_yaokyuu() ? 16 : 8;
        }

        if (pair_tile_ == tiles::kP || pair_tile_ == tiles::kF || pair_tile_ == tiles::kC) {
            fu += 2;
        } else {
            if (pair_tile_ == sup_.bakaze) fu += 2;
            if (pair_tile_ == sup_.jikaze) fu += 2;
        }

        if (fu == 20) {
            if (!sup_.is_menzen) return 30;
            if (has_pinfu) return sup_.is_ron ? 30 : 20;
            return sup_.is_ron ? 40 : 30;
        }

        if (!sup_.is_ron) {
            fu += 2;
        } else if (sup_.is_menzen) {
            fu += 10;
        }

        if (!winning_tile_makes_minkou_) {
            if (pair_tile_ == sup_.winning_tile) {
                fu += 2;
            } else {
                for (std::uint8_t s : menzen_shuntsu_) {
                    if (s + 1 == sup_.winning_tile ||
                        (s % 9 == 0 && s + 2 == sup_.winning_tile) ||
                        (s % 9 == 6 && s == sup_.winning_tile)) {
                        fu += 2;
                        break;
                    }
                }
            }
        }

        return static_cast<std::uint8_t>(((fu - 1) / 10 + 1) * 10);
    }

    template <bool ReturnIfAny>
    std::optional<Agari> search_yakus() const noexcept {
        std::uint8_t han = 0;
        std::uint8_t yakuman = 0;

        bool has_pinfu = false;
        if (menzen_shuntsu_.size() == 4 &&
            pair_tile_ != tiles::kP && pair_tile_ != tiles::kF && pair_tile_ != tiles::kC &&
            pair_tile_ != sup_.bakaze && pair_tile_ != sup_.jikaze) {
            for (std::uint8_t s : menzen_shuntsu_) {
                const std::uint8_t num = static_cast<std::uint8_t>(s % 9 + 1);
                if ((num <= 6 && s == sup_.winning_tile) ||
                    (num >= 2 && s + 2 == sup_.winning_tile)) {
                    has_pinfu = true;
                    break;
                }
            }
        }

        auto make_ret = [&]() -> std::optional<Agari> {
            if (yakuman > 0) return Agari::yakuman(yakuman);
            if (han > 0) {
                const std::uint8_t fu = (ReturnIfAny || han >= 5) ? 0 : calc_fu(has_pinfu);
                return Agari::normal(fu, han);
            }
            return std::nullopt;
        };

        if (has_pinfu) {
            han += 1;
            if constexpr (ReturnIfAny) return make_ret();
        }
        if (div_.has_chitoi) {
            han += 2;
            if constexpr (ReturnIfAny) return make_ret();
        }
        if (div_.has_ryanpeikou) {
            han += 3;
            if constexpr (ReturnIfAny) return make_ret();
        }
        if (div_.has_chuuren) {
            yakuman += 1;
            if constexpr (ReturnIfAny) return make_ret();
        }

        bool has_tanyao = true;
        if (div_.has_chitoi) {
            for (std::size_t i = 0; i < 7; ++i) {
                const std::uint8_t t = tile14_[i];
                const std::uint8_t kind = t / 9;
                const std::uint8_t num = t % 9;
                if (!(kind < 3 && num > 0 && num < 8)) {
                    has_tanyao = false;
                    break;
                }
            }
        } else {
            auto check_shuntsu = [&](std::uint8_t s) {
                const std::uint8_t num = s % 9;
                if (!(num > 0 && num < 6)) has_tanyao = false;
            };
            auto check_kotsu = [&](std::uint8_t k) {
                const std::uint8_t kind = k / 9;
                const std::uint8_t num = k % 9;
                if (!(kind < 3 && num > 0 && num < 8)) has_tanyao = false;
            };
            for (std::uint8_t s : menzen_shuntsu_) if (has_tanyao) check_shuntsu(s);
            for (std::uint8_t s : sup_.chis) if (has_tanyao) check_shuntsu(s);
            for (std::uint8_t k : menzen_kotsu_) if (has_tanyao) check_kotsu(k);
            for (std::uint8_t k : sup_.pons) if (has_tanyao) check_kotsu(k);
            for (std::uint8_t k : sup_.minkans) if (has_tanyao) check_kotsu(k);
            for (std::uint8_t k : sup_.ankans) if (has_tanyao) check_kotsu(k);
            if (has_tanyao) check_kotsu(pair_tile_);
        }
        if (has_tanyao) {
            han += 1;
            if constexpr (ReturnIfAny) return make_ret();
        }

        const bool has_toitoi = !div_.has_chitoi && menzen_shuntsu_.empty() && sup_.chis.empty();
        if (has_toitoi) {
            han += 2;
            if constexpr (ReturnIfAny) return make_ret();
        }

        int isou_kind = -1;
        bool has_jihai = false;
        bool is_chinitsu_or_honitsu = true;
        auto check_isou = [&](std::uint8_t m) -> bool {
            const int kind = m / 9;
            if (kind >= 3) {
                has_jihai = true;
                return true;
            }
            if (isou_kind >= 0) {
                if (isou_kind != kind) {
                    is_chinitsu_or_honitsu = false;
                    return false;
                }
            } else {
                isou_kind = kind;
            }
            return true;
        };
        if (div_.has_chitoi) {
            for (std::size_t i = 0; i < 7; ++i) {
                if (!check_isou(tile14_[i])) break;
            }
        } else {
            bool cont = true;
            for (std::uint8_t k : menzen_kotsu_) { if (!check_isou(k)) { cont = false; break; } }
            if (cont) for (std::uint8_t k : sup_.pons) { if (!check_isou(k)) { cont = false; break; } }
            if (cont) for (std::uint8_t k : sup_.minkans) { if (!check_isou(k)) { cont = false; break; } }
            if (cont) for (std::uint8_t k : sup_.ankans) { if (!check_isou(k)) { cont = false; break; } }
            if (cont) for (std::uint8_t s : menzen_shuntsu_) { if (!check_isou(s)) { cont = false; break; } }
            if (cont) for (std::uint8_t s : sup_.chis) { if (!check_isou(s)) { cont = false; break; } }
            if (cont) check_isou(pair_tile_);
        }
        if (isou_kind < 0) {
            yakuman += 1;
            if constexpr (ReturnIfAny) return make_ret();
        } else if (is_chinitsu_or_honitsu) {
            han += static_cast<std::uint8_t>((has_jihai ? 2 : 5) + (sup_.is_menzen ? 1 : 0));
            if constexpr (ReturnIfAny) return make_ret();
        }

        if (!div_.has_chitoi) {
            // 一盃口
            if (div_.has_ipeikou) {
                han += 1;
                if constexpr (ReturnIfAny) return make_ret();
            } else if (!sup_.ankans.empty() && sup_.is_menzen && menzen_shuntsu_.size() >= 2) {
                std::array<std::uint8_t, 3> marks{};
                bool ipeikou = false;
                for (std::uint8_t t : menzen_shuntsu_) {
                    const std::size_t kind = t / 9;
                    const std::uint8_t num = t % 9;
                    if (((marks[kind] >> num) & 1u) != 0) {
                        ipeikou = true;
                        break;
                    }
                    marks[kind] |= static_cast<std::uint8_t>(1u << num);
                }
                if (ipeikou) {
                    han += 1;
                    if constexpr (ReturnIfAny) return make_ret();
                }
            }

            // 一気通貫
            if (sup_.is_menzen && div_.has_ittsuu) {
                han += 2;
                if constexpr (ReturnIfAny) return make_ret();
            } else if (sup_.chis.empty() && div_.has_ittsuu) {
                han += 1;
                if constexpr (ReturnIfAny) return make_ret();
            } else if (menzen_shuntsu_.size() + sup_.chis.size() >= 3) {
                std::array<std::uint8_t, 3> kinds{};
                auto mark_ittsuu = [&](std::uint8_t s) {
                    const std::size_t kind = s / 9;
                    const std::uint8_t num = s % 9;
                    if (num == 0) kinds[kind] |= 0b001;
                    else if (num == 3) kinds[kind] |= 0b010;
                    else if (num == 6) kinds[kind] |= 0b100;
                };
                for (std::uint8_t s : menzen_shuntsu_) mark_ittsuu(s);
                for (std::uint8_t s : sup_.chis) mark_ittsuu(s);
                if (kinds[0] == 0b111 || kinds[1] == 0b111 || kinds[2] == 0b111) {
                    han += 1;
                    if constexpr (ReturnIfAny) return make_ret();
                }
            }

            // 三色同順 / 三色同刻
            std::array<std::uint8_t, 9> s_counter{};
            for (std::uint8_t s : menzen_shuntsu_) s_counter[s % 9] |= static_cast<std::uint8_t>(1u << (s / 9));
            for (std::uint8_t s : sup_.chis) s_counter[s % 9] |= static_cast<std::uint8_t>(1u << (s / 9));
            if (std::find(s_counter.begin(), s_counter.end(), 0b111) != s_counter.end()) {
                han += sup_.is_menzen ? 2 : 1;
                if constexpr (ReturnIfAny) return make_ret();
            } else {
                std::array<std::uint8_t, 9> k_counter{};
                auto mark_k = [&](std::uint8_t k) {
                    const std::uint8_t kind = k / 9;
                    if (kind < 3) {
                        k_counter[k % 9] |= static_cast<std::uint8_t>(1u << kind);
                    }
                };
                for (std::uint8_t k : menzen_kotsu_) mark_k(k);
                for (std::uint8_t k : sup_.pons) mark_k(k);
                for (std::uint8_t k : sup_.minkans) mark_k(k);
                for (std::uint8_t k : sup_.ankans) mark_k(k);
                if (std::find(k_counter.begin(), k_counter.end(), 0b111) != k_counter.end()) {
                    han += 2;
                    if constexpr (ReturnIfAny) return make_ret();
                }
            }

            const std::size_t ankous_count =
                sup_.ankans.size() + menzen_kotsu_.size() - (winning_tile_makes_minkou_ ? 1 : 0);
            if (ankous_count == 4) {
                yakuman += 1;
                if constexpr (ReturnIfAny) return make_ret();
            } else if (ankous_count == 3) {
                han += 2;
                if constexpr (ReturnIfAny) return make_ret();
            }

            const std::size_t kans_count = sup_.ankans.size() + sup_.minkans.size();
            if (kans_count == 4) {
                yakuman += 1;
                if constexpr (ReturnIfAny) return make_ret();
            } else if (kans_count == 3) {
                han += 2;
                if constexpr (ReturnIfAny) return make_ret();
            }

            auto is_green_kotsu = [](std::uint8_t k) {
                return k == tiles::k2s || k == tiles::k3s || k == tiles::k4s ||
                       k == tiles::k6s || k == tiles::k8s || k == tiles::kF;
            };
            bool has_ryuisou = is_green_kotsu(pair_tile_);
            for (std::uint8_t k : menzen_kotsu_) if (!is_green_kotsu(k)) has_ryuisou = false;
            for (std::uint8_t k : sup_.pons) if (!is_green_kotsu(k)) has_ryuisou = false;
            for (std::uint8_t k : sup_.minkans) if (!is_green_kotsu(k)) has_ryuisou = false;
            for (std::uint8_t k : sup_.ankans) if (!is_green_kotsu(k)) has_ryuisou = false;
            for (std::uint8_t s : menzen_shuntsu_) if (s != tiles::k2s) has_ryuisou = false;
            for (std::uint8_t s : sup_.chis) if (s != tiles::k2s) has_ryuisou = false;
            if (has_ryuisou) {
                yakuman += 1;
                if constexpr (ReturnIfAny) return make_ret();
            }

            if (!has_tanyao) {
                std::array<bool, 7> jihai{};
                auto mark_j = [&](std::uint8_t k) {
                    if (k >= 27) jihai[k - 27] = true;
                };
                for (std::uint8_t k : menzen_kotsu_) mark_j(k);
                for (std::uint8_t k : sup_.pons) mark_j(k);
                for (std::uint8_t k : sup_.minkans) mark_j(k);
                for (std::uint8_t k : sup_.ankans) mark_j(k);

                if (jihai[sup_.bakaze - 27]) {
                    han += 1;
                    if constexpr (ReturnIfAny) return make_ret();
                }
                if (jihai[sup_.jikaze - 27]) {
                    han += 1;
                    if constexpr (ReturnIfAny) return make_ret();
                }

                const std::uint8_t sangens = static_cast<std::uint8_t>(
                    (jihai[4] ? 1 : 0) + (jihai[5] ? 1 : 0) + (jihai[6] ? 1 : 0));
                if (sangens > 0) {
                    han += sangens;
                    if constexpr (ReturnIfAny) return make_ret();
                    if (sangens == 3) {
                        yakuman += 1;
                        if constexpr (ReturnIfAny) return make_ret();
                    } else if (sangens == 2 &&
                               (pair_tile_ == tiles::kP || pair_tile_ == tiles::kF || pair_tile_ == tiles::kC)) {
                        han += 2;
                        if constexpr (ReturnIfAny) return make_ret();
                    }
                }

                const int winds = (jihai[0] ? 1 : 0) + (jihai[1] ? 1 : 0) +
                                  (jihai[2] ? 1 : 0) + (jihai[3] ? 1 : 0);
                if (winds == 4) {
                    yakuman += 1;
                    if constexpr (ReturnIfAny) return make_ret();
                } else if (winds == 3 &&
                           (pair_tile_ == tiles::kE || pair_tile_ == tiles::kS ||
                            pair_tile_ == tiles::kW || pair_tile_ == tiles::kN)) {
                    yakuman += 1;
                    if constexpr (ReturnIfAny) return make_ret();
                }
            }
        }

        if (!has_tanyao) {
            bool has_jihai_y = false;
            auto is_yaokyuu_y = [&](std::uint8_t k) -> bool {
                const std::uint8_t kind = k / 9;
                if (kind >= 3) {
                    has_jihai_y = true;
                    return true;
                }
                const std::uint8_t num = k % 9;
                return num == 0 || num == 8;
            };
            bool ok = true;
            if (div_.has_chitoi) {
                for (std::size_t i = 0; i < 7; ++i) {
                    if (!is_yaokyuu_y(tile14_[i])) { ok = false; break; }
                }
            } else {
                for (std::uint8_t k : menzen_kotsu_) if (ok && !is_yaokyuu_y(k)) ok = false;
                for (std::uint8_t k : sup_.pons) if (ok && !is_yaokyuu_y(k)) ok = false;
                for (std::uint8_t k : sup_.minkans) if (ok && !is_yaokyuu_y(k)) ok = false;
                for (std::uint8_t k : sup_.ankans) if (ok && !is_yaokyuu_y(k)) ok = false;
                if (ok && !is_yaokyuu_y(pair_tile_)) ok = false;
            }
            if (ok) {
                if (div_.has_chitoi || has_toitoi) {
                    if (has_jihai_y) {
                        han += 2;
                    } else {
                        yakuman += 1;
                    }
                    if constexpr (ReturnIfAny) return make_ret();
                } else {
                    bool is_chanta = true;
                    for (std::uint8_t s : menzen_shuntsu_) {
                        const std::uint8_t num = s % 9;
                        if (num != 0 && num != 6) { is_chanta = false; break; }
                    }
                    if (is_chanta) {
                        for (std::uint8_t s : sup_.chis) {
                            const std::uint8_t num = s % 9;
                            if (num != 0 && num != 6) { is_chanta = false; break; }
                        }
                    }
                    if (is_chanta) {
                        han += static_cast<std::uint8_t>((has_jihai_y ? 1 : 2) + (sup_.is_menzen ? 1 : 0));
                        if constexpr (ReturnIfAny) return make_ret();
                    }
                }
            }
        }

        return make_ret();
    }

private:
    bool compute_winning_tile_makes_minkou() const noexcept {
        if (!sup_.is_ron) return false;
        if (!menzen_kotsu_.contains(sup_.winning_tile)) return false;
        if (sup_.winning_tile >= 27) return true;
        const std::uint8_t kind = sup_.winning_tile / 9;
        const std::uint8_t num = sup_.winning_tile % 9;
        const std::uint8_t low = static_cast<std::uint8_t>(kind * 9 + (num >= 2 ? num - 2 : 0));
        const std::uint8_t high = static_cast<std::uint8_t>(kind * 9 + std::min<std::uint8_t>(num, 6));
        for (std::uint8_t t = low; t <= high; ++t) {
            if (menzen_shuntsu_.contains(t)) return false;
        }
        return true;
    }

    const AgariCalculator& sup_;
    const std::array<std::uint8_t, 14>& tile14_;
    const Div& div_;
    std::uint8_t pair_tile_;
    SmallVec<std::uint8_t, 4> menzen_kotsu_;
    SmallVec<std::uint8_t, 4> menzen_shuntsu_;
    bool winning_tile_makes_minkou_ = false;
};

}  // namespace

void init_table(std::span<const std::uint8_t> raw_agari_bytes) {
    std::call_once(g_init_flag, [&]() {
        g_table.assign(kTableSlots, HashSlot{});
        std::size_t pos = 0;
        for (std::size_t i = 0; i < kAgariTableSize; ++i) {
            const std::uint32_t key = read_u32_le(raw_agari_bytes, pos);
            if (pos >= raw_agari_bytes.size()) {
                throw std::runtime_error("truncated agari table v_size");
            }
            const std::uint8_t v_size = raw_agari_bytes[pos++];
            DivList list;
            for (std::uint8_t j = 0; j < v_size; ++j) {
                list.push_back(Div::from_u32(read_u32_le(raw_agari_bytes, pos)));
            }
            std::size_t slot = hash_key(key);
            while (g_table[slot].occupied) {
                slot = (slot + 1) & (kTableSlots - 1);
            }
            g_table[slot].key = key;
            g_table[slot].divs = std::move(list);
            g_table[slot].occupied = true;
        }
        if (pos != raw_agari_bytes.size()) {
            throw std::runtime_error("unexpected trailing bytes in agari table");
        }
        g_initialized = true;
    });
}

bool is_initialized() noexcept {
    return g_initialized;
}

bool AgariCalculator::has_yaku() const {
    assert(is_menzen == (chis.empty() && pons.empty() && minkans.empty()));
    if (is_menzen && shanten::calc_kokushi(*tehai) == -1) {
        return true;
    }
    const auto [tile14, key] = get_tile14_and_key(*tehai);
    const DivList* divs = lookup_divs(key);
    if (!divs) return false;
    for (const Div& div : *divs) {
        if (DivWorker(*this, tile14, div).search_yakus<true>().has_value()) {
            return true;
        }
    }
    return false;
}

std::optional<Agari> AgariCalculator::search_yakus() const {
    assert(is_menzen == (chis.empty() && pons.empty() && minkans.empty()));
    if (is_menzen && shanten::calc_kokushi(*tehai) == -1) {
        return Agari::yakuman(1);
    }
    const auto [tile14, key] = get_tile14_and_key(*tehai);
    const DivList* divs = lookup_divs(key);
    if (!divs) return std::nullopt;
    std::optional<Agari> best;
    for (const Div& div : *divs) {
        auto res = DivWorker(*this, tile14, div).search_yakus<false>();
        if (res.has_value() && (!best.has_value() || *best < *res)) {
            best = res;
        }
    }
    return best;
}

std::optional<Agari> AgariCalculator::agari(std::uint8_t additional_hans, std::uint8_t doras) const {
    if (auto found = search_yakus()) {
        if (!found->is_yakuman) {
            found->han = static_cast<std::uint8_t>(found->han + additional_hans + doras);
        }
        return found;
    }
    if (additional_hans == 0) {
        return std::nullopt;
    }
    if (additional_hans + doras >= 5) {
        return Agari::normal(0, static_cast<std::uint8_t>(additional_hans + doras));
    }
    const auto [tile14, key] = get_tile14_and_key(*tehai);
    const DivList* divs = lookup_divs(key);
    if (!divs || divs->empty()) return std::nullopt;
    std::uint8_t max_fu = 0;
    for (const Div& div : *divs) {
        max_fu = std::max(max_fu, DivWorker(*this, tile14, div).calc_fu(false));
    }
    return Agari::normal(max_fu, static_cast<std::uint8_t>(additional_hans + doras));
}

std::optional<std::uint8_t> max_fu_for_test(const AgariCalculator& calc) {
    const auto [tile14, key] = get_tile14_and_key(*calc.tehai);
    const DivList* divs = lookup_divs(key);
    if (!divs || divs->empty()) return std::nullopt;
    std::uint8_t max_fu = 0;
    for (const Div& div : *divs) {
        max_fu = std::max(max_fu, DivWorker(calc, tile14, div).calc_fu(false));
    }
    return max_fu;
}

bool check_ankan_after_riichi(
    const std::array<std::uint8_t, 34>& tehai,
    std::uint8_t len_div3,
    Tile tile,
    bool strict) {
    const std::size_t tile_id = tile.deaka().as_usize();
    if (tehai[tile_id] != 4) return false;
    if (tile_id >= 27) return true;

    auto tehai_before_tsumo = tehai;
    tehai_before_tsumo[tile_id] -= 1;

    for (std::size_t wait = 0; wait < 34; ++wait) {
        if (tehai_before_tsumo[wait] == 4) continue;
        auto tmp = tehai_before_tsumo;
        tmp[wait] += 1;
        if (shanten::calc_all(tmp, len_div3) != -1) continue;

        if (wait == tile_id) return false;

        auto tehai_after = tehai;
        tehai_after[tile_id] = 0;
        tehai_after[wait] += 1;
        const auto [_, key_after] = get_tile14_and_key(tehai_after);
        const DivList* divs_after = lookup_divs(key_after);
        if (!divs_after) return false;

        if (strict) {
            auto tehai_before = tehai_before_tsumo;
            tehai_before[wait] += 1;
            const auto [__, key_before] = get_tile14_and_key(tehai_before);
            const DivList* divs_before = lookup_divs(key_before);
            assert(divs_before != nullptr);
            if (divs_after->size() != divs_before->size()) {
                return false;
            }
        }
    }
    return true;
}

}  // namespace libriichi::algo::agari
