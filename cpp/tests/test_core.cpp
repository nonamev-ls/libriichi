#include "libriichi/algo/agari.hpp"
#include "libriichi/algo/point.hpp"
#include "libriichi/algo/shanten.hpp"
#include "libriichi/algo/sp.hpp"
#include "libriichi/hand.hpp"
#include "libriichi/json.hpp"
#include "libriichi/mjai/event.hpp"
#include "libriichi/rankings.hpp"
#include "libriichi/ruleset.hpp"
#include "libriichi/state/obs_encoder.hpp"
#include "libriichi/state/player_state.hpp"
#include "libriichi/tile.hpp"

#include <cmath>
#include <cstdint>
#include <filesystem>
#include <fstream>
#include <iostream>
#include <stdexcept>
#include <string>
#include <vector>

#ifndef LIBRIICHI_TEST_DATA_DIR
#error "LIBRIICHI_TEST_DATA_DIR must be defined"
#endif

namespace {

std::vector<std::uint8_t> read_binary_file(const std::filesystem::path& path) {
    std::ifstream ifs(path, std::ios::binary | std::ios::ate);
    if (!ifs) {
        throw std::runtime_error("failed to open test data file: " + path.string());
    }
    const auto sz = ifs.tellg();
    ifs.seekg(0);
    std::vector<std::uint8_t> buf(static_cast<std::size_t>(sz));
    if (!ifs.read(reinterpret_cast<char*>(buf.data()), sz)) {
        throw std::runtime_error("failed to read test data file: " + path.string());
    }
    return buf;
}

#define CHECK(cond)                                                                      \
    do {                                                                                 \
        if (!(cond)) {                                                                   \
            throw std::runtime_error(                                                    \
                std::string("CHECK failed: ") + #cond + " at line " + std::to_string(__LINE__)); \
        }                                                                                \
    } while (false)

#define CHECK_THROWS(expr)                                                               \
    do {                                                                                 \
        bool threw = false;                                                              \
        try {                                                                            \
            (void)(expr);                                                                \
        } catch (...) {                                                                  \
            threw = true;                                                                \
        }                                                                                \
        if (!threw) {                                                                    \
            throw std::runtime_error(                                                    \
                std::string("Expected exception for: ") + #expr + " at line " + std::to_string(__LINE__)); \
        }                                                                                \
    } while (false)

bool feq(float a, float b) {
    return std::fabs(a - b) <= 1e-5f;
}

void test_tile() {
    using namespace libriichi;
    CHECK(Tile::from_string("E")->as_u8() == tiles::kE);
    CHECK(Tile::from_string("5mr")->as_u8() == tiles::k5mr);
    CHECK(Tile::from_string("?")->as_u8() == tiles::kUnknown);
    CHECK(Tile::from_id(0).has_value());
    CHECK(Tile::from_id(36).has_value());
    CHECK(Tile::from_id(37).has_value());
    CHECK(!Tile::from_string("").has_value());
    CHECK(!Tile::from_string("0s").has_value());
    CHECK(!Tile::from_string("!").has_value());
    CHECK(!Tile::from_id(38).has_value());

    for (std::size_t id = 0; id < 37; ++id) {
        const Tile t = *Tile::from_id(id);
        CHECK(t.prev().next() == t.deaka());
        CHECK(t.next().prev() == t.deaka());
    }

    CHECK(Tile(tiles::k1m).augment<FourPlayer>() == Tile(tiles::k1p));
    CHECK(Tile(tiles::k1p).augment<FourPlayer>() == Tile(tiles::k1m));
    CHECK(Tile(tiles::k1m).augment<ThreePlayer>() == Tile(tiles::k1m));
    CHECK(Tile(tiles::k1p).augment<ThreePlayer>() == Tile(tiles::k1s));
    CHECK(Tile(tiles::k5pr).augment<ThreePlayer>() == Tile(tiles::k5sr));
}

void test_hand() {
    using namespace libriichi;
    const auto h1 = hand("1111m 333p 222s 444z");
    CHECK(h1[tiles::k1m] == 4);
    CHECK(h1[tiles::k3p] == 3);
    CHECK(h1[tiles::k2s] == 3);
    CHECK(h1[tiles::kN] == 3);

    const auto ha = hand_with_aka("22334450m234p2s3s4s");
    CHECK(ha[tiles::k5m] == 1);
    CHECK(ha[tiles::k5mr] == 1);

    std::array<std::uint8_t, 34> tiles{};
    tiles[tiles::k3m] = 2; tiles[tiles::k5m] = 1; tiles[tiles::k6m] = 1; tiles[tiles::k7m] = 1;
    tiles[tiles::k3p] = 1; tiles[tiles::k4p] = 1; tiles[tiles::k5p] = 1;
    tiles[tiles::k6p] = 1; tiles[tiles::k7p] = 1; tiles[tiles::k8p] = 1;
    tiles[tiles::k6s] = 1; tiles[tiles::k7s] = 1; tiles[tiles::k8s] = 1;
    CHECK(tiles_to_string(tiles, {true, false, false}) == "33067m 345678p 678s");
}

void test_rankings() {
    using namespace libriichi;
    const auto r1 = Rankings<4>::compute({25000, 25000, 30000, 20000});
    CHECK((r1.player_by_rank == std::array<std::uint8_t, 4>{2, 0, 1, 3}));
    CHECK((r1.rank_by_player == std::array<std::uint8_t, 4>{1, 2, 0, 3}));

    const auto r2 = Rankings<4>::compute({18000, 32000, 32000, 18000});
    CHECK((r2.player_by_rank == std::array<std::uint8_t, 4>{1, 2, 0, 3}));

    const auto r3 = Rankings<3>::compute({20000, 40000, 40000});
    CHECK((r3.player_by_rank == std::array<std::uint8_t, 3>{1, 2, 0}));
    CHECK((r3.rank_by_player == std::array<std::uint8_t, 3>{2, 0, 1}));
}

void test_point() {
    using namespace libriichi;
    using namespace libriichi::algo;
    const std::vector<int> fus = {20, 25, 30, 40, 50, 60, 70, 80, 90, 100, 110};
    for (int fu : fus) {
        for (int han = 1; han <= 14; ++han) {
            if (han == 1 && fu < 30) continue;
            int base = 0;
            if (han >= 13) base = 8000;
            else if (han >= 11) base = 6000;
            else if (han >= 8) base = 4000;
            else if (han >= 6) base = 3000;
            else if (han >= 5) base = 2000;
            else base = std::min(fu * (1 << (2 + han)), 2000);
            auto gp = [&](int mult) { return (base * mult + 99) / 100 * 100; };

            const Point p_ko = Point::calc(false, static_cast<std::uint8_t>(fu), static_cast<std::uint8_t>(han));
            CHECK(p_ko.tsumo_ko == gp(1));
            CHECK(p_ko.tsumo_oya == gp(2));
            CHECK(p_ko.ron == gp(4));
            CHECK(p_ko.tsumo_total<FourPlayer>(false) == p_ko.tsumo_ko * 2 + p_ko.tsumo_oya);
            CHECK(p_ko.tsumo_total<ThreePlayer>(false) == p_ko.tsumo_ko + p_ko.tsumo_oya);

            const Point p_oya = Point::calc(true, static_cast<std::uint8_t>(fu), static_cast<std::uint8_t>(han));
            CHECK(p_oya.tsumo_ko == gp(2));
            CHECK(p_oya.ron == gp(6));
            CHECK(p_oya.tsumo_total<FourPlayer>(true) == p_oya.tsumo_ko * 3);
            CHECK(p_oya.tsumo_total<ThreePlayer>(true) == p_oya.tsumo_ko * 2);
        }
    }
}

void test_shanten() {
    using namespace libriichi;
    using namespace libriichi::algo::shanten;
    CHECK(calc_all(hand("1111m 333p 222s 444z"), 4) == 1);
    CHECK(calc_all(hand("147m 258p 369s 1234z"), 4) == 6);
    CHECK(calc_all(hand("468m 33346p 7s"), 3) == 2);
    CHECK(calc_all(hand("147m 258p 3s"), 2) == 4);
    CHECK(calc_all(hand("4455s"), 1) == 0);
    CHECK(calc_all(hand("7z"), 0) == 0);
    CHECK(calc_all(hand("15559m 19p 19s 1234z"), 4) == 3);
    CHECK(calc_all(hand("9999m 6677p 88s 355z"), 4) == 2);
    CHECK(calc_all(hand("19m 19p 159s 123456z"), 4) == 1);

    CHECK(calc_all(hand("122334m 678p 37s 22z 5s"), 4) == 0);
    CHECK(calc_all(hand("12223456m 78889p 2m"), 4) == -1);
    CHECK(calc_all(hand("55m"), 0) == -1);
}

void test_agari() {
    using namespace libriichi;
    using namespace libriichi::algo::agari;

    {
        const auto t = hand("2234455m 234p 234s 3m");
        AgariCalculator calc{&t, true, {}, {}, {}, {}, tiles::kE, tiles::kS, tiles::k3m, true};
        CHECK(calc.search_yakus() == Agari::normal(40, 4));
    }
    {
        const auto t = hand("12334m 345p 22s 777z 2m");
        AgariCalculator calc{&t, true, {}, {}, {}, {}, tiles::kE, tiles::kE, tiles::k3m, false};
        const auto p = calc.agari(2, 0)->point(true);
        CHECK((p == algo::Point{7700, 2600, 0}));
    }
    {
        const auto t = hand("2255m 445p 667788s 5p");
        AgariCalculator calc{&t, true, {}, {}, {}, {}, tiles::kE, tiles::kS, tiles::k5p, true};
        CHECK(calc.search_yakus() == Agari::normal(25, 3));
    }
    {
        const auto t = hand("55566677m 11p 7m");
        const std::array<std::uint8_t, 1> ank = {tiles::k9s};
        AgariCalculator calc{&t, true, {}, {}, {}, ank, tiles::kE, tiles::kE, tiles::k7m, false};
        CHECK(calc.search_yakus() == Agari::yakuman(1));
        calc.is_ron = true;
        CHECK(calc.search_yakus() == Agari::normal(80, 4));
    }
    {
        const auto t = hand("111444m 45556s 22z 5s");
        AgariCalculator calc{&t, true, {}, {}, {}, {}, tiles::kS, tiles::kS, tiles::k5s, true};
        CHECK(calc.search_yakus() == Agari::normal(60, 2));
    }
    {
        auto t = hand("12345m 567s 11222z");
        t[tiles::kS] += 1;
        CHECK(check_ankan_after_riichi(t, 4, Tile(tiles::kS), true));
    }
    {
        auto t = hand("123456m 4445s 111z");
        t[tiles::k4s] += 1;
        CHECK(!check_ankan_after_riichi(t, 4, Tile(tiles::k4s), false));
    }
}

void test_sp() {
    using namespace libriichi;
    using namespace libriichi::algo::sp;

    const std::array<Tile, 1> dora = {Tile(tiles::k6m)};
    SPCalculator<FourPlayer> calc{
        4, {}, {}, {}, {}, tiles::kE, tiles::kE, true, 0, dora,
        true, true, true, true, false, true, true
    };
    const auto tehai = hand("45677m 456778p 248s");
    auto seen = tehai;
    seen[tiles::k6m] += 1;
    const InitState init{tehai, {false, false, false}, seen, {false, false, false}};
    const std::int8_t s = algo::shanten::calc_all(tehai, 4);
    const auto cands = calc.calc(init, true, 15, s);
    CHECK(!cands.empty());
    CHECK(cands[0].tile == Tile(tiles::k2s));
    CHECK(cands[0].required_tiles.size() == 17);
    CHECK(cands[0].num_required_tiles == 57);
    CHECK(cands[0].shanten_down);
    CHECK(feq(cands[0].tenpai_probs[0], 0.90023905f));
    CHECK(feq(cands[0].win_probs[0], 0.34794784f));
    CHECK(std::fabs(cands[0].exp_values[0] - 5894.7617f) < 0.05f);
}

void test_mjai_and_state() {
    using namespace libriichi;
    const auto ev = mjai::Event<FourPlayer>::from_json(
        R"({"type":"start_game","names":["A","B","C","D"],"seed":[123,456]})");
    CHECK(ev.type() == mjai::EventType::StartGame);
    CHECK(ev.to_json() == R"({"type":"start_game","names":["A","B","C","D"],"seed":[123,456]})");

    CHECK_THROWS(mjai::Event<FourPlayer>::from_json(R"({"type":"reach","actor":4})"));
    CHECK_THROWS(mjai::Event<ThreePlayer>::from_json(R"({"type":"reach","actor":3})"));
    CHECK_THROWS(mjai::Event<FourPlayer>::from_json(R"({"type":"nukidora","actor":0,"pai":"N"})"));

    state::PlayerState<FourPlayer> st4(0);
    st4.update_json(R"({"type":"start_kyoku","bakaze":"E","dora_marker":"2m","kyoku":1,"honba":0,"kyotaku":0,"oya":0,"scores":[25000,25000,25000,25000],"tehais":[["5mr","9m","3p","1s","4s","4s","5sr","6s","6s","7s","E","E","P"],["?","?","?","?","?","?","?","?","?","?","?","?","?"],["?","?","?","?","?","?","?","?","?","?","?","?","?"],["?","?","?","?","?","?","?","?","?","?","?","?","?"]]})");
    const auto cans4 = st4.update_json(R"({"type":"tsumo","actor":0,"pai":"C"})");
    CHECK(cans4.can_discard);
    const auto [obs4, mask4] = st4.encode_obs(4, false);
    CHECK(obs4.size() == 1012 * 34);
    CHECK(mask4.size() == 46);
    CHECK(mask4[tiles::k5mr] == 1);
    CHECK(mask4[tiles::kC] == 1);

    state::PlayerState<ThreePlayer> st3(0);
    st3.update_json(R"({"type":"start_kyoku","bakaze":"E","dora_marker":"1s","kyoku":1,"honba":0,"kyotaku":0,"oya":0,"scores":[35000,35000,35000],"tehais":[["1m","9m","1p","2p","3p","5pr","6p","7p","1s","2s","3s","E","N"],["?","?","?","?","?","?","?","?","?","?","?","?","?"],["?","?","?","?","?","?","?","?","?","?","?","?","?"]]})");
    const auto cans3 = st3.update_json(R"({"type":"tsumo","actor":0,"pai":"N"})");
    CHECK(cans3.can_discard);
    CHECK(cans3.can_nukidora);
    const auto [obs3, mask3] = st3.encode_obs(5, false);
    CHECK(obs3.size() == 780 * 34);
    CHECK(mask3.size() == 44);
    CHECK(mask3[ThreePlayer::kActionNukidora] == 1);
}

}  // namespace

int main() {
    try {
        const std::filesystem::path data_dir(LIBRIICHI_TEST_DATA_DIR);
        const auto suhai = read_binary_file(data_dir / "shanten_suhai.bin");
        const auto jihai = read_binary_file(data_dir / "shanten_jihai.bin");
        const auto agari = read_binary_file(data_dir / "agari.bin");
        libriichi::algo::shanten::init_tables(suhai, jihai);
        libriichi::algo::agari::init_table(agari);

        test_tile();
        test_hand();
        test_rankings();
        test_point();
        test_shanten();
        test_agari();
        test_sp();
        test_mjai_and_state();

        std::cout << "All C++ core tests passed.\n";
        return 0;
    } catch (const std::exception& exc) {
        std::cerr << "TEST FAILURE: " << exc.what() << "\n";
        return 1;
    }
}
