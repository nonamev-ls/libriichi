#pragma once

#include "libriichi/ruleset.hpp"
#include "libriichi/tile.hpp"

#include <array>
#include <cstdint>
#include <memory>
#include <optional>
#include <string>
#include <string_view>
#include <utility>
#include <variant>
#include <vector>

namespace libriichi::mjai {

enum class EventType {
    None,
    StartGame,
    StartKyoku,
    Tsumo,
    Dahai,
    Chi,
    Pon,
    Daiminkan,
    Kakan,
    Ankan,
    Dora,
    Nukidora,
    Reach,
    ReachAccepted,
    Hora,
    Ryukyoku,
    EndKyoku,
    EndGame,
};

struct Metadata {
    std::optional<std::vector<float>> q_values;
    std::optional<std::uint64_t> mask_bits;
    std::optional<bool> is_greedy;
    std::optional<std::size_t> batch_size;
    std::optional<std::uint64_t> eval_time_ns;
    std::optional<std::int8_t> shanten;
    std::optional<bool> at_furiten;
    std::unique_ptr<Metadata> kan_select;

    Metadata() = default;
    Metadata(const Metadata& other);
    Metadata& operator=(const Metadata& other);
    Metadata(Metadata&&) noexcept = default;
    Metadata& operator=(Metadata&&) noexcept = default;
};

template <typename Ruleset>
struct Event {
    static constexpr std::size_t N = Ruleset::num_players;

    struct NoneData {};
    struct StartGameData {
        std::array<std::string, N> names{};
        std::optional<std::pair<std::uint64_t, std::uint64_t>> seed;
    };
    struct StartKyokuData {
        Tile bakaze;
        Tile dora_marker;
        std::uint8_t kyoku = 1;
        std::uint8_t honba = 0;
        std::uint8_t kyotaku = 0;
        std::uint8_t oya = 0;
        std::array<std::int32_t, N> scores{};
        std::array<std::array<Tile, 13>, N> tehais{};
    };
    struct TsumoData {
        std::uint8_t actor = 0;
        Tile pai;
    };
    struct DahaiData {
        std::uint8_t actor = 0;
        Tile pai;
        bool tsumogiri = false;
    };
    struct ChiData {
        std::uint8_t actor = 0;
        std::uint8_t target = 0;
        Tile pai;
        std::array<Tile, 2> consumed{};
    };
    struct PonData {
        std::uint8_t actor = 0;
        std::uint8_t target = 0;
        Tile pai;
        std::array<Tile, 2> consumed{};
    };
    struct DaiminkanData {
        std::uint8_t actor = 0;
        std::uint8_t target = 0;
        Tile pai;
        std::array<Tile, 3> consumed{};
    };
    struct KakanData {
        std::uint8_t actor = 0;
        Tile pai;
        std::array<Tile, 3> consumed{};
    };
    struct AnkanData {
        std::uint8_t actor = 0;
        std::array<Tile, 4> consumed{};
    };
    struct DoraData {
        Tile dora_marker;
    };
    struct NukidoraData {
        std::uint8_t actor = 0;
        Tile pai;
    };
    struct ReachData {
        std::uint8_t actor = 0;
    };
    struct ReachAcceptedData {
        std::uint8_t actor = 0;
    };
    struct HoraData {
        std::uint8_t actor = 0;
        std::uint8_t target = 0;
        std::optional<std::array<std::int32_t, N>> deltas;
        std::optional<std::vector<Tile>> ura_markers;
    };
    struct RyukyokuData {
        std::optional<std::array<std::int32_t, N>> deltas;
    };
    struct EndKyokuData {};
    struct EndGameData {};

    using Payload = std::variant<
        NoneData,
        StartGameData,
        StartKyokuData,
        TsumoData,
        DahaiData,
        ChiData,
        PonData,
        DaiminkanData,
        KakanData,
        AnkanData,
        DoraData,
        NukidoraData,
        ReachData,
        ReachAcceptedData,
        HoraData,
        RyukyokuData,
        EndKyokuData,
        EndGameData>;

    Payload payload{NoneData{}};

    [[nodiscard]] EventType type() const noexcept {
        return static_cast<EventType>(payload.index());
    }

    [[nodiscard]] std::optional<std::uint8_t> actor() const noexcept {
        switch (type()) {
            case EventType::Tsumo: return std::get<TsumoData>(payload).actor;
            case EventType::Dahai: return std::get<DahaiData>(payload).actor;
            case EventType::Chi: return std::get<ChiData>(payload).actor;
            case EventType::Pon: return std::get<PonData>(payload).actor;
            case EventType::Daiminkan: return std::get<DaiminkanData>(payload).actor;
            case EventType::Kakan: return std::get<KakanData>(payload).actor;
            case EventType::Ankan: return std::get<AnkanData>(payload).actor;
            case EventType::Nukidora: return std::get<NukidoraData>(payload).actor;
            case EventType::Reach: return std::get<ReachData>(payload).actor;
            case EventType::ReachAccepted: return std::get<ReachAcceptedData>(payload).actor;
            case EventType::Hora: return std::get<HoraData>(payload).actor;
            default: return std::nullopt;
        }
    }

    [[nodiscard]] bool is_in_game_announce() const noexcept {
        const auto t = type();
        return t == EventType::ReachAccepted || t == EventType::Dora || t == EventType::Hora;
    }

    void augment() noexcept;

    [[nodiscard]] static Event from_json(std::string_view json_str);
    [[nodiscard]] std::string to_json() const;
    [[nodiscard]] std::string debug_string() const;
};

template <typename Ruleset>
struct EventExt {
    Event<Ruleset> event;
    std::optional<Metadata> meta;

    static EventExt no_meta(Event<Ruleset> ev) {
        return EventExt{std::move(ev), std::nullopt};
    }

    [[nodiscard]] std::string to_json() const;
};

template <typename Ruleset>
struct EventWithCanAct {
    Event<Ruleset> event;
    std::optional<bool> can_act;

    [[nodiscard]] static EventWithCanAct from_json(std::string_view json_str);
};

extern template struct Event<FourPlayer>;
extern template struct Event<ThreePlayer>;
extern template struct EventExt<FourPlayer>;
extern template struct EventExt<ThreePlayer>;
extern template struct EventWithCanAct<FourPlayer>;
extern template struct EventWithCanAct<ThreePlayer>;

}  // namespace libriichi::mjai
