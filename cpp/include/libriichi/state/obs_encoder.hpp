#ifndef LIBRIICHI_STATE_OBS_ENCODER_HPP_
#define LIBRIICHI_STATE_OBS_ENCODER_HPP_

#include <array>
#include <cstdint>
#include <utility>
#include <vector>

#include "libriichi/ruleset.hpp"
#include "libriichi/state/player_state.hpp"

namespace libriichi::state {

template <typename Ruleset>
class ObsEncoder {
 public:
  static std::pair<std::vector<float>,
                   std::array<std::uint8_t, Ruleset::kActionSpace>>
  encode(const PlayerState<Ruleset>& state, std::uint32_t version,
         bool at_kan_select);

 private:
  struct Context;
};

extern template class ObsEncoder<FourPlayer>;
extern template class ObsEncoder<ThreePlayer>;

}  // namespace libriichi::state

#endif  // LIBRIICHI_STATE_OBS_ENCODER_HPP_
