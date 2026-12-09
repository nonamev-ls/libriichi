#ifndef LIBRIICHI_HAND_HPP_
#define LIBRIICHI_HAND_HPP_

#include <array>
#include <cstdint>
#include <string>
#include <string_view>

namespace libriichi {

// Parses Tenhou-style hand strings (e.g. "0m 123z") into 37-tile counts.
// Throws std::runtime_error on invalid characters.
[[nodiscard]] std::array<std::uint8_t, 37> hand_with_aka(std::string_view s);

// Parses Tenhou-style hand strings into deaka'd 34-tile counts.
// Throws std::runtime_error on invalid characters.
[[nodiscard]] std::array<std::uint8_t, 34> hand(std::string_view s);

// Formats 34-tile counts + aka flags back into Tenhou-style notation.
[[nodiscard]] std::string tiles_to_string(
    const std::array<std::uint8_t, 34>& tiles, const std::array<bool, 3>& akas);

}  // namespace libriichi

#endif  // LIBRIICHI_HAND_HPP_
