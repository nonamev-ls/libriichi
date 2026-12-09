#pragma once

#include <cstdint>
#include <optional>
#include <string>
#include <string_view>

namespace libriichi {

namespace tiles {
inline constexpr std::uint8_t k1m = 0;
inline constexpr std::uint8_t k2m = 1;
inline constexpr std::uint8_t k3m = 2;
inline constexpr std::uint8_t k4m = 3;
inline constexpr std::uint8_t k5m = 4;
inline constexpr std::uint8_t k6m = 5;
inline constexpr std::uint8_t k7m = 6;
inline constexpr std::uint8_t k8m = 7;
inline constexpr std::uint8_t k9m = 8;

inline constexpr std::uint8_t k1p = 9;
inline constexpr std::uint8_t k2p = 10;
inline constexpr std::uint8_t k3p = 11;
inline constexpr std::uint8_t k4p = 12;
inline constexpr std::uint8_t k5p = 13;
inline constexpr std::uint8_t k6p = 14;
inline constexpr std::uint8_t k7p = 15;
inline constexpr std::uint8_t k8p = 16;
inline constexpr std::uint8_t k9p = 17;

inline constexpr std::uint8_t k1s = 18;
inline constexpr std::uint8_t k2s = 19;
inline constexpr std::uint8_t k3s = 20;
inline constexpr std::uint8_t k4s = 21;
inline constexpr std::uint8_t k5s = 22;
inline constexpr std::uint8_t k6s = 23;
inline constexpr std::uint8_t k7s = 24;
inline constexpr std::uint8_t k8s = 25;
inline constexpr std::uint8_t k9s = 26;

inline constexpr std::uint8_t kE = 27;
inline constexpr std::uint8_t kS = 28;
inline constexpr std::uint8_t kW = 29;
inline constexpr std::uint8_t kN = 30;
inline constexpr std::uint8_t kP = 31;
inline constexpr std::uint8_t kF = 32;
inline constexpr std::uint8_t kC = 33;

inline constexpr std::uint8_t k5mr = 34;
inline constexpr std::uint8_t k5pr = 35;
inline constexpr std::uint8_t k5sr = 36;
inline constexpr std::uint8_t kUnknown = 37;
inline constexpr std::size_t kNumTileStrings = 38;
}  // namespace tiles

class Tile {
public:
    constexpr Tile() noexcept : id_(tiles::kUnknown) {}
    constexpr explicit Tile(std::uint8_t id) noexcept : id_(id) {}

    [[nodiscard]] static std::optional<Tile> from_id(std::size_t id) noexcept;
    [[nodiscard]] static std::optional<Tile> from_string(std::string_view s) noexcept;

    [[nodiscard]] constexpr std::uint8_t as_u8() const noexcept { return id_; }
    [[nodiscard]] constexpr std::size_t as_usize() const noexcept { return id_; }

    [[nodiscard]] constexpr Tile deaka() const noexcept {
        switch (id_) {
            case tiles::k5mr: return Tile(tiles::k5m);
            case tiles::k5pr: return Tile(tiles::k5p);
            case tiles::k5sr: return Tile(tiles::k5s);
            default: return *this;
        }
    }

    [[nodiscard]] constexpr Tile akaize() const noexcept {
        switch (id_) {
            case tiles::k5m: return Tile(tiles::k5mr);
            case tiles::k5p: return Tile(tiles::k5pr);
            case tiles::k5s: return Tile(tiles::k5sr);
            default: return *this;
        }
    }

    [[nodiscard]] constexpr bool is_aka() const noexcept {
        return id_ == tiles::k5mr || id_ == tiles::k5pr || id_ == tiles::k5sr;
    }

    [[nodiscard]] constexpr bool is_jihai() const noexcept {
        return id_ >= tiles::kE && id_ <= tiles::kC;
    }

    [[nodiscard]] constexpr bool is_yaokyuu() const noexcept {
        return id_ == tiles::k1m || id_ == tiles::k9m ||
               id_ == tiles::k1p || id_ == tiles::k9p ||
               id_ == tiles::k1s || id_ == tiles::k9s ||
               is_jihai();
    }

    [[nodiscard]] constexpr bool is_unknown() const noexcept {
        return id_ >= tiles::kUnknown;
    }

    [[nodiscard]] constexpr Tile next() const noexcept {
        if (is_unknown()) return *this;
        const Tile t = deaka();
        const std::uint8_t kind = t.id_ / 9;
        const std::uint8_t num = t.id_ % 9;
        if (kind < 3) {
            return Tile(static_cast<std::uint8_t>(kind * 9 + (num + 1) % 9));
        }
        if (num < 4) {
            return Tile(static_cast<std::uint8_t>(27 + (num + 1) % 4));
        }
        return Tile(static_cast<std::uint8_t>(27 + 4 + (num - 4 + 1) % 3));
    }

    [[nodiscard]] constexpr Tile prev() const noexcept {
        if (is_unknown()) return *this;
        const Tile t = deaka();
        const std::uint8_t kind = t.id_ / 9;
        const std::uint8_t num = t.id_ % 9;
        if (kind < 3) {
            return Tile(static_cast<std::uint8_t>(kind * 9 + (num + 8) % 9));
        }
        if (num < 4) {
            return Tile(static_cast<std::uint8_t>(27 + (num + 3) % 4));
        }
        return Tile(static_cast<std::uint8_t>(27 + 4 + (num - 4 + 2) % 3));
    }

    template <typename Ruleset>
    [[nodiscard]] constexpr Tile augment() const noexcept {
        if (is_unknown()) return *this;
        const Tile t = deaka();
        const std::uint8_t tid = t.id_;
        const std::uint8_t kind = tid / 9;
        Tile ret = t;
        if constexpr (Ruleset::is_sanma) {
            if (kind == 1) ret = Tile(static_cast<std::uint8_t>(tid + 9));
            else if (kind == 2) ret = Tile(static_cast<std::uint8_t>(tid - 9));
        } else {
            if (kind == 0) ret = Tile(static_cast<std::uint8_t>(tid + 9));
            else if (kind == 1) ret = Tile(static_cast<std::uint8_t>(tid - 9));
        }
        return is_aka() ? ret.akaize() : ret;
    }

    /// Returns < 0 if self < other, 0 if equal, > 0 if self > other.
    [[nodiscard]] int cmp_discard_priority(Tile other) const noexcept;

    [[nodiscard]] std::string_view to_string() const noexcept;

    [[nodiscard]] constexpr bool operator==(const Tile& other) const noexcept = default;

private:
    std::uint8_t id_;
};

}  // namespace libriichi
