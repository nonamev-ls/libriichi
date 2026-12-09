#include "libriichi/mjai/event.hpp"
#include "libriichi/json.hpp"

#include <limits>
#include <stdexcept>

namespace libriichi::mjai {

Metadata::Metadata(const Metadata& other)
    : q_values(other.q_values),
      mask_bits(other.mask_bits),
      is_greedy(other.is_greedy),
      batch_size(other.batch_size),
      eval_time_ns(other.eval_time_ns),
      shanten(other.shanten),
      at_furiten(other.at_furiten),
      kan_select(other.kan_select ? std::make_unique<Metadata>(*other.kan_select) : nullptr) {}

Metadata& Metadata::operator=(const Metadata& other) {
    if (this == &other) return *this;
    q_values = other.q_values;
    mask_bits = other.mask_bits;
    is_greedy = other.is_greedy;
    batch_size = other.batch_size;
    eval_time_ns = other.eval_time_ns;
    shanten = other.shanten;
    at_furiten = other.at_furiten;
    kan_select = other.kan_select ? std::make_unique<Metadata>(*other.kan_select) : nullptr;
    return *this;
}

namespace {

const json::Value& require_field(const json::Value& obj, std::string_view key, std::string_view ev_type) {
    const json::Value* v = obj.find(key);
    if (!v) {
        throw std::runtime_error("missing field '" + std::string(key) + "' in event '" + std::string(ev_type) + "'");
    }
    return *v;
}

std::uint8_t parse_bounded_u8(
    const json::Value& v,
    std::uint8_t min_v,
    std::uint8_t max_v,
    std::string_view field) {
    const std::int64_t raw = v.as_i64(field);
    if (raw < 0 || raw > 255) {
        throw std::runtime_error("out-of-range u8 for " + std::string(field) + ": " + std::to_string(raw));
    }
    const auto val = static_cast<std::uint8_t>(raw);
    if (val < min_v || val > max_v) {
        throw std::runtime_error("out-of-range number " + std::to_string(val) + " for " + std::string(field));
    }
    return val;
}

std::uint8_t parse_u8(const json::Value& v, std::string_view field) {
    return parse_bounded_u8(v, 0, 255, field);
}

std::int32_t parse_i32(const json::Value& v, std::string_view field) {
    const std::int64_t raw = v.as_i64(field);
    if (raw < std::numeric_limits<std::int32_t>::min() ||
        raw > std::numeric_limits<std::int32_t>::max()) {
        throw std::runtime_error("out-of-range i32 for " + std::string(field));
    }
    return static_cast<std::int32_t>(raw);
}

Tile parse_tile(const json::Value& v, std::string_view field) {
    const std::string_view s = v.as_string(field);
    const auto t = Tile::from_string(s);
    if (!t.has_value()) {
        throw std::runtime_error("not a valid tile: \"" + std::string(s) + "\"");
    }
    return *t;
}

template <std::size_t K>
std::array<Tile, K> parse_tile_array(const json::Value& v, std::string_view field) {
    const auto& arr = v.as_array(field);
    if (arr.size() != K) {
        throw std::runtime_error(
            "expected array of length " + std::to_string(K) + " for " + std::string(field) +
            ", got " + std::to_string(arr.size()));
    }
    std::array<Tile, K> out{};
    for (std::size_t i = 0; i < K; ++i) {
        out[i] = parse_tile(arr[i], field);
    }
    return out;
}

template <std::size_t K>
std::array<std::int32_t, K> parse_i32_array(const json::Value& v, std::string_view field) {
    const auto& arr = v.as_array(field);
    if (arr.size() != K) {
        throw std::runtime_error(
            "expected array of length " + std::to_string(K) + " for " + std::string(field) +
            ", got " + std::to_string(arr.size()));
    }
    std::array<std::int32_t, K> out{};
    for (std::size_t i = 0; i < K; ++i) {
        out[i] = parse_i32(arr[i], field);
    }
    return out;
}

template <typename Ruleset>
Event<Ruleset> parse_event_object(const json::Value& root) {
    constexpr std::size_t N = Ruleset::num_players;
    constexpr std::uint8_t kMaxActor = static_cast<std::uint8_t>(N - 1);
    constexpr std::uint8_t kMaxKyoku = static_cast<std::uint8_t>(N);

    const std::string_view type_str = require_field(root, "type", "<root>").as_string("type");
    Event<Ruleset> ev;

    if (type_str == "none") {
        ev.payload = typename Event<Ruleset>::NoneData{};
    } else if (type_str == "start_game") {
        typename Event<Ruleset>::StartGameData data;
        if (const auto* names_v = root.find("names"); names_v && !names_v->is_null()) {
            const auto& arr = names_v->as_array("names");
            if (arr.size() != N) {
                throw std::runtime_error("expected start_game.names of length " + std::to_string(N));
            }
            for (std::size_t i = 0; i < N; ++i) {
                data.names[i] = std::string(arr[i].as_string("names"));
            }
        }
        if (const auto* seed_v = root.find("seed"); seed_v && !seed_v->is_null()) {
            const auto& arr = seed_v->as_array("seed");
            if (arr.size() != 2) {
                throw std::runtime_error("expected start_game.seed of length 2");
            }
            data.seed = std::pair{arr[0].as_u64("seed[0]"), arr[1].as_u64("seed[1]")};
        }
        ev.payload = std::move(data);
    } else if (type_str == "start_kyoku") {
        typename Event<Ruleset>::StartKyokuData data;
        data.bakaze = parse_tile(require_field(root, "bakaze", type_str), "bakaze");
        data.dora_marker = parse_tile(require_field(root, "dora_marker", type_str), "dora_marker");
        data.kyoku = parse_bounded_u8(require_field(root, "kyoku", type_str), 1, kMaxKyoku, "kyoku");
        data.honba = parse_u8(require_field(root, "honba", type_str), "honba");
        data.kyotaku = parse_u8(require_field(root, "kyotaku", type_str), "kyotaku");
        data.oya = parse_bounded_u8(require_field(root, "oya", type_str), 0, kMaxActor, "oya");
        data.scores = parse_i32_array<N>(require_field(root, "scores", type_str), "scores");
        const auto& tehais_arr = require_field(root, "tehais", type_str).as_array("tehais");
        if (tehais_arr.size() != N) {
            throw std::runtime_error("expected start_kyoku.tehais of length " + std::to_string(N));
        }
        for (std::size_t i = 0; i < N; ++i) {
            data.tehais[i] = parse_tile_array<13>(tehais_arr[i], "tehais[i]");
        }
        ev.payload = std::move(data);
    } else if (type_str == "tsumo") {
        ev.payload = typename Event<Ruleset>::TsumoData{
            parse_bounded_u8(require_field(root, "actor", type_str), 0, kMaxActor, "actor"),
            parse_tile(require_field(root, "pai", type_str), "pai"),
        };
    } else if (type_str == "dahai") {
        ev.payload = typename Event<Ruleset>::DahaiData{
            parse_bounded_u8(require_field(root, "actor", type_str), 0, kMaxActor, "actor"),
            parse_tile(require_field(root, "pai", type_str), "pai"),
            require_field(root, "tsumogiri", type_str).as_bool("tsumogiri"),
        };
    } else if (type_str == "chi") {
        ev.payload = typename Event<Ruleset>::ChiData{
            parse_bounded_u8(require_field(root, "actor", type_str), 0, kMaxActor, "actor"),
            parse_bounded_u8(require_field(root, "target", type_str), 0, kMaxActor, "target"),
            parse_tile(require_field(root, "pai", type_str), "pai"),
            parse_tile_array<2>(require_field(root, "consumed", type_str), "consumed"),
        };
    } else if (type_str == "pon") {
        ev.payload = typename Event<Ruleset>::PonData{
            parse_bounded_u8(require_field(root, "actor", type_str), 0, kMaxActor, "actor"),
            parse_bounded_u8(require_field(root, "target", type_str), 0, kMaxActor, "target"),
            parse_tile(require_field(root, "pai", type_str), "pai"),
            parse_tile_array<2>(require_field(root, "consumed", type_str), "consumed"),
        };
    } else if (type_str == "daiminkan") {
        ev.payload = typename Event<Ruleset>::DaiminkanData{
            parse_bounded_u8(require_field(root, "actor", type_str), 0, kMaxActor, "actor"),
            parse_bounded_u8(require_field(root, "target", type_str), 0, kMaxActor, "target"),
            parse_tile(require_field(root, "pai", type_str), "pai"),
            parse_tile_array<3>(require_field(root, "consumed", type_str), "consumed"),
        };
    } else if (type_str == "kakan") {
        ev.payload = typename Event<Ruleset>::KakanData{
            parse_bounded_u8(require_field(root, "actor", type_str), 0, kMaxActor, "actor"),
            parse_tile(require_field(root, "pai", type_str), "pai"),
            parse_tile_array<3>(require_field(root, "consumed", type_str), "consumed"),
        };
    } else if (type_str == "ankan") {
        ev.payload = typename Event<Ruleset>::AnkanData{
            parse_bounded_u8(require_field(root, "actor", type_str), 0, kMaxActor, "actor"),
            parse_tile_array<4>(require_field(root, "consumed", type_str), "consumed"),
        };
    } else if (type_str == "dora") {
        ev.payload = typename Event<Ruleset>::DoraData{
            parse_tile(require_field(root, "dora_marker", type_str), "dora_marker"),
        };
    } else if (type_str == "nukidora") {
        if constexpr (!Ruleset::is_sanma) {
            throw std::runtime_error("unknown variant `nukidora` in 4-player event");
        } else {
            ev.payload = typename Event<Ruleset>::NukidoraData{
                parse_bounded_u8(require_field(root, "actor", type_str), 0, kMaxActor, "actor"),
                parse_tile(require_field(root, "pai", type_str), "pai"),
            };
        }
    } else if (type_str == "reach") {
        ev.payload = typename Event<Ruleset>::ReachData{
            parse_bounded_u8(require_field(root, "actor", type_str), 0, kMaxActor, "actor"),
        };
    } else if (type_str == "reach_accepted") {
        ev.payload = typename Event<Ruleset>::ReachAcceptedData{
            parse_bounded_u8(require_field(root, "actor", type_str), 0, kMaxActor, "actor"),
        };
    } else if (type_str == "hora") {
        typename Event<Ruleset>::HoraData data;
        data.actor = parse_bounded_u8(require_field(root, "actor", type_str), 0, kMaxActor, "actor");
        data.target = parse_bounded_u8(require_field(root, "target", type_str), 0, kMaxActor, "target");
        if (const auto* d_v = root.find("deltas"); d_v && !d_v->is_null()) {
            data.deltas = parse_i32_array<N>(*d_v, "deltas");
        }
        if (const auto* u_v = root.find("ura_markers"); u_v && !u_v->is_null()) {
            const auto& arr = u_v->as_array("ura_markers");
            std::vector<Tile> ura;
            ura.reserve(arr.size());
            for (const auto& item : arr) {
                ura.push_back(parse_tile(item, "ura_markers"));
            }
            data.ura_markers = std::move(ura);
        }
        ev.payload = std::move(data);
    } else if (type_str == "ryukyoku") {
        typename Event<Ruleset>::RyukyokuData data;
        if (const auto* d_v = root.find("deltas"); d_v && !d_v->is_null()) {
            data.deltas = parse_i32_array<N>(*d_v, "deltas");
        }
        ev.payload = std::move(data);
    } else if (type_str == "end_kyoku") {
        ev.payload = typename Event<Ruleset>::EndKyokuData{};
    } else if (type_str == "end_game") {
        ev.payload = typename Event<Ruleset>::EndGameData{};
    } else {
        throw std::runtime_error("unknown event type: " + std::string(type_str));
    }

    return ev;
}

template <typename Ruleset>
void write_event_fields(json::Writer& w, const Event<Ruleset>& ev) {
    using Ev = Event<Ruleset>;
    switch (ev.type()) {
        case EventType::None:
            w.key("type"); w.value_string("none");
            break;
        case EventType::StartGame: {
            const auto& d = std::get<typename Ev::StartGameData>(ev.payload);
            w.key("type"); w.value_string("start_game");
            w.key("names");
            w.begin_array();
            for (const auto& s : d.names) w.value_string(s);
            w.end_array();
            if (d.seed.has_value()) {
                w.key("seed");
                w.begin_array();
                w.value_u64(d.seed->first);
                w.value_u64(d.seed->second);
                w.end_array();
            }
            break;
        }
        case EventType::StartKyoku: {
            const auto& d = std::get<typename Ev::StartKyokuData>(ev.payload);
            w.key("type"); w.value_string("start_kyoku");
            w.key("bakaze"); w.value_string(d.bakaze.to_string());
            w.key("dora_marker"); w.value_string(d.dora_marker.to_string());
            w.key("kyoku"); w.value_u64(d.kyoku);
            w.key("honba"); w.value_u64(d.honba);
            w.key("kyotaku"); w.value_u64(d.kyotaku);
            w.key("oya"); w.value_u64(d.oya);
            w.key("scores");
            w.begin_array();
            for (auto s : d.scores) w.value_i64(s);
            w.end_array();
            w.key("tehais");
            w.begin_array();
            for (const auto& h : d.tehais) {
                w.begin_array();
                for (Tile t : h) w.value_string(t.to_string());
                w.end_array();
            }
            w.end_array();
            break;
        }
        case EventType::Tsumo: {
            const auto& d = std::get<typename Ev::TsumoData>(ev.payload);
            w.key("type"); w.value_string("tsumo");
            w.key("actor"); w.value_u64(d.actor);
            w.key("pai"); w.value_string(d.pai.to_string());
            break;
        }
        case EventType::Dahai: {
            const auto& d = std::get<typename Ev::DahaiData>(ev.payload);
            w.key("type"); w.value_string("dahai");
            w.key("actor"); w.value_u64(d.actor);
            w.key("pai"); w.value_string(d.pai.to_string());
            w.key("tsumogiri"); w.value_bool(d.tsumogiri);
            break;
        }
        case EventType::Chi: {
            const auto& d = std::get<typename Ev::ChiData>(ev.payload);
            w.key("type"); w.value_string("chi");
            w.key("actor"); w.value_u64(d.actor);
            w.key("target"); w.value_u64(d.target);
            w.key("pai"); w.value_string(d.pai.to_string());
            w.key("consumed");
            w.begin_array();
            for (Tile t : d.consumed) w.value_string(t.to_string());
            w.end_array();
            break;
        }
        case EventType::Pon: {
            const auto& d = std::get<typename Ev::PonData>(ev.payload);
            w.key("type"); w.value_string("pon");
            w.key("actor"); w.value_u64(d.actor);
            w.key("target"); w.value_u64(d.target);
            w.key("pai"); w.value_string(d.pai.to_string());
            w.key("consumed");
            w.begin_array();
            for (Tile t : d.consumed) w.value_string(t.to_string());
            w.end_array();
            break;
        }
        case EventType::Daiminkan: {
            const auto& d = std::get<typename Ev::DaiminkanData>(ev.payload);
            w.key("type"); w.value_string("daiminkan");
            w.key("actor"); w.value_u64(d.actor);
            w.key("target"); w.value_u64(d.target);
            w.key("pai"); w.value_string(d.pai.to_string());
            w.key("consumed");
            w.begin_array();
            for (Tile t : d.consumed) w.value_string(t.to_string());
            w.end_array();
            break;
        }
        case EventType::Kakan: {
            const auto& d = std::get<typename Ev::KakanData>(ev.payload);
            w.key("type"); w.value_string("kakan");
            w.key("actor"); w.value_u64(d.actor);
            w.key("pai"); w.value_string(d.pai.to_string());
            w.key("consumed");
            w.begin_array();
            for (Tile t : d.consumed) w.value_string(t.to_string());
            w.end_array();
            break;
        }
        case EventType::Ankan: {
            const auto& d = std::get<typename Ev::AnkanData>(ev.payload);
            w.key("type"); w.value_string("ankan");
            w.key("actor"); w.value_u64(d.actor);
            w.key("consumed");
            w.begin_array();
            for (Tile t : d.consumed) w.value_string(t.to_string());
            w.end_array();
            break;
        }
        case EventType::Dora: {
            const auto& d = std::get<typename Ev::DoraData>(ev.payload);
            w.key("type"); w.value_string("dora");
            w.key("dora_marker"); w.value_string(d.dora_marker.to_string());
            break;
        }
        case EventType::Nukidora: {
            const auto& d = std::get<typename Ev::NukidoraData>(ev.payload);
            w.key("type"); w.value_string("nukidora");
            w.key("actor"); w.value_u64(d.actor);
            w.key("pai"); w.value_string(d.pai.to_string());
            break;
        }
        case EventType::Reach: {
            const auto& d = std::get<typename Ev::ReachData>(ev.payload);
            w.key("type"); w.value_string("reach");
            w.key("actor"); w.value_u64(d.actor);
            break;
        }
        case EventType::ReachAccepted: {
            const auto& d = std::get<typename Ev::ReachAcceptedData>(ev.payload);
            w.key("type"); w.value_string("reach_accepted");
            w.key("actor"); w.value_u64(d.actor);
            break;
        }
        case EventType::Hora: {
            const auto& d = std::get<typename Ev::HoraData>(ev.payload);
            w.key("type"); w.value_string("hora");
            w.key("actor"); w.value_u64(d.actor);
            w.key("target"); w.value_u64(d.target);
            if (d.deltas.has_value()) {
                w.key("deltas");
                w.begin_array();
                for (auto v : *d.deltas) w.value_i64(v);
                w.end_array();
            }
            if (d.ura_markers.has_value()) {
                w.key("ura_markers");
                w.begin_array();
                for (Tile t : *d.ura_markers) w.value_string(t.to_string());
                w.end_array();
            }
            break;
        }
        case EventType::Ryukyoku: {
            const auto& d = std::get<typename Ev::RyukyokuData>(ev.payload);
            w.key("type"); w.value_string("ryukyoku");
            if (d.deltas.has_value()) {
                w.key("deltas");
                w.begin_array();
                for (auto v : *d.deltas) w.value_i64(v);
                w.end_array();
            }
            break;
        }
        case EventType::EndKyoku:
            w.key("type"); w.value_string("end_kyoku");
            break;
        case EventType::EndGame:
            w.key("type"); w.value_string("end_game");
            break;
    }
}

void write_metadata_object(json::Writer& w, const Metadata& m) {
    w.begin_object();
    if (m.q_values.has_value()) {
        w.key("q_values");
        w.begin_array();
        for (float q : *m.q_values) w.value_f32(q);
        w.end_array();
    }
    if (m.mask_bits.has_value()) {
        w.key("mask_bits"); w.value_u64(*m.mask_bits);
    }
    if (m.is_greedy.has_value()) {
        w.key("is_greedy"); w.value_bool(*m.is_greedy);
    }
    if (m.batch_size.has_value()) {
        w.key("batch_size"); w.value_u64(*m.batch_size);
    }
    if (m.eval_time_ns.has_value()) {
        w.key("eval_time_ns"); w.value_u64(*m.eval_time_ns);
    }
    if (m.shanten.has_value()) {
        w.key("shanten"); w.value_i64(*m.shanten);
    }
    if (m.at_furiten.has_value()) {
        w.key("at_furiten"); w.value_bool(*m.at_furiten);
    }
    if (m.kan_select) {
        w.key("kan_select");
        write_metadata_object(w, *m.kan_select);
    }
    w.end_object();
}

}  // namespace

template <typename Ruleset>
void Event<Ruleset>::augment() noexcept {
    auto swap_tile = [](Tile& t) { t = t.template augment<Ruleset>(); };
    switch (type()) {
        case EventType::StartKyoku: {
            auto& d = std::get<StartKyokuData>(payload);
            swap_tile(d.bakaze);
            swap_tile(d.dora_marker);
            for (auto& hand_arr : d.tehais) {
                for (Tile& t : hand_arr) swap_tile(t);
            }
            break;
        }
        case EventType::Tsumo:
            swap_tile(std::get<TsumoData>(payload).pai);
            break;
        case EventType::Dahai:
            swap_tile(std::get<DahaiData>(payload).pai);
            break;
        case EventType::Nukidora:
            swap_tile(std::get<NukidoraData>(payload).pai);
            break;
        case EventType::Chi: {
            auto& d = std::get<ChiData>(payload);
            swap_tile(d.pai);
            for (Tile& t : d.consumed) swap_tile(t);
            break;
        }
        case EventType::Pon: {
            auto& d = std::get<PonData>(payload);
            swap_tile(d.pai);
            for (Tile& t : d.consumed) swap_tile(t);
            break;
        }
        case EventType::Daiminkan: {
            auto& d = std::get<DaiminkanData>(payload);
            swap_tile(d.pai);
            for (Tile& t : d.consumed) swap_tile(t);
            break;
        }
        case EventType::Kakan: {
            auto& d = std::get<KakanData>(payload);
            swap_tile(d.pai);
            for (Tile& t : d.consumed) swap_tile(t);
            break;
        }
        case EventType::Ankan: {
            auto& d = std::get<AnkanData>(payload);
            for (Tile& t : d.consumed) swap_tile(t);
            break;
        }
        case EventType::Dora:
            swap_tile(std::get<DoraData>(payload).dora_marker);
            break;
        case EventType::Hora: {
            auto& d = std::get<HoraData>(payload);
            if (d.ura_markers.has_value()) {
                for (Tile& t : *d.ura_markers) swap_tile(t);
            }
            break;
        }
        default:
            break;
    }
}

template <typename Ruleset>
Event<Ruleset> Event<Ruleset>::from_json(std::string_view json_str) {
    const json::Value root = json::parse(json_str);
    return parse_event_object<Ruleset>(root);
}

template <typename Ruleset>
std::string Event<Ruleset>::to_json() const {
    json::Writer w;
    w.begin_object();
    write_event_fields(w, *this);
    w.end_object();
    return w.finish();
}

template <typename Ruleset>
std::string Event<Ruleset>::debug_string() const {
    return to_json();
}

template <typename Ruleset>
std::string EventExt<Ruleset>::to_json() const {
    json::Writer w;
    w.begin_object();
    write_event_fields(w, event);
    if (meta.has_value()) {
        w.key("meta");
        write_metadata_object(w, *meta);
    }
    w.end_object();
    return w.finish();
}

template <typename Ruleset>
EventWithCanAct<Ruleset> EventWithCanAct<Ruleset>::from_json(std::string_view json_str) {
    const json::Value root = json::parse(json_str);
    EventWithCanAct<Ruleset> out;
    out.event = parse_event_object<Ruleset>(root);
    if (const auto* ca = root.find("can_act"); ca && !ca->is_null()) {
        out.can_act = ca->as_bool("can_act");
    }
    return out;
}

template struct Event<FourPlayer>;
template struct Event<ThreePlayer>;
template struct EventExt<FourPlayer>;
template struct EventExt<ThreePlayer>;
template struct EventWithCanAct<FourPlayer>;
template struct EventWithCanAct<ThreePlayer>;

}  // namespace libriichi::mjai
