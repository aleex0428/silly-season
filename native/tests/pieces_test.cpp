// 1.4.0: the player's side of the market and the paddock's memory, piece by piece, on the engine alone (no plugin).
//   pieces_test.exe <data/baseline.json>
#include <algorithm>
#include <cmath>
#include <cstdio>
#include <cstring>
#include <fstream>
#include <map>
#include <set>
#include <sstream>

#include "../src/market.hpp"
#include "../src/text.hpp"

namespace json = swofty::json;
static json::Value g_base;
static int failures = 0;
static void check(bool ok, const std::string &what)
{
    if (!ok)
        ++failures;
    std::printf("  %s %s\n", ok ? "ok  " : "FAIL", what.c_str());
}

// a 2026 career with the player in `team` (a created driver at that overall, or the driver of the game who races there
// when overall is 0), his contract ending in `ends` seasons (0: this one) and read from the game
static ss::State career(uint64_t seed, const std::string &team, float overall = 0, int ends = 0)
{
    ss::State st;
    std::string err;
    if (!ss::init(st, g_base, "f1_career_2026", seed, &err))
        std::printf("  init: %s\n", err.c_str());
    std::vector<ss::GridCar> cars;
    const std::string me = overall > 0 ? "player" : st.team(team)->seats[0];
    for (const ss::Team &t : st.teams)
        for (int k = 0; k < 2; ++k)
            if (const std::string &who = t.seats[static_cast<size_t>(k)]; !who.empty())
                cars.push_back({t.id == team && k == 0 ? me : who, t.id, t.id == team && k == 0, k});
    ss::sync_grid(st, cars);
    ss::Driver *d = st.driver(me);
    if (overall > 0) {
        d->pace = d->racecraft = d->awareness = d->experience = overall;
        d->pace_peak = d->racecraft_peak = d->awareness_peak = d->experience_peak = overall + 2;
        d->born = st.year - 25;
    }
    d->contract = st.year + ends;
    st.me.contract_read = 0;
    st.season_index = 0;
    return st;
}

#include "offers_test.inl"
#include "boss_test.inl"
#include "growth_test.inl"
#include "memory_test.inl"
#include "together_test.inl"
#include "manual_test.inl"
#include "agent_test.inl"
#include "exits_test.inl"

int main(int argc, char **argv)
{
    std::setvbuf(stdout, nullptr, _IONBF, 0); // what it was at, if it crashes
    std::ifstream f(argc > 1 ? argv[1] : "../data/baseline.json", std::ios::binary);
    std::stringstream text;
    text << f.rdbuf();
    g_base = json::parse(text.str(), nullptr);
    // all of them, or the one named: they share nothing, so they can run at the same time
    const std::string part = argc > 2 ? argv[2] : "";
    bool ran = false;
    for (const auto &[name, run] : {std::pair{"offers", &offers_tests}, std::pair{"boss", &boss_tests}, std::pair{"growth", &growth_tests},
                                    std::pair{"memory", &memory_tests}, std::pair{"together", &together_tests}, std::pair{"manual", &manual_tests}, std::pair{"agent", &agent_tests}, std::pair{"exits", &exits_tests}})
        if (part.empty() || part == name) {
            run();
            ran = true;
        }
    if (!ran) {
        std::printf("pieces_test: no part called %s\n", part.c_str());
        return 1;
    }
    std::printf(failures ? "%d check(s) failed\n" : "all pieces pass\n", failures);
    return failures ? 1 : 0;
}
