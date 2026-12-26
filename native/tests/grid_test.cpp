// Checks the real-grid reader on the host: a fake career entity holds entrant rows laid out as the SDK's
// game headers say, and the market must take the game's grid from them.
//
//   grid_test.exe <data/baseline.json>
#define SILLY_SEASON_PREVIEW 1
#include "../src/plugin.cpp"

#include "fake_career.hpp"

static int failures = 0;
static void check(bool ok, const char *what)
{
    std::printf("%s %s\n", ok ? "  ok  " : "  FAIL", what);
    failures += ok ? 0 : 1;
}

// the baseline 2025 grid as rows, with an edit applied: a -> b's seat and b -> a's seat
static void grid_rows(const std::string &swap_a, const std::string &swap_b, const std::string &human)
{
    fake::rows.clear();
    for (const ss::Team &t : g_state.teams)
        for (int k = 0; k < 2; ++k) {
            std::string who = t.seats[static_cast<size_t>(k)];
            if (who == swap_a)
                who = swap_b;
            else if (who == swap_b)
                who = swap_a;
            const ss::Driver *d = g_state.driver(who);
            if (d)
                fake::add_row(static_cast<uint32_t>(d->stat), static_cast<uint32_t>(t.stat), k, who == human);
            else
                std::printf("  (no driver for %s seat %d: '%s')\n", t.id.c_str(), k, who.c_str());
        }
    fake::add_row(71, -1, -1, false); // a reserve without a team
    fake::publish();
}

int main(int argc, char **argv)
{
    if (argc < 2) {
        std::printf("grid_test <baseline.json>\n");
        return 2;
    }
    static SwoftyApi api{};
    api.version = SWOFTY_API_VERSION;
    api.log = fake::log_;
    api.career = &fake::career;
    swofty::api = &api;

    std::ifstream f(argv[1], std::ios::binary);
    std::stringstream text;
    text << f.rdbuf();
    json::Error err;
    json::Value baseline = json::parse(text.str(), &err);
    if (!ss::init(g_state, baseline, "f1_career_2025", 42, nullptr)) {
        std::printf("init failed\n");
        return 1;
    }
    g_loaded = true;
    g_baseline = baseline;
    g_baseline_ok = true;

    std::printf("an edited grid: Verstappen and Russell swapped, Hamilton the human\n");
    grid_rows("max_verstappen", "george_russell", "lewis_hamilton");
    bool ok = sync_real_grid();
    check(ok, "the rows are read");
    check(g_state.driver("max_verstappen") && g_state.driver("max_verstappen")->team == "mercedes", "Verstappen is at Mercedes");
    check(g_state.driver("george_russell") && g_state.driver("george_russell")->team == "redbull", "Russell is at Red Bull");
    check(g_state.player == "lewis_hamilton" && g_state.player_team == "ferrari", "the player is Hamilton at Ferrari");
    check(g_state.protected_ids.empty(), "nobody is protected");

    std::printf("Konnersport stays out of a career that doesn't have it\n");
    {
        const ss::Team *kon = g_state.team("konnersport");
        check(kon && kon->optional && !kon->active, "Konnersport waits off the grid");
        check(g_state.shielded("aiden_jackson") && g_state.shielded("callie_mayer"), "its drivers can't be signed");
        ss::Settings s;
        update_overlay(s);
        bool listed = false;
        for (const UiDriver &u : g_ov.free_agents)
            listed = listed || u.name == "Aiden Jackson";
        for (const UiTeam &t : g_ov.grid)
            listed = listed || t.name == "Konnersport";
        check(!listed, "neither the team nor its drivers show in the hub");
    }

    std::printf("the eleventh team (Konnersport, in the custom team's slot): the market plans it\n");
    grid_rows("", "", "lewis_hamilton");
    fake::add_row(102, 104, 0, false);
    fake::add_row(127, 104, 1, false);
    fake::publish();
    ok = sync_real_grid();
    check(ok, "the rows are read");
    {
        const ss::Team *kon = g_state.team("konnersport");
        check(kon && kon->active, "Konnersport is in this career");
        check(kon && kon->seats[0] == "aiden_jackson" && kon->seats[1] == "callie_mayer", "Jackson and Mayer race for it");
        check(!g_state.shielded("aiden_jackson") && g_state.protected_ids.empty(), "its drivers are part of the market");
        check(g_row_team_stat["konnersport"] == 104, "its seats are written to the slot the game uses (104)");
        ss::Settings s;
        update_overlay(s);
        bool shown = false;
        for (const UiTeam &t : g_ov.grid)
            shown = shown || t.name == "Konnersport";
        check(shown, "the hub shows it");
    }

    // the baseline grid with these two in the cars of a slot, as the game's rows would show them
    auto with_eleventh = [](const char *first, const char *second, uint32_t slot) {
        fake::rows.clear();
        for (const ss::Team &t : g_state.teams)
            for (int k = 0; k < 2 && !t.optional; ++k)
                if (const ss::Driver *d = g_state.driver(t.seats[static_cast<size_t>(k)]))
                    fake::add_row(static_cast<uint32_t>(d->stat), static_cast<uint32_t>(t.stat), k, d->id == "lewis_hamilton");
        for (int k = 0; k < 2; ++k)
            fake::add_row(static_cast<uint32_t>(std::as_const(g_baseline)["drivers"][k ? second : first]["stat"].as_int()), slot, k, false);
        fake::publish();
        return sync_real_grid();
    };
    auto in_hub = [](const char *team) {
        ss::Settings s;
        update_overlay(s);
        return std::any_of(g_ov.grid.begin(), g_ov.grid.end(), [&](const UiTeam &t) { return t.name == team; });
    };
    {
        const ss::State kept = g_state;
        auto fresh = [&] {
            g_state = ss::State{};
            ss::init(g_state, baseline, "f1_career_2025", 42, nullptr);
        };
        std::printf("the eleventh team is APXGP: the same slot, told by its drivers\n");
        fresh();
        check(!g_state.team("zenith_25") && !g_state.driver("zenith_driverfirst"), "APXGP isn't in a market the game doesn't show it to");
        check(!in_hub("APXGP"), "and isn't shown");
        check(with_eleventh("zenith_driverfirst", "zenith_driversecond", 104), "the rows are read");
        {
            const ss::Team *apx = g_state.team("zenith_25");
            check(apx && apx->active && apx->seats[0] == "zenith_driverfirst" && apx->seats[1] == "zenith_driversecond",
                  "APXGP is in this career with Hayes and Pearce");
            check(!g_state.team("konnersport")->active, "Konnersport isn't");
            check(!g_state.shielded("zenith_driversecond") && g_state.shielded("aiden_jackson") && g_state.shielded("callie_mayer"),
                  "Hayes and Pearce are in the market; Jackson and Mayer aren't");
            check(g_row_team_stat["zenith_25"] == 104 && !g_row_team_stat.count("konnersport"), "its seats are written to slot 104");
            check(in_hub("APXGP") && !in_hub("Konnersport"), "the hub shows APXGP, not Konnersport");
        }
        std::printf("APXGP keeps its name when its drivers leave, and in a save\n");
        with_eleventh("jak_crawford", "zenith_driversecond", 104);
        check(g_state.team("zenith_25")->active && g_state.team("zenith_25")->seats[0] == "jak_crawford", "a new team-mate for Pearce");
        with_eleventh("jak_crawford", "victor_martins", 104);
        check(g_state.team("zenith_25")->active && !g_state.team("konnersport")->active, "with neither of them it is still APXGP");
        {
            ss::State back;
            check(ss::from_json(back, ss::to_json(g_state)), "the save reads back");
            g_state = back;
            ss::refresh_from_baseline(g_state, baseline);
            with_eleventh("jak_crawford", "victor_martins", 104);
            check(g_state.team("zenith_25")->active && !g_state.team("konnersport")->active, "and it is APXGP after loading it");
        }
        std::printf("Konnersport is still Konnersport\n");
        fresh();
        with_eleventh("aiden_jackson", "callie_mayer", 104);
        check(g_state.team("konnersport")->active && !g_state.team("zenith_25"), "Jackson and Mayer: Konnersport");
        with_eleventh("jak_crawford", "zenith_driverfirst", 104);
        check(g_state.team("konnersport")->active && !g_state.team("zenith_25")->active, "Hayes put in one of its cars later: still Konnersport");
        fresh();
        with_eleventh("jak_crawford", "victor_martins", 104);
        check(g_state.team("konnersport")->active && !g_state.team("zenith_25"), "nobody's drivers: Konnersport, as before");
        std::printf("APXGP in a slot of its own\n");
        fresh();
        {
            static SwoftyCareerOps own_slot{};
            own_slot.version = SWOFTY_CAREER_OPS_VERSION;
            own_slot.available = [] { return 1; };
            own_slot.team_stat = [](const char *id, uint32_t *out) -> int {
                if (std::string_view(id) != "game/zenith_25")
                    return SWOFTY_ASSET_OK + 1;
                *out = 154;
                return SWOFTY_ASSET_OK;
            };
            swofty::career::detail::set_ops_table(&own_slot);
            with_eleventh("zenith_driverfirst", "zenith_driversecond", 154);
            swofty::career::detail::set_ops_table(nullptr);
            check(g_state.team("zenith_25") && g_state.team("zenith_25")->active && !g_state.team("konnersport")->active &&
                      g_row_team_stat["zenith_25"] == 154,
                  "it is told from its drivers there too, and its seats are written there");
        }

        std::printf("a career 1.4.0 saved, with APXGP taken for Konnersport\n");
        {
            // what 1.4.0 left: Hayes and Pearce, whom it didn't know, in Konnersport's seats
            ss::Value old_base = baseline;
            old_base["careers"]["f1_career_2025"]["grid"].if_object()->erase("zenith_25");
            old_base["teams"].if_object()->erase("zenith_25");
            old_base["drivers"].if_object()->erase("zenith_driverfirst");
            old_base["drivers"].if_object()->erase("zenith_driversecond");
            ss::State old;
            check(ss::init(old, old_base, "f1_career_2025", 42, nullptr) && !old.team("zenith_25"), "the old market doesn't know APXGP");
            std::vector<ss::GridCar> cars;
            for (const ss::Team &t : old.teams)
                for (int k = 0; k < 2 && !t.optional; ++k)
                    cars.push_back({t.seats[static_cast<size_t>(k)], t.id, t.seats[static_cast<size_t>(k)] == "lewis_hamilton", k});
            for (int k = 0; k < 2; ++k) {
                ss::Driver d;
                d.id = k ? "zenith_driversecond" : "zenith_driverfirst";
                d.name = k ? "Joshua Pearce" : "Sonny Hayes";
                d.kind = "f1";
                d.stat = k ? 171 : 170;
                d.born = k ? 1999 : 1971;
                old.drivers.emplace(d.id, d);
                cars.push_back({d.id, "konnersport", false, k});
            }
            ss::sync_grid(old, cars);
            ss::Settings s;
            ss::season_preview(old, s);
            for (int r = 1; r <= 12; ++r)
                ss::complete_round(old, s, r, 24);
            const int points = old.team("konnersport")->points;
            const std::string before = ss::dump_save(ss::to_json(old));
            check(before.find("Konnersport") != std::string::npos, "its news speak of Konnersport");
            ss::from_json(g_state, ss::to_json(old));
            ss::refresh_from_baseline(g_state, baseline);
            const ss::Team *apx = g_state.team("zenith_25"), *kon = g_state.team("konnersport");
            check(apx && apx->active && apx->name == "APXGP" && apx->family == "apxgp" && apx->points == points,
                  "the team is APXGP now, with its season");
            check(kon && !kon->active && kon->name == "Konnersport" && kon->seats[0].empty() && kon->seats[1].empty(), "Konnersport waits off the grid");
            check(g_state.driver("zenith_driverfirst")->team == "zenith_25" && g_state.driver("zenith_driversecond")->team == "zenith_25",
                  "Hayes and Pearce race for it");
            bool told = false;
            for (const ss::NewsItem &n : g_state.news)
                for (const std::string &x : {n.title, n.body, n.title_en, n.body_en, n.title_es, n.body_es, n.from, n.to})
                    told = told || x.find("onnersport") != std::string::npos || x.find("KONNERSPORT") != std::string::npos;
            check(!told, "no news of this career names Konnersport");
            check(!g_state.shielded("aiden_jackson"), "Jackson, on the market until now, stays on it");
            const std::string once = ss::dump_save(ss::to_json(g_state));
            ss::State again;
            ss::from_json(again, ss::to_json(g_state));
            ss::refresh_from_baseline(again, baseline);
            check(ss::dump_save(ss::to_json(again)) == once, "a second load changes nothing");
            check(with_eleventh("zenith_driverfirst", "zenith_driversecond", 104) && g_state.team("zenith_25")->active &&
                      !g_state.team("konnersport")->active,
                  "and the game's rows agree");
            // a real Konnersport career is left alone
            ss::State kon_old;
            ss::init(kon_old, old_base, "f1_career_2025", 42, nullptr);
            cars.pop_back();
            cars.pop_back();
            cars.push_back({"aiden_jackson", "konnersport", false, 0});
            cars.push_back({"callie_mayer", "konnersport", false, 1});
            ss::sync_grid(kon_old, cars);
            ss::refresh_from_baseline(kon_old, baseline);
            check(kon_old.team("konnersport")->active && !kon_old.team("zenith_25"), "a Konnersport career stays one");
        }
        g_state = kept;
    }

    std::printf("My Team in the custom team's slot: the player's own team, not Konnersport\n");
    fake::rows.clear();
    for (const ss::Team &t : g_state.teams)
        for (int k = 0; k < 2; ++k)
            if (const ss::Driver *d = g_state.driver(t.seats[static_cast<size_t>(k)]))
                if (d->id != "lewis_hamilton" && d->id != "liam_lawson" && t.id != "konnersport")
                    fake::add_row(static_cast<uint32_t>(d->stat), static_cast<uint32_t>(t.stat), k, false);
    fake::add_row(9000, 104, 0, true);
    fake::add_row(static_cast<uint32_t>(g_state.driver("liam_lawson")->stat), 104, 1, false);
    fake::publish();
    ok = sync_real_grid();
    check(ok, "the rows are read");
    check(g_state.player_team.empty() && !g_own_team_name.empty(), "the player drives for his own team");
    check(g_state.shielded("liam_lawson"), "his team-mate Lawson is protected");
    check(!g_state.team("konnersport")->active, "Konnersport isn't in this career");
    {
        ss::Settings s;
        update_overlay(s);
        const UiTeam *own = nullptr;
        for (const UiTeam &t : g_ov.grid)
            if (t.id == "#own")
                own = &t;
        check(own && own->name == "My Team" && own->seat[1].name == "Liam Lawson", "My Team is the twelfth team of the grid page, with Lawson");
        bool lawson = false;
        for (const UiDriver &u : g_ov.drivers)
            lawson = lawson || (u.name == "Liam Lawson" && u.team == "My Team");
        check(lawson, "Lawson is in the drivers' table as a My Team driver");
        check(g_ov.team_card("#own") != nullptr, "My Team has a team card");
        int ranks = 0;
        for (const UiTeam &t : g_ov.teams)
            ranks += t.rank >= 1 && t.rank <= static_cast<int>(g_ov.teams.size());
        check(ranks == static_cast<int>(g_ov.teams.size()), "every team, My Team included, has a place in the order");
    }
    {
        ss::Settings s;
        auto picks = ss::scout(g_state, s, "", 5);
        check(!picks.empty(), "the scout has a shortlist for the second seat");
        bool sane = true;
        for (const ss::ScoutPick &p : picks)
            sane = sane && p.driver != "liam_lawson" && p.driver != g_state.player && !g_state.shielded(p.driver);
        check(sane, "the shortlist leaves out the team-mate, the player and protected drivers");
    }

    std::printf("My Team: the human and his team-mate race for a team the baseline doesn't have\n");
    fake::rows.clear();
    for (const ss::Team &t : g_state.teams)
        for (int k = 0; k < 2; ++k)
            if (const ss::Driver *d = g_state.driver(t.seats[static_cast<size_t>(k)]))
                if (d->id != "lewis_hamilton" && d->id != "liam_lawson")
                    fake::add_row(static_cast<uint32_t>(d->stat), static_cast<uint32_t>(t.stat), k, false);
    fake::add_row(9000, 900, 0, true); // a created driver in his own team
    fake::add_row(static_cast<uint32_t>(g_state.driver("liam_lawson")->stat), 900, 1, false);
    fake::publish();
    ok = sync_real_grid();
    check(ok, "the rows are read");
    check(g_state.player_team.empty() && !g_own_team_name.empty(), "the player drives for his own team");
    check(g_state.shielded("liam_lawson"), "his team-mate Lawson is protected");
    check(g_state.driver("liam_lawson")->team.empty(), "Lawson is on no team the market plans");
    {
        ss::Settings s;
        update_overlay(s);
        check(g_ov.has_player && g_ov.player_team == "My Team" && g_ov.teammate == "Liam Lawson", "the hub shows the player's own team");
    }

    std::printf("a career met in its fifth season (2029 in a 2025 career)\n");
    {
        g_state.group = "f1_career_2025";
        int before = g_state.driver("max_verstappen")->contract;
        check(realign_year(4), "the market moves on");
        check(g_state.year == 2029, "the market's year is 2029");
        const ss::Driver *v = g_state.driver("max_verstappen");
        check(v->contract == before + 4 && v->contract >= 2029, "Verstappen's contract moves on four years");
        check(!realign_year(4), "a second visit changes nothing");
        bool veterans_off = true;
        for (const auto &[id, d] : g_state.drivers)
            if (d.team.empty() && d.kind == "f1" && d.age(2029) >= 36 && !d.retired && !g_state.shielded(id) && id != g_state.player)
                veterans_off = false;
        check(veterans_off, "veterans off the grid have retired");
    }

    std::printf("the season's results come from the standings, each round once\n");
    {
        // back to the 2025 grid with Hamilton the human
        g_state.protected_ids.clear();
        grid_rows("", "", "lewis_hamilton");
        sync_real_grid();
        std::vector<uint32_t> order;
        for (const char *id : {"max_verstappen", "lando_norris", "oscar_piastri", "charles_leclerc", "lewis_hamilton", "george_russell",
                               "andrea-kimi_antonelli", "alex_albon", "carlos_sainz-jr", "fernando_alonso", "lance_stroll", "pierre_gasly",
                               "franco_colapinto", "esteban_ocon", "oliver_bearman", "nico_hulkenberg", "gabriel_bortoleto", "yuki_tsunoda",
                               "liam_lawson", "isack_hadjar"})
            if (const ss::Driver *d = g_state.driver(id))
                order.push_back(static_cast<uint32_t>(d->stat));
        check(order.size() == 20, "twenty drivers in the race");
        fake::add_round(order);
        std::vector<uint32_t> reversed(order.rbegin(), order.rend());
        fake::add_round(reversed);
        fake::publish_standings();
        static SwoftyCareerOps standings_ops{};
        standings_ops.version = SWOFTY_CAREER_OPS_VERSION;
        standings_ops.available = [] { return 1; };
        standings_ops.standings = fake::standings_call;
        swofty::career::detail::set_ops_table(&standings_ops);
        g_state.results_read = 0;
        g_state.round = 2; // 15 Nov: a round of the table counts once it is over (here: the market is past both)
        int v_before = g_state.driver("max_verstappen")->points, h_before = g_state.driver("isack_hadjar")->points;
        take_season_data();
        check(g_results_rounds == 2, "two rounds run");
        check(g_state.results_read == 2, "both rounds taken");
        check(g_state.driver("max_verstappen")->points == v_before + 25 + 0, "Verstappen: a win and a last place");
        check(g_state.driver("isack_hadjar")->points == h_before + 0 + 25, "Hadjar: a last place and a win");
        take_season_data();
        check(g_state.driver("max_verstappen")->points == v_before + 25, "a second visit takes nothing twice");
    }

    std::printf("the player's secret meeting is news once\n");
    {
        size_t news = g_state.news.size();
        g_player_stat = static_cast<uint32_t>(g_state.driver("lewis_hamilton")->stat);
        fake::set_meeting(g_player_stat, 77, static_cast<uint32_t>(g_state.team("mclaren")->stat));
        take_season_data();
        check(g_state.news.size() == news + 1 && g_state.news.back().title.find("MCLAREN") != std::string::npos,
              "the paddock hears of a meeting with McLaren");
        take_season_data();
        check(g_state.news.size() == news + 1, "the same meeting isn't news twice");
    }

    std::printf("drivers of the game the baseline doesn't have (More Driver Models)\n");
    {
        float now = 0, peak = 0;
        check(game_pool::curve("@v2@minx:0,maxx:10,miny:0,maxy:100,0:0.85,0:0.85,1:0.89,1:0.89", now, peak) &&
                  std::fabs(now - 85) < 0.01f && std::fabs(peak - 89) < 0.01f,
              "a statistics curve gives the rating now and at its peak");
        check(game_pool::words("lng_andrea_kimi") == "Andrea Kimi", "a name key gives the name");
        std::vector<ss::GameDriver> pool;
        ss::GameDriver hartley;
        hartley.id = "extra_hartley";
        hartley.name = "Extra Hartley";
        hartley.stat = 253;
        hartley.born = 2000;
        hartley.rated = true;
        hartley.pace = 80, hartley.racecraft = 82, hartley.awareness = 84, hartley.experience = 88;
        hartley.pace_peak = 80, hartley.racecraft_peak = 82, hartley.awareness_peak = 84, hartley.experience_peak = 88;
        pool.push_back(hartley);
        ss::GameDriver prost;
        prost.id = "alain_prost";
        prost.name = "Alain Prost";
        prost.born = 1900;
        prost.legend = true;
        pool.push_back(prost);
        ss::GameDriver known;
        known.id = "max_verstappen";
        pool.push_back(known);
        int added = ss::adopt_game_drivers(g_state, pool);
        check(added == 2, "two drivers new to the market");
        const ss::Driver *h = g_state.driver("extra_hartley");
        check(h && h->pace == 80 && h->kind == "pool" && h->team.empty() && !g_state.shielded("extra_hartley"),
              "a driver another addon adds is a free agent with the game's ratings");
        const ss::Driver *p = g_state.driver("alain_prost");
        check(p && p->kind == "legend" && p->age(g_state.year) >= 26 && p->age(g_state.year) <= 33,
              "Prost is a legend with an age that fits (the game says 1900)");
        check(ss::adopt_game_drivers(g_state, pool) == 0, "a second read adds nobody");
        // a player's report (24 Dec): with Legends off, More Driver Models' drivers of F1's past were free agents
        const char *const past[] = {"kimi_raikkonen", "esteban_gutierrez", "kamui_kobayashi", "sebastian_vettel", "pastor_maldonado"};
        std::vector<ss::GameDriver> old;
        for (const char *id : past) {
            ss::GameDriver o;
            o.id = o.name = id;
            o.kind = "pool";
            o.born = 1900;
            o.rated = true;
            o.pace = o.racecraft = o.awareness = o.experience = o.pace_peak = o.racecraft_peak = o.awareness_peak = o.experience_peak = 88;
            o.legend = ss::past_driver(id);
            old.push_back(o);
        }
        ss::GameDriver recent = hartley;
        recent.id = recent.name = "daniel_ricciardo";
        recent.legend = ss::past_driver(recent.id);
        old.push_back(recent);
        ss::State joined = g_state;
        ss::adopt_game_drivers(joined, old);
        // a market saved by 1.3.1: they are in it already, as ordinary free agents; one of them races now, and another
        // raced earlier in this career
        ss::State saved = g_state;
        for (ss::GameDriver o : old) {
            o.legend = false;
            ss::adopt_game_drivers(saved, {o});
        }
        saved.driver("pastor_maldonado")->team = "haas_26";
        saved.driver("sebastian_vettel")->c_starts = 20;
        ss::adopt_game_drivers(saved, old);
        ss::Settings off, on;
        on.legends = true;
        for (const char *id : past) {
            check(joined.driver(id)->kind == "legend" && !ss::on_the_market(joined, off, id) && ss::on_the_market(joined, on, id),
                  (std::string(id) + " is only on the market with Legends on").c_str());
            const bool raced = std::string(id) == "pastor_maldonado" || std::string(id) == "sebastian_vettel";
            check(saved.driver(id)->kind == (raced ? "pool" : "legend"), (std::string(id) + " in a saved market" + (raced ? " races or raced: he stays" : "")).c_str());
        }
        {   // one of them races because the player put him there (an editor), or is his team-mate in My Team
            ss::State mine = joined;
            mine.driver("kimi_raikkonen")->team = "haas_26";
            mine.own_mate = "kamui_kobayashi";
            ss::adopt_game_drivers(mine, old);
            check(mine.driver("kimi_raikkonen")->kind == "pool" && ss::on_the_market(mine, off, "kimi_raikkonen"),
                  "a driver of the past who races is a driver like any other");
            check(mine.driver("kamui_kobayashi")->kind == "pool", "so is the player's team-mate in his own team");
            ss::State first = g_state;
            first.own_mate = "kamui_kobayashi";
            ss::adopt_game_drivers(first, old);
            check(first.driver("kamui_kobayashi")->kind == "pool", "from the first read too");
        }
        for (uint64_t seed = 1; seed <= 6; ++seed) { // a market saved mid-season with one of them already in talks
            ss::State st = g_state;
            st.rng = st.seed = seed * 977;
            st.round = 0;
            st.finalised = false;
            for (ss::GameDriver o : old) {
                o.legend = false;
                ss::adopt_game_drivers(st, {o});
            }
            for (int r = 1; r <= 14; ++r)
                ss::complete_round(st, off, r, 24);
            for (ss::Deal &d : st.deals)
                if (d.stage != ss::Stage::collapsed && (d.driver == "kimi_raikkonen" || d.driver == "esteban_gutierrez" || d.driver == "kamui_kobayashi"))
                    d.stage = ss::Stage::collapsed;
            ss::Deal talks;
            talks.id = st.next_deal_id++;
            talks.driver = "kimi_raikkonen";
            talks.team = st.teams.front().id;
            talks.kind = "transfer";
            talks.year = st.year + 1;
            talks.until = st.year + 2;
            talks.stage = ss::Stage::talks;
            talks.opened = 12;
            st.deals.push_back(talks);
            ss::adopt_game_drivers(st, old);
            const int from = st.next_news_id;
            for (int r = 15; r <= 24; ++r)
                ss::complete_round(st, off, r, 24);
            bool seated = false, open = false, signed_up = false;
            for (const auto &[team, pair] : st.next_grid)
                for (const std::string &who : pair)
                    seated |= who == "kimi_raikkonen" || who == "esteban_gutierrez" || who == "kamui_kobayashi";
            for (const ss::Deal &d : st.deals)
                open |= d.id == talks.id && d.stage != ss::Stage::collapsed;
            for (const ss::NewsItem &n : st.news)
                signed_up |= n.id >= from && n.kind == "official" && n.driver == "kimi_raikkonen";
            check(st.finalised && !seated && !open && !signed_up, "his talks fall through and he gets no seat");
        }
        check(joined.driver("daniel_ricciardo")->kind == "pool" && ss::on_the_market(joined, off, "daniel_ricciardo"),
              "a driver who raced in F1 lately is an ordinary free agent");
    }

    std::printf("1.4.0: the player's own market says what the panel shows\n");
    {
        int told = 0, bad = 0, renewed_only = 0;
        for (uint64_t seed = 1; seed <= 60; ++seed) {
            ss::State st;
            std::string err;
            check(ss::init(st, g_baseline, "f1_career_2026", seed, &err), "a market to test with");
            std::vector<ss::GridCar> cars;
            const std::string mine = seed % 3 == 0 ? "gm_cadillac_26" : seed % 3 == 1 ? "haas_26" : "renault_26";
            std::string me;
            for (const ss::Team &t : st.teams)
                for (int k = 0; k < 2; ++k) {
                    const bool human = t.id == mine && k == 0;
                    if (human)
                        me = t.seats[0];
                    if (!t.seats[static_cast<size_t>(k)].empty())
                        cars.push_back({t.seats[static_cast<size_t>(k)], t.id, human, k});
                }
            if (me.empty())
                continue;
            ss::sync_grid(st, cars);
            ss::Settings s;
            s.rumours = ss::Rumours::many;
            for (int r = 1; r <= 24; ++r) {
                const int from = st.next_news_id;
                ss::complete_round(st, s, r, 24);
                for (const ss::NewsItem &n : st.news) {
                    if (n.id < from || n.kind != "player")
                        continue;
                    // the teams it names, and how much they want him now
                    for (const ss::Suitor &x : ss::player_suitors(st, s))
                        if (x.status != "own" && n.body_en.find(st.team(x.team)->name) != std::string::npos) {
                            ++told;
                            bad += x.status == "cool";
                        }
                    renewed_only += n.body_en.find(st.team(mine)->name) != std::string::npos;
                }
            }
        }
        std::printf("  (%d stories of a team that wants him, %d of a team that doesn't; %d of his own team)\n", told, bad, renewed_only);
        check(told > 20 && bad == 0, "a team is only said to want him when the panel says so");
    }
    std::printf("1.4.0: an offer the player accepted, in the market's plan\n");
    for (int ending = 0; ending < 3; ++ending) { // he signs it in the game, he stays where he was, he turns up somewhere else
        int careers = 0, planned = 0, old_seat = 0, twice = 0, holes = 0, writes = 0, elsewhere = 0, exits = 0;
        for (uint64_t seed = 1; seed <= 90; ++seed) {
            ss::State st;
            std::string err;
            ss::init(st, g_baseline, "f1_career_2026", seed, &err);
            const std::string old_team = seed % 2 ? "haas_26" : "sauber_26", deal_team = seed % 3 ? "williams_26" : "mclaren_26",
                              third = "renault_26";
            const std::string me = seed % 4 ? "player" : st.team(old_team)->seats[0];
            std::vector<ss::GridCar> cars;
            for (const ss::Team &t : st.teams)
                for (int k = 0; k < 2; ++k)
                    if (!t.seats[static_cast<size_t>(k)].empty())
                        cars.push_back({t.id == old_team && k == 0 ? me : t.seats[static_cast<size_t>(k)], t.id, t.id == old_team && k == 0, k});
            ss::sync_grid(st, cars);
            st.driver(me)->contract = st.year;
            ss::Settings s;
            s.offers = false; // only the plan here
            s.protect_teammate = seed % 5 == 0;
            for (int r = 1; r <= 24; ++r) {
                if (r == 14) {
                    ss::Offer o;
                    o.id = st.me.next_offer++;
                    o.team = deal_team;
                    o.made = o.until = r;
                    o.state = "accepted";
                    st.me.offers.push_back(o);
                }
                ss::complete_round(st, s, r, 24);
                if (r >= 14 && r < 24) {
                    const auto g = ss::projected_grid(st, s);
                    planned += g.at(deal_team)[0] == me || g.at(deal_team)[1] == me;
                    old_seat += g.at(old_team)[0] == me || g.at(old_team)[1] == me;
                }
            }
            const auto &grid = st.next_grid;
            elsewhere += grid.at(deal_team)[0] != me && grid.at(deal_team)[1] != me;
            old_seat += grid.at(old_team)[0] == me || grid.at(old_team)[1] == me || grid.at(old_team)[0].empty() || grid.at(old_team)[1].empty();
            for (const ss::Move &m : st.history)
                exits += m.driver == me;
            const std::string now = ending == 0 ? deal_team : ending == 1 ? old_team : third;
            const size_t seat = seed / 7 % 2;
            if (now != old_team) {
                const std::string out = st.team(now)->seats[seat];
                cars.clear();
                for (const ss::Team &t : st.teams)
                    for (int k = 0; k < 2; ++k) {
                        std::string who = t.seats[static_cast<size_t>(k)];
                        who = who == me ? out : who == out ? me : who;
                        if (!who.empty())
                            cars.push_back({who, t.id, who == me, k});
                    }
                ss::sync_grid(st, cars);
            }
            const auto changes = ss::start_new_season(st, s, nullptr);
            ++careers;
            for (const ss::SeatChange &c : changes)
                writes += c.driver == me;
            std::map<std::string, int> cars_of;
            for (const ss::Team &t : st.teams)
                if (t.active)
                    for (const std::string &who : t.seats) {
                        holes += who.empty();
                        ++cars_of[who];
                    }
            for (const auto &[who, n] : cars_of)
                twice += !who.empty() && n > 1;
            elsewhere += st.driver(me)->team != now;
        }
        std::printf("  (%d careers: shown there %d times of %d, in his old car %d, two cars %d, empty cars %d)\n", careers, planned, careers * 10,
                    old_seat, twice, holes);
        check(planned == careers * 10 && old_seat == 0, "from the day he accepts, next season's grid has him there and his old car for somebody else");
        check(elsewhere == 0 && exits == 0, "the market takes him for nobody's exit, and he is where the game has him");
        check(twice == 0 && holes == 0 && writes == 0, "at the new season every car has one driver, and his is never written");
    }
    std::printf("1.4.0: what every piece shares: trust, promises, grudges, milestones\n");
    {
        ss::State st;
        std::string err;
        ss::init(st, g_baseline, "f1_career_2026", 3, &err);
        ss::Driver *d = st.driver("lando_norris");
        for (int i = 0; i < 12; ++i)
            ss::remember(st, d->id, "win", "mclaren_26", "", i == 0 ? 9 : 1 + i % 3);
        check(d->milestones.size() == ss::kMilestones && d->milestones.front().weight == 9, "eight milestones at most, and the big one stays");
        st.player_team = "haas_26";
        check(ss::trust_step(st) == 0, "a boss nobody has met yet: neither here nor there");
        ss::trust(st, 25, "race", "3");
        check(st.me.boss.team == "haas_26" && st.me.boss.name == st.team("haas_26")->tp_name && st.me.boss.trust == 75 && ss::trust_step(st) == 1,
              "trust goes to his own team's principal");
        for (int i = 0; i < 9; ++i)
            ss::trust(st, 30, "race", "1");
        check(st.me.boss.trust == 100 && ss::trust_step(st) == 2 && st.me.boss.log.size() == ss::kTrustLog && st.me.boss.log.back().change == 0 + 0,
              "to 100 at most, with the change that really happened");
        ss::hold_grudge(st, "williams_26");
        check(st.me.grudges["williams_26"] == st.year + 3, "a grudge lasts three seasons");
        ss::promised(st, "stay", "haas_26");
        ss::promised(st, "stay", "haas_26");
        check(st.me.promises.size() == 1, "the same promise twice is one");
        ss::settle_promises(st, "stay", "haas_26", false);
        check(st.me.promises[0].state == "broken", "and it can be broken");
    }
    std::printf("1.4.0: the player's career and the paddock's memory in the save\n");
    {
        ss::State st;
        std::string err;
        ss::init(st, g_baseline, "f1_career_2026", 11, &err);
        const std::string plain = ss::dump_save(ss::to_json(st));
        for (const char *key : {"\"me\"", "\"rivalries\"", "\"recalled\"", "\"arc\"", "\"milestones\""})
            check(plain.find(key) == std::string::npos, "a career without any of it writes nothing new");
        ss::PlayerCareer &me = st.me;
        me.offers.push_back({3, "haas_26", "first", "esteban_ocon", 8, 12, 15, "asked", "role", false, true, true});
        me.offers.push_back({4, "williams_26", "second", "", 0, 13, 20, "open", "", true, false, false});
        me.next_offer = 5;
        me.boss = {"williams_26", "Marcus Hale", 64.5f, 2026, 7, true, 2, -3, {{2026, 12, 4, "race", "7"}, {2026, 13, -6, "press", ""}}};
        me.requests.push_back({"mate", "carlos_sainz-jr", "no_contract", 2026, 9, 10});
        me.promises.push_back({"stay", "williams_26", "broken", 2026, 8});
        me.grudges["haas_26"] = 2028;
        me.contract_read = 0;
        me.contract_broken = true;
        me.signed_team = "haas_26";
        me.signed_year = 2026;
        me.signed_round = 20;
        st.rivalries.push_back({"lando_norris", "oscar_piastri", "mates", 2, 2026});
        st.recalled["sacked|lando_norris"] = 2027;
        st.driver("lando_norris")->arc = 3;
        st.driver("lando_norris")->milestones.push_back({"title", "mclaren_26", "", 2026, 24, 9});
        ss::State back;
        const std::string text = ss::dump_save(ss::to_json(st));
        check(ss::from_json(back, json::parse(text, nullptr)), "a career with all of it loads");
        check(back.me == st.me, "the player's career comes back as it was");
        check(back.rivalries == st.rivalries && back.recalled == st.recalled, "so do the rivalries and what was recalled");
        check(back.driver("lando_norris")->arc == 3 && back.driver("lando_norris")->milestones == st.driver("lando_norris")->milestones,
              "and a driver's milestones");
        check(ss::dump_save(ss::to_json(back)) == text, "saved again, it is the same file");
        // a save somebody edited by hand
        std::string odd = text;
        for (auto [a, b] : {std::pair{"\"trust\":64.5", "\"trust\":900"}, {"\"level\":2", "\"level\":77"}, {"\"arc\":3", "\"arc\":-9"},
                            {"\"role\":\"second\"", "\"role\":\"king\""}, {"\"state\":\"asked\"", "\"state\":17"}}) {
            const size_t at = odd.find(a);
            check(at != std::string::npos, a);
            if (at != std::string::npos)
                odd.replace(at, std::strlen(a), b);
        }
        ss::State mended;
        check(ss::from_json(mended, json::parse(odd, nullptr)), "a damaged one loads too");
        check(mended.me.boss.trust == 100 && mended.rivalries[0].level == 3 && mended.driver("lando_norris")->arc == 0 &&
                  mended.me.offers.size() == 2 && mended.me.offers[1].role == "equal" && mended.me.offers[0].state == "expired",
              "with its numbers and words brought back to what they can be");
    }
    std::printf("1.4.0: the player changes teams\n");
    {
        ss::State st;
        std::string err;
        ss::init(st, g_baseline, "f1_career_2026", 5, &err);
        auto grid = [&](const std::string &team) {
            std::vector<ss::GridCar> cars;
            for (const ss::Team &t : st.teams)
                for (int k = 0; k < 2; ++k) {
                    std::string who = t.seats[static_cast<size_t>(k)];
                    if (t.id == team && k == 0)
                        cars.push_back({"player", t.id, true, 0});
                    else if (!who.empty() && who != "player")
                        cars.push_back({who, t.id, false, k});
                }
            ss::sync_grid(st, cars);
        };
        grid("haas_26");
        check(st.player_team == "haas_26" && st.history.empty(), "his first team is no move");
        st.player_loyalty = 2;
        st.team_comfort = -2;
        st.push_signing = true;
        st.teammate_wish = "lando_norris";
        grid("haas_26");
        check(st.player_loyalty == 2 && st.team_comfort == -2, "the same team changes nothing");
        const int from = st.next_news_id;
        grid("williams_26");
        check(st.player_loyalty == 0 && st.team_comfort == 0 && !st.push_signing && st.teammate_wish.empty(),
              "what he promised or asked his old team stays there");
        check(st.history.size() == 1 && st.history.back().driver == "player" && st.history.back().from == "haas_26" &&
                  st.history.back().to == "williams_26", "his move is in the archive");
        int stories = 0;
        for (const ss::NewsItem &n : st.news)
            stories += n.id >= from && n.kind == "player" && n.body_en.find("Williams") != std::string::npos;
        check(stories == 1, "and in the news, once");
    }

    std::printf("the esports drivers can be left out of the market\n");
    {   // a player's report (25 Dec): switched off in the game, they were still free agents in F7
        const std::set<std::string> racers{"brendon_leigh", "david_tonizza", "jarno_opmeer", "lucas_blakeley", "frederik_rasmussen"};
        ss::State base; // 2026: all five are in its pool
        ss::init(base, g_baseline, "f1_career_2026", 7, nullptr);
        ss::Settings on, off;
        off.esports = false;
        for (const std::string &id : racers)
            check(base.driver(id) && ss::on_the_market(base, on, id) && !ss::on_the_market(base, off, id), (id + " is only on the market with the setting on").c_str());
        ss::State some = base;
        some.driver("jarno_opmeer")->team = "haas_26";
        ss::Deal signed_up, talks;
        signed_up.driver = "brendon_leigh";
        talks.driver = "david_tonizza";
        signed_up.team = talks.team = "haas_26";
        signed_up.year = talks.year = some.year + 1;
        signed_up.stage = ss::Stage::official;
        talks.stage = ss::Stage::talks;
        some.deals = {signed_up, talks};
        some.teams[0].reserve = "lucas_blakeley";
        some.teams[1].reserve = "matias_zagazeta";
        check(ss::on_the_market(some, off, "jarno_opmeer") && ss::on_the_market(some, off, "brendon_leigh"), "the ones who race or have signed stay");
        ss::State kept = some;
        check(ss::drop_left_out(kept, on) == 0 && kept.teams[0].reserve == "lucas_blakeley", "nothing changes with the setting on");
        check(ss::drop_left_out(some, off) == 2 && some.teams[0].reserve.empty() && some.teams[1].reserve == "matias_zagazeta" &&
                  some.deals[0].stage == ss::Stage::official && some.deals[1].stage == ss::Stage::collapsed,
              "the others leave their reserve seat and their talks, and nobody else does");
        int seen = 0;
        for (uint64_t seed = 1; seed <= 8; ++seed) {
            ss::State st = base;
            st.rng = st.seed = seed * 977;
            st.round = 0;
            st.finalised = false;
            for (int season = 0; season < 4; ++season) {
                ss::drop_left_out(st, off);
                for (int r = 1; r <= 24; ++r)
                    ss::complete_round(st, off, r, 24);
                for (const auto &[team, pair] : st.next_grid)
                    seen += static_cast<int>(racers.count(pair[0]) + racers.count(pair[1]));
                for (const ss::Team &t : st.teams)
                    seen += static_cast<int>(racers.count(t.reserve) + racers.count(t.seats[0]) + racers.count(t.seats[1]));
                for (const ss::Deal &d : st.deals)
                    seen += static_cast<int>(racers.count(d.driver));
                ss::start_new_season(st, off);
            }
        }
        check(seen == 0, ("in 32 seasons nobody signs, seats or talks to one: " + std::to_string(seen)).c_str());
    }

    std::printf("the player changes teams over the winter: his old seat isn't his any more\n");
    {
        int back = 0, twice = 0, holes = 0, lost = 0, careers = 0;
        for (uint64_t seed = 1; seed <= 120; ++seed) {
            ss::State st;
            std::string err;
            ss::init(st, g_baseline, "f1_career_2026", seed, &err);
            const std::string old_team = seed % 2 ? "haas_26" : "williams_26", new_team = seed % 3 ? "renault_26" : "ferrari_26";
            const bool custom = seed % 4 != 0; // a created driver, or a driver of the game
            std::string me;
            std::vector<ss::GridCar> cars;
            for (const ss::Team &t : st.teams)
                for (int k = 0; k < 2; ++k) {
                    const std::string who = t.seats[static_cast<size_t>(k)];
                    const bool human = t.id == old_team && k == static_cast<int>(seed / 2 % 2);
                    if (human)
                        me = custom ? "player" : who;
                    if (!who.empty())
                        cars.push_back({human ? me : who, t.id, human, k});
                }
            ss::sync_grid(st, cars);
            ss::Settings s;
            s.protect_teammate = seed % 5 < 2;
            for (int r = 1; r <= 24; ++r)
                ss::complete_round(st, s, r, 24);
            // the game moves him; the driver who had that car takes his (the game's own swap)
            cars.clear();
            const size_t seat = seed / 5 % 2;
            const std::string out = st.team(new_team)->seats[seat];
            for (const ss::Team &t : st.teams)
                for (int k = 0; k < 2; ++k) {
                    std::string who = t.seats[static_cast<size_t>(k)];
                    who = who == me ? out : who == out ? me : who;
                    if (!who.empty())
                        cars.push_back({who, t.id, who == me, k});
                }
            ss::sync_grid(st, cars);
            const auto changes = ss::start_new_season(st, s, nullptr);
            ++careers;
            for (const ss::SeatChange &c : changes)
                back += c.driver == me;
            std::map<std::string, int> cars_of;
            for (const ss::Team &t : st.teams)
                if (t.active)
                    for (const std::string &who : t.seats) {
                        holes += who.empty();
                        ++cars_of[who];
                    }
            for (const auto &[who, n] : cars_of)
                twice += !who.empty() && n > 1;
            lost += st.driver(me)->team != new_team;
        }
        std::printf("  (%d careers: %d writes of the player, %d drivers in two cars, %d empty cars)\n", careers, back, twice, holes);
        check(back == 0, "the market never plans him back into it");
        check(twice == 0 && holes == 0, "every car has one driver, and every driver one car");
        check(lost == 0, "he stays where the game put him");
    }

    std::printf("1.1.0 phase 5: who the game takes for a seat (race drivers, free agents; not reserves)\n");
    {
        // a driver off the grid with a stat id: as a reserve (a team, no seat), then as a free agent
        std::string spare;
        for (const auto &[id, d] : g_state.drivers)
            if (d.team.empty() && d.stat > 0 && d.stat != 71 && !d.retired && d.kind != "player" && g_state.driver(id) &&
                id.find("extra") == std::string::npos && d.stat < 3000) {
                spare = id;
                break;
            }
        check(!spare.empty(), "a driver off the grid to test with");
        uint32_t spare_stat = spare.empty() ? 0 : static_cast<uint32_t>(g_state.driver(spare)->stat);
        grid_rows("", "", "lewis_hamilton");
        fake::add_row(spare_stat, 0, -1, false); // Mercedes' reserve: a team, no race seat
        fake::publish();
        check(sync_real_grid() && g_state.game_rows_known, "the rows say who can take a seat");
        check(g_state.seatable("max_verstappen"), "a race driver can take a seat");
        check(!g_state.seatable(spare), "a reserve can't (the core refuses him)");
        grid_rows("", "", "lewis_hamilton");
        fake::add_row(spare_stat, -1, -1, false); // now a free agent
        fake::publish();
        check(sync_real_grid() && g_state.seatable(spare), "a free agent can");
        // a sacking the game turns down: the market undoes it and its news goes
        ss::Settings s;
        ss::Team *t = g_state.team("williams");
        std::string out = t ? t->seats[0] : std::string();
        ss::State::Change ch;
        ch.kind = "sacking";
        ch.team = "williams";
        ch.seat = 0;
        ch.out = out;
        ch.in = spare;
        ch.out_contract = g_state.driver(out) ? g_state.driver(out)->contract : 0;
        ch.news = 999999;
        ch.round = g_state.round;
        g_state.changes.push_back(ch);
        if (t)
            t->seats[0] = spare; // as midseason() leaves the model
        g_state.driver(spare)->team = "williams";
        g_state.driver(spare)->seat = 0;
        if (ss::Driver *o = g_state.driver(out)) {
            o->team.clear();
            o->seat = -1;
            o->released = true;
        }
        g_state.pending.push_back({"williams", 0, spare, "midseason"});
        swofty::career::detail::set_ops_table(nullptr);
        apply_changes(ss::take_pending(g_state), "mid-season"); // no career ops on the host: the write fails
        check(t && t->seats[0] == out && g_state.driver(out)->team == "williams" && !g_state.driver(out)->released,
              "a refused sacking is undone: the driver keeps his seat");
        check(g_state.changes.empty(), "and the change is gone");
    }

    std::printf("F2 Revamp: silly_season.market's sign() takes a promotion as a signing\n");
    {
        // an F2 driver (a stat id the market doesn't know) takes Alpine's second seat, then F2 Revamp calls sign()
        grid_rows("", "", "lewis_hamilton");
        const ss::Team *alpine = g_state.team("renault");
        uint32_t f2_stat = 2999;
        for (size_t off = 0; alpine && off < fake::rows.size(); off += 0x88) {
            uint32_t team = 0, driver = 0;
            uint16_t pos = 0;
            std::memcpy(&team, fake::rows.data() + off + 0x58, 4);
            std::memcpy(&driver, fake::rows.data() + off + 0x50, 4);
            std::memcpy(&pos, fake::rows.data() + off + 0x80, 2);
            if ((team >> 16) == static_cast<uint32_t>(alpine->stat) && (pos & 0xff) == 1)
                fake::put32(fake::rows, off + 0x50, f2_stat << 16); // his row now
        }
        fake::publish();
        int until = g_state.year + 1;
        int r = kMarketService.sign(f2_stat, alpine ? static_cast<uint32_t>(alpine->stat) : 0, until);
        std::string id = known_driver(f2_stat);
        const ss::Driver *d = g_state.driver(id);
        check(r == 0, "sign() takes it");
        check(d && d->team == "renault" && d->contract == until, "the driver races for Alpine with the contract F2 Revamp gave");
        size_t news = g_state.news.size();
        check(kMarketService.sign(f2_stat, static_cast<uint32_t>(alpine->stat), until) == 0 && g_state.news.size() == news,
              "a repeat is the same contract, with no new news");
        check(kMarketService.sign(f2_stat, 0x3ff0, until) == 1, "an unknown team is refused");
        bool was = g_loaded;
        g_loaded = false;
        check(kMarketService.sign(f2_stat, static_cast<uint32_t>(alpine->stat), until) == 2, "no market loaded: refused");
        g_loaded = was;
    }

    std::printf("rows that don't look like a grid are left alone\n");
    fake::rows.clear();
    fake::add_row(1, 1, 0, false);
    fake::add_row(2, 1, 0, false); // two on one seat
    fake::publish();
    check(!sync_real_grid(), "two drivers on one seat: not synced");
    fake::rows.assign(10, 0);
    fake::publish();
    check(!sync_real_grid(), "a row list of the wrong size: not synced");

    std::printf(failures ? "%d check(s) failed\n" : "all grid checks passed\n", failures);
    return failures ? 1 : 0;
}
