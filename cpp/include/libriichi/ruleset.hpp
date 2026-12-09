#pragma once

#include <algorithm>
#include <array>
#include <cassert>
#include <cstddef>
#include <cstdint>
#include <stdexcept>
#include <utility>

namespace libriichi {

template <typename T, std::size_t Cap>
class SmallVec {
public:
    constexpr SmallVec() noexcept = default;

    [[nodiscard]] constexpr std::size_t size() const noexcept { return len_; }
    [[nodiscard]] constexpr bool empty() const noexcept { return len_ == 0; }
    [[nodiscard]] static constexpr std::size_t capacity() noexcept { return Cap; }

    constexpr void clear() noexcept { len_ = 0; }

    constexpr void push_back(const T& v) {
        if (len_ >= Cap) {
            throw std::out_of_range("SmallVec capacity exceeded");
        }
        data_[len_++] = v;
    }

    constexpr void push_back(T&& v) {
        if (len_ >= Cap) {
            throw std::out_of_range("SmallVec capacity exceeded");
        }
        data_[len_++] = std::move(v);
    }

    [[nodiscard]] constexpr T& operator[](std::size_t idx) noexcept {
        assert(idx < len_);
        return data_[idx];
    }
    [[nodiscard]] constexpr const T& operator[](std::size_t idx) const noexcept {
        assert(idx < len_);
        return data_[idx];
    }

    [[nodiscard]] constexpr T* begin() noexcept { return data_.data(); }
    [[nodiscard]] constexpr T* end() noexcept { return data_.data() + len_; }
    [[nodiscard]] constexpr const T* begin() const noexcept { return data_.data(); }
    [[nodiscard]] constexpr const T* end() const noexcept { return data_.data() + len_; }

    [[nodiscard]] constexpr bool contains(const T& v) const noexcept {
        for (std::size_t i = 0; i < len_; ++i) {
            if (data_[i] == v) return true;
        }
        return false;
    }

    constexpr void erase_value(const T& v) noexcept {
        std::size_t out = 0;
        for (std::size_t i = 0; i < len_; ++i) {
            if (!(data_[i] == v)) {
                data_[out++] = std::move(data_[i]);
            }
        }
        len_ = out;
    }

    [[nodiscard]] constexpr bool operator==(const SmallVec& other) const noexcept {
        if (len_ != other.len_) return false;
        for (std::size_t i = 0; i < len_; ++i) {
            if (!(data_[i] == other.data_[i])) return false;
        }
        return true;
    }

private:
    std::array<T, Cap> data_{};
    std::size_t len_ = 0;
};

struct FourPlayer {
    static constexpr std::size_t num_players = 4;
    static constexpr std::size_t action_space = 46;
    static constexpr std::size_t grp_size = 7;
    static constexpr std::uint32_t max_version = 4;
    static constexpr std::uint8_t initial_tiles_left = 70;
    static constexpr float tiles_left_denom = 69.0f;
    static constexpr std::uint8_t all_last_south_kyoku = 3;
    static constexpr bool is_sanma = false;

    static constexpr std::size_t kActionRiichi = 37;
    static constexpr std::size_t kActionChiLow = 38;
    static constexpr std::size_t kActionChiMid = 39;
    static constexpr std::size_t kActionChiHigh = 40;
    static constexpr std::size_t kActionPon = 41;
    static constexpr std::size_t kActionKan = 42;
    static constexpr std::size_t kActionAgari = 43;
    static constexpr std::size_t kActionRyukyoku = 44;
    static constexpr std::size_t kActionPass = 45;

    static constexpr std::pair<std::size_t, std::size_t> obs_shape(std::uint32_t version) {
        switch (version) {
            case 1: return {938, 34};
            case 2: return {942, 34};
            case 3: return {934, 34};
            case 4: return {1012, 34};
            default: throw std::invalid_argument("unsupported obs version");
        }
    }

    static constexpr std::pair<std::size_t, std::size_t> oracle_obs_shape(std::uint32_t version) {
        switch (version) {
            case 1: return {211, 34};
            case 2:
            case 3:
            case 4: return {217, 34};
            default: throw std::invalid_argument("unsupported oracle_obs version");
        }
    }
};

struct ThreePlayer {
    static constexpr std::size_t num_players = 3;
    static constexpr std::size_t action_space = 44;
    static constexpr std::size_t grp_size = 6;
    static constexpr std::uint32_t max_version = 5;
    static constexpr std::uint8_t initial_tiles_left = 55;
    static constexpr float tiles_left_denom = 54.0f;
    static constexpr std::uint8_t all_last_south_kyoku = 2;
    static constexpr bool is_sanma = true;

    static constexpr std::size_t kActionRiichi = 37;
    static constexpr std::size_t kActionNukidora = 38;
    static constexpr std::size_t kActionPon = 39;
    static constexpr std::size_t kActionKan = 40;
    static constexpr std::size_t kActionAgari = 41;
    static constexpr std::size_t kActionRyukyoku = 42;
    static constexpr std::size_t kActionPass = 43;

    static constexpr std::pair<std::size_t, std::size_t> obs_shape(std::uint32_t version) {
        switch (version) {
            case 1: return {938, 34};
            case 2: return {942, 34};
            case 3: return {934, 34};
            case 4: return {1012, 34};
            case 5: return {780, 34};
            default: throw std::invalid_argument("unsupported obs version");
        }
    }

    static constexpr std::pair<std::size_t, std::size_t> oracle_obs_shape(std::uint32_t version) {
        switch (version) {
            case 1: return {211, 34};
            case 2:
            case 3:
            case 4: return {217, 34};
            case 5: return {170, 34};
            default: throw std::invalid_argument("unsupported oracle_obs version");
        }
    }
};

}  // namespace libriichi
