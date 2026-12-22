// plugin.cpp on the host, run through whole careers against a fake game (fake_game.hpp): the addon registers and
// loads as in the game, and the test plays the career: Team HQ visits, sessions, races with their telemetry, the
// game's saves, the season's turn, leaving and loading again. What the engine's tests (sim_test) can't see is checked
// here: that the market's grid follows the game's, that a game save skipped for "nothing changed" never loses a
// change, that the provisional list is read once, what counts on track, and how long each handler takes.
//
//   plugin_test.exe <data/baseline.json> <swofty.json> [verbose | bench]
//
// verbose prints the addon's log as it goes (otherwise only a failed scenario's); bench times the handlers.
#define SILLY_SEASON_PREVIEW 1
#define SILLY_SEASON_FIXED_SEED 1
#include "../src/plugin.cpp"

#include "fake_game.hpp"

#include <random>

namespace {

int failures = 0;
bool g_verbose = false;
size_t g_scenario_from = 0; // the log's size when the scenario began
int g_scenario_failures = 0;

void check(bool ok, const std::string &what)
{
    std::printf("%s %s\n", ok ? "  ok  " : "  FAIL", what.c_str());
    if (!ok) {
        ++failures;
        ++g_scenario_failures;
    }
}

void begin(const char *title)
{
    std::printf("\n%s\n", title);
    g_scenario_from = ::fake::log_lines.size();
    g_scenario_failures = 0;
}

// a failed scenario shows the addon's log (its last lines), which says what the market made of the game
void end()
{
    if (!g_scenario_failures || g_verbose)
        return;
    size_t from = std::max(g_scenario_from, ::fake::log_lines.size() > 60 ? ::fake::log_lines.size() - 60 : 0);
    std::printf("  ---- the addon's log (last %zu lines of the scenario)\n", ::fake::log_lines.size() - from);
    for (size_t i = from; i < ::fake::log_lines.size(); ++i)
        std::printf("  | %s\n", ::fake::log_lines[i].c_str());
}

std::string read_file(const char *path)
{
    std::ifstream f(path, std::ios::binary);
    std::stringstream ss;
    ss << f.rdbuf();
    return ss.str();
}

double ms_since(std::chrono::steady_clock::time_point t0)
{
    return std::chrono::duration<double, std::milli>(std::chrono::steady_clock::now() - t0).count();
}

// ---------------------------------------------------------------------------------------------------
// The career the fake game runs: its rows, its round, its sessions

struct Career {
    ::fake::Game &g;
    const json::Value &baseline;
    std::string group, id, human;
    uint32_t mode = SWOFTY_CAREER_DRIVER;
    std::mt19937 rng{12345};
    std::map<uint32_t, std::string> by_stat; // the baseline's drivers
    bool loaded = false, at_hub = false;
    // cars a session adds to the career's race seats (another addon's entry list): driver stat ids, raced for this team
    std::vector<uint32_t> extra_cars;
    std::string extra_team = "sauber";
    bool udp = true; // the game's UDP output is on: the feed's participants carry driver ids
    std::string mate = "victor_martins"; // My Team: the second driver of the player's own team
    bool flipped = false; // the game holds each team's two drivers the other way round from the baseline (build_rows)

    // the game itself puts a driver in another's race seat (its own market in My Team, an editor): the rows swap drivers
    bool game_moves(const std::string &in, const std::string &out)
    {
        size_t a = SIZE_MAX, b = SIZE_MAX;
        for (size_t off = 0; off + 0x88 <= ::fake::rows.size(); off += 0x88) {
            uint32_t d = 0;
            std::memcpy(&d, ::fake::rows.data() + off + 0x50, 4);
            auto it = by_stat.find(d >> 16);
            if (it == by_stat.end())
                continue;
            if (it->second == in)
                a = off;
            if (it->second == out)
                b = off;
        }
        if (a == SIZE_MAX || b == SIZE_MAX)
            return false;
        uint32_t da = 0, db = 0;
        std::memcpy(&da, ::fake::rows.data() + a + 0x50, 4);
        std::memcpy(&db, ::fake::rows.data() + b + 0x50, 4);
        std::memcpy(::fake::rows.data() + a + 0x50, &db, 4);
        std::memcpy(::fake::rows.data() + b + 0x50, &da, 4);
        return true;
    }

    Career(::fake::Game &game, const json::Value &base, std::string data_group, std::string career_id, std::string human_driver,
           uint32_t career_mode = SWOFTY_CAREER_DRIVER)
        : g(game), baseline(base), group(std::move(data_group)), id(std::move(career_id)), human(std::move(human_driver)),
          mode(career_mode)
    {
        build_rows();
    }

    // the data group's grid as the game's career rows: two race drivers a team, the free agents, and the teams'
    // reserve drivers (a team, no race seat)
    void build_rows()
    {
        ss::State w;
        std::string err;
        if (!ss::init(w, baseline, group, 7, &err)) {
            std::printf("  (the fake career can't start: %s)\n", err.c_str());
            return;
        }
        ::fake::rows.clear();
        g.driver_stats.clear();
        g.team_stats.clear();
        by_stat.clear();
        std::set<std::string> placed;
        uint32_t human_stat = 0, human_team = 0;
        for (const ss::Team &t : w.teams) {
            if (!t.active)
                continue;
            g.team_stats[t.id] = static_cast<uint32_t>(t.stat);
            for (int k = 0; k < 2; ++k)
                if (const ss::Driver *d = w.driver(t.seats[static_cast<size_t>(k)])) {
                    ::fake::add_row(static_cast<uint32_t>(d->stat), t.stat, flipped ? 1 - k : k, d->id == human);
                    placed.insert(d->id);
                    if (d->id == human) {
                        human_stat = static_cast<uint32_t>(d->stat);
                        human_team = static_cast<uint32_t>(t.stat);
                    }
                }
            if (const ss::Driver *r = w.driver(t.reserve); r && placed.insert(r->id).second)
                ::fake::add_row(static_cast<uint32_t>(r->stat), t.stat, -1, false);
        }
        if (mode == SWOFTY_CAREER_MY_TEAM) {
            // the player's own team races in the custom team's slot (stat 104): a created driver and a team-mate
            human_stat = 9000;
            human_team = 104;
            ::fake::add_row(human_stat, human_team, 0, true);
            if (const ss::Driver *m = w.driver(mate)) {
                ::fake::add_row(static_cast<uint32_t>(m->stat), human_team, 1, false);
                placed.insert(m->id);
            }
        }
        for (const auto &[did, d] : w.drivers) {
            if (d.regen || d.kind == "player")
                continue;
            g.driver_stats[did] = static_cast<uint32_t>(d.stat);
            by_stat[static_cast<uint32_t>(d.stat)] = did;
            if (placed.count(did) || d.stat == 0) // stat 0 is Carlos Sainz, and what a driver without a stat id holds
                continue;
            if (d.kind == "reserve" && !d.reserve_of.empty()) {
                if (const ss::Team *t = w.team(d.reserve_of)) {
                    ::fake::add_row(static_cast<uint32_t>(d.stat), t->stat, -1, false);
                    continue;
                }
            }
            ::fake::add_row(static_cast<uint32_t>(d.stat), -1, -1, false); // a free agent
        }
        ::fake::publish();
        ::fake::sessions.clear();
        ::fake::records.clear();
        ::fake::publish_standings();
        ::fake::career_state = SwoftyCareerState{};
        ::fake::career_state.loaded = 1;
        ::fake::career_state.mode = mode;
        ::fake::career_state.has_player = human_stat || human_team ? 1 : 0;
        ::fake::career_state.player_driver = human_stat << 16;
        ::fake::career_state.player_team = human_team << 16;
        std::snprintf(::fake::career_state.key, sizeof ::fake::career_state.key, "dc-%08x", human_stat << 16);
        ::fake::have_state = true;
        g.season_index = 0;
        g.round = 1;
        g.rounds = 24;
        g.seats_writable = mode != SWOFTY_CAREER_MY_TEAM; // the core has no contracts manager to write to in My Team
        g.refuse_all = false;
        g.seats_ignored = false;
        g.busy_after_writes = 0;
        g.refuse.clear();
        g.seat_log.clear();
        g.seats_ok = g.seats_refused = 0;
        pause(false);
    }

    struct Seat {
        uint32_t driver = 0, team = 0;
        int seat = 0;
        bool human = false;
    };
    // the race seats the rows hold now
    std::vector<Seat> seats() const
    {
        std::vector<Seat> out;
        for (size_t off = 0; off + 0x88 <= ::fake::rows.size(); off += 0x88) {
            uint32_t ordinal = 0, d = 0, t = 0;
            uint16_t pos = 0;
            std::memcpy(&ordinal, ::fake::rows.data() + off + 0x48, 4);
            std::memcpy(&d, ::fake::rows.data() + off + 0x50, 4);
            std::memcpy(&t, ::fake::rows.data() + off + 0x58, 4);
            std::memcpy(&pos, ::fake::rows.data() + off + 0x80, 2);
            if ((t & 0xffff0000u) == 0x3fff0000u || !(pos >> 8))
                continue;
            out.push_back({d >> 16, t >> 16, pos & 0xff, (ordinal & 0x10000000u) != 0});
        }
        return out;
    }
    std::string team_of_stat(uint32_t stat) const
    {
        for (const auto &[tid, s] : g.team_stats)
            if (s == stat)
                return tid;
        return {};
    }
    // the session's cars: the race seats in row order (car 0 first), named as the game names them
    std::vector<events::Entrant> entrants() const
    {
        std::vector<events::Entrant> out;
        uint32_t car = 0;
        for (const Seat &s : seats()) {
            events::Entrant e;
            e.car = car++;
            auto it = by_stat.find(s.driver);
            e.driver = Ref<drivers::Identity>("game/" + (it == by_stat.end() ? "stat_" + std::to_string(s.driver) : it->second));
            e.team = Ref<teams::Identity>("game/" + team_of_stat(s.team));
            e.human = s.human;
            out.push_back(e);
        }
        for (uint32_t stat : extra_cars) {
            events::Entrant e;
            e.car = car++;
            auto it = by_stat.find(stat);
            e.driver = Ref<drivers::Identity>("game/" + (it == by_stat.end() ? "stat_" + std::to_string(stat) : it->second));
            e.team = Ref<teams::Identity>("game/" + extra_team);
            out.push_back(e);
        }
        return out;
    }
    // the session's car of a driver (its index in the feed and in the telemetry events)
    uint32_t car_of(const std::string &driver) const
    {
        uint32_t car = 0;
        for (const events::Entrant &e : entrants()) {
            if (e.driver.id() == "game/" + driver)
                return car;
            ++car;
        }
        return 99;
    }
    void pause(bool on)
    {
        using Fn = void (*)(uint32_t);
        if (auto fn = reinterpret_cast<Fn>(GetProcAddress(GetModuleHandleW(L"swofty_core.dll"), "StubSetPause")))
            fn(on ? 1u : 0u);
    }

    void context()
    {
        g.set_mode(mode == SWOFTY_CAREER_MY_TEAM ? events::Mode::my_team : events::Mode::driver_career);
        g.set_career(id, group);
        g.career_id = id;
    }
    void create()
    {
        context();
        g.hook("career.created");
        g.hook("career.loaded"); // the game loads the career it just made
        loaded = true;
    }
    void load()
    {
        context();
        g.hook("career.loaded");
        loaded = true;
    }
    void unload()
    {
        if (at_hub)
            leave_hub();
        g.hook("career.unloaded");
        loaded = false;
    }
    void enter_hub()
    {
        context();
        at_hub = true;
        g.fire("career.hub", 1, mode, &::fake::career_state);
    }
    void leave_hub()
    {
        at_hub = false;
        g.fire("career.hub", 0, mode, &::fake::career_state);
    }
    void game_save() { g.hook("career.saving"); }

    // a session of the weekend, as the core tells it: every session comes typed as practice in careers
    void session_start()
    {
        if (at_hub)
            leave_hub();
        context();
        g.set_session(events::SessionType::practice);
        g.set_participants(entrants());
        g.write_feed([&](SwoftyTelemetryFeed &f) {
            std::memset(&f.session, 0, sizeof f.session);
            std::memset(f.participants, 0, sizeof f.participants);
            uint32_t car = 0;
            std::vector<Seat> cars = seats();
            for (uint32_t stat : extra_cars)
                cars.push_back({stat, 0, 0, false});
            for (const Seat &s : cars) {
                if (car >= 24)
                    break;
                if (udp) { // the participants packet: without the game's UDP output the slots stay empty
                    SwoftyParticipant &p = f.participants[car];
                    p.version = SWOFTY_TELEMETRY_VERSION;
                    p.driver_id = s.driver;
                    p.ai_controlled = s.human ? 0 : 1;
                    p.race_number = static_cast<uint8_t>(car + 2);
                    if (s.human)
                        f.session.player_index = car;
                }
                ++car;
            }
            f.session.participant_count = car;
        });
        g.hook("session.start");
    }
    void session_end()
    {
        g.hook("session.end");
        g.hook("session.unload");
    }
    void lights_out() { g.fire("race.start"); }
    void clock(float t)
    {
        g.write_feed([&](SwoftyTelemetryFeed &f) { f.session.session_time = t; });
    }
    void overtake(uint32_t a, uint32_t b, float t)
    {
        clock(t);
        g.fire("telemetry.overtake", a, b);
    }
    void collision(uint32_t a, uint32_t b, float t)
    {
        clock(t);
        g.fire("telemetry.collision", a, b);
    }
    void retirement(uint32_t a, int reason, float t)
    {
        clock(t);
        g.fire("telemetry.retirement", a, reason);
    }

    // the race's classification goes into the game's standings and the game moves to the next round
    void finish_race()
    {
        std::vector<uint32_t> order;
        for (const Seat &s : seats())
            order.push_back(s.driver);
        std::shuffle(order.begin(), order.end(), rng);
        ::fake::add_round(order);
        ::fake::publish_standings();
        ++g.round;
    }
    // a whole weekend from Team HQ: practice, the race (some overtakes and a collision), back to Team HQ
    void weekend(bool with_track_events = true)
    {
        session_start();
        game_save();
        session_end();
        session_start();
        lights_out();
        if (with_track_events) {
            size_t n = std::min<size_t>(seats().size(), 24);
            std::uniform_int_distribution<uint32_t> car(0, static_cast<uint32_t>(n ? n - 1 : 0));
            float t = 5;
            for (int i = 0; i < 12 && n > 1; ++i) {
                uint32_t a = car(rng), b = car(rng);
                if (a != b)
                    overtake(a, b, t += 40);
            }
            uint32_t a = car(rng), b = car(rng);
            if (a != b)
                collision(a, b, t += 10);
        }
        game_save();
        session_end();
        finish_race();
        game_save();
        enter_hub();
        g.frames(2.5);
        game_save();
    }
    // the season ends: the game opens the next one at its first round, with empty standings
    void next_season()
    {
        g.hook("career.season.end");
        ++g.season_index;
        g.round = 1;
        ::fake::sessions.clear();
        ::fake::records.clear();
        ::fake::publish_standings();
    }
};

// the market's race seats and the game's rows tell the same grid; "" or the first difference
std::string grid_difference(const Career &c)
{
    for (const Career::Seat &s : c.seats()) {
        std::string team = c.team_of_stat(s.team);
        const ss::Team *t = g_state.team(team);
        if (!t)
            continue; // a team the market doesn't plan
        std::string who = t->seats[static_cast<size_t>(s.seat)];
        // a stand-in races the car for a round while the seat stays the regular driver's in the market
        for (const ss::State::Standin &sb : g_state.standins)
            if (sb.team == team && sb.out == who)
                who = sb.in;
        const ss::Driver *d = g_state.driver(who);
        uint32_t stat = s.human ? s.driver : d ? static_cast<uint32_t>(d->stat) : 0xffffffffu;
        if (s.human ? who != g_state.player : (!d || stat != s.driver))
            return team + " seat " + std::to_string(s.seat) + ": the game has driver " + std::to_string(s.driver) +
                   ", the market " + (who.empty() ? std::string("nobody") : who);
    }
    return {};
}

// what the storage holds for the loaded career is the market as it is now; "" or what differs
std::string save_difference(const ::fake::Game &g)
{
    if (!g_loaded)
        return {};
    auto it = g.files.find(storage_path(g_state.career));
    if (it == g.files.end())
        return "nothing is stored under " + storage_path(g_state.career);
    std::string now = ss::dump_save(ss::to_json(g_state));
    if (it->second == now)
        return {};
    size_t at = 0;
    while (at < now.size() && at < it->second.size() && now[at] == it->second[at])
        ++at;
    size_t from = at > 60 ? at - 60 : 0;
    return "stored and current differ at byte " + std::to_string(at) + ": stored ..." + it->second.substr(from, 120) +
           "... now ..." + now.substr(from, 120) + "...";
}

// the loaded career's save as the addon wrote it, kept next to the exe (build/saves/<name>.json) for the tools to
// read: tools/ss_save.py check tells whether each is a coherent market
std::string g_saves_dir;
void keep_save(const ::fake::Game &g, const char *name)
{
    auto it = g.files.find(storage_path(g_state.career));
    if (g_saves_dir.empty() || it == g.files.end())
        return;
    CreateDirectoryA(g_saves_dir.c_str(), nullptr);
    std::ofstream f(g_saves_dir + "/" + name + ".json", std::ios::binary);
    f << it->second;
}

// ---------------------------------------------------------------------------------------------------
// Scenarios

void registration(::fake::Game &g)
{
    begin("the addon registers and loads");
    check(g.registry.ids("hub.tab").size() == 3, "three Team HQ tabs (2025, Progressive, F2 Revamp): " +
                                                     std::to_string(g.registry.ids("hub.tab").size()));
    check(::fake::Game::logged("is not a") == 0, "every setting of the code is an option of swofty.json");
    check(g.handlers("career.loaded") == 1 && g.handlers("career.saving") == 1 && g.handlers("career.unloaded") == 1,
          "career loaded, saving and unloaded are handled");
    check(g.handlers("telemetry.overtake") == 1 && g.handlers("race.start") == 1 && g.handlers("career.hub") == 1,
          "the hub, lights out and the overtakes are subscribed");
    check(g.frame_fns.size() == 1, "one frame callback");
    check(!g.published.empty() && g.published[0] == "silly_season.market", "the market service is published");
    check(::fake::Game::logged("baseline: ok") == 1, "the baseline was read");
    end();
}

// a whole season of a new Driver Career and the turn into the next, with every game save checked
void whole_season(::fake::Game &g, const json::Value &baseline)
{
    begin("a new Driver Career (2025): a season, its turn, leaving and loading again");
    Career c(g, baseline, "f1_career_2025", "f1_career_2025.driver_career:new1", "lando_norris");
    c.create();
    check(g_loaded, "the market is loaded for the new career");
    c.enter_hub();
    g.frames(2.5);
    check(g_state.player == "lando_norris" && g_state.player_team == "mclaren",
          "the player is Norris at McLaren: " + g_state.player + " / " + g_state.player_team);
    check(grid_difference(c).empty(), "first Team HQ: the market's grid is the game's " + grid_difference(c));
    c.game_save();
    check(save_difference(g).empty(), "the first save holds the market " + save_difference(g));
    check(g.files.count("careers/provisional.json") == 1, "a new career's market is noted in the provisional list");

    int bad_grid = 0, bad_save = 0;
    std::string first_grid, first_save;
    auto look = [&](const char *when) {
        if (std::string d = grid_difference(c); !d.empty() && !bad_grid++)
            first_grid = std::string(when) + ": " + d;
        if (std::string d = save_difference(g); !d.empty() && !bad_save++)
            first_save = std::string(when) + ": " + d;
    };
    for (int r = 1; r <= 24; ++r) {
        if (r == 3) // the game saved the new career's slot: it runs under its real id from here
            c.id = "f1_career_2025.driver_career:{0f6c7a55-21aa-4f0e-9c3b-5d2f1e8a7b10}";
        c.weekend();
        look(("round " + std::to_string(r)).c_str());
    }
    check(g_state.round == 24, "the market ran the 24 rounds: " + std::to_string(g_state.round));
    check(bad_grid == 0, "after every race the market's grid is the game's" + (bad_grid ? " (" + first_grid + ")" : std::string()));
    check(bad_save == 0, "after every game save the storage holds the market" + (bad_save ? " (" + first_save + ")" : std::string()));
    check(g_state.career == c.id, "the market moved to the career's real id");
    check(g.files.count(storage_path("f1_career_2025.driver_career:new1")) == 0, "the provisional id's file is gone");
    check(g.reads["careers/provisional.json"] <= 1,
          "the provisional list was read at most once: " + std::to_string(g.reads["careers/provisional.json"]));
    check(::fake::Game::logged("on track, round") >= 20, "the races' overtakes and collisions reached the market: " +
                                                           std::to_string(::fake::Game::logged("on track, round")) + " rounds");
    check(::fake::Game::logged("results: 24 round(s) run") >= 1, "the game's results were read to the last round");

    int year = g_state.year;
    size_t seats_before = static_cast<size_t>(g.seats_ok + g.seats_refused);
    c.next_season();
    c.enter_hub();
    g.frames(2.5);
    c.game_save();
    check(g_state.year == year + 1 && g_state.season_index == 1, "the season turned: " + std::to_string(g_state.year));
    check(static_cast<size_t>(g.seats_ok + g.seats_refused) > seats_before,
          "the new grid was written to the game: " + std::to_string(g.seats_ok) + " seat(s) taken, " +
              std::to_string(g.seats_refused) + " refused");
    check(grid_difference(c).empty(), "the new season's grid is the game's " + grid_difference(c));
    check(save_difference(g).empty(), "and it is saved " + save_difference(g));

    // leaving and loading again gives the same market
    c.weekend();
    std::string before = ss::dump_save(ss::to_json(g_state));
    int news = static_cast<int>(g_state.news.size());
    c.unload();
    check(!g_loaded, "the career unloads");
    check(g.files[storage_path(c.id)] == before, "leaving saved the market as it was");
    check(::fake::Game::logged("the game's saves for this career") >= 1, "the saves' count is logged on leaving");
    c.load();
    c.enter_hub();
    check(g_loaded && g_state.year == year + 1 && g_state.round == 1 && static_cast<int>(g_state.news.size()) >= news,
          "loading again continues it: " + std::to_string(g_state.year) + ", round " + std::to_string(g_state.round));
    check(grid_difference(c).empty(), "with the game's grid " + grid_difference(c));
    c.game_save();
    keep_save(g, "driver_career_two_seasons");
    c.unload();
    end();
}

// The game saves the profile all the time; 1.1.3 skips the market's JSON when nothing took its lock since the last
// write. Whatever happens between two saves, what is stored must be the market as it is.
void saves_never_lose(::fake::Game &g, const json::Value &baseline, unsigned seed, int steps)
{
    begin(("game saves between random events never lose a change (seed " + std::to_string(seed) + ")").c_str());
    Career c(g, baseline, "f1_career_2025", "f1_career_2025.driver_career:{seed-" + std::to_string(seed) + "}", "george_russell");
    c.rng.seed(seed);
    c.load();
    c.enter_hub();
    g.frames(2.5);
    c.game_save();
    std::mt19937 rng(seed * 7919u + 1);
    auto pick = [&](int n) { return static_cast<int>(rng() % static_cast<unsigned>(n)); };
    int bad = 0, in_session = 0;
    std::string first, last_action;
    std::map<std::string, int> done;
    for (int i = 0; i < steps; ++i) {
        int a = pick(15);
        const char *what = "";
        size_t cars = std::min<size_t>(c.seats().size(), 24);
        switch (a) {
        case 0:
            what = "team hq";
            if (in_session) {
                c.session_end();
                in_session = 0;
            }
            c.enter_hub();
            break;
        case 1:
            what = "frames";
            g.frames(0.5 + pick(4));
            break;
        case 2:
            what = "session start";
            if (in_session)
                c.session_end();
            c.session_start();
            in_session = 1;
            break;
        case 3:
            what = "lights out";
            if (in_session)
                c.lights_out();
            break;
        case 4:
        case 5:
            what = "overtake";
            c.overtake(static_cast<uint32_t>(pick(int(cars))), static_cast<uint32_t>(pick(int(cars))), float(i) * 3);
            break;
        case 6:
            what = "collision";
            c.collision(static_cast<uint32_t>(pick(int(cars))), static_cast<uint32_t>(pick(int(cars))), float(i) * 3);
            break;
        case 7:
            what = "retirement";
            c.retirement(static_cast<uint32_t>(pick(int(cars))), pick(2) ? 8 : 3, float(i) * 3);
            break;
        case 8: {
            what = "race finished";
            if (in_session) {
                c.session_end();
                in_session = 0;
            }
            if (g.round <= g.rounds)
                c.finish_race();
            else
                c.next_season();
            break;
        }
        case 9: {
            what = "ratings read";
            drivers::events::RatingsRead r{};
            r.size = sizeof r;
            r.payload_version = 1;
            auto it = c.by_stat.begin();
            std::advance(it, pick(int(c.by_stat.size())));
            std::string ref = "game/" + it->second;
            r.driver_id = ref.c_str();
            r.stat = static_cast<drivers::Stat>(pick(4));
            r.value = float(60 + pick(35));
            g.hook("driver.ratings.read", &r);
            break;
        }
        case 10:
            what = "press answer";
            g.pick("press_answer", std::to_string(1 + pick(3)));
            g.frames(0.1);
            break;
        case 11:
            what = "menu report";
            g.pick("menu", pick(2) ? "noticias" : "bolsa");
            g.frames(0.1);
            break;
        case 12:
            what = "panel opened";
            g_seen_request = true;
            g.frames(0.1);
            break;
        case 13:
            what = "overlays watched";
            g_awards_done = g_state.year;
            g_cover_done = g_state.year;
            g_reveal_done = g_state.year;
            g.frames(0.1);
            break;
        case 14:
            what = "lap and weekend end";
            g.hook("session.lap");
            g.hook("career.weekend.end");
            g.hook("career.moves.finalised");
            break;
        }
        ++done[what];
        c.game_save();
        if (std::string d = save_difference(g); !d.empty() && !bad++)
            first = "step " + std::to_string(i) + ", after '" + what + "' (before it: '" + last_action + "'): " + d;
        last_action = what;
    }
    std::string mix;
    for (const auto &[what, n] : done)
        mix += (mix.empty() ? "" : ", ") + std::string(what) + " " + std::to_string(n);
    std::printf("  (%d steps: %s)\n", steps, mix.c_str());
    check(bad == 0, "the storage held the market after each of the " + std::to_string(steps) + " game saves" +
                        (bad ? ": " + std::to_string(bad) + " differ; first at " + first : std::string()));
    check(g_saves_skipped > steps / 4, "and many were skipped without building the JSON: " + std::to_string(g_saves_skipped));
    c.unload();
    end();
}

// What a race's telemetry counts. The core tells an overtake at every change of the classification, so a five-lap
// race gave 746 of them in the game (2026-11-11): places swapped back and forth, the start, and three cars of
// another addon's entry list that hold no seat in the career.
void track_events(::fake::Game &g, const json::Value &baseline)
{
    begin("on track: what the market keeps of a race's telemetry");
    Career c(g, baseline, "f1_career_2025", "f1_career_2025.driver_career:{track}", "lando_norris");
    // on track through another addon's entry list: Crawford and Aron, free agents of this career, and Perez, whom a
    // 2025 career doesn't have at all
    c.extra_cars = {148, 160, 14};
    c.load();
    c.enter_hub();
    g.frames(2.5);
    uint32_t ver = c.car_of("max_verstappen"), lec = c.car_of("charles_leclerc"), ham = c.car_of("lewis_hamilton"),
             rus = c.car_of("george_russell"), alo = c.car_of("fernando_alonso"), sai = c.car_of("carlos_sainz-jr"),
             cra = c.car_of("jak_crawford"), aro = c.car_of("paul_aron"), per = c.car_of("stat_14"), nor = c.car_of("lando_norris"),
             pia = c.car_of("oscar_piastri"), gas = c.car_of("pierre_gasly"), oco = c.car_of("esteban_ocon");
    check(std::max({ver, lec, ham, rus, alo, sai, cra, aro, per, nor, pia, gas, oco}) < 24, "the test's thirteen cars are on the grid");
    size_t from = ::fake::log_lines.size();
    c.session_start();
    check(::fake::Game::logged("3 car(s) hold no race seat in the market's grid: jak_crawford (sauber), paul_aron (sauber), stat_14 (sauber)", from) == 1,
          "the three cars without a seat in the career are named in the log: " + ::fake::Game::last_line("hold no race seat"));
    c.overtake(ver, lec, 1); // before lights out
    c.lights_out();
    c.overtake(ver, lec, 10);  // kept
    c.overtake(ver, lec, 20);  // the same pair again: repeated
    c.overtake(ham, rus, 22);  // kept, until
    c.overtake(rus, ham, 30);  // he takes the place back: neither stands
    c.overtake(ver, lec, 100); // well later: a new overtake
    c.overtake(cra, alo, 110); // a car without a seat in the career
    c.overtake(alo, aro, 111); // and another
    c.overtake(per, gas, 112); // a car the market can't tell
    c.pause(true);
    c.overtake(alo, gas, 120); // while paused
    c.pause(false);
    c.overtake(nor, pia, 130); // the player's
    c.overtake(sai, oco, 135); // Carlos Sainz: driver id 0
    c.collision(alo, gas, 200);
    c.collision(gas, alo, 203); // the same crash told from the other car
    c.retirement(oco, 8, 210);
    c.retirement(oco, 8, 215); // he retires once
    c.retirement(cra, 3, 216); // a car without a seat
    c.overtake(pia, ver, 300); // then a flashback to 250: this never happened
    c.overtake(lec, pia, 251);
    c.session_end();
    c.overtake(ver, lec, 400); // after the race (its replays)
    std::string line = ::fake::Game::last_line("on track: race over");
    check(line.find("18 event(s) from the game, 7 kept (5 overtake(s), 1 collision(s), 1 retirement(s))") != std::string::npos,
          "18 events in the race, 7 kept: " + line);
    check(line.find("left out: 3 repeated, 2 given back, 3 of cars with no race seat in the market, 1 of cars it can't tell, "
                    "1 while paused, 1 before a flashback or restart") != std::string::npos,
          "and each one left out has its reason");
    c.finish_race();
    c.enter_hub();
    g.frames(2.5);
    check(::fake::Game::logged("on track, round 1: 5 overtake(s), 1 collision(s), 1 mechanical retirement(s)", from) == 1,
          "Team HQ hands the race to the market: " + ::fake::Game::last_line("on track, round"));
    auto passes = [](const char *id) {
        const ss::Driver *d = g_state.driver(id);
        return d ? static_cast<int>(d->s_overtakes) : -1;
    };
    check(passes("max_verstappen") == 2 && passes("carlos_sainz-jr") == 1 && passes("lando_norris") == 1 && passes("charles_leclerc") == 1,
          "Verstappen 2, Sainz 1, the player 1, Leclerc 1: " + std::to_string(passes("max_verstappen")) + ", " +
              std::to_string(passes("carlos_sainz-jr")) + ", " + std::to_string(passes("lando_norris")) + ", " +
              std::to_string(passes("charles_leclerc")));
    check(passes("jak_crawford") == 0 && passes("lewis_hamilton") == 0 && passes("george_russell") == 0 && passes("oscar_piastri") == 0,
          "nothing for the car without a seat, the place given back or the flashback");
    const ss::Driver *al = g_state.driver("fernando_alonso"), *oc = g_state.driver("esteban_ocon");
    check(al && al->s_incidents == 1 && oc && oc->s_failures == 1, "one incident for Alonso, one failure for Ocon");

    // a restart: lights out twice in one session
    from = ::fake::log_lines.size();
    c.session_start();
    c.lights_out();
    c.overtake(ver, lec, 10);
    c.overtake(ham, rus, 50);
    c.lights_out();
    c.overtake(gas, alo, 8);
    c.session_end();
    check(::fake::Game::logged("lights out again in this session (a restart): 2 event(s) of the first start are dropped", from) == 1,
          "a restarted race drops its first start");
    check(::fake::Game::last_line("on track: race over").find("1 kept (1 overtake(s)") != std::string::npos,
          "and keeps what happened after it: " + ::fake::Game::last_line("on track: race over"));
    c.finish_race();
    c.enter_hub();

    // the game's UDP output is off: no car can be told, and nothing may land on the player
    int mine = passes("lando_norris");
    c.udp = false;
    c.session_start();
    c.lights_out();
    c.overtake(ver, lec, 10);
    c.overtake(nor, pia, 20);
    c.collision(alo, gas, 30);
    c.retirement(oco, 8, 40);
    c.session_end();
    line = ::fake::Game::last_line("on track: race over");
    check(line.find("4 event(s) from the game, 0 kept") != std::string::npos && line.find("4 of cars it can't tell") != std::string::npos,
          "without driver ids nothing is kept: " + line);
    c.finish_race();
    c.enter_hub();
    check(passes("lando_norris") == mine, "and the player isn't given the others' overtakes");
    c.unload();
    end();
}

// My Team: the core can't write race seats there, so the market only watches the game's own moves
void my_team(::fake::Game &g, const json::Value &baseline)
{
    begin("My Team: the market observes and writes no seat");
    g.pick("intensity", "caos");
    Career c(g, baseline, "f1_career_2025", "f1_career_2025.my_team:{own}", "", SWOFTY_CAREER_MY_TEAM);
    size_t from = ::fake::log_lines.size();
    c.load();
    c.enter_hub();
    g.frames(2.5);
    check(g_state.observer, "the career is an observer's");
    check(::fake::Game::logged("My Team: only the game changes race seats here", from) == 1, "and the log says so");
    check(g_state.own_mate == "victor_martins" && g_state.player_team.empty(),
          "the player's own team: his team-mate is Martins (" + g_state.own_mate + ")");
    int bad = 0;
    std::string first;
    for (int r = 1; r <= 24; ++r) {
        if (r == 12)
            c.game_moves("jak_crawford", "esteban_ocon"); // the game's own market: Crawford takes Ocon's Haas
        c.weekend();
        if (std::string d = grid_difference(c); !d.empty() && !bad++)
            first = "round " + std::to_string(r) + ": " + d;
    }
    check(bad == 0, "the market's grid is the game's after every race" + (bad ? " (" + first + ")" : std::string()));
    check(::fake::Game::logged("observer: 1 move(s) the game made told as official", from) == 1,
          "the game's move is told as a signing: " + ::fake::Game::last_line("observer:"));
    c.next_season();
    c.enter_hub();
    g.frames(2.5);
    check(g.seats_ok + g.seats_refused == 0, "no seat was asked of the game in the whole season and its turn: " +
                                                 std::to_string(g.seats_ok + g.seats_refused));
    check(::fake::Game::logged("the game's grid stands", from) == 1, "the new season keeps the game's grid");
    check(grid_difference(c).empty(), "which is still the market's " + grid_difference(c));
    {
        // 1.2.6: his own team's seat is never TO RENEW, even with the contract ending this season
        std::lock_guard lock(g_lock);
        int contract = g_state.drivers[g_state.player].contract;
        g_state.drivers[g_state.player].contract = g_state.year;
        update_overlay(settings());
        int own_seats = 0, tagged = 0;
        for (const UiTeam &t : g_ov.grid)
            if (t.id == "#own")
                for (const UiSeat &x : t.seat)
                    if (x.player) {
                        ++own_seats;
                        tagged += x.renew;
                    }
        check(own_seats == 1 && tagged == 0, "My Team: the own team's player seat is never TO RENEW");
        g_state.drivers[g_state.player].contract = contract;
        update_overlay(settings());
    }
    c.game_save();
    check(save_difference(g).empty(), "and it is saved " + save_difference(g));
    keep_save(g, "my_team_observer");
    c.unload();
    g.pick("intensity", "realista");
    end();
}

// 1.2.2 (players' reports): My Team on a grid edited before the career started (drivers swapped between teams, one of
// them into the player's own team): the standings fill and the market counts each GP when it ends
void my_team_edited_grid(::fake::Game &g, const json::Value &baseline)
{
    begin("1.2.2: My Team on an edited grid: the standings fill and every GP counts");
    Career c(g, baseline, "f1_career_2025", "f1_career_2025.my_team:{edited}", "", SWOFTY_CAREER_MY_TEAM);
    // the editor's grid: Hamilton and Albon swap teams, Hulkenberg takes Martins' seat in the player's team
    check(c.game_moves("lewis_hamilton", "alex_albon"), "the editor swaps Hamilton and Albon");
    check(c.game_moves("nico_hulkenberg", "victor_martins"), "and puts Hulkenberg in the player's team");
    ::fake::publish();
    size_t from = ::fake::log_lines.size();
    c.load();
    c.enter_hub();
    g.frames(2.5);
    for (int r = 1; r <= 3; ++r)
        c.weekend(false);
    int raced = 0;
    for (const auto &[id, d] : g_state.drivers)
        raced += d.starts > 0;
    check(g_state.round == 3, "the market is at round 3 after three GPs: " + std::to_string(g_state.round) + " (" +
                                  ::fake::Game::last_line("results:") + ")");
    check(raced >= 18, "the drivers who raced have their starts: " + std::to_string(raced));
    {
        std::lock_guard lock(g_lock);
        update_overlay(settings());
    }
    adopt_overlay();
    check(g_ov.standings.size() >= 18, "F7's standings hold the field: " + std::to_string(g_ov.standings.size()));
    check(grid_difference(c).empty(), "the market's grid is the edited one: " + grid_difference(c));
    // the core's championship table (swofty::standings): the race drivers in row order, 10 points less each place
    static std::vector<SwoftyStandingsRow> table_rows;
    table_rows.clear();
    for (const Career::Seat &s : c.seats()) {
        SwoftyStandingsRow r{};
        r.driver = s.driver;
        r.team = s.team;
        r.position = static_cast<int32_t>(table_rows.size()) + 1;
        r.points = std::max(0, 250 - 10 * r.position);
        r.flags = s.human ? SWOFTY_STANDINGS_PLAYER : 0;
        table_rows.push_back(r);
    }
    static SwoftyStandings table{};
    table.version = 1;
    table.available = []() -> int { return 1; };
    table.season = [](SwoftyStandingsSeason *out) -> int {
        *out = SwoftyStandingsSeason{};
        out->season_index = 0;
        out->round = 4;
        out->rounds = 24;
        out->raced = 3;
        out->drivers = static_cast<uint32_t>(table_rows.size());
        return SWOFTY_ASSET_OK;
    };
    table.drivers = [](SwoftyStandingsRow *out, uint32_t cap, uint32_t *count) -> int {
        *count = static_cast<uint32_t>(table_rows.size());
        for (uint32_t i = 0; out && i < cap && i < *count; ++i)
            out[i] = table_rows[i];
        return SWOFTY_ASSET_OK;
    };
    table.constructors = [](SwoftyStandingsRow *, uint32_t, uint32_t *count) -> int {
        *count = 0;
        return SWOFTY_ASSET_OK;
    };
    swofty::standings::detail::set_table(&table);
    {
        // the market without a race counted (what the reports showed): F7 still shows the game's table
        std::lock_guard lock(g_lock);
        ss::State keep = g_state;
        for (auto &[id, d] : g_state.drivers)
            d.starts = 0;
        update_overlay(settings());
        g_state = std::move(keep);
    }
    adopt_overlay();
    swofty::standings::detail::set_table(nullptr);
    check(g_ov.standings.size() >= 18, "with no race counted by the market, F7 shows the game's table: " +
                                           std::to_string(g_ov.standings.size()));
    (void)from;
    c.unload();
    end();
}

// The game refuses every seat the market asks for (a reserve, a busy career): whatever the market announced is
// taken back, so its grid stays the game's and no news tells a move that never happened.
void refused_seats(::fake::Game &g, const json::Value &baseline, int career)
{
    begin(("the game refuses every seat change: the market takes its moves back (career " + std::to_string(career) + ")").c_str());
    g.pick("intensity", "caos");
    Career c(g, baseline, "f1_career_2025", "f1_career_2025.driver_career:{refused-" + std::to_string(career) + "}", "charles_leclerc");
    c.rng.seed(static_cast<unsigned>(career));
    size_t from = ::fake::log_lines.size();
    c.load();
    g.refuse_all = true;
    c.enter_hub();
    g.frames(2.5);
    int bad = 0;
    std::string first;
    for (int r = 1; r <= 24; ++r) {
        c.weekend();
        if (std::string d = grid_difference(c); !d.empty() && !bad++)
            first = "round " + std::to_string(r) + ": " + d;
    }
    c.next_season();
    c.enter_hub();
    g.frames(2.5);
    if (std::string d = grid_difference(c); !d.empty() && !bad++)
        first = "the new season: " + d;
    size_t asked = static_cast<size_t>(g.seats_refused);
    std::printf("  (%zu seat(s) asked and refused; %zu sacking(s) or swap(s) undone, %zu stand-in(s) called off)\n", asked,
                ::fake::Game::logged("the game kept its driver", from), ::fake::Game::logged("the stand-in is called off", from));
    check(asked > 0 && g.seats_ok == 0, "the market asked for seats and the game refused them all: " + std::to_string(asked));
    check(bad == 0, "the market's grid stayed the game's all along" + (bad ? " (" + first + ")" : std::string()));
    check(::fake::Game::logged("seat(s) written;", from) == 1 &&
              ::fake::Game::last_line("seat(s) written;").find(", 0 taken back") == std::string::npos &&
              ::fake::Game::last_line("seat(s) written;").find(", 0 waiting") != std::string::npos,
          "the new season's refusals are taken back: " + ::fake::Game::last_line("seat(s) written;"));
    c.game_save();
    check(save_difference(g).empty(), "and the market is saved " + save_difference(g));
    keep_save(g, ("refused_seats_" + std::to_string(career)).c_str());
    c.unload();
    g.pick("intensity", "realista");
    end();
}

// A seat is written to the game by its index in the team (0 or 1), so the market must hold each driver on the index
// the game holds him on. Here the game orders every team the other way round from the baseline, in a lively market:
// each change the market writes must take out the driver it announced, never his team-mate.
void seat_order(::fake::Game &g, const json::Value &baseline)
{
    begin("the game orders each team's seats the other way round: the market writes to the game's seat");
    g.pick("intensity", "caos");
    Career c(g, baseline, "f1_career_2025", "f1_career_2025.driver_career:{order}", "fernando_alonso");
    c.flipped = true;
    c.build_rows();
    size_t from = ::fake::log_lines.size();
    c.load();
    c.enter_hub();
    g.frames(2.5);
    check(grid_difference(c).empty(), "first Team HQ: every driver is on the game's seat index " + grid_difference(c));
    int bad = 0;
    std::string first;
    for (int season = 0; season < 2; ++season) {
        for (int r = 1; r <= 24; ++r) {
            c.weekend();
            if (std::string d = grid_difference(c); !d.empty() && !bad++)
                first = "season " + std::to_string(season + 1) + ", round " + std::to_string(r) + ": " + d;
        }
        c.next_season();
        c.enter_hub();
        g.frames(2.5);
        if (std::string d = grid_difference(c); !d.empty() && !bad++)
            first = "the turn after season " + std::to_string(season + 1) + ": " + d;
    }
    std::printf("  (%d seat(s) written to the game, %d refused; %zu mid-season)\n", g.seats_ok, g.seats_refused,
                ::fake::Game::logged("] mid-season: ", from));
    check(g.seats_ok >= 4, "the market wrote seats to the game in two seasons: " + std::to_string(g.seats_ok));
    check(bad == 0, "and after every one the game's grid is the market's" + (bad ? " (" + first + ")" : std::string()));
    c.game_save();
    keep_save(g, "lively_market_two_seasons");
    c.unload();
    g.pick("intensity", "realista");
    end();
}

// The addon's own "timing" lines, written only when something is slow: a slow disk shows them, in the form
// tools/swperf.py reads ("[silly-season] timing: save 41 ms (to_json 3, storage 36)").
void timing_lines(::fake::Game &g, const json::Value &baseline)
{
    begin("slow work is told in \"timing\" lines tools/swperf.py can read");
    Career c(g, baseline, "f1_career_2025", "f1_career_2025.driver_career:{slow}", "alex_albon");
    c.load();
    size_t from = ::fake::log_lines.size();
    g.write_delay_ms = 35;
    c.enter_hub();
    g.write_delay_ms = 0;
    // the pattern tools/swperf.py uses, and its parts ("name ms", comma separated)
    auto parse = [](const std::string &line, std::string &what, int &total, std::map<std::string, int> &parts) {
        size_t at = line.find("[silly-season] timing: ");
        if (at == std::string::npos)
            return false;
        std::string rest = line.substr(at + 23);
        size_t ms = rest.find(" ms ("), close = rest.rfind(')');
        if (ms == std::string::npos || close == std::string::npos || close != rest.size() - 1)
            return false;
        size_t sp = rest.rfind(' ', ms - 1);
        if (sp == std::string::npos)
            return false;
        what = rest.substr(0, sp);
        total = std::atoi(rest.substr(sp + 1, ms - sp - 1).c_str());
        std::string list = rest.substr(ms + 5, close - ms - 5);
        for (size_t p = 0; p < list.size();) {
            size_t comma = list.find(", ", p);
            std::string part = list.substr(p, comma == std::string::npos ? std::string::npos : comma - p);
            size_t s2 = part.rfind(' ');
            if (s2 == std::string::npos)
                return part == "-";
            parts[part.substr(0, s2)] = std::atoi(part.substr(s2 + 1).c_str());
            if (comma == std::string::npos)
                break;
            p = comma + 2;
        }
        return true;
    };
    std::string hq, save;
    for (size_t i = from; i < ::fake::log_lines.size(); ++i) {
        if (::fake::log_lines[i].find("timing: team hq") != std::string::npos)
            hq = ::fake::log_lines[i];
        if (::fake::log_lines[i].find("timing: save") != std::string::npos)
            save = ::fake::log_lines[i];
    }
    std::string what;
    int total = 0;
    std::map<std::string, int> parts;
    check(parse(save, what, total, parts) && what == "save" && total >= 35 && parts["storage"] >= 35,
          "a slow write shows as the save's storage part: " + save);
    parts.clear();
    check(parse(hq, what, total, parts) && what == "team hq" && total >= 35 && parts["save"] >= 35,
          "and as the Team HQ visit's save part: " + hq);
    from = ::fake::log_lines.size();
    c.game_save();
    c.leave_hub();
    c.enter_hub();
    check(::fake::Game::logged("timing:", from) == 0, "nothing is told when nothing is slow");
    c.unload();
    end();
}

// How long the addon's own work takes on the game's thread, handler by handler, over a season of a career. The fake
// game answers at once, so this is the addon's share alone (the game's memory reads and its text refresh are not in it).
void bench(::fake::Game &g, const json::Value &baseline)
{
    std::printf("\nthe addon's own time per handler (a 2025 Driver Career, 2 seasons, on this PC)\n");
    struct Stat {
        std::vector<double> ms;
    };
    std::map<std::string, Stat> stats;
    std::vector<std::string> order;
    auto time = [&](const char *what, auto &&fn) {
        auto t0 = std::chrono::steady_clock::now();
        fn();
        if (!stats.count(what))
            order.push_back(what);
        stats[what].ms.push_back(ms_since(t0));
    };
    Career c(g, baseline, "f1_career_2025", "f1_career_2025.driver_career:new7", "lando_norris");
    time("career.created + loaded", [&] { c.create(); });
    for (int season = 0; season < 2; ++season) {
        for (int r = 1; r <= 24; ++r) {
            time(r == 1 ? (season ? "career.hub (season's turn)" : "career.hub (first visit)") : "career.hub (after a race)",
                 [&] { c.enter_hub(); });
            for (int f = 0; f < 150; ++f)
                time("frame at Team HQ", [&] { g.frames(1.0 / 60.0); });
            time("career.saving (after Team HQ)", [&] { c.game_save(); });
            time("career.saving (nothing changed)", [&] { c.game_save(); });
            c.leave_hub();
            time("session.start", [&] { c.session_start(); });
            c.lights_out();
            for (int i = 0; i < 300; ++i)
                time("telemetry event", [&] { c.overtake(static_cast<uint32_t>(i % 20), static_cast<uint32_t>((i * 7 + 3) % 20), float(i) * 2); });
            for (int f = 0; f < 60; ++f)
                time("frame in a session", [&] { g.frames(1.0 / 60.0); });
            time("session.end", [&] { c.session_end(); });
            c.finish_race();
        }
        c.next_season();
    }
    time("career.unloaded", [&] { c.unload(); });
    time("career.loaded (saved market)", [&] { c.load(); });
    c.unload();
    std::printf("  %-34s %7s %9s %9s %9s\n", "handler", "calls", "mean ms", "p95 ms", "max ms");
    for (const std::string &k : order) {
        std::vector<double> v = stats[k].ms;
        std::sort(v.begin(), v.end());
        double sum = 0;
        for (double x : v)
            sum += x;
        std::printf("  %-34s %7zu %9.3f %9.3f %9.3f\n", k.c_str(), v.size(), sum / double(v.size()),
                    v[std::min(v.size() - 1, static_cast<size_t>(0.95 * double(v.size() - 1) + 0.5))], v.back());
    }
}

// the human's row in the fake career: its offset, or SIZE_MAX
size_t human_row()
{
    for (size_t off = 0; off + 0x88 <= ::fake::rows.size(); off += 0x88) {
        uint32_t ordinal = 0;
        std::memcpy(&ordinal, ::fake::rows.data() + off + 0x48, 4);
        if (ordinal & 0x10000000u)
            return off;
    }
    return SIZE_MAX;
}

// 1.2.6: the row's hex and Seat Audit's clock are made without the CRT's slow paths; what they say doesn't change
void cheap_formats()
{
    begin("a career row in hex and the Seat Audit clock read as before");
    std::string raw, want;
    for (int b = 0; b < 256; ++b) {
        raw += static_cast<char>(b);
        char two[3];
        std::snprintf(two, sizeof two, "%02x", b);
        want += two;
    }
    check(hex_of(raw) == want && hex_of("").empty(), "every byte as %02x writes it");
    _putenv_s("TZ", ""); // the CRT on Windows' own time zone, as in the game
    _tzset();
    const std::time_t now = std::time(nullptr);
    std::string differ;
    for (int k = -180; k <= 180; ++k) { // a year around today, every hour of the day: summer time and winter time
        const std::time_t t = now + static_cast<std::time_t>(k) * (86400 + 3617);
        char at[16];
        std::tm tm{};
        localtime_s(&tm, &t);
        std::tm today{};
        localtime_s(&today, &now);
        if (tm.tm_year != today.tm_year)
            continue; // Windows tells the current year's rules
        std::strftime(at, sizeof at, "%H:%M:%S", &tm);
        if (clock_of(t) != at)
            differ = clock_of(t) + " for " + at;
    }
    check(differ.empty(), "the clock is localtime's at every instant tried " + differ);
    end();
}

// F2 Revamp 0.8.1 publishes no f2_revamp.career service: 1.1.2 waited for it forever, so no market ever started in
// F1 after the F2 season (two players' reports, 11 Nov). The player's team (F2 teams 489-499) now says it.
void f2_revamp_without_service(::fake::Game &g, const json::Value &baseline)
{
    begin("an F2 Revamp career without its service: the market waits through F2, then starts in F1");
    Career c(g, baseline, "f1_career_2026", "f1_career_2026.driver_career:{f2rev}", "arvid_lindblad");
    c.group = "f1_career_f2_26"; // F2 Revamp's data group (the rows are the 2026 grid's)
    size_t hr = human_row();
    uint32_t f1_team = 0;
    std::memcpy(&f1_team, ::fake::rows.data() + hr + 0x58, 4);
    ::fake::put32(::fake::rows, hr + 0x58, 491u << 16); // the player in an F2 team
    size_t from = ::fake::log_lines.size();
    c.load();
    check(!g_loaded && g_f2_waiting, "in F2 the market waits, unloaded");
    check(::fake::Game::logged("the player is in F2 (his team says so: F2 Revamp publishes no service)", from) == 1,
          "and says why: " + ::fake::Game::last_line("F2 Revamp career"));
    c.enter_hub();
    g.frames(2.5);
    check(!g_loaded, "a Team HQ visit still in F2 changes nothing");
    c.leave_hub();
    ::fake::put32(::fake::rows, hr + 0x58, f1_team); // the F2 season is over: F2 Revamp moves him to his F1 team
    c.enter_hub();
    g.frames(2.5);
    check(g_loaded && !g_f2_waiting, "the first Team HQ in F1 starts the market");
    check(::fake::Game::logged("the player is in F1 now; the market starts", from) == 1, "and the log says so");
    check(g_state.group == "f1_career_f2_26" && g_state.year == 2027, "on F2 Revamp's group, in 2027: " + std::to_string(g_state.year));
    check(grid_difference(c).empty(), "with the game's grid " + grid_difference(c));
    c.unload();
    end();
}

// A created driver whose career state carries a stock driver's stat id (Felipe Massa's) became that driver for good
// in 1.1.2 when the first Team HQ couldn't read the career's rows (players' reports: "player felipe_massa"). Now a
// stock driver is the player only when the market already has him in the player's team; a save stuck that way heals.
void borrowed_identity(::fake::Game &g, const json::Value &baseline)
{
    begin("a created driver never takes a stock driver's identity, and a save that did is mended");
    Career c(g, baseline, "f1_career_2026", "f1_career_2026.driver_career:{created}", "lance_stroll");
    size_t hr = human_row();
    ::fake::put32(::fake::rows, hr + 0x50, 3u << 16);        // his row: Alonso's stat (3), as the reports show
    ::fake::career_state.player_driver = 4u << 16;            // his career state: Massa's (4)
    c.load();
    ::fake::entity[0x2f8] = 1; // the first visit can't read the rows (the game is busy with them)
    c.enter_hub();
    g.frames(2.5);
    check(g_state.player == "player", "the career state's Massa isn't taken for the player: " + g_state.player);
    c.leave_hub();
    ::fake::entity[0x2f8] = 0;
    c.enter_hub();
    g.frames(2.5);
    const ss::Team *t = g_state.team("forceindia_26");
    check(g_state.player == "player" && t && t->seats[1] == "fernando_alonso",
          "with the rows: the player is his own driver and Alonso races beside him: " + g_state.player + ", " +
              (t ? t->seats[0] + " / " + t->seats[1] : std::string("?")));
    // a save of 1.1.2 that made him Massa: the next visit gives him back his own identity
    {
        std::vector<ss::GridCar> cars;
        for (const ss::Team &x : g_state.teams)
            for (int k = 0; k < 2; ++k)
                if (!x.seats[static_cast<size_t>(k)].empty())
                    cars.push_back({x.seats[static_cast<size_t>(k)] == "player" ? "felipe_massa" : x.seats[static_cast<size_t>(k)],
                                    x.id, x.seats[static_cast<size_t>(k)] == "player", k});
        ss::sync_grid(g_state, cars);
    }
    check(g_state.player == "felipe_massa", "(set up: the market took him for Massa)");
    size_t from = ::fake::log_lines.size();
    c.leave_hub();
    c.enter_hub();
    g.frames(2.5);
    const ss::Driver *massa = g_state.driver("felipe_massa");
    check(g_state.player == "player" && massa && massa->team.empty(), "the next Team HQ mends it: " + g_state.player);
    check(::fake::Game::logged("the player went by felipe_massa, another driver's identity", from) == 1, "and says so");
    int you = 0;
    for (const UiTeam &u : g_ov.teams)
        for (const UiSeat &s : u.seat)
            you += s.player;
    check(you == 1, "the hub shows the player in one seat: " + std::to_string(you));
    c.unload();
    ::fake::career_state.player_driver = 0;
    end();
}

// 1.2.7 (a player's report, 22 Dec): what the launcher's championship snapshot says of the season (raced: the rounds
// whose main race has results)
SwoftyStandingsSeason g_table_season{};
std::vector<SwoftyStandingsRow> g_table_rows;
void season_table(int season_index, int round, int raced, std::vector<SwoftyStandingsRow> rows = {})
{
    g_table_season = SwoftyStandingsSeason{};
    g_table_season.season_index = season_index;
    g_table_season.round = round;
    g_table_season.rounds = 24;
    g_table_season.scored = g_table_season.raced = raced;
    g_table_season.drivers = static_cast<uint32_t>(rows.size());
    g_table_rows = std::move(rows);
    static SwoftyStandings table{};
    table.version = 1;
    table.available = []() -> int { return 1; };
    table.season = [](SwoftyStandingsSeason *out) -> int {
        *out = g_table_season;
        return SWOFTY_ASSET_OK;
    };
    table.drivers = [](SwoftyStandingsRow *out, uint32_t cap, uint32_t *count) -> int {
        *count = static_cast<uint32_t>(g_table_rows.size());
        for (uint32_t i = 0; out && i < cap && i < *count; ++i)
            out[i] = g_table_rows[i];
        return SWOFTY_ASSET_OK;
    };
    table.constructors = [](SwoftyStandingsRow *, uint32_t, uint32_t *count) -> int {
        *count = 0;
        return SWOFTY_ASSET_OK;
    };
    swofty::standings::detail::set_table(&table);
}
void no_season_table() { swofty::standings::detail::set_table(nullptr); }

int player_starts();
void visit(Career &c, ::fake::Game &g);
std::vector<uint32_t> race_order(Career &c);

game_ratings::Reading reading(uint8_t kind, uint32_t stat, float overall, float v)
{
    game_ratings::Reading r;
    r.kind = kind;
    r.stat = stat;
    r.overall = overall;
    for (float &x : r.v)
        x = v;
    return r;
}

// 1.2.7 (the same report: 85 in Silly Season, 99 in the game): a created driver's key is his own kind with a small
// number, and a stock driver has that number too (his was 2, Daniel Ricciardo's). His ratings are his key's.
void created_driver_ratings(::fake::Game &g, const json::Value &baseline)
{
    begin("a created driver has his own ratings, not those of the stock driver with his number");
    Career c(g, baseline, "f1_career_2026", "f1_career_2026.driver_career:{created-ratings}", "lance_stroll");
    size_t hr = human_row();
    ::fake::put32(::fake::rows, hr + 0x50, (4u << 16) | 1u); // number 4 of the created drivers; Felipe Massa is the game's 4
    ::fake::career_state.player_driver = (4u << 16) | 1u;
    c.load();
    c.enter_hub();
    g.frames(2.5);
    check(g_state.player == "player", "he is his own driver, not Felipe Massa: " + g_state.player);
    std::lock_guard lock(g_lock);
    size_t from = ::fake::log_lines.size();
    // the game's table: the stock drivers first, then the created one
    apply_game_ratings({reading(0, 4, 85, 80), reading(0, 3, 88, 84), reading(1, 4, 99, 97), reading(1, 3, 40, 40)});
    const ss::Driver *me = g_state.driver("player"), *massa = g_state.driver("felipe_massa"),
                     *alonso = g_state.driver("fernando_alonso");
    check(me && std::lround(me->game_overall) == 99 && std::lround(me->pace) == 97,
          "the player shows 99: " + (me ? std::to_string(me->game_overall) : std::string("-")));
    check(massa && std::lround(massa->game_overall) == 85, "and Massa his own 85");
    check(alonso && std::lround(alonso->game_overall) == 88, "a created entry with Alonso's number says nothing of Alonso");
    check(::fake::Game::logged("the player is a created driver (player 99:", from) == 1, "the log says his");
    // a stock driver as the player: as before
    g_player_key = 3u << 16;
    g_player_stat = 3;
    std::string was = g_state.player;
    g_state.player = "fernando_alonso";
    apply_game_ratings({reading(0, 3, 90, 86), reading(1, 3, 40, 40)});
    check(alonso && std::lround(alonso->game_overall) == 90, "a stock player keeps reading his own entry");
    g_state.player = was;
    c.unload();
    ::fake::career_state.player_driver = 0;
    end();
}

// a market that took the created driver for the stock driver of his number (Massa isn't in another car, so 1.2.6 saw
// nothing odd): he is himself again and keeps his season
void created_driver_identity(::fake::Game &g, const json::Value &baseline)
{
    begin("a created driver saved as the stock driver of his number is himself again, with his season");
    Career c(g, baseline, "f1_career_2026", "f1_career_2026.driver_career:{created-id}", "lance_stroll");
    size_t hr = human_row();
    ::fake::put32(::fake::rows, hr + 0x50, 4u << 16); // as 1.2.6 read it: Massa's number, no kind
    c.load();
    c.enter_hub();
    g.frames(2.5);
    check(g_state.player == "felipe_massa", "(set up: the market has him as Massa: " + g_state.player + ")");
    c.weekend(false);
    c.weekend(false);
    int starts = player_starts();
    const int points = g_state.driver(g_state.player)->points;
    check(starts == 2, "(set up: two races)");
    c.leave_hub();
    ::fake::put32(::fake::rows, human_row() + 0x50, (4u << 16) | 1u);
    c.enter_hub();
    g.frames(2.5);
    const ss::Driver *me = g_state.driver("player"), *massa = g_state.driver("felipe_massa");
    check(g_state.player == "player" && me && me->starts == 2 && me->points == points && me->race_pos.size() == 2,
          "he is himself, with his races and points: " + g_state.player + ", " + std::to_string(player_starts()));
    check(massa && massa->starts == 0 && massa->points == 0 && massa->team.empty(), "and Massa has none of them");
    c.weekend(false);
    check(player_starts() == 3, "the next race goes to him");
    c.unload();
    end();
}

// 1.2.8 (Swofty's review of 1.2.7): the same career, but the first Team HQ can't read the rows: the career state alone
// says he is a created driver. He took his own name there without his season, and the next visit had nothing to mend.
void created_driver_identity_unread(::fake::Game &g, const json::Value &baseline)
{
    begin("the same when the first Team HQ can't read the career's rows");
    Career c(g, baseline, "f1_career_2026", "f1_career_2026.driver_career:{created-unread}", "lance_stroll");
    ::fake::put32(::fake::rows, human_row() + 0x50, 4u << 16); // as 1.2.6 read it: Massa's number, no kind
    c.load();
    c.enter_hub();
    g.frames(2.5);
    check(g_state.player == "felipe_massa", "(set up: the market has him as Massa: " + g_state.player + ")");
    c.weekend(false);
    c.weekend(false);
    const int points = g_state.driver(g_state.player)->points;
    const std::string team = g_state.player_team;
    std::string mate;
    for (const std::string &who : g_state.team(team)->seats)
        if (who != g_state.player)
            mate = who;
    check(player_starts() == 2 && !mate.empty(), "(set up: two races beside " + mate + ")");
    c.game_save();
    c.unload();
    // the update: his key with its kind, and the rows busy at the first visit
    ::fake::put32(::fake::rows, human_row() + 0x50, (4u << 16) | 1u);
    ::fake::career_state.player_driver = (4u << 16) | 1u;
    c.load();
    ::fake::entity[0x2f8] = 1;
    c.enter_hub();
    g.frames(2.5);
    auto his = [&](const char *when) {
        const ss::Driver *me = g_state.driver("player"), *massa = g_state.driver("felipe_massa"), *m = g_state.driver(mate);
        check(g_state.player == "player" && me && me->starts == 2 && me->points == points && me->race_pos.size() == 2,
              std::string(when) + ": he is himself, with his season: " + g_state.player + ", " + std::to_string(player_starts()));
        check(massa && massa->starts == 0 && massa->team.empty(), std::string(when) + ": Massa has none of it, nor a seat");
        check(me && me->team == team && m && m->team == team,
              std::string(when) + ": he takes his own seat, not " + mate + "'s: " + (m ? m->team : std::string("?")));
    };
    his("rows unread");
    c.leave_hub();
    ::fake::entity[0x2f8] = 0;
    c.enter_hub();
    g.frames(2.5);
    his("rows read");
    c.weekend(false);
    check(player_starts() == 3, "the next race goes to him");
    c.unload();
    ::fake::career_state.player_driver = 0;
    end();
}

// 1.2.7 (the same report: 8 races driven, 7 counted): the race ends, the game closes before Team HQ and the calendar
// stays on that round until the weekend is left. Nothing of this run says a race ended; the standings do.
void race_before_a_restart(::fake::Game &g, const json::Value &baseline)
{
    begin("a race run before the game was closed counts at the next Team HQ, with the calendar still on its round");
    Career c(g, baseline, "f1_career_2026", "f1_career_2026.driver_career:{restart}", "oscar_piastri");
    season_table(0, 1, 0);
    c.load();
    c.enter_hub();
    g.frames(2.5);
    c.weekend(false);
    season_table(0, 3, 2);
    c.weekend(false);
    check(player_starts() == 2 && g_state.round == 2, "(set up: two rounds)");
    // round 3: only its qualifying is in the table
    c.leave_hub();
    ::fake::add_round(race_order(c));
    ::fake::publish_standings();
    c.enter_hub();
    g.frames(2.5);
    check(player_starts() == 2 && g_state.round == 2, "a round without its main race still waits: " + std::to_string(player_starts()));
    // the race: the launcher's snapshot says three rounds have it
    c.unload();
    season_table(0, 3, 3);
    c.load();
    c.enter_hub();
    g.frames(2.5);
    check(player_starts() == 3 && g_state.round == 3 && g_state.results_read == 3,
          "the third race counts: " + std::to_string(player_starts()) + " starts, round " + std::to_string(g_state.round));
    c.leave_hub();
    c.enter_hub();
    g.frames(2.5);
    check(player_starts() == 3 && g_state.round == 3, "once");
    // another season's snapshot (not refreshed yet) says nothing
    c.leave_hub();
    ++g.round;
    ::fake::add_round(race_order(c));
    ::fake::publish_standings();
    season_table(1, 4, 9);
    c.enter_hub();
    g.frames(2.5);
    check(player_starts() == 3, "a snapshot of another season counts nothing: " + std::to_string(player_starts()));
    no_season_table();
    c.unload();
    end();
}

// 1.2.7 (the same report: 2030 in Silly Season, 2031 in the game): the player's contract is the game's
void player_contract(::fake::Game &g, const json::Value &baseline)
{
    begin("the player's contract is the game's own");
    Career c(g, baseline, "f1_career_2026", "f1_career_2026.driver_career:{contract}", "oscar_piastri");
    uint32_t stat = 0, team = 0;
    for (const Career::Seat &s : c.seats())
        if (s.human) {
            stat = s.driver;
            team = s.team;
        }
    g.season_index = 4; // 2030
    ::fake::set_contract(stat << 16, team, 1, 3, false);            // last year's, ended
    ::fake::set_contract((stat << 16) | 1u, team, 9, 12);           // a created driver with his number
    ::fake::set_contract(stat << 16, team, 2, 5);                   // to the end of 2031
    c.load();
    c.enter_hub();
    g.frames(2.5);
    const ss::Driver *me = g_state.driver(g_state.player);
    check(g_state.year == 2030 && me && me->contract == 2031, "until 2031: " + (me ? std::to_string(me->contract) : std::string("-")));
    check(g_ov.future.contract == 2031, "and F7 says so: " + std::to_string(g_ov.future.contract));
    // nonsense isn't taken
    ::fake::clear_contracts();
    ::fake::set_contract(stat << 16, team, 2, 400);
    visit(c, g);
    me = g_state.driver(g_state.player);
    check(me && me->contract == 2031, "a contract that makes no sense is left out: " + std::to_string(me->contract));
    // another team's (a move the game hasn't made yet) isn't this seat's
    ::fake::clear_contracts();
    ::fake::set_contract(stat << 16, team + 1, 3, 7);
    visit(c, g);
    me = g_state.driver(g_state.player);
    check(me && me->contract == 2031, "nor one with another team: " + std::to_string(me->contract));
    ::fake::clear_contracts();
    c.unload();
    end();
}

// 1.2.7: a driver's card says the game's points (its sprints and fastest laps included), as the standings page does
void card_points(::fake::Game &g, const json::Value &baseline)
{
    begin("a driver's card has the game's points");
    Career c(g, baseline, "f1_career_2026", "f1_career_2026.driver_career:{cards}", "oscar_piastri");
    c.load();
    c.enter_hub();
    g.frames(2.5);
    c.weekend(false);
    std::vector<SwoftyStandingsRow> rows;
    for (const Career::Seat &s : c.seats()) {
        SwoftyStandingsRow r{};
        r.driver = s.driver;
        r.team = s.team;
        r.position = static_cast<int32_t>(rows.size()) + 1;
        r.points = 300 - r.position;
        r.wins = 1;
        r.podiums = 2;
        r.flags = s.human ? SWOFTY_STANDINGS_PLAYER : 0;
        rows.push_back(r);
    }
    season_table(0, 2, 1, rows);
    visit(c, g);
    int wrong = 0, seen = 0;
    for (const UiDriverCard &d : g_ov.cards)
        for (const SwoftyStandingsRow &r : rows)
            if (known_driver(r.driver) == d.id) {
                ++seen;
                wrong += d.points != r.points || d.wins != 1 || d.podiums != 2;
            }
    check(seen >= 20 && wrong == 0, std::to_string(seen) + " cards, " + std::to_string(wrong) + " unlike the game");
    no_season_table();
    c.unload();
    end();
}

// 1.2.9 (launcher 1.13.12's driver_kind): a created driver with the number of a driver who races (3: Alonso). The
// standings gave both rows the same number, and Alonso's results went to the player too
void created_driver_results(::fake::Game &g, const json::Value &baseline)
{
    for (bool kinds : {true, false}) {
        begin(kinds ? "a created driver and the stock driver with his number: each has his own results"
                    : "the same on a launcher that doesn't tell the kinds: as before");
        Career c(g, baseline, "f1_career_2026", kinds ? "f1_career_2026.driver_career:{kinds}" : "f1_career_2026.driver_career:{nokinds}",
                 "lance_stroll");
        const uint32_t mine = (3u << 16) | 1u, alonso = 3u << 16;
        ::fake::put32(::fake::rows, human_row() + 0x50, mine);
        ::fake::career_state.player_driver = mine;
        c.load();
        c.enter_hub();
        g.frames(2.5);
        check(g_state.player == "player", "he is his own driver: " + g_state.player);
        c.leave_hub();
        std::vector<uint32_t> order{mine};
        for (const Career::Seat &s : c.seats())
            if (!s.human && s.driver != 3)
                order.push_back(s.driver << 16);
        order.insert(order.begin() + 4, alonso); // the player wins, Alonso is fifth
        ::fake::add_round(order);
        ::fake::publish_standings();
        static const int kPoints[] = {25, 18, 15, 12, 10, 8, 6, 4, 2, 1};
        std::vector<SwoftyStandingsRow> rows;
        for (size_t i = 0; i < order.size(); ++i) {
            SwoftyStandingsRow r{};
            r.driver = order[i] >> 16;
            r.team = SWOFTY_STANDINGS_NONE;
            r.position = static_cast<int32_t>(i + 1);
            r.points = i < 10 ? kPoints[i] : 0;
            r.wins = i == 0;
            r.podiums = i < 3;
            r.flags = order[i] == mine || (!kinds && r.driver == 3) ? SWOFTY_STANDINGS_PLAYER : 0; // an older core flags both
            r.driver_kind = kinds ? static_cast<uint8_t>((order[i] & 0xff) + 1) : 0;
            rows.push_back(r);
        }
        ++g.round;
        season_table(0, 2, 1, rows);
        c.enter_hub();
        g.frames(2.5);
        const ss::Driver *me = g_state.driver("player"), *al = g_state.driver("fernando_alonso");
        if (kinds) {
            check(me && me->starts == 1 && me->points == 25 && me->wins == 1,
                  "the player: one race, 25 points: " + std::to_string(me->starts) + ", " + std::to_string(me->points));
            check(al && al->starts == 1 && al->points == 10, "Alonso: one race, 10 points: " + std::to_string(al->starts) + ", " +
                                                                 std::to_string(al->points));
            int shown_me = -1, shown_al = -1, twice = 0;
            for (const UiStanding &u : g_ov.standings) {
                twice += u.id == "player";
                (u.id == "player" ? shown_me : u.id == "fernando_alonso" ? shown_al : twice) += 0;
                if (u.id == "player")
                    shown_me = u.points;
                if (u.id == "fernando_alonso")
                    shown_al = u.points;
            }
            check(twice == 1 && shown_me == 25 && shown_al == 10,
                  "and F7's standings say the same: " + std::to_string(shown_me) + " / " + std::to_string(shown_al));
        } else {
            check(me && me->starts >= 1 && g_state.round == 1, "the race counts, without the kinds");
        }
        no_season_table();
        c.unload();
        ::fake::career_state.player_driver = 0;
        end();
    }
}

// the rows of a Progressive career in `year`, `human` in his real car
struct RealRows {
    uint32_t human_stat = 0, human_team = 0;
};
RealRows real_rows(::fake::Game &g, int year, const std::string &human)
{
    ::fake::rows.clear();
    RealRows out;
    std::map<std::string, uint32_t> stat_of;
    uint32_t next_stat = 300;
    for (const auto &[stat, id] : g_real_stats)
        stat_of[id] = stat;
    auto stat_for = [&](const std::string &id) {
        auto it = stat_of.find(id);
        return it != stat_of.end() ? it->second : (stat_of[id] = next_stat++);
    };
    std::set<std::string> seated;
    for (const json::Value &t : *g_real["seasons"][std::to_string(year)]["teams"].if_array()) {
        auto slot = g_real_slots.find(static_cast<int>(t["slot"].as_int()));
        if (slot == g_real_slots.end() || !g.team_stats.count(slot->second))
            continue;
        const uint32_t team = g.team_stats[slot->second];
        for (const json::Value &d : *t["drivers"].if_array()) {
            std::string id(d["driver"].as_string());
            const bool me = id == human;
            if (me)
                out = {stat_for(id), team};
            ::fake::add_row(stat_for(id), team, static_cast<int>(d["position"].as_int()), me, d["look"]["stat_id"].as_int());
            seated.insert(id);
        }
    }
    for (const json::Value &p : *g_real["pool"].if_array())
        if (std::string id(p["driver"].as_string()); !seated.count(id))
            ::fake::add_row(stat_for(id), -1, -1, false, p["default_look"]["stat_id"].as_int(-1));
    ::fake::publish();
    ::fake::career_state.player_driver = out.human_stat << 16;
    ::fake::career_state.player_team = out.human_team << 16;
    return out;
}

// 1.2.9 (a player's report: Haas, Cadillac and Hadjar in the news of a Progressive career started in 2011)
void progressive_not_todays_market(::fake::Game &g, const json::Value &baseline)
{
    begin("a Progressive career never runs on a market of today's teams");
    if (!load_real_data()) {
        std::printf("  (Progressive Career on the Swofty Seasons isn't installed: skipped)\n");
        end();
        return;
    }
    if (g_real_first > 2011) {
        end();
        return;
    }
    const std::string id = "f1_career_sw_progressive.driver_career:{prog-2011}", key = "dc-00070000-2011";
    auto old_market = [&](const std::string &career, const char *group) {
        ss::State old;
        ss::init(old, g_baseline, "f1_career_2026", 5, nullptr);
        old.career = career;
        old.group = group;
        old.season_index = 0;
        old.player = "lewis_hamilton";
        old.player_team = "ferrari_26";
        old.revision = 7;
        check(storage::write(storage_path(career), ss::dump_save(ss::to_json(old))) == storage::Result::ok, "(set up: an older market)");
    };
    auto is_2011 = [&](const char *when) {
        const ss::Team *haas = g_state.team("haas_26");
        check(g_loaded && g_state.real && g_state.year == 2011 && g_state.season_index == 0,
              std::string(when) + ": the market is 2011's: " + std::to_string(g_state.year));
        check(haas && haas->name != "Haas", std::string(when) + ": and its teams: " + (haas ? haas->name : std::string("?")));
        std::string today;
        for (const ss::NewsItem &n : g_state.news)
            for (const char *w : {"Hadjar", "Cadillac", "Haas"})
                if ((n.title_en + n.body_en).find(w) != std::string::npos)
                    today += " " + n.title_en;
        check(today.empty(), std::string(when) + ": no news of today's teams and drivers" + today);
    };
    // the driver's older 2026 market, kept under the tracker's key before 1.1.51
    {
        Career c(g, baseline, "f1_career_2026", id.c_str(), "lewis_hamilton");
        c.group = kRealGroup;
        old_market(key, "f1_career_2026");
        real_rows(g, 2011, "lewis_hamilton");
        g.rounds = 19;
        std::snprintf(::fake::career_state.key, sizeof ::fake::career_state.key, "%s", key.c_str());
        size_t from = ::fake::log_lines.size();
        c.load();
        c.enter_hub();
        g.frames(2.5);
        is_2011("an older market of the same driver");
        check(::fake::Game::logged("is another kind of career's", from) >= 1, "the log says why it isn't taken");
        c.weekend(false);
        c.weekend(false);
        is_2011("two races later");
        // free agents: nobody who was a child
        int children = 0;
        for (const UiDriver &u : g_ov.free_agents)
            children += u.age < 18;
        check(children == 0 && !g_ov.free_agents.empty(), "no free agent is a child in 2011: " + std::to_string(children));
        c.unload();
    }
    // a career that already took one (1.2.8 and before): its market says it is this group's, in today's year
    {
        Career c(g, baseline, "f1_career_2026", id.c_str(), "lewis_hamilton");
        c.group = kRealGroup;
        old_market(id, kRealGroup);
        real_rows(g, 2011, "lewis_hamilton");
        g.rounds = 19;
        ::fake::career_state.key[0] = 0;
        c.load();
        c.enter_hub();
        g.frames(2.5);
        is_2011("a career that already had it");
        c.unload();
    }
    // the game doesn't say its round yet: the market waits, it doesn't play a 2026 season
    {
        Career c(g, baseline, "f1_career_2026", "f1_career_sw_progressive.driver_career:{prog-noround}", "lewis_hamilton");
        c.group = kRealGroup;
        real_rows(g, 2011, "lewis_hamilton");
        g.rounds = 19;
        g.round_known = false;
        c.load();
        c.enter_hub();
        g.frames(2.5);
        c.leave_hub();
        g_weekends_ended = 3;
        c.enter_hub();
        g.frames(2.5);
        check(g_state.round == 0 && g_state.news.empty() && g_ov.waiting_year,
              "without the game's round: no round played, no news: " + std::to_string(g_state.news.size()));
        g.round_known = true;
        c.leave_hub();
        c.enter_hub();
        g.frames(2.5);
        is_2011("with the round");
        c.unload();
    }
    ::fake::career_state.key[0] = 0;
    ::fake::career_state.player_driver = 0;
    end();
}

// A new market whose first Team HQ finds a race in the standings while the calendar hasn't run one (a player's
// screenshot: "after 1 races" before his first race): those results aren't taken
void results_before_the_first_race(::fake::Game &g, const json::Value &baseline)
{
    begin("a new market leaves out standings the calendar hasn't run yet");
    Career c(g, baseline, "f1_career_2026", "f1_career_2026.driver_career:{start}", "oscar_piastri");
    std::vector<uint32_t> order;
    for (const Career::Seat &s : c.seats())
        order.push_back(s.driver);
    ::fake::add_round(order); // another championship's race in the table the market reads
    ::fake::publish_standings();
    size_t from = ::fake::log_lines.size();
    c.load();
    c.enter_hub();
    g.frames(2.5);
    int points = 0;
    for (const auto &[id, d] : g_state.drivers)
        points += d.points;
    check(points == 0, "no driver has points before the first race: " + std::to_string(points));
    check(::fake::Game::logged("the calendar hasn't run a race yet; left out", from) == 1, "and the log says so");
    check(std::any_of(g_ov.drivers.begin(), g_ov.drivers.end(), [](const UiDriver &u) { return u.player; }),
          "the player is on the Drivers list, marked as him");
    // his first real race counts as usual
    c.weekend();
    points = 0;
    for (const auto &[id, d] : g_state.drivers)
        points += d.points;
    // 1.1.3: the other championship's row stays out of the count: the first race is round 1 (it was taken as round 2,
    // the left-out row counted as read)
    check(points == 101 && g_state.results_read == 1 && g_state.round == 1,
          "the first race run counts, as round 1: " + std::to_string(points) + " points, " + std::to_string(g_state.results_read) +
              " round(s) read");
    c.unload();
    end();
}

// A Progressive career (Progressive Career on the Swofty Seasons, read from the addon installed on this PC; skipped
// without it). The game's rows hold each driver at +0x50 and his look at +0x54, each with its own stat id; the season
// addons' own drivers (sw16_rosberg) carry a stat id the launcher gives them, which years.json can't know. 1.1.0-1.1.2
// matched the drivers against the looks, never recognised the year and the market waited for good (players' reports,
// 12 Nov: no rumours from round 3 on, the panel in 2026).
void progressive_career(::fake::Game &g, const json::Value &baseline)
{
    begin("a Progressive career in 2015: the year is told from the looks, and each driver by his");
    if (!load_real_data()) {
        std::printf("  (Progressive Career on the Swofty Seasons isn't installed: skipped)\n");
        end();
        return;
    }
    const int year = 2015, rounds = 19;
    Career c(g, baseline, "f1_career_2026", "f1_career_sw_progressive.driver_career:{prog}", "lewis_hamilton");
    c.group = kRealGroup;
    // the rows as Progressive leaves them: the year's line-ups in their looks, the rest of its pool as free agents
    ::fake::rows.clear();
    std::map<std::string, uint32_t> stat_of; // the driver's stat id in the game
    uint32_t next_stat = 300;                // the launcher's for a season addon's driver: numbers the looks also use
    for (const auto &[stat, id] : g_real_stats) // a stock driver keeps his own (Hamilton: 7)
        stat_of[id] = stat;
    auto stat_for = [&](const std::string &id) {
        auto it = stat_of.find(id);
        return it != stat_of.end() ? it->second : (stat_of[id] = next_stat++);
    };
    std::set<std::string> seated;
    uint32_t human_team = 0;
    size_t cars = 0;
    for (const json::Value &t : *g_real["seasons"][std::to_string(year)]["teams"].if_array()) {
        auto slot = g_real_slots.find(static_cast<int>(t["slot"].as_int()));
        if (slot == g_real_slots.end() || !g.team_stats.count(slot->second))
            continue;
        uint32_t team = g.team_stats[slot->second];
        for (const json::Value &d : *t["drivers"].if_array()) {
            std::string id(d["driver"].as_string());
            bool human = id == "lewis_hamilton";
            human_team = human ? team : human_team;
            ::fake::add_row(stat_for(id), team, static_cast<int>(d["position"].as_int()), human, d["look"]["stat_id"].as_int());
            seated.insert(id);
            ++cars;
        }
    }
    for (const json::Value &p : *g_real["pool"].if_array()) {
        std::string id(p["driver"].as_string());
        if (!seated.count(id))
            ::fake::add_row(stat_for(id), -1, -1, false, p["default_look"]["stat_id"].as_int(-1));
    }
    ::fake::publish();
    ::fake::career_state.player_driver = stat_for("lewis_hamilton") << 16;
    ::fake::career_state.player_team = human_team << 16;
    g.rounds = rounds;
    size_t from = ::fake::log_lines.size();
    c.load();
    c.enter_hub();
    g.frames(2.5);
    check(::fake::Game::logged("the grid's looks match " + std::to_string(year) + " best (" + std::to_string(cars) + " of " +
                                   std::to_string(cars) + " cars",
                               from) == 1,
          "the looks tell the year: " + ::fake::Game::last_line("the grid's looks match"));
    check(g_loaded && g_state.real && g_state.year == year && g_state.season_index == 0,
          "the market takes the real season " + std::to_string(year) + ": " + std::to_string(g_state.year));
    check(::fake::Game::logged("the real year can't be told", from) == 0, "and doesn't wait for another Team HQ");
    check(!g_ov.waiting_year, "the panel isn't left on \"Reading the real season\"");
    const ss::Team *m = g_state.team("mercedes_26");
    check(m && m->seats[0] == "lewis_hamilton" && m->seats[1] == "sw16_rosberg",
          "Mercedes: Hamilton and Rosberg: " + (m ? m->seats[0] + " / " + m->seats[1] : std::string("?")));
    std::string wrong;
    for (const Career::Seat &s : c.seats()) {
        const ss::Team *t = g_state.team(c.team_of_stat(s.team));
        std::string who = t ? t->seats[static_cast<size_t>(s.seat)] : "";
        if (!s.human && known_driver(s.driver) != who)
            wrong += " " + std::to_string(s.driver) + "=" + known_driver(s.driver) + "/" + who;
    }
    check(wrong.empty(), "every car's driver is the market's driver in that seat" + wrong);
    auto strays = [] {
        std::string out;
        for (const auto &[id, d] : g_state.drivers)
            if (id.rfind("stat_", 0) == 0)
                out += " " + id;
        return out;
    };
    check(strays().empty(), "no driver is added by his stat id:" + strays());
    check(g_state.game_seatable.count("sw16_rosberg") && g_state.game_seatable.count("sw15_maldonado"),
          "the season addons' drivers can take a seat (career rows)");
    // 15 Nov: the player stays in the team the game's rows give him (the other cars: the check above)
    {
        std::string mine;
        for (const Career::Seat &s : c.seats())
            if (s.human)
                mine = c.team_of_stat(s.team);
        check(!mine.empty() && g_state.player_team == mine, "the first historical Team HQ keeps the player in his team: " +
                                                                 g_state.player_team + " / " + mine);
    }
    // a race: every classified car's points go to the market's drivers
    c.weekend(false);
    int points = 0;
    for (const auto &[id, d] : g_state.drivers)
        points += d.points;
    check(points == 101 && strays().empty(), "the race's 101 points all go to the market's drivers: " + std::to_string(points));
    check(g_state.round == 1 && g_state.year == year, "the market moves on to round 1 of " + std::to_string(year));
    c.unload();
    end();
}

// 1.2.6 (a player's report): My Team on a Progressive season. The game alone changes race seats in My Team, so the
// market is an observer's there too, though Progressive sets the real grid.
void progressive_my_team(::fake::Game &g, const json::Value &baseline)
{
    begin("a Progressive My Team career in 2015: the market observes, as in any My Team");
    if (!load_real_data()) {
        std::printf("  (Progressive Career on the Swofty Seasons isn't installed: skipped)\n");
        end();
        return;
    }
    const int year = 2015, rounds = 19;
    Career c(g, baseline, "f1_career_2026", "f1_career_sw_progressive.my_team:{prog-mt}", "lewis_hamilton", SWOFTY_CAREER_MY_TEAM);
    c.group = kRealGroup;
    ::fake::rows.clear();
    std::map<std::string, uint32_t> stat_of;
    uint32_t next_stat = 300;
    for (const auto &[stat, id] : g_real_stats)
        stat_of[id] = stat;
    auto stat_for = [&](const std::string &id) {
        auto it = stat_of.find(id);
        return it != stat_of.end() ? it->second : (stat_of[id] = next_stat++);
    };
    std::set<std::string> seated;
    uint32_t human_team = 0;
    for (const json::Value &t : *g_real["seasons"][std::to_string(year)]["teams"].if_array()) {
        auto slot = g_real_slots.find(static_cast<int>(t["slot"].as_int()));
        if (slot == g_real_slots.end() || !g.team_stats.count(slot->second))
            continue;
        uint32_t team = g.team_stats[slot->second];
        for (const json::Value &d : *t["drivers"].if_array()) {
            std::string id(d["driver"].as_string());
            bool human = id == "lewis_hamilton";
            human_team = human ? team : human_team;
            ::fake::add_row(stat_for(id), team, static_cast<int>(d["position"].as_int()), human, d["look"]["stat_id"].as_int());
            seated.insert(id);
        }
    }
    for (const json::Value &p : *g_real["pool"].if_array()) {
        std::string id(p["driver"].as_string());
        if (!seated.count(id))
            ::fake::add_row(stat_for(id), -1, -1, false, p["default_look"]["stat_id"].as_int(-1));
    }
    ::fake::publish();
    ::fake::career_state.player_driver = stat_for("lewis_hamilton") << 16;
    ::fake::career_state.player_team = human_team << 16;
    g.rounds = rounds;
    size_t from = ::fake::log_lines.size();
    // the first Team HQ visit comes before the core can say the career's mode (the market reads the real grid then);
    // the second one sees My Team: the market was already a real season's and must still become an observer
    ::fake::career_state.loaded = 0;
    c.load();
    c.enter_hub();
    g.frames(2.5);
    ::fake::career_state.loaded = 1;
    c.leave_hub();
    c.enter_hub();
    g.frames(2.5);
    check(g_loaded && g_state.real && g_state.year == year, "the market takes the real season 2015");
    check(g_state.observer, "a Progressive My Team career is an observer's");
    check(::fake::Game::logged("My Team: only the game changes race seats here", from) == 1, "and the log says so");
    // final review: an observer market never makes a deal official, so the player's seat on a real grid (no own
    // team is built on a real season) must not say TO RENEW all season
    {
        std::lock_guard lock(g_lock);
        int contract = g_state.drivers[g_state.player].contract;
        bool was_final = g_state.finalised;
        g_state.finalised = false;
        g_state.drivers[g_state.player].contract = g_state.year;
        update_overlay(settings());
        int seats = 0, tagged = 0;
        for (const UiTeam &t : g_ov.grid)
            for (const UiSeat &x : t.seat)
                if (x.player) {
                    ++seats;
                    tagged += x.renew;
                }
        check(seats == 1 && tagged == 0, "a Progressive My Team player's seat is never TO RENEW: seats " + std::to_string(seats) +
                                             ", tagged " + std::to_string(tagged));
        g_state.drivers[g_state.player].contract = contract;
        g_state.finalised = was_final;
        update_overlay(settings());
    }
    // the game swaps two other drivers' seats mid-season: the observer reads a move, but a real season's grid is
    // Progressive's, so the log must not claim "0 move(s) told as official" (observe_grid never tells on a real season)
    std::vector<std::string> others; // two drivers of the market who aren't the player
    auto game_swaps_two_others = [&] {
        for (const ss::Team &t : g_state.teams) // one from each of two teams
            for (const std::string &who : t.seats)
                if (!who.empty() && who != g_state.player && who != g_state.own_mate && others.size() < 2 &&
                    (others.empty() || g_state.driver(others[0])->team != t.id)) {
                    others.push_back(who);
                    break;
                }
        size_t a = SIZE_MAX, b = SIZE_MAX;
        for (size_t off = 0; others.size() == 2 && off + 0x88 <= ::fake::rows.size(); off += 0x88) {
            uint32_t d = 0;
            std::memcpy(&d, ::fake::rows.data() + off + 0x50, 4);
            a = (d >> 16) == stat_for(others[0]) ? off : a;
            b = (d >> 16) == stat_for(others[1]) ? off : b;
        }
        check(a != SIZE_MAX && b != SIZE_MAX, "(set up: two other drivers' rows are found)");
        if (a != SIZE_MAX && b != SIZE_MAX) {
            // the two drivers (their rows stay theirs) change team: the team and seat words trade places
            for (size_t word : {size_t(0x58), size_t(0x5c)}) {
                uint32_t ta = 0, tb = 0;
                std::memcpy(&ta, ::fake::rows.data() + a + word, 4);
                std::memcpy(&tb, ::fake::rows.data() + b + word, 4);
                std::memcpy(::fake::rows.data() + a + word, &tb, 4);
                std::memcpy(::fake::rows.data() + b + word, &ta, 4);
            }
            uint16_t sa = 0, sb = 0;
            std::memcpy(&sa, ::fake::rows.data() + a + 0x80, 2);
            std::memcpy(&sb, ::fake::rows.data() + b + 0x80, 2);
            std::memcpy(::fake::rows.data() + a + 0x80, &sb, 2);
            std::memcpy(::fake::rows.data() + b + 0x80, &sa, 2);
        }
    };
    size_t move_from = 0;
    for (int r = 1; r <= rounds; ++r) {
        if (r == 10) {
            game_swaps_two_others();
            move_from = ::fake::log_lines.size();
        }
        c.weekend();
    }
    check(::fake::Game::logged("real grid:", move_from) >= 1, "(set up: the game's swap is read)");
    check(::fake::Game::logged("observer: 0 move(s)", move_from) == 0,
          "a real season's move doesn't log 'observer: 0 move(s)' (Progressive sets the grid)");
    check(g.seats_ok + g.seats_refused == 0, "no seat was asked of the game in the season");
    size_t winter_from = ::fake::log_lines.size();
    c.next_season();
    c.enter_hub();
    g.frames(2.5);
    check(::fake::Game::logged("observer: 0 move(s)", winter_from) == 0,
          "a real season's winter doesn't log 'observer: 0 move(s)' (Progressive sets the grid)");
    check(g_state.real && g_state.observer && g_state.year == 2016, "the next real season, still an observer's");
    c.game_save();
    check(save_difference(g).empty(), "and it is saved " + save_difference(g));
    c.unload();
    end();
}

// ---------------------------------------------------------------------------------------------------
// 1.1.3, the fixes of 13 Nov: each case reproduced in the fake game first

int player_starts()
{
    const ss::Driver *me = g_state.driver(g_state.player);
    return me ? me->starts : -1;
}

void visit(Career &c, ::fake::Game &g)
{
    c.leave_hub();
    c.enter_hub();
    g.frames(2.5);
}

// The game's standings, empty for one Team HQ visit after two races (the calendar at round 3): the market was reset
// and the player's starts went to 0, and the table back whole didn't bring them back.
void shorter_standings(::fake::Game &g, const json::Value &baseline)
{
    begin("standings shorter for a moment keep the market; another career's start a new one");
    Career c(g, baseline, "f1_career_2026", "f1_career_2026.driver_career:{short}", "oscar_piastri");
    c.load();
    c.enter_hub();
    g.frames(2.5);
    c.weekend(false);
    c.weekend(false);
    check(g_state.results_read == 2 && player_starts() == 2, "(set up: two races taken, the player has 2 starts)");
    auto whole = ::fake::sessions;
    ::fake::sessions.clear();
    ::fake::publish_standings();
    size_t from = ::fake::log_lines.size();
    visit(c, g);
    check(::fake::Game::logged("a new market starts", from) == 0, "an empty table for a visit doesn't start a new market");
    check(::fake::Game::logged("shorter than the market's 2 round(s) for now; the market is kept", from) == 1,
          "and the log says it kept it: " + ::fake::Game::last_line("the standings"));
    check(player_starts() == 2 && g_state.results_read == 2, "the player still has 2 starts: " + std::to_string(player_starts()));
    ::fake::sessions = whole;
    ::fake::publish_standings();
    visit(c, g);
    check(player_starts() == 2 && g_state.results_read == 2, "the table whole again: nothing is taken twice");
    // 15 Nov: round 1 now reads with its winner and runner-up the other way round (a penalty after the flag): a
    // correction of that race, not another career (two careers under one id: another_career_same_id)
    uint32_t a = 0, b = 0;
    std::memcpy(&a, ::fake::records[0].data(), 4);
    std::memcpy(&b, ::fake::records[0].data() + 0x10, 4);
    std::memcpy(::fake::records[0].data(), &b, 4);
    std::memcpy(::fake::records[0].data() + 0x10, &a, 4);
    from = ::fake::log_lines.size();
    visit(c, g);
    check(::fake::Game::logged("round 1 in the standings isn't the round 1 the market took", from) == 1 &&
              ::fake::Game::logged("a new market starts", from) == 0 && player_starts() == 2 && g_state.results_read == 2,
          "a corrected race keeps the market and what it counted");
    check(::fake::Game::logged("a correction", from) >= 1, "and the log calls it a correction: " + ::fake::Game::last_line("a correction"));
    c.unload();
    end();
}

// Standings of another championship before the first race, then the game replaces the whole table with the first
// race's: its points are round 1's
void first_race_replaces_the_table(::fake::Game &g, const json::Value &baseline)
{
    begin("another championship's standings replaced by the first race: its points are round 1's");
    Career c(g, baseline, "f1_career_2026", "f1_career_2026.driver_career:{replace}", "oscar_piastri");
    std::vector<uint32_t> order;
    for (const Career::Seat &s : c.seats())
        order.push_back(s.driver);
    ::fake::add_round(order);
    ::fake::publish_standings();
    c.load();
    c.enter_hub();
    g.frames(2.5);
    check(g_state.round == 0 && g_state.results_read == 0 && g_state.foreign_keys.size() == 1,
          "(set up: the other table is left out, and the round doesn't move)");
    ::fake::sessions.clear();
    ::fake::records.clear();
    ::fake::publish_standings();
    size_t from = ::fake::log_lines.size();
    c.weekend(false);
    int points = 0;
    for (const auto &[id, d] : g_state.drivers)
        points += d.points;
    check(points == 101 && g_state.results_read == 1 && g_state.round == 1,
          "the first race's 101 points, as round 1: " + std::to_string(points) + " points, " +
              std::to_string(g_state.results_read) + " round(s) read");
    check(::fake::Game::logged("no longer start with the 1 round(s) of another championship", from) == 1 &&
              g_state.foreign_keys.empty(),
          "and the other table is forgotten");
    c.unload();
    end();
}

// Progressive's rows for a year: its line-ups in their looks, the rest of its pool as free agents. The cars on the grid.
size_t progressive_rows(::fake::Game &g, int year)
{
    ::fake::rows.clear();
    std::map<std::string, uint32_t> stat_of;
    uint32_t next_stat = 300;
    for (const auto &[stat, id] : g_real_stats)
        stat_of[id] = stat;
    auto stat_for = [&](const std::string &id) {
        auto it = stat_of.find(id);
        return it != stat_of.end() ? it->second : (stat_of[id] = next_stat++);
    };
    std::set<std::string> seated;
    uint32_t human_team = 0;
    size_t cars = 0;
    for (const json::Value &t : *g_real["seasons"][std::to_string(year)]["teams"].if_array()) {
        auto slot = g_real_slots.find(static_cast<int>(t["slot"].as_int()));
        if (slot == g_real_slots.end() || !g.team_stats.count(slot->second))
            continue;
        uint32_t team = g.team_stats[slot->second];
        for (const json::Value &d : *t["drivers"].if_array()) {
            std::string id(d["driver"].as_string());
            bool human = id == "lewis_hamilton";
            human_team = human ? team : human_team;
            ::fake::add_row(stat_for(id), team, static_cast<int>(d["position"].as_int()), human, d["look"]["stat_id"].as_int());
            seated.insert(id);
            ++cars;
        }
    }
    for (const json::Value &p : *g_real["pool"].if_array()) {
        std::string id(p["driver"].as_string());
        if (!seated.count(id))
            ::fake::add_row(stat_for(id), -1, -1, false, p["default_look"]["stat_id"].as_int(-1));
    }
    ::fake::publish();
    ::fake::career_state.player_driver = stat_for("lewis_hamilton") << 16;
    ::fake::career_state.player_team = human_team << 16;
    return cars;
}

// A Progressive career of 2015 closed, another loaded while the game still fills its rows: its first Team HQ took the
// year from the first career's rows (left in memory) and started in 2015
void progressive_switch(::fake::Game &g, const json::Value &baseline)
{
    begin("Progressive: a career loaded after another, its rows not ready, waits for its own year");
    if (!load_real_data()) {
        std::printf("  (Progressive Career on the Swofty Seasons isn't installed: skipped)\n");
        end();
        return;
    }
    Career a(g, baseline, "f1_career_2026", "f1_career_sw_progressive.driver_career:{prog-a}", "lewis_hamilton");
    a.group = kRealGroup;
    progressive_rows(g, 2015);
    g.rounds = 19;
    a.load();
    a.enter_hub();
    g.frames(2.5);
    check(g_state.real && g_state.year == 2015, "(set up: the first career is in 2015)");
    a.unload();
    Career b(g, baseline, "f1_career_2026", "f1_career_sw_progressive.driver_career:{prog-b}", "lewis_hamilton");
    b.group = kRealGroup;
    size_t cars = progressive_rows(g, 2017);
    g.rounds = 20;
    ::fake::entity[0x2f8] = 1; // the game is still filling the rows
    size_t from = ::fake::log_lines.size();
    b.load();
    b.enter_hub();
    g.frames(2.5);
    check(::fake::Game::logged("this career's rows weren't read in this visit; the real year waits", from) == 1,
          "the first read fails: the year waits for this career's rows");
    check(::fake::Game::logged("the grid's looks match", from) == 0 && g_state.season_index < 0,
          "the first career's rows tell nothing: " + ::fake::Game::last_line("the grid's looks match"));
    check(g_ov.waiting_year, "the panel says it is reading the real season");
    ::fake::entity[0x2f8] = 0;
    from = ::fake::log_lines.size();
    visit(b, g);
    check(::fake::Game::logged("the grid's looks match 2017 best (" + std::to_string(cars) + " of " + std::to_string(cars), from) == 1 &&
              g_state.real && g_state.year == 2017,
          "the next Team HQ reads 2017 from its own rows: " + std::to_string(g_state.year));
    check(!g_ov.waiting_year, "and the panel opens the market");
    b.unload();
    end();
}

// a career played to the winter's Team HQ (not entered yet)
void to_winter(Career &c, ::fake::Game &g)
{
    c.load();
    c.enter_hub();
    g.frames(2.5);
    for (int r = 1; r <= 24; ++r)
        c.weekend(false);
    c.next_season();
}

void restores_winter_grid(::fake::Game &g, const json::Value &baseline)
{
    begin("2026 Driver Career: the game reloads its previous lineup before the first race of 2027");
    Career c(g, baseline, "f1_career_2026", "f1_career_2026.driver_career:{winter-reload}", "george_russell");
    c.load();
    c.enter_hub();
    g.rounds = 16;
    for (int r = 1; r <= 16; ++r)
        c.weekend(false);
    c.next_season();
    const auto previous_rows = ::fake::rows;
    visit(c, g);
    check(g_state.season_index == 1 && g_state.year == 2027 && g_state.round == 0, "the career is at season 2 round 1");
    check(!g_state.winter_moves.empty() && grid_difference(c).empty(), "the game shows the original set of transfers");
    const auto transferred_rows = ::fake::rows;
    const std::vector<events::Entrant> without_ids(23);
    const size_t from = ::fake::log_lines.size();
    check(!take_grid(without_ids, "session start") && ::fake::Game::logged("23 without a driver id", from) == 1 &&
              ::fake::Game::logged("hold no race seat", from) == 0,
          "23 anonymous participants ask for a later read without reporting missing seats");
    const int first_writes = g.seats_ok;
    c.game_save();
    c.unload();
    std::copy(previous_rows.begin(), previous_rows.end(), ::fake::rows.begin());
    c.load();
    visit(c, g);
    check(g.seats_ok > first_writes && ::fake::rows == transferred_rows && grid_difference(c).empty(),
          "reloading the previous grid restores the confirmed transfers");
    const int restored_writes = g.seats_ok;
    visit(c, g);
    check(g.seats_ok == restored_writes, "the same load does not repeat the writes");
    c.game_save();
    c.unload();
    std::copy(previous_rows.begin(), previous_rows.end(), ::fake::rows.begin());
    check(c.game_moves("max_verstappen", "lando_norris"), "an editor sets a different lineup before the next load");
    const auto edited_rows = ::fake::rows;
    c.load();
    visit(c, g);
    check(g.seats_ok == restored_writes && ::fake::rows == edited_rows && grid_difference(c).empty(),
          "the edited lineup remains in place");
    c.unload();
    end();
}

void standin_stays_out_when_rows_disagree(::fake::Game &g, const json::Value &baseline)
{
    begin("the career acknowledges a stand-in but leaves the original driver in the car");
    Career c(g, baseline, "f1_career_2026", "f1_career_2026.driver_career:{standin-noop}", "george_russell");
    c.load();
    visit(c, g);
    auto reserve = std::find_if(g_state.game_seatable.begin(), g_state.game_seatable.end(), [](const std::string &id) {
        const ss::Driver *d = g_state.driver(id);
        return d && d->team.empty();
    });
    const ss::Team *haas = g_state.team("haas_26");
    check(reserve != g_state.game_seatable.end() && haas, "the career offers a free agent for the seat");
    if (reserve != g_state.game_seatable.end() && haas) {
        g_state.standins.push_back({haas->seats[0], *reserve, haas->id, 0, 1});
        g_state.pending.push_back({haas->id, 0, *reserve, "standin"});
        g.seats_ignored = true;
        const int writes = g.seats_ok;
        visit(c, g);
        // 1.2.2: not at once: the game can be slow to show the seat
        check(g.seats_ok > writes && g_state.standins.size() == 1 && !g_state.standins[0].shown,
              "the stand-in waits for the game to show who has the seat: " + ::fake::Game::last_line("stand-in"));
        c.weekend(false);
        check(g_state.standins.empty() && grid_difference(c).empty(),
              "its race over with the rows still holding the original driver, the stand-in is called off: " +
                  ::fake::Game::last_line("stand-in"));
        g.seats_ignored = false;
    }
    c.unload();
    end();
}

// 1.2.3: the player restores an older backup of his career (launcher 1.11.9): the game is back some GPs, the market's
// save is ahead. The market goes back to its snapshot of that GP instead of starting again, and nothing is told twice.
void restored_backup(::fake::Game &g, const json::Value &baseline)
{
    begin("1.2.3: a restored backup takes the market back to that GP, without a new market");
    Career c(g, baseline, "f1_career_2025", "f1_career_2025.driver_career:{restore}", "lando_norris");
    c.load();
    c.enter_hub();
    g.frames(2.5);
    std::map<int, int> news_at; // the market's next news id after each round
    for (int r = 1; r <= 10; ++r) {
        c.weekend(false);
        news_at[g_state.round] = g_state.next_news_id;
    }
    check(g_state.round == 10, "ten GPs run: " + std::to_string(g_state.round));
    auto back_to = [&](int completed) {
        c.unload();
        while (static_cast<int>(::fake::sessions.size()) > completed) {
            ::fake::sessions.pop_back();
            ::fake::records.pop_back();
        }
        ::fake::publish_standings();
        g.round = completed + 1;
        c.load();
        c.enter_hub();
        g.frames(2.5);
    };
    size_t from = ::fake::log_lines.size();
    back_to(4); // a backup of six GPs before
    check(::fake::Game::logged("the market goes back to its snapshot of round 4", from) == 1,
          "the market goes back to round 4: " + ::fake::Game::last_line("restore:"));
    check(::fake::Game::logged("a new market starts", from) == 0, "and no new market starts");
    check(g_state.round == 4 && g_state.next_news_id == news_at[4],
          "its news end where they did at round 4: " + std::to_string(g_state.next_news_id) + " / " + std::to_string(news_at[4]));
    for (int r = 5; r <= 7; ++r)
        c.weekend(false);
    std::map<std::string, int> titles;
    int twice = 0;
    for (const ss::NewsItem &n : g_state.news)
        if (n.year == g_state.year && (n.kind == "official" || n.kind == "sacking" || n.kind == "standin"))
            twice += ++titles[n.title] > 1;
    check(g_state.round == 7 && twice == 0, "three GPs on, no signing or change is told twice: " + std::to_string(twice));
    from = ::fake::log_lines.size();
    back_to(5); // two GPs back
    check(g_state.round == 5 && ::fake::Game::logged("snapshot of round 5", from) == 1, "a second restore works too: " +
                                                                                          std::to_string(g_state.round));
    for (int r = 6; r <= 14; ++r)
        c.weekend(false);
    from = ::fake::log_lines.size();
    back_to(1); // further back than the eight kept
    check(::fake::Game::logged("a new market starts", from) == 1, "a GP no snapshot covers any more: a new market, as before");
    c.unload();
    end();
}

// 1.2.3 (launcher 1.11.9): My Team when no row says who the human is: the 2026 telemetry marks the player's own cars,
// and they tell his team and his team-mate
void my_team_from_telemetry(::fake::Game &g, const json::Value &baseline)
{
    begin("1.2.3: My Team: the telemetry's own-team marks tell the player's team without a human row");
    Career c(g, baseline, "f1_career_2025", "f1_career_2025.my_team:{mt-feed}", "", SWOFTY_CAREER_MY_TEAM);
    c.load();
    c.enter_hub();
    g.frames(2.5);
    c.session_start();
    uint32_t mate_stat = g.driver_stats["victor_martins"];
    g.write_feed([&](SwoftyTelemetryFeed &f) {
        for (SwoftyParticipant &p : f.participants)
            if (p.driver_id == 9000 || p.driver_id == mate_stat)
                p.my_team = 1;
    });
    {
        std::lock_guard lock(g_lock);
        note_my_team_cars();
    }
    check(::fake::Game::last_line("the telemetry marks the player's own cars").find("9000") != std::string::npos,
          "the marks are read: " + ::fake::Game::last_line("My Team: the telemetry"));
    // the rows lose the human's mark (a read the game hasn't finished)
    for (size_t off = 0; off + 0x88 <= ::fake::rows.size(); off += 0x88) {
        uint32_t ordinal = 0;
        std::memcpy(&ordinal, ::fake::rows.data() + off + 0x48, 4);
        ordinal &= ~0x10000000u;
        std::memcpy(::fake::rows.data() + off + 0x48, &ordinal, 4);
    }
    {
        std::lock_guard lock(g_lock);
        g_state.own_mate.clear();
    }
    c.session_end();
    c.enter_hub();
    g.frames(2.5);
    check(g_state.own_mate == "victor_martins", "his team-mate is still Martins: " + g_state.own_mate);
    c.unload();
    end();
}

// 1.2.3 (players' reports): My Team racing as a driver of the game (Jak Crawford, signed at the start): he is the
// player's, never a free agent, an F2 driver or another team's academy driver
void my_team_stock_driver(::fake::Game &g, const json::Value &baseline)
{
    begin("1.2.3: My Team racing as Jak Crawford: never listed as a free agent or an F2 or academy driver");
    Career c(g, baseline, "f1_career_2025", "f1_career_2025.my_team:{crawford}", "", SWOFTY_CAREER_MY_TEAM);
    // the human's row takes Crawford's driver id; the created driver's id goes to Crawford's old free-agent row
    size_t human = SIZE_MAX, his = SIZE_MAX;
    uint32_t crawford = g.driver_stats["jak_crawford"];
    for (size_t off = 0; off + 0x88 <= ::fake::rows.size(); off += 0x88) {
        uint32_t ordinal = 0, d = 0;
        std::memcpy(&ordinal, ::fake::rows.data() + off + 0x48, 4);
        std::memcpy(&d, ::fake::rows.data() + off + 0x50, 4);
        if (ordinal & 0x10000000u)
            human = off;
        else if ((d >> 16) == crawford)
            his = off;
    }
    check(human != SIZE_MAX && his != SIZE_MAX, "the fake career has the human's row and Crawford's");
    if (human != SIZE_MAX && his != SIZE_MAX) {
        uint32_t a = 0, b = 0;
        std::memcpy(&a, ::fake::rows.data() + human + 0x50, 4);
        std::memcpy(&b, ::fake::rows.data() + his + 0x50, 4);
        std::memcpy(::fake::rows.data() + human + 0x50, &b, 4);
        std::memcpy(::fake::rows.data() + his + 0x50, &a, 4);
        ::fake::publish();
        ::fake::career_state.player_driver = crawford << 16;
    }
    if (ss::Driver *d = g_state.driver("jak_crawford"))
        d->academy = "williams"; // what a save of 1.2.1 could hold
    c.load();
    c.enter_hub();
    g.frames(2.5);
    for (int r = 1; r <= 2; ++r)
        c.weekend(false);
    {
        std::lock_guard lock(g_lock);
        update_overlay(settings());
    }
    adopt_overlay();
    auto listed = [](const std::vector<UiDriver> &list) {
        return std::any_of(list.begin(), list.end(), [](const UiDriver &u) { return u.id == "jak_crawford"; });
    };
    check(g_state.player == "jak_crawford", "the market takes him as the player: " + g_state.player);
    check(!listed(g_ov.free_agents), "he isn't a free agent");
    check(!listed(g_ov.f2), "nor in the F2 table");
    const ss::Driver *d = g_state.driver("jak_crawford");
    bool role = false;
    for (const UiDriver &u : g_ov.drivers)
        if (u.id == "jak_crawford")
            role = !u.role.empty();
    check(d && d->academy.empty() && !role, "nor another team's academy driver");
    c.unload();
    end();
}

// 1.2.3 (players' reports): the Team HQ tab on the loading screen to the next session: its rows do nothing there
void hq_tab_outside_hq(::fake::Game &g, const json::Value &baseline)
{
    begin("1.2.3: the Team HQ tab's rows do nothing outside Team HQ");
    Career c(g, baseline, "f1_career_2025", "f1_career_2025.driver_career:{loading}", "lando_norris");
    c.load();
    c.enter_hub();
    g.frames(2.5);
    c.leave_hub(); // the loading screen to the next session
    size_t from = ::fake::log_lines.size();
    g_open_request = false;
    g.pick("open_market", "open");
    g.pick("press_answer", "1");
    g.frames(0.2);
    check(!g_open_request && ::fake::Game::logged("outside Team HQ", from) == 2,
          "opening the market and answering the press are ignored: " + ::fake::Game::last_line("outside Team HQ"));
    g.pick("open_market", "-");
    g.pick("press_answer", "-");
    c.enter_hub();
    g.frames(2.5);
    g.pick("open_market", "open");
    check(g_open_request.load(), "back at Team HQ the tab opens the market again");
    g_open_request = false;
    g.pick("open_market", "-");
    c.unload();
    end();
}

// 1.2.3: Roster Recovery: R pressed twice on Seat Audit at Team HQ rebuilds the market from the loaded grid, with a copy
// kept first; pressed once, nothing happens
void roster_recovery(::fake::Game &g, const json::Value &baseline)
{
    begin("1.2.3: Roster Recovery rebuilds the market from the loaded grid only when pressed twice");
    Career c(g, baseline, "f1_career_2025", "f1_career_2025.driver_career:{rebuild}", "lando_norris");
    c.load();
    c.enter_hub();
    g.frames(2.5);
    for (int r = 1; r <= 3; ++r)
        c.weekend(false);
    size_t from = ::fake::log_lines.size();
    int starts_before = 0;
    for (const auto &[id, d] : g_state.drivers)
        starts_before += d.starts;
    request_rebuild(); // R on Seat Audit
    g.frames(0.5);
    check(::fake::Game::logged("roster recovery:", from) == 0 && g_rebuild_armed, "one press only arms it");
    // the editor moves two drivers while the player looks at Team HQ
    c.game_moves("lewis_hamilton", "alex_albon");
    request_rebuild();
    g.frames(0.5);
    check(::fake::Game::logged("roster recovery: the market takes the grid loaded now (read)", from) == 1,
          "the second press rebuilds it: " + ::fake::Game::last_line("roster recovery:"));
    check(grid_difference(c).empty(), "the market's grid is the loaded one: " + grid_difference(c));
    int starts_after = 0;
    for (const auto &[id, d] : g_state.drivers)
        starts_after += d.starts;
    check(starts_after == starts_before && g_state.round == 3, "and the season so far stays: " + std::to_string(starts_after));
    bool copy = false;
    for (const auto &[path, text] : g.files)
        copy = copy || path.find("careers/backup/") == 0;
    check(copy, "a copy of the market before it is kept");
    c.unload();
    end();
}

// 1.2.3: Seat Audit: each seat of the market against the game's rows, and when they were last read
void seat_audit(::fake::Game &g, const json::Value &baseline)
{
    begin("1.2.3: Seat Audit shows each seat in the market and in the game");
    Career c(g, baseline, "f1_career_2025", "f1_career_2025.driver_career:{audit}", "lando_norris");
    size_t from = ::fake::log_lines.size();
    c.load();
    c.enter_hub();
    g.frames(2.5);
    visit(c, g);
    check(::fake::Game::logged("diagnostics: launcher core", from) == 1 &&
              ::fake::Game::last_line("diagnostics: launcher core").find("0 seat(s) unlike the game, 0 not read") != std::string::npos,
          "one diagnostics line for the career: " + ::fake::Game::last_line("diagnostics: launcher core"));
    {
        std::lock_guard lock(g_lock);
        update_overlay(settings());
    }
    adopt_overlay();
    const UiAudit &a = g_ov.audit;
    int you = 0, seats = 0;
    for (const UiAuditTeam &t : a.teams)
        for (const UiAuditSeat &s : t.seat) {
            ++seats;
            you += s.state == 5;
        }
    check(a.read && !a.at.empty(), "this visit's read, with its time: " + a.at);
    check(you == 1 && a.same == seats - 1 && a.differ == 0 && a.unread == 0,
          "every seat the same in the game, yours apart: " + std::to_string(a.same) + " of " + std::to_string(seats));
    check(a.free_seatable > 0 && !a.free_best.empty(), "and the free drivers the game lets race: " + std::to_string(a.free_seatable));
    c.unload();
    end();
}

// 1.2.2: Your Future's followed teams: up to three, kept in the save, each with its interest's move since the last GP
void followed_teams(::fake::Game &g, const json::Value &baseline)
{
    begin("1.2.2: followed teams: three at most, saved, with the interest's move since the last GP");
    Career c(g, baseline, "f1_career_2025", "f1_career_2025.driver_career:{follow}", "lando_norris");
    c.load();
    c.enter_hub();
    g.frames(2.5);
    auto ask = [&](const std::string &team) {
        request_follow(team);
        g.frames(0.1);
    };
    for (const char *t : {"ferrari", "haas", "williams", "alpine"})
        ask(t);
    check(g_state.followed.size() == 3 && g_state.followed[2] == "williams",
          "three teams followed, the fourth refused: " + std::to_string(g_state.followed.size()));
    check(::fake::Game::last_line("followed teams:").find("three are followed already") != std::string::npos,
          "the log says why: " + ::fake::Game::last_line("followed teams:"));
    ask("haas");
    check(g_state.followed.size() == 2 && g_state.followed[1] == "williams", "asking again stops following Haas");
    c.weekend(false);
    c.weekend(false);
    {
        std::lock_guard lock(g_lock);
        update_overlay(settings());
    }
    adopt_overlay();
    const auto &f = g_ov.future.followed;
    check(f.size() == 2 && f[0].id == "ferrari" && f[0].has_delta, "after two GPs the panel shows each team's move since the last one");
    check(f.size() == 2 && !f[0].seat[0].name.empty() && f[0].seat[0].contract > 0, "and each seat with its contract");
    c.game_save();
    check(save_difference(g).empty(), "the followed teams are saved " + save_difference(g));
    ss::State copy;
    ss::from_json(copy, ss::to_json(g_state));
    check(copy.followed == g_state.followed && copy.interest_prev == g_state.interest_prev && copy.interest_round == g_state.interest_round,
          "and read back as they were");
    c.unload();
    end();
}

// 1.2.2 (players' reports, F2 Revamp: Beganovic / dm_212): the game takes a stand-in's seat but shows it late. The
// stand-in stays, is confirmed when the seat shows him, races, and the regular driver comes back after his round.
void standin_shown_late(::fake::Game &g, const json::Value &baseline)
{
    begin("1.2.2: a stand-in the game shows late waits, is confirmed and hands the seat back after his race");
    Career c(g, baseline, "f1_career_2026", "f1_career_2026.driver_career:{standin-late}", "george_russell");
    c.load();
    visit(c, g);
    std::string in = g_state.seatable("dino_beganovic") && g_state.driver("dino_beganovic") &&
                             g_state.driver("dino_beganovic")->team.empty()
                         ? "dino_beganovic"
                         : std::string();
    if (in.empty()) {
        auto reserve = std::find_if(g_state.game_seatable.begin(), g_state.game_seatable.end(), [](const std::string &id) {
            const ss::Driver *d = g_state.driver(id);
            return d && d->team.empty();
        });
        if (reserve != g_state.game_seatable.end())
            in = *reserve;
    }
    const ss::Team *haas = g_state.team("haas_26");
    check(!in.empty() && haas, "a free driver for Haas: " + in);
    if (!in.empty() && haas) {
        const std::string out = haas->seats[0];
        g_state.standins.push_back({out, in, haas->id, 0, g_state.round + 1});
        g_state.pending.push_back({haas->id, 0, in, "standin"});
        g.seats_ignored = true; // the game says ok and shows nothing yet
        visit(c, g);
        g.seats_ignored = false;
        check(g_state.standins.size() == 1 && !g_state.standins[0].shown, "the stand-in waits after the write");
        check(c.game_moves(in, out), "the game seats him before the race");
        c.session_start();
        check(g_state.standins.size() == 1 && g_state.standins[0].shown,
              "the session's grid confirms him: " + ::fake::Game::last_line("stand-in"));
        c.session_end();
        c.session_start();
        c.lights_out();
        c.session_end();
        c.finish_race();
        c.enter_hub();
        g.frames(2.5);
        const ss::Team *now = g_state.team("haas_26");
        check(g_state.standins.empty() && now && now->seats[0] == out, "after his race the seat goes back to " + out);
        check(grid_difference(c).empty(), "and the game's grid is the market's again: " + grid_difference(c));
        check(::fake::Game::last_line("stand-in").find("called off") == std::string::npos, "and he was never called off");
    }
    c.unload();
    end();
}

// New season's seats: written, then confirmed by a read of the rows; never taken from the market's own plan
void seats_confirmed(::fake::Game &g, const json::Value &baseline)
{
    g.pick("intensity", "caos");
    {
        begin("new season: a seat the game says ok to but doesn't apply is taken back");
        Career c(g, baseline, "f1_career_2025", "f1_career_2025.driver_career:{ignored}", "charles_leclerc");
        c.rng.seed(21);
        to_winter(c, g);
        g.seats_ignored = true;
        size_t from = ::fake::log_lines.size();
        c.enter_hub();
        g.frames(2.5);
        // 15 Nov: the game can be slow to show a seat: the first read waits, the next Team HQ takes them back
        std::string line = ::fake::Game::last_line("seat(s) written;");
        check(::fake::Game::logged("seat(s) written;", from) == 1 && line.find(", 0 taken back") != std::string::npos &&
                  line.find(", 0 waiting for the game to show them") == std::string::npos,
              "the writes the game didn't show yet wait one Team HQ: " + line);
        check(g_ov.open_seats > 0, "and the panel says the grid is pending confirmation, not confirmed");
        from = ::fake::log_lines.size();
        visit(c, g);
        line = ::fake::Game::last_line("seat(s) written;");
        check(line.find(", 0 taken back") == std::string::npos && line.find("(0 the game took but never showed)") == std::string::npos,
              "at the next Team HQ they are taken back: " + line);
        check(::fake::Game::logged("his deal goes back to", from) >= 1, "and each driver's old deal comes back: " +
                                                                            ::fake::Game::last_line("his deal goes back"));
        check(grid_difference(c).empty(), "the market's grid is the game's " + grid_difference(c));
        check(g_state.seat_checks.empty(), "no seat is left open");
        g.seats_ignored = false;
        c.unload();
        end();
    }
    {
        begin("new season: the rows can't be read after the writes: the seats wait, the next Team HQ settles them");
        Career c(g, baseline, "f1_career_2025", "f1_career_2025.driver_career:{reread}", "charles_leclerc");
        c.rng.seed(22);
        to_winter(c, g);
        g.busy_after_writes = 1;
        size_t from = ::fake::log_lines.size();
        c.enter_hub();
        g.frames(2.5);
        std::string line = ::fake::Game::last_line("seat(s) written;");
        check(line.find(", 0 waiting for the next read") == std::string::npos && line.find(", 0 taken back") != std::string::npos,
              "nothing is taken as done or taken back without a read: " + line);
        check(!g_state.seat_checks.empty(), "the seats stay open");
        ::fake::entity[0x2f8] = 0;
        g.busy_after_writes = 0;
        from = ::fake::log_lines.size();
        visit(c, g);
        check(::fake::Game::logged("new season (checked again)", from) == 1, "the next Team HQ checks them again: " +
                                                                               ::fake::Game::last_line("checked again"));
        check(g_state.seat_checks.empty() && grid_difference(c).empty(), "settled, and the market's grid is the game's " +
                                                                             grid_difference(c));
        c.unload();
        end();
    }
    {
        begin("new season: the rows can't be read at the winter's Team HQ: nothing written, the next one writes");
        Career c(g, baseline, "f1_career_2025", "f1_career_2025.driver_career:{skipped}", "charles_leclerc");
        c.rng.seed(23);
        to_winter(c, g);
        ::fake::entity[0x2f8] = 1;
        int ok_before = g.seats_ok;
        size_t from = ::fake::log_lines.size();
        c.enter_hub();
        g.frames(2.5);
        check(::fake::Game::logged("no seat is written yet", from) == 1 && g.seats_ok == ok_before, "no seat is written without a read");
        check(!g_state.seat_checks.empty(), "the planned seats wait, announced");
        ::fake::entity[0x2f8] = 0;
        visit(c, g);
        check(g.seats_ok > ok_before && g_state.seat_checks.empty() && grid_difference(c).empty(),
              "the next Team HQ writes and confirms them " + grid_difference(c));
        c.unload();
        end();
    }
    {
        begin("new season: some seats refused, the rest confirmed");
        Career c(g, baseline, "f1_career_2025", "f1_career_2025.driver_career:{partial}", "charles_leclerc");
        c.rng.seed(24);
        to_winter(c, g);
        for (const auto &[id, d] : g_state.drivers)
            if (d.stat > 0 && d.stat % 3 == 0)
                g.refuse.insert(static_cast<uint32_t>(d.stat));
        size_t from = ::fake::log_lines.size();
        c.enter_hub();
        g.frames(2.5);
        std::string line = ::fake::Game::last_line("seat(s) written;");
        check(::fake::Game::logged("seat(s) written;", from) == 1 && line.find("; 0 confirmed") == std::string::npos,
              "the seats the game took are confirmed: " + line);
        check(grid_difference(c).empty() && g_state.seat_checks.empty(), "and the market's grid is the game's " + grid_difference(c));
        g.refuse.clear();
        c.unload();
        end();
    }
    g.pick("intensity", "realista");
}

// A collision at 300 s, a flashback to 25 s and nothing else in the race: the collision stayed (Verstappen's
// incident). And the give-back the flashback undid takes nothing from the overtake before it.
void flashback_without_events(::fake::Game &g, const json::Value &baseline)
{
    begin("on track: a flashback with nothing after it undoes what came after its moment");
    Career c(g, baseline, "f1_career_2025", "f1_career_2025.driver_career:{flash}", "lando_norris");
    c.load();
    c.enter_hub();
    g.frames(2.5);
    uint32_t ver = c.car_of("max_verstappen"), alo = c.car_of("fernando_alonso"), ham = c.car_of("lewis_hamilton"),
             rus = c.car_of("george_russell");
    size_t from = ::fake::log_lines.size();
    c.session_start();
    c.lights_out();
    c.overtake(ham, rus, 22);
    c.overtake(rus, ham, 30); // given back
    c.collision(ver, alo, 300);
    c.clock(25); // the flashback, and the race runs on without another event
    g.frames(1.5);
    c.session_end();
    c.finish_race();
    c.enter_hub();
    g.frames(2.5);
    check(::fake::Game::logged("the session clock went back from 300 s to 25 s (a flashback): 2 event(s)", from) == 1,
          "the clock going back is seen without another event: " + ::fake::Game::last_line("the session clock went back"));
    const ss::Driver *v = g_state.driver("max_verstappen"), *a = g_state.driver("fernando_alonso"), *h = g_state.driver("lewis_hamilton");
    check(v && a && v->s_incidents == 0 && a->s_incidents == 0, "no incident for Verstappen or Alonso");
    check(h && h->s_overtakes == 1, "Hamilton's overtake stands: its give-back never happened");
    c.unload();
    end();
}

// A breakdown classified at the back (P20 in the standings) took the form from 0.00 to -0.25
void breakdown_keeps_form(::fake::Game &g, const json::Value &baseline)
{
    begin("a breakdown classified at the back leaves the driver's form as it was");
    Career c(g, baseline, "f1_career_2025", "f1_career_2025.driver_career:{failure}", "lando_norris");
    c.load();
    c.enter_hub();
    g.frames(2.5);
    const std::string who = "esteban_ocon";
    uint32_t car = c.car_of(who);
    ss::Driver *d = g_state.driver(who);
    float before = d ? d->form : 99;
    uint32_t stat = d ? static_cast<uint32_t>(d->stat) : 0;
    c.session_start();
    c.lights_out();
    c.retirement(car, 8, 100);
    c.session_end();
    std::vector<uint32_t> order;
    for (const Career::Seat &s : c.seats())
        if (s.driver != stat)
            order.push_back(s.driver);
    order.push_back(stat); // classified last
    ::fake::add_round(order);
    ::fake::publish_standings();
    ++g.round;
    c.enter_hub();
    g.frames(2.5);
    d = g_state.driver(who);
    check(d && d->failed_round == 1 && d->starts == 1 && d->race_pos.size() == 1 && d->race_pos[0] == static_cast<int>(order.size()),
          "his start counts, at the back");
    check(d && std::fabs(d->form - before) < 1e-4f,
          "his form stays: " + std::to_string(before) + " -> " + std::to_string(d ? d->form : 0));
    c.unload();
    end();
}

// Two careers in one game run: the overlays' count of shown reports used to carry over, and the second career's
// reports, numbered from 1 again, never showed
void overlays_across_careers(::fake::Game &g, const json::Value &baseline)
{
    begin("two careers in one game run: nothing of the first waits, and the second's report is new to the overlays");
    Career a(g, baseline, "f1_career_2026", "f1_career_2026.driver_career:{ov-a}", "oscar_piastri");
    a.load();
    a.enter_hub();
    g.frames(2.5);
    a.weekend(false);
    a.weekend(false);
    ovl::report_shown = g_ov.report.id; // the render thread showed it
    ovl::generation_seen = g_ov_generation.load();
    int shown = ovl::report_shown;
    a.unload();
    {
        std::lock_guard lock(g_ov_lock);
        check(g_ov.signings.empty() && g_ov.farewells.empty() && g_ov.strips.empty() && g_ov.alerts.empty() && g_ov.report.id == 0,
              "nothing of the first career waits to be shown");
    }
    Career b(g, baseline, "f1_career_2026", "f1_career_2026.driver_career:{ov-b}", "lando_norris");
    b.load();
    b.enter_hub();
    g.frames(2.5);
    b.weekend(false);
    // the render thread's next paint
    if (g_ov_generation.load() != ovl::generation_seen) {
        ovl::generation_seen = g_ov_generation.load();
        reset_paint_state();
    }
    check(shown > 0 && ovl::report_shown == 0 && g_ov.report.id > ovl::report_shown,
          "the second career's report " + std::to_string(g_ov.report.id) + " is new to the overlays");
    b.unload();
    end();
}

// ---------------------------------------------------------------------------------------------------
// 1.1.3, the audit of 15 Nov: each case reproduced in the fake game first

std::vector<uint32_t> race_order(Career &c)
{
    std::vector<uint32_t> order;
    for (const Career::Seat &s : c.seats())
        order.push_back(s.driver);
    std::shuffle(order.begin(), order.end(), c.rng);
    return order;
}

std::string counted_now() { return g_state.counted.count(g_state.season_index) ? g_state.counted[g_state.season_index] : ""; }

// a race run without visiting Team HQ after it: lights out, the session's end, the classification, the next round
void race_no_hub(Career &c, bool typed = false)
{
    c.session_start();
    if (typed)
        c.g.set_session(events::SessionType::race);
    c.lights_out();
    c.session_end();
    c.finish_race();
}

// Two careers under one id: the market of the first is loaded for the second, whose races are all different
void another_career_same_id(::fake::Game &g, const json::Value &baseline)
{
    begin("two careers under one id: every race reads differently, a new market starts and the old one is kept");
    Career c(g, baseline, "f1_career_2026", "f1_career_2026.driver_career:{twins}", "oscar_piastri");
    c.load();
    c.enter_hub();
    g.frames(2.5);
    for (int i = 0; i < 3; ++i)
        c.weekend(false);
    check(g_state.results_read == 3 && player_starts() == 3, "(set up: three races taken)");
    c.unload();
    ::fake::sessions.clear();
    ::fake::records.clear();
    c.rng.seed(999);
    for (int r = 0; r < 3; ++r)
        ::fake::add_round(race_order(c));
    ::fake::publish_standings();
    size_t from = ::fake::log_lines.size();
    c.load();
    c.enter_hub();
    g.frames(2.5);
    check(::fake::Game::logged("another career's, by its results", from) == 1, "the market is another career's: " +
                                                                                    ::fake::Game::last_line("a new market starts"));
    bool kept = false;
    for (const auto &[path, text] : g.files)
        kept = kept || path.rfind("careers/backup/", 0) == 0;
    check(kept && ::fake::Game::logged("the market before the reset is kept in careers/backup/", from) == 1,
          "a copy of the old market is kept before the reset");
    check(g_state.results_read == 3 && player_starts() == 3, "the new market takes this career's own three races: " +
                                                                std::to_string(player_starts()));
    c.unload();
    end();
}

// Practice, qualifying and a sprint never count as the round's race; the race does, once
void sessions_before_the_race(::fake::Game &g, const json::Value &baseline)
{
    begin("a round counts once its race is over: practice, qualifying and a sprint don't");
    Career c(g, baseline, "f1_career_2026", "f1_career_2026.driver_career:{sessions}", "oscar_piastri");
    c.load();
    c.enter_hub();
    g.frames(2.5);
    // qualifying: the standings get round 1's qualifying (as many cars as the race); the calendar stays at round 1
    c.session_start();
    c.session_end();
    ::fake::add_round(race_order(c));
    ::fake::publish_standings();
    size_t from = ::fake::log_lines.size();
    c.enter_hub();
    g.frames(2.5);
    check(g_state.round == 0 && g_state.results_read == 0 && player_starts() == 0,
          "qualifying in the table, the calendar still at round 1: no round run, no start (" + std::to_string(player_starts()) + ")");
    check(::fake::Game::logged("round 1 not over yet", from) == 1, "the log says it waits: " + ::fake::Game::last_line("not over yet"));
    // a sprint ends (its session says so): still not the race
    c.session_start();
    g.set_session(events::SessionType::sprint);
    c.session_end();
    c.enter_hub();
    g.frames(2.5);
    check(g_state.round == 0 && player_starts() == 0, "a sprint over: still no round run");
    // the race: its row replaces qualifying's, a race session ends; the calendar hasn't moved yet
    ::fake::sessions.pop_back();
    ::fake::records.pop_back();
    ::fake::add_round(race_order(c));
    ::fake::publish_standings();
    c.session_start();
    g.set_session(events::SessionType::race);
    c.lights_out();
    c.session_end();
    c.enter_hub();
    g.frames(2.5);
    check(g_state.round == 1 && g_state.results_read == 1 && player_starts() == 1 && counted_now() == "t",
          "the race over (its session said so): round 1 counts, once: " + counted_now());
    ++g.round;
    visit(c, g);
    check(g_state.round == 1 && player_starts() == 1, "back at Team HQ with the calendar moved on: nothing counts twice");
    c.unload();
    end();
}

// A race the market simulated (the standings weren't there yet), whose results come at a later visit
void late_standings(::fake::Game &g, const json::Value &baseline)
{
    begin("a race simulated before its results came: the results add nothing when they come");
    Career c(g, baseline, "f1_career_2026", "f1_career_2026.driver_career:{late}", "oscar_piastri");
    c.load();
    c.enter_hub();
    g.frames(2.5);
    c.session_start();
    c.lights_out();
    c.session_end();
    ++g.round; // the calendar moves on, the standings stay empty
    c.enter_hub();
    g.frames(2.5);
    check(g_state.round == 1 && counted_now() == "s" && player_starts() == 1, "round 1 simulated: one start (" + counted_now() + ")");
    ::fake::add_round(race_order(c));
    ::fake::publish_standings();
    size_t from = ::fake::log_lines.size();
    visit(c, g);
    check(player_starts() == 1 && counted_now() == "k", "the late results add nothing: still one start (" + counted_now() + ")");
    check(::fake::Game::logged("came in the standings later", from) == 1, "and the log says why");
    c.unload();
    end();
}

// Three races before one Team HQ visit: each round once, from the standings, none simulated
void several_rounds_at_once(::fake::Game &g, const json::Value &baseline)
{
    begin("three races before one Team HQ visit: each round counted once, with its results");
    Career c(g, baseline, "f1_career_2026", "f1_career_2026.driver_career:{batch}", "oscar_piastri");
    c.load();
    c.enter_hub();
    g.frames(2.5);
    for (int i = 0; i < 3; ++i)
        race_no_hub(c);
    c.enter_hub();
    g.frames(2.5);
    check(g_state.round == 3 && g_state.results_read == 3 && player_starts() == 3 && counted_now() == "ttt",
          "three rounds, three starts, all from the standings: " + counted_now());
    c.unload();
    end();
}

// The first Team HQ of a new season, with 0, 1 and 2 of its races already run, after a year with one race
void first_visit_of_a_season(::fake::Game &g, const json::Value &baseline)
{
    for (int n = 0; n <= 2; ++n) {
        std::string title = "the new season's first Team HQ with " + std::to_string(n) + " race(s) run: the two years apart";
        begin(title.c_str());
        Career c(g, baseline, "f1_career_2026", "f1_career_2026.driver_career:{turn" + std::to_string(n) + "}", "oscar_piastri");
        c.load();
        c.enter_hub();
        g.frames(2.5);
        c.weekend(false); // the year's one race in the market
        ss::CareerTotals before = ss::career_totals(g_state, *g_state.driver(g_state.player));
        int year = g_state.year;
        check(before.starts == 1, "(set up: one start in the year that closes)");
        c.leave_hub();
        c.next_season();
        for (int i = 0; i < n; ++i)
            race_no_hub(c);
        c.enter_hub();
        g.frames(2.5);
        ss::CareerTotals after = ss::career_totals(g_state, *g_state.driver(g_state.player));
        check(g_state.year == year + 1 && g_state.results_read == n && player_starts() == n,
              "the new year has its " + std::to_string(n) + " race(s): " + std::to_string(player_starts()));
        check(after.starts == 1 + n, "the career's starts: the old year's one and the new year's " + std::to_string(n) + " (" +
                                         std::to_string(after.starts) + ")");
        check(std::any_of(g_state.awards.begin(), g_state.awards.end(), [&](const ss::State::Award &a) { return a.year == year; }),
              "the closed year has its awards");
        c.unload();
        end();
    }
}

// A winter whose grid read is rejected (more than two cars on teams the career doesn't know): nothing is written
void rejected_grid(::fake::Game &g, const json::Value &baseline)
{
    begin("a grid read rejected for unknown teams: no winter seat is written until a valid read");
    Career c(g, baseline, "f1_career_2025", "f1_career_2025.driver_career:{rejected}", "charles_leclerc");
    c.rng.seed(31);
    g.pick("intensity", "caos");
    to_winter(c, g);
    auto rows = ::fake::rows;
    int moved = 0;
    for (size_t off = 0; off + 0x88 <= ::fake::rows.size() && moved < 3; off += 0x88) {
        uint32_t t = 0, ordinal = 0;
        uint16_t pos = 0;
        std::memcpy(&t, ::fake::rows.data() + off + 0x58, 4);
        std::memcpy(&pos, ::fake::rows.data() + off + 0x80, 2);
        std::memcpy(&ordinal, ::fake::rows.data() + off + 0x48, 4);
        if ((t & 0xffff0000u) == 0x3fff0000u || !(pos >> 8) || (ordinal & 0x10000000u))
            continue; // a race seat of an AI driver (the human's team would be taken for his own)
        uint32_t unknown = (900u + static_cast<uint32_t>(moved)) << 16;
        std::memcpy(::fake::rows.data() + off + 0x58, &unknown, 4);
        ++moved;
    }
    int ok_before = g.seats_ok;
    size_t from = ::fake::log_lines.size();
    c.enter_hub();
    g.frames(2.5);
    check(g.seats_ok == ok_before && ::fake::Game::logged("no valid read of the game's grid", from) == 1,
          "no seat is written on a rejected grid: " + ::fake::Game::last_line("new season:"));
    check(!g_state.seat_checks.empty(), "the planned seats wait");
    ::fake::rows = rows;
    visit(c, g);
    check(g.seats_ok > ok_before && grid_difference(c).empty(), "a valid read writes them " + grid_difference(c));
    check(g_state.team("konnersport") && !g_row_team_stat.count("konnersport") &&
              write_blocked({"konnersport", 0, "aiden_jackson", "season"}),
          "a team in the baseline but absent from the current grid cannot receive a seat write");
    g.pick("intensity", "realista");
    c.unload();
    end();
}

// A new career's first save: the write under its real id fails, then works
void provisional_until_read_back(::fake::Game &g, const json::Value &baseline)
{
    begin("a new career's first save: the provisional copy stays until the real one reads back");
    std::string prov = "f1_career_2026.driver_career:new7", real = "f1_career_2026.driver_career:{first-save}";
    Career c(g, baseline, "f1_career_2026", prov, "oscar_piastri");
    c.create();
    c.enter_hub();
    g.frames(2.5);
    c.weekend(false);
    check(g.files.count(storage_path(prov)) == 1, "(set up: saved under the provisional id)");
    c.id = real;
    c.context();
    g.fail_writes.insert(storage_path(real));
    g.fail_data_set = true;
    c.game_save();
    auto listed = [&](const std::string &id) {
        auto it = g.files.find(kProvisionalList);
        return it != g.files.end() && it->second.find(id) != std::string::npos;
    };
    check(g.files.count(storage_path(prov)) == 1 && listed(prov), "both writes failed: the provisional copy and its entry stay");
    g.fail_writes.clear();
    g.fail_data_set = false;
    c.game_save();
    check(g.files.count(storage_path(real)) == 1 && g.files.count(storage_path(prov)) == 0 && !listed(prov),
          "the real copy reads back: the provisional one goes");
    c.unload();
    end();
}

// Two copies of one career with different revisions, and another career's copy under this career's path
void copies_on_load(::fake::Game &g, const json::Value &baseline)
{
    begin("loading takes the newest copy of this career, and never another career's");
    Career c(g, baseline, "f1_career_2026", "f1_career_2026.driver_career:{copies}", "oscar_piastri");
    c.load();
    c.enter_hub();
    g.frames(2.5);
    c.weekend(false);
    g.fail_data_set = true; // the career data stays behind from here
    c.weekend(false);
    c.weekend(false);
    int starts = player_starts();
    c.unload();
    g.fail_data_set = false;
    size_t from = ::fake::log_lines.size();
    c.load();
    check(player_starts() == starts && ::fake::Game::logged("the newer (storage) is taken", from) == 1,
          "the storage's newer copy is taken: " + std::to_string(player_starts()) + " start(s)");
    c.unload();
    Career b(g, baseline, "f1_career_2026", "f1_career_2026.driver_career:{not-copies}", "oscar_piastri");
    g.files[storage_path(b.id)] = g.files[storage_path(c.id)];
    g.career_data.erase(b.id + "|" + kAddon);
    from = ::fake::log_lines.size();
    b.load();
    check(::fake::Game::logged("is career f1_career_2026.driver_career:{copies}'s; it is left alone", from) == 1 &&
              g_state.season_index < 0,
          "a copy that names another career is left alone: a new market");
    b.unload();
    end();
}

// A save written before 15 Nov: no revision, no counted rounds, the first key scheme
void older_save(::fake::Game &g, const json::Value &baseline)
{
    begin("a save from before 15 Nov loads, and its rounds aren't counted again");
    Career c(g, baseline, "f1_career_2026", "f1_career_2026.driver_career:{older}", "oscar_piastri");
    c.load();
    c.enter_hub();
    g.frames(2.5);
    c.weekend(false);
    c.weekend(false);
    int starts = player_starts();
    // the save as an older build wrote it: no revision, no counted rounds, the first fingerprints
    json::Error err;
    json::Value v = json::parse(g.files[storage_path(c.id)], &err);
    std::vector<game_data::Round> rounds;
    std::string why;
    game_data::read_results(rounds, why);
    v.erase("revision");
    v.erase("counted");
    v.erase("key_scheme");
    json::Value keys = json::Value::array();
    for (const game_data::Round &r : rounds)
        keys.push_back(static_cast<int64_t>(round_key(r, 1)));
    v["result_keys"] = std::move(keys);
    c.unload();
    g.files[storage_path(c.id)] = json::dump(v);
    g.career_data.erase(c.id + "|" + kAddon);
    size_t from = ::fake::log_lines.size();
    c.load();
    check(g_state.revision == 0 && counted_now() == "tt", "it loads, its two rounds known as taken: " + counted_now());
    c.enter_hub();
    g.frames(2.5);
    check(player_starts() == starts && ::fake::Game::logged("a new market starts", from) == 0, "nothing counted twice, no reset");
    check(g_state.key_scheme == 2 && ::fake::Game::logged("fingerprints move to the whole classification", from) == 1,
          "its fingerprints move to the new scheme");
    c.unload();
    end();
}

// 1.1.51: a career loaded with Continue (no save slot picked) is named by the career tracker's key ("dc-..."), which
// every career of that driver shares: the market is kept under the save slot's id, found in the core's career index
// 1.1.52 (players' reports, 24 Nov): every session typed as practice, the game's round not moved on yet and no standings
// read: the race still counts its round once its lights went out (it sat a round behind before)
void lights_out_counts_the_round(::fake::Game &g, const json::Value &baseline)
{
    begin("1.1.52: a race the core calls practice counts its round by its lights out");
    Career c(g, baseline, "f1_career_2026", "f1_career_2026.driver_career:{lights}", "oscar_piastri");
    c.load();
    c.enter_hub();
    g.frames(2.5);
    int before = g_state.round;
    int game_round = g.round;
    c.session_start(); // practice, as the core gives it
    c.session_end();
    c.session_start();
    c.lights_out();
    c.session_end();   // the race, still typed practice; the calendar and the standings haven't moved
    c.enter_hub();
    g.frames(2.5);
    check(g.round == game_round && g_state.round == game_round,
          "the race's round is counted: market round " + std::to_string(before) + " -> " + std::to_string(g_state.round) +
              " (the game still at " + std::to_string(game_round) + ")");
    check(::fake::Game::last_line("its lights went out").find("counted as a race") != std::string::npos,
          "the log says why: " + ::fake::Game::last_line("its lights went out"));
    c.unload();
}

// 1.1.52: the season's results from the launcher's own call (career::standings, career ops 8) before the game's layout
std::string g_standings_json;
void standings_from_the_launcher(::fake::Game &g)
{
    begin("1.1.52: the season's results come from the launcher's standings call first");
    auto rounds_of = [](int i, bool run_third) {
        std::string r;
        const std::string sprint = i == 0 ? "" : R"({"session":15,"position":)" + std::to_string(i + 1) + R"(,"status":0},)";
        for (int k = 0; k < 2; ++k) {
            r += std::string(k ? "," : "") + R"({"points":0,"finishes":[{"session":12,"position":)" + std::to_string(13 - i) +
                 R"(,"status":0},)" + sprint + R"({"session":16,"position":)" + std::to_string(i == 11 ? 0 : 11 - i) + R"(,"status":0}]})";
        }
        return r + (run_third ? R"(,{"points":0,"finishes":[]})" : "");
    };
    g_standings_json = R"({"season":0,"rounds":3,"drivers":[)";
    for (int i = 0; i < 12; ++i)
        g_standings_json += std::string(i ? "," : "") + R"({"driver":)" + std::to_string(100 + i) + R"(,"position":)" +
                            std::to_string(i + 1) + R"(,"points":0,"rounds":[)" + rounds_of(i, true) + "]}";
    g_standings_json += R"(,{"driver":112,"position":13,"points":0,"rounds":[{"points":0,"finishes":[{"session":12,"position":1}]},{"points":0,"finishes":[{"session":12,"position":1}]}]})";
    g_standings_json += "]}";
    g.ops_t.standings = [](char *out, size_t cap, size_t *len) {
        *len = g_standings_json.size();
        if (cap < g_standings_json.size())
            return int(SWOFTY_TOO_SMALL);
        std::memcpy(out, g_standings_json.data(), g_standings_json.size());
        return int(SWOFTY_ASSET_OK);
    };
    std::vector<game_data::Round> rounds;
    std::string why;
    bool read = game_data::read_results(rounds, why);
    check(read && rounds.size() == 2, "two rounds run, the third not yet (" + why + ")");
    check(std::string(game_data::g_results_route) == "the launcher's standings", "read through the launcher's call");
    check(!rounds.empty() && rounds[0].size() == 11 && rounds[0][0].stat == 110 && rounds[0][0].position == 1 &&
              rounds[0].back().stat == 100,
          "the Grand Prix takes precedence when the first driver's record omits the sprint");
    // a round whose positions don't add up is refused, as the game's own read refuses it
    std::string good = g_standings_json;
    size_t at = g_standings_json.find(R"("session":16,"position":2)");
    g_standings_json.replace(at, std::strlen(R"("session":16,"position":2)"), R"("session":16,"position":1)");
    read = game_data::read_results(rounds, why);
    check(!read && rounds.empty() && why.find("positions") != std::string::npos, "positions that don't add up: not read");
    g_standings_json = good;
    g.ops_t.standings = nullptr;
    read = game_data::read_results(rounds, why);
    check(!read && rounds.empty() && why.find("doesn't serve the standings") != std::string::npos,
          "1.2.0: without the call, no results (the game's own layout is no longer read): " + why);
    g.ops_t.standings = ::fake::standings_call;
}

void edited_identities(::fake::Game &g, const json::Value &baseline)
{
    begin("team and driver display names follow the effective database without changing the race ids");
    ss::init(g_state, baseline, "f1_career_2026", 7, nullptr);
    ss::GameDriver custom;
    custom.id = "dm_212";
    custom.name = "DM212";
    custom.stat = 212;
    ss::adopt_game_drivers(g_state, {custom});
    SwoftyDb db{};
    db.available = [] { return 1; };
    db.open = [](const char *table, SwoftyDbCursor *row) {
        *row = {};
        row->table = std::strcmp(table, "entrants.drivers") == 0 ? 1 : 2;
        return int(SWOFTY_ASSET_OK);
    };
    db.step = [](SwoftyDbCursor *row) {
        return ++row->index < (row->table == 1 ? 2u : 1u) ? int(SWOFTY_ASSET_OK) : int(SWOFTY_ASSET_LATE);
    };
    db.row_name = [](const SwoftyDbCursor *row) -> const char * {
        return row->table == 2 ? "haas_26" : row->index == 0 ? "dm_212" : "lando_norris";
    };
    db.cell = [](const SwoftyDbCursor *row, const char *field, SwoftyDbValue *out) {
        std::string_view key(field);
        if (row->table == 2)
            out->s = key == "display_name" ? "lng_edited_haas" : key == "display_name_code" ? "CSE" :
                     key == "timing_tower_texture_path" ? "editor_haas_26" :
                     key == "ui_team_colour" ? "-13340417" : nullptr; // 1.2.3: 0xFF3470FF, the Grid Editor's
        else if (row->index == 0)
            out->s = key == "first_name" ? "Dino" : key == "last_name" ? "Beganović" : nullptr;
        else
            out->s = key == "first_name" ? "lng_edited_lando" : key == "last_name" ? "de la Rosa" : nullptr;
        return out->s ? int(SWOFTY_ASSET_OK) : int(SWOFTY_ASSET_INVALID);
    };
    g.lang_t.text = [](const char *key, char *out, size_t cap, size_t *len) {
        std::string_view value = std::string_view(key) == "lng_edited_haas" ? "{o:upper}M{/o}{o:lower}c{/o}{o:upper}L{/o}aren Racing" :
                                 std::string_view(key) == "lng_edited_lando" ? "Álex" : "";
        if (value.empty() || cap < value.size())
            return int(SWOFTY_ASSET_INVALID);
        std::memcpy(out, value.data(), value.size());
        *len = value.size();
        return int(SWOFTY_ASSET_OK);
    };
    g.api.db = &db;
    lang::detail::set_version(2);
    g_identity_language.reset();
    refresh_game_identities();
    check(g_state.driver("dm_212")->name == "Dino Beganović" && g_state.driver("dm_212")->stat == 212,
          "Driver Manager uses the literal name and keeps the dm_212 id");
    check(g_state.driver("lando_norris")->name == "Álex de la Rosa", "an existing driver can mix a text key and a literal name");
    check(g_state.team("haas_26")->name == "McLaren Racing" && g_state.team("haas_26")->code == "CSE",
          "the grid uses the edited name and code for the same team row, the game's markup rendered (1.2.3): " +
              g_state.team("haas_26")->name);
    check(g_state.team("haas_26")->colour == 0x3470FFu, "and the colour the Grid Editor set (1.2.3)");
    check(ss::clean_markup("{O:UPPER}M{/O}{O:LOWER}C{/O}{O:UPPER}L{/O}AREN") == "McLAREN" &&
              ss::clean_markup("Kimi {o:bold}Räikkönen{/o} {x}") == "Kimi Räikkönen {x}" && ss::clean_markup("Ferrari") == "Ferrari",
          "markup in a headline and in other tags is cleaned, a plain brace left alone");
    check(g_badge_refs["haas_26"] == "#overrides.osd.timing_tower.team_badges_hud.editor_haas_26",
          "the grid requests the badge from the effective team row");
    check(game_pool::driver_display_name("lng_missing", "Norris").empty(), "an unresolved key never becomes a display name");
    g.api.db = nullptr;
    g.lang_t.text = nullptr;
    lang::detail::set_version(0);
    end();
}

void continue_keeps_slot(::fake::Game &g, const json::Value &baseline)
{
    begin("1.1.51: a career loaded with Continue keeps its market under its save slot");
    const std::string grp = "f1_career_2026";
    const std::string slot_a = grp + ".driver_career:a1a1a1a1a1a1a1a1";
    const std::string slot_b = grp + ".driver_career:b2b2b2b2b2b2b2b2"; // its name once loaded from the save list
    const std::string slot_c = grp + ".driver_career:c3c3c3c3c3c3c3c3";
    Career c(g, baseline, grp, slot_a, "oscar_piastri");
    const std::string key(::fake::career_state.key);
    const std::string d = std::to_string(::fake::career_state.player_driver >> 16);
    // A loaded from its slot before; B and C only listed; another profile's slot of the same driver, played last
    auto index = [&](int64_t a_played, int64_t b_played, bool with_c) {
        auto slot = [&](const std::string &id, const char *profile, const char *s, int64_t played, bool content) {
            return R"({"career":")" + id + R"(","mode":"driver_career",)" + (content ? R"("content":")" + grp + R"(",)" : "") +
                   R"("status":"present","profile":")" + profile + R"(","slot":")" + s + R"(","driver_raw":)" + d +
                   R"(,"last_played":)" + std::to_string(played) + "}";
        };
        std::string t = R"({"version":1,"careers":[{"career":")" + key + R"(","mode":"driver_career","content":")" + grp +
                        R"(","status":"present","profile":"p"},)" + slot(slot_a, "p", "a1a1a1a1a1a1a1a1", a_played, true) +
                        "," + slot("driver_career:b2b2b2b2b2b2b2b2", "p", "b2b2b2b2b2b2b2b2", b_played, false) + "," +
                        slot("driver_career:d4d4d4d4d4d4d4d4", "other", "d4d4d4d4d4d4d4d4", 99999, false);
        if (with_c)
            t += "," + slot("driver_career:c3c3c3c3c3c3c3c3", "p", "c3c3c3c3c3c3c3c3", 5000, false);
        return t + "]}";
    };
    auto career_in = [&](const std::string &id) {
        auto it = g.files.find(storage_path(id));
        if (it == g.files.end())
            return std::string("(none)");
        json::Error err;
        return std::string(json::parse(it->second, &err)["career"].as_string());
    };

    g.career_index = index(2000, 1000, false);
    c.load(); // from the save list: the slot's id
    c.enter_hub();
    g.frames(2.5);
    c.weekend(false);
    c.weekend(false);
    int starts = player_starts();
    c.unload();
    check(career_in(slot_a) == slot_a, "(set up: saved under the slot's id)");

    c.id = key; // Continue: the tracker key
    size_t from = ::fake::log_lines.size();
    c.load();
    check(g_state.career == slot_a && player_starts() == starts &&
              ::fake::Game::logged("the market is kept under its save slot " + slot_a, from) == 1,
          "Continue loads the slot's market: " + g_state.career + ", " + std::to_string(player_starts()) + " start(s)");
    c.enter_hub();
    g.frames(2.5);
    c.weekend(false);
    c.unload();
    check(g.files.count(storage_path(key)) == 0 && career_in(slot_a) == slot_a && player_starts() == starts + 1,
          "it saves under the slot's id, never the tracker key");

    g.career_index = index(2000, 3000, false); // another career of the same driver was played last
    from = ::fake::log_lines.size();
    c.load();
    check(g_state.career == slot_b, "Continue on the other career: its own slot, named like the data group's: " + g_state.career);
    c.unload();
    check(career_in(slot_a) == slot_a, "the first career's market is left alone");

    g.career_index = index(2000, 1000, false);
    Career n(g, baseline, grp, key, "oscar_piastri"); // a new career named by the tracker key
    from = ::fake::log_lines.size();
    n.create();
    check(g_state.career == key + ":new" && ::fake::Game::logged("a new career named by the career tracker's key", from) == 1,
          "a new career runs under its own provisional id, not the driver's newest slot: " + g_state.career);
    n.enter_hub();
    g.frames(2.5);
    n.weekend(false);
    check(g_state.career == key + ":new" && g.files.count(storage_path(key + ":new")) == 1,
          "until the index lists its slot it stays there: " + g_state.career);
    g.career_index = index(2000, 1000, true); // the game saved it: a slot of this driver that wasn't there
    n.game_save();
    n.game_save();
    check(g_state.career == slot_c && career_in(slot_c) == slot_c && g.files.count(storage_path(key + ":new")) == 0,
          "then the market moves to its slot and the provisional copy goes: " + g_state.career);
    n.unload();
    check(career_in(slot_a) == slot_a, "the first career's market is still its own");

    g.career_index.clear(); // no index: the tracker key, as before
    from = ::fake::log_lines.size();
    c.load();
    check(g_state.career == key && ::fake::Game::logged("career index can't be read", from) == 1,
          "without the core's index the market stays under the tracker key");
    c.unload();
    end();
}

// Two provisional markets of the same kind of career, either of which could be the loaded one
void two_provisionals(::fake::Game &g, const json::Value &baseline)
{
    begin("two provisional markets that could both be this career's: neither is taken");
    for (const char *id : {"f1_career_2026.driver_career:new8", "f1_career_2026.driver_career:new9"}) {
        Career p(g, baseline, "f1_career_2026", id, "oscar_piastri");
        p.create();
        p.enter_hub();
        g.frames(2.5);
        p.unload();
    }
    Career c(g, baseline, "f1_career_2026", "f1_career_2026.driver_career:{which}", "oscar_piastri");
    size_t from = ::fake::log_lines.size();
    c.load();
    check(::fake::Game::logged("2 provisional markets could be this career's", from) == 1 && g_adopted_from.empty(),
          "neither is adopted: " + ::fake::Game::last_line("provisional markets"));
    c.unload();
    end();
}

// On track: a restart in a new session, two GPs before one Team HQ visit, a clean race, and a feed that comes late
void track_attempts(::fake::Game &g, const json::Value &baseline)
{
    begin("on track: a restart's new session, two GPs before one Team HQ, a clean race, a late feed");
    Career c(g, baseline, "f1_career_2025", "f1_career_2025.driver_career:{attempts}", "lando_norris");
    c.load();
    c.enter_hub();
    g.frames(2.5);
    uint32_t ver = c.car_of("max_verstappen"), lec = c.car_of("charles_leclerc"), ham = c.car_of("lewis_hamilton"),
             rus = c.car_of("george_russell"), alo = c.car_of("fernando_alonso"), gas = c.car_of("pierre_gasly");
    auto passes = [](const char *id) {
        const ss::Driver *d = g_state.driver(id);
        return d ? static_cast<int>(d->s_overtakes) : -1;
    };
    size_t from = ::fake::log_lines.size();
    // GP 1: an overtake, then a restart that opens a new session
    c.session_start();
    c.lights_out();
    c.overtake(ver, lec, 10);
    g.fire("session.end", 1);
    c.session_end();
    c.session_start();
    c.lights_out();
    c.overtake(ham, rus, 20);
    c.session_end();
    c.finish_race();
    // GP 2, with no Team HQ in between: a collision
    c.session_start();
    c.lights_out();
    c.collision(alo, gas, 30);
    c.session_end();
    c.finish_race();
    c.enter_hub();
    g.frames(2.5);
    check(::fake::Game::logged("on track, round 1: 1 overtake(s), 0 collision(s)", from) == 1 &&
              ::fake::Game::logged("on track, round 2: 0 overtake(s), 1 collision(s)", from) == 1,
          "each GP to its own round: " + ::fake::Game::last_line("on track, round"));
    check(passes("max_verstappen") == 0 && passes("lewis_hamilton") == 1, "the restarted attempt counts nothing");
    // a clean race: data, and 0 incidents
    int rounds = g_state.track_rounds;
    c.session_start();
    c.lights_out();
    c.session_end();
    c.finish_race();
    visit(c, g);
    check(g_state.track_rounds == rounds + 1, "a clean race read with the telemetry is a race with data");
    // the feed isn't there at lights out, then it is
    g_feed = nullptr;
    g_feed_retry_seconds = 0;
    g.feed_late = true;
    c.session_start();
    c.lights_out();
    g.feed_late = false;
    c.overtake(ver, lec, 40);
    c.session_end();
    check(::fake::Game::last_line("on track: race over").find("1 kept (1 overtake(s)") != std::string::npos,
          "a feed that comes late is picked up: " + ::fake::Game::last_line("on track: race over"));
    g_feed_retry_seconds = 10;
    c.finish_race();
    c.enter_hub();
    c.unload();
    end();
}

// The banner shows four items at most: the ones left out are neither marked seen nor skipped
void banner_cursor()
{
    begin("breaking news: only the banners shown are marked seen; the rest come next time");
    ss::State st;
    for (int i = 1; i <= 6; ++i) {
        ss::NewsItem n;
        n.id = i;
        n.kind = "official";
        n.official = true;
        n.body = "x";
        st.news.push_back(n);
    }
    auto first = ss::take_breaking(st, 4);
    check(first.size() == 4 && st.news[3].shown && !st.news[4].shown && !st.news[5].shown, "four shown, two not marked seen");
    auto second = ss::take_breaking(st, 4);
    check(second.size() == 2 && second[0].id == 5, "the two left out come next time");
}

// 1.1.4: the overlays' data goes from the flow thread to the render thread in one hand-over: what waits to be shown is
// carried into the next data (oldest first, within each queue's cap), and another career's data drops it
void overlay_hand_over()
{
    begin("1.1.4: the overlays' data is handed over between threads without losing what waits");
    OverlayData saved = std::move(g_ov);
    g_ov = OverlayData{};
    g_ov.alerts.push_back({"Ferrari", "FER", 0xE8002D, 70});
    {
        // built twice before the render thread takes it: both builds' new items wait, the oldest first
        OverlayData a;
        a.alerts.push_back({"Mercedes", "MER", 0x27F4D2, 80});
        auto made = std::make_unique<OverlayData>(std::move(a));
        std::lock_guard lock(g_ov_lock);
        g_ov_next = std::move(made);
    }
    {
        OverlayData b;
        b.alerts.push_back({"McLaren", "MCL", 0xFF8000, 90});
        b.alerts.push_back({"Alpine", "ALP", 0x0093CC, 60});
        auto made = std::make_unique<OverlayData>(std::move(b));
        std::lock_guard lock(g_ov_lock);
        carry_queues(*made, *g_ov_next); // what publish_overlay does when the last one wasn't taken
        g_ov_next = std::move(made);
    }
    check(adopt_overlay(), "the render thread takes the newest data");
    check(g_ov.alerts.size() == 3 && g_ov.alerts[0].code == "MER" && g_ov.alerts[2].code == "ALP",
          "the queue keeps its cap of 3, the oldest dropped first: " + std::to_string(g_ov.alerts.size()));
    check(!adopt_overlay(), "nothing new: nothing taken");
    {
        OverlayData blank;
        blank.fresh = true;
        auto made = std::make_unique<OverlayData>(std::move(blank));
        std::lock_guard lock(g_ov_lock);
        g_ov_next = std::move(made);
    }
    adopt_overlay();
    check(g_ov.alerts.empty() && !g_ov.career, "another career: nothing of the last one waits");
    g_ov = std::move(saved);
}

// A stand-in for the core's overlay: it draws nothing, keeps who has the keyboard and gives the keys the test
// holds. As in the core, a key press reaches the game only while the addon doesn't hold the focus
namespace fake_overlay {
bool held = false;
SwoftyInput keys{};
std::set<std::string> drawn; // the texts of the last frame

const SwoftyOverlay table = {
    [] { return 1; },
    [](SwoftyPaintFn, void *, uint32_t *) { return int(SWOFTY_ASSET_OK); },
    [](uint32_t) { return int(SWOFTY_ASSET_OK); },
    [](const SwoftyPaint *, float *w, float *h) { *w = 1920; *h = 1080; },
    [](SwoftyPaint *, float, float, float, float, uint32_t) {},
    [](SwoftyPaint *, float, float, float, float, float, uint32_t) {},
    [](SwoftyPaint *, float, float, float, float, float, uint32_t) {},
    [](SwoftyPaint *, float, float, float, uint32_t, const char *) {},
    [](const SwoftyPaint *, float size, const char *t, float *w, float *h) {
        if (w) *w = size * 0.5f * static_cast<float>(std::strlen(t));
        if (h) *h = size;
    },
    [](const char *, const char *) { return int(SWOFTY_ASSET_UNAVAILABLE); },
    [](SwoftyPaint *, const char *, float, float, float, float, uint32_t) { return int(SWOFTY_ASSET_UNAVAILABLE); },
    [](SwoftyPaint *, float, float, float, float, float, uint32_t) {},
    [](SwoftyPaint *, float, float, float, float, float, float, uint32_t) {},
    [](SwoftyPaint *, float, float, float, float, float, uint32_t, uint32_t, uint32_t) {},
    [](SwoftyPaint *, float, float, float, uint32_t) {},
    [](SwoftyPaint *, float, float, float, float, uint32_t) {},
    [](SwoftyPaint *, float, float, float, float, float, float, uint32_t) {},
    [](SwoftyPaint *, const float *, uint32_t, float, uint32_t, uint32_t) {},
    [](SwoftyPaint *, const float *, uint32_t, uint32_t) {},
    [](SwoftyPaint *, float, float, const SwoftyTextStyle *, const char *t) { drawn.insert(t); },
    [](const SwoftyPaint *, const SwoftyTextStyle *st, const char *t, float *w, float *h) {
        if (w) *w = st->size * 0.5f * static_cast<float>(std::strlen(t));
        if (h) *h = static_cast<float>(st->size);
    },
    [](SwoftyPaint *, const char *, float, float, float, float, float, float, float, float, uint32_t) { return int(SWOFTY_ASSET_UNAVAILABLE); },
    [](SwoftyPaint *, const char *, float, float, float, float, float, float, float, float, float, uint32_t) { return int(SWOFTY_ASSET_UNAVAILABLE); },
    [](const char *, float *, float *) { return int(SWOFTY_ASSET_UNAVAILABLE); },
    [](SwoftyPaint *, float, float, float, float) {},
    [](SwoftyPaint *) {},
    [](SwoftyPaint *, const float *) {},
    [](SwoftyPaint *) {},
    [](SwoftyPaint *, float) {},
    [](SwoftyPaint *) {},
    [](const SwoftyPaint *, float *x, float *y, float *w, float *h) { *x = *y = 0; *w = 1920; *h = 1080; },
    [](const SwoftyPaint *) { return 1.0f; },
    [](const SwoftyPaint *, SwoftyInput *o) {
        uint32_t size = o->size;
        *o = keys;
        o->size = size;
        return int(SWOFTY_ASSET_OK);
    },
    [](int on) { held = on != 0; return int(SWOFTY_ASSET_OK); }};

// one frame with these keys down (a key that wasn't down on the last frame counts as pressed); tap: they went down and
// came up within it
void frame(std::initializer_list<uint32_t> down, bool tap = false)
{
    SwoftyInput next{};
    next.x = next.y = -1;
    for (uint32_t vk : down) {
        uint8_t bit = static_cast<uint8_t>(1u << (vk & 7));
        next.keys_down[vk >> 3] |= bit;
        if (!(keys.keys_down[vk >> 3] & bit))
            next.keys_pressed[vk >> 3] |= bit;
    }
    if (tap)
        std::memset(next.keys_down, 0, sizeof next.keys_down);
    keys = next;
    drawn.clear();
    paint(reinterpret_cast<ov::Paint *>(1), nullptr);
}
} // namespace fake_overlay

// A player's report, 23 Dec: the panel gave the keyboard back while Esc was still down, and the game took the rest of
// that key press as its own Back
void esc_stays_with_the_panel(::fake::Game &g, const json::Value &baseline)
{
    begin("the Esc that closes the panel never reaches the game");
    using fake_overlay::frame;
    using fake_overlay::held;
    Career c(g, baseline, "f1_career_2025", "f1_career_2025.driver_career:{esc}", "lando_norris");
    c.load();
    c.enter_hub();
    g.frames(2.5);
    {
        std::lock_guard lock(g_lock);
        update_overlay(settings());
    }
    g.api.overlay = &fake_overlay::table;
    const uint32_t key = static_cast<uint32_t>(panel_key_vk());
    auto open_panel = [&] {
        frame({});
        frame({key});
        frame({});
    };
    frame({});
    g_ov.awards_pending = g_ov.cover_pending = 0;
    g_ov.reveal_pending = false;
    ovl::current = ovl::Show::none;

    open_panel();
    check(g_board_open && held, "the panel opens and takes the keyboard");
    frame({VK_ESCAPE});
    check(!g_board_open, "Esc closes it at once");
    check(held, "with Esc still down the keyboard isn't the game's yet");
    frame({VK_ESCAPE});
    check(held, "nor while it stays down");
    frame({});
    check(held, "nor on the frame it comes up");
    frame({});
    check(!held && !g_board_open, "one frame later the game has it back");

    open_panel();
    frame({VK_ESCAPE});
    frame({VK_ESCAPE});
    check(held, "Alt+Tab with Esc down: its release never comes");
    keyboard::closed_at -= std::chrono::seconds(3);
    frame({VK_ESCAPE});
    check(!held, "after a while it is given back anyway");

    open_panel();
    frame({VK_ESCAPE});
    frame({});
    frame({VK_ESCAPE});
    check(held, "Esc twice in a row: the second press is kept too");
    frame({});
    frame({});
    check(!held, "until it comes up");

    open_panel();
    frame({VK_ESCAPE}, true);
    check(!g_board_open && held, "a tap shorter than a frame waits a frame as well");
    frame({});
    frame({});
    check(!held, "and then goes back");

    open_panel();
    frame({key});
    check(!g_board_open && !held, "closed with the panel's key: given back at once, as before");

    open_panel();
    frame({VK_ESCAPE});
    frame({VK_ESCAPE, key});
    check(g_board_open && held, "opened again with Esc still down: the panel has the keyboard");
    frame({});
    frame({});
    frame({});
    check(g_board_open && held, "and keeps it when Esc comes up");
    frame({VK_ESCAPE});
    ++g_ov_generation; // the career goes away with the key down
    frame({VK_ESCAPE});
    check(!held, "another career: nothing of the last one keeps the keyboard");
    frame({});

    // the core never keeps a pad's buttons from the game, so with a pad the footer names the keyboard's key to close
    open_panel();
    ui4::pad_mode = true;
    frame({});
    check(fake_overlay::drawn.contains("LB") && fake_overlay::drawn.contains(panel_key_label()) && !fake_overlay::drawn.contains("B"),
          std::string("with a pad the footer closes the panel with ") + panel_key_label() + ", not with B");
    frame({key});
    frame({});

    // a full-screen moment skipped with Enter: the game would press what's under it
    g_ov.awards_pending = 2025;
    g_ov.awards.clear();
    UiAward award;
    award.year = 2025;
    g_ov.awards.push_back(award);
    g_at_hq = true;
    ovl::current = ovl::Show::none;
    frame({});
    check(ovl::current == ovl::Show::awards && held, "the awards take the keyboard");
    ovl::at -= std::chrono::seconds(1);
    frame({VK_RETURN});
    check(ovl::current != ovl::Show::awards && held, "skipped with Enter: kept while it is down");
    frame({});
    frame({});
    check(!held, "and given back once it is up");

    g.api.overlay = nullptr;
    fake_overlay::keys = {};
    reset_paint_state();
    c.unload();
    end();
}

// 1.1.4: the panel's sections: every page once, in order, Q/E reach them all and come back
void panel_sections()
{
    begin("1.1.4: the F7 panel's five sections hold every page once");
    std::set<int> seen;
    int covered = 0;
    for (int s = 0; s < kSectionCount; ++s) {
        covered += kSections[s].count;
        for (int j = 0; j < kSections[s].count; ++j) {
            int page = kOrder[kSections[s].first + j];
            seen.insert(page);
            check(section_of(page) == s, std::string("page ") + kPages[page].en + " is in its section");
        }
    }
    check(covered == kPageCount && static_cast<int>(seen.size()) == kPageCount, "the sections hold the 18 pages, each once");
    int at = P_PADDOCK, steps = 0;
    std::set<int> visited;
    do {
        visited.insert(at);
        at = kOrder[(order_of(at) + 1) % kPageCount];
        ++steps;
    } while (at != P_PADDOCK && steps < 100);
    check(steps == kPageCount && static_cast<int>(visited.size()) == kPageCount, "E steps through every page and back to the Paddock");
    check(section_of(P_PRESS) == section_of(P_FUTURE), "the press and Your Future share the YOU section");
}

// 1.1.4: the Grid page's seats say what the game shows: written and waiting, or confirmed
void grid_seat_states(::fake::Game &g, const json::Value &baseline)
{
    begin("1.1.4: next season's seats carry their state in the game");
    Career c(g, baseline, "f1_career_2025", "f1_career_2025.driver_career:{seatstate}", "lando_norris");
    c.load();
    c.enter_hub();
    ss::Settings s = settings();
    {
        std::lock_guard lock(g_lock);
        g_state.seat_checks.clear();
        // a seat the market planned for next season, written and not shown yet, and one the game confirmed
        auto grid = ss::projected_grid(g_state, s);
        int made = 0;
        for (const ss::Team &t : g_state.teams) {
            const std::string &who = grid[t.id][0];
            if (who.empty() || made >= 2)
                continue;
            ss::State::SeatCheck sc;
            sc.team = t.id;
            sc.driver = who;
            sc.year = g_state.year;
            sc.state = made == 0 ? 1 : 2;
            g_state.seat_checks.push_back(sc);
            ++made;
        }
        update_overlay(s);
    }
    int waiting = 0, confirmed = 0;
    for (const UiTeam &t : g_ov.grid)
        for (const UiSeat &seat : t.seat) {
            waiting += seat.game == 1;
            confirmed += seat.game == 2;
        }
    check(waiting == 1 && confirmed == 1, "one seat waits for the game, one is confirmed: " + std::to_string(waiting) + "/" +
                                              std::to_string(confirmed));
    {
        std::lock_guard lock(g_lock);
        g_state.seat_checks.clear();
    }
    c.leave_hub();
    c.unload();
}

// 1.2.6: the player's expiring seat is tagged TO RENEW on the projected Grid; never on the final grid or in My Team
void grid_renew(::fake::Game &g, const json::Value &baseline)
{
    begin("1.2.6: the player's expiring seat is tagged TO RENEW on the projected Grid");
    Career c(g, baseline, "f1_career_2025", "f1_career_2025.driver_career:{renew}", "lewis_hamilton");
    c.load();
    c.enter_hub();
    ss::Settings s = settings();
    auto renew_of_player = [] {
        for (const UiTeam &t : g_ov.grid)
            for (const UiSeat &x : t.seat)
                if (x.player)
                    return x.renew ? 1 : 0;
        return -1;
    };
    {
        std::lock_guard lock(g_lock);
        int contract = g_state.drivers[g_state.player].contract;
        bool finalised = g_state.finalised;
        g_state.finalised = false;
        g_state.drivers[g_state.player].contract = g_state.year;
        update_overlay(s);
        check(renew_of_player() == 1, "an expiring player's seat is TO RENEW");
        g_state.drivers[g_state.player].contract = g_state.year + 1;
        update_overlay(s);
        check(renew_of_player() == 0, "renewed: no tag");
        g_state.drivers[g_state.player].contract = g_state.year;
        auto saved_next = g_state.next_grid;
        for (const ss::Team &t : g_state.teams)
            g_state.next_grid[t.id] = t.seats; // the final grid: the game's seats as they are
        g_state.finalised = true;
        update_overlay(s);
        check(renew_of_player() == 0, "the final grid is the game's: no tag");
        g_state.finalised = false;
        g_state.next_grid = saved_next;
        // an official renewal of his own for next season clears the tag
        ss::Deal deal;
        deal.driver = g_state.player;
        deal.team = g_state.drivers[g_state.player].team;
        deal.kind = "renewal";
        deal.year = g_state.year + 1;
        deal.until = g_state.year + 2;
        deal.stage = ss::Stage::official;
        g_state.deals.push_back(deal);
        update_overlay(s);
        check(renew_of_player() == 0, "an official renewal of his own: no tag");
        g_state.deals.pop_back();
        g_state.drivers[g_state.player].contract = contract;
        g_state.finalised = finalised;
        update_overlay(s);
    }
    c.leave_hub();
    c.unload();
    end();
}

// The press hint at Team HQ names the panel's key as set
void press_key(::fake::Game &g, const json::Value &baseline)
{
    begin("the press hint names the panel key as set");
    Career c(g, baseline, "f1_career_2026", "f1_career_2026.driver_career:{presskey}", "oscar_piastri");
    c.load();
    c.enter_hub();
    g.frames(2.5);
    ss::State::Press q;
    q.id = 99;
    q.question = "?";
    q.answers = {"a", "b", "c"};
    g.pick("panel_key", "f9");
    visit(c, g); // Team HQ takes the setting
    g_state.press = q;
    g.pick("menu", "prensa");
    check(g_report.find("with F9.") != std::string::npos || g_report.find("con F9.") != std::string::npos,
          "the hint says F9: " + g_report.substr(g_report.rfind('\n', g_report.size() - 2) + 1));
    g.pick("panel_key", "f7");
    visit(c, g);
    g_state.press.reset();
    c.unload();
    end();
}

void hq_tab_rows(::fake::Game &g, const json::Value &baseline)
{
    begin("1.2.0: the Team HQ tab shows the market and opens the panel");
    Career c(g, baseline, "f1_career_2026", "f1_career_2026.driver_career:{hqtab}", "oscar_piastri");
    c.load();
    c.enter_hub();
    g.frames(2.5);
    {
        std::lock_guard lock(g_lock);
        auto rows = hq_tab::build(g_state, settings());
        bool filled = true;
        for (const auto &r : rows)
            filled = filled && !r.description.empty();
        check(filled, "every row has a description");
        check(!rows[hq_tab::R_VALUE].value.empty() && rows[hq_tab::R_VALUE].value != "-", "the value row shows the player's value: " +
                                                                                             rows[hq_tab::R_VALUE].value);
        check(rows[hq_tab::R_OPEN].value == "F7", "the open row names the panel key: " + rows[hq_tab::R_OPEN].value);
        ss::State::Press q;
        q.id = 77;
        q.question = "Will you stay?";
        q.answers = {"Yes", "Maybe", "No"};
        g_state.press = q;
        rows = hq_tab::build(g_state, settings());
        check(rows[hq_tab::R_PRESS].description.find("Will you stay? 1) Yes 2) Maybe 3) No") == 0,
              "the press row shows the question and its answers: " + rows[hq_tab::R_PRESS].description);
        g_state.press.reset();
        check(hq_tab::cut(std::string(300, 'a'), 196).size() == 196, "the ellipsis fits inside the requested limit");
        // 1.2.6: the row's value is cut by letters, wherever the two-byte ones are
        std::string de, a40(40, 'a'), a37(37, 'a');
        for (int i = 0; i < 60; ++i)
            de += "\xD0\x94";
        check(hq_tab::cut_letters(a40, 40) == a40 && hq_tab::cut_letters(a40 + de, 40) == a37 + "..." && hq_tab::cut_letters(de.substr(0, 80), 40) == de.substr(0, 80) &&
                  hq_tab::cut_letters(de, 40) == de.substr(0, 74) + "...",
              "40 letters stay 40 letters: " + hq_tab::cut_letters(a40 + de, 40));
        check(hq_tab::cut("aaa\xc3\xa9" "bbb", 7) == "aaa...", "a cut never splits a UTF-8 character");
        check(hq_tab::cut("long", 0).empty() && hq_tab::cut("long", 2) == "..", "tiny limits bound the ellipsis too");
    }
    g_open_request = false;
    g.pick("open_market", "open");
    check(g_open_request.load() && g_reset_open_row.load(), "Open the market asks for the panel and resets the row");
    g.frames(0.1);
    check(!g_reset_open_row.load(), "the row went back to rest");
    g_open_request = false;
    c.unload();
    end();
}

// ---------------------------------------------------------------------------------------------------
// 1.2.6: the language option. The shipped file, the community's on top, the game's language for Automatic, the own
// file, the bundled font for the languages the built-in one can't draw, and the tables a career load swaps.

std::string g_es_json;               // data/lang/es.json, next to the baseline the test was given
std::string g_game_lang;             // what the fake core says the game's language is ("": not known)
bool g_fake_v5 = true;               // the fake core's overlay is version 5 or more
bool g_fail_font = false;            // load_font answers an error
std::vector<std::pair<std::string, std::string>> g_fonts_loaded; // load_font calls: id, file

int fake_game_language(char *out, size_t cap, size_t *len)
{
    if (g_game_lang.empty() || g_game_lang.size() >= cap)
        return SWOFTY_ASSET_UNAVAILABLE;
    std::memcpy(out, g_game_lang.data(), g_game_lang.size());
    *len = g_game_lang.size();
    return SWOFTY_ASSET_OK;
}

void languages(::fake::Game &g, const json::Value &baseline)
{
    begin("1.2.6: the language option, the files it loads and the font");
    g_font_v5 = [] { return g_fake_v5; };
    g_font_load = [](std::string_view id, std::string_view file) {
        g_fonts_loaded.emplace_back(std::string(id), std::string(file));
        return g_fail_font ? swofty::overlay::Result::invalid : swofty::overlay::Result::ok;
    };
    g.lang_t.language = fake_game_language;
    lang::detail::set_version(2);
    int n = 0;
    auto load_with = [&](const std::string &choice) {
        g.pick("language", choice);
        Career c(g, baseline, "f1_career_2026", "f1_career_2026.driver_career:{lang-" + std::to_string(++n) + "}", "oscar_piastri");
        c.load();
        c.enter_hub();
        g.frames(0.5);
        c.unload();
    };
    auto you = [] { return std::string(tr(ss::text::lang_of(settings().lang), "You")); };
    check(!g_es_json.empty(), "data/lang/es.json read next to the baseline");
    g.files["data/lang/es.json"] = g_es_json;

    // the default: Automatic; a game whose language isn't known reads English
    g_game_lang.clear();
    load_with("auto");
    check(settings().lang == "en" && you() == "You", "Automatic without the game's language: English (" + settings().lang + ")");

    // Español: today's Spanish, the stories written in Spanish too
    load_with("es");
    check(settings().lang == "es" && you() == "T\xC3\xBA", "Español: the shipped Spanish (" + you() + ")");
    check(g_state.local_lang == "es" && g_state.player_name == "T\xC3\xBA", "the market writes its stories in Spanish (local_lang " +
          g_state.local_lang + ", player " + g_state.player_name + ")");
    check(std::string(tr(ss::text::lang_of("es"), "LATEST NEWS")) == "\xC3\x9ALTIMAS NOTICIAS", "a panel text in Spanish");
    check(::fake::Game::logged("data/lang/es.json: ") > 0, "the log names the file: " + ::fake::Game::last_line("data/lang/es.json"));
    check(g_ui_font.load() == nullptr, "Spanish keeps the built-in font");

    // Automatic: the game's language when Silly Season has a file for it, else English
    g_game_lang = "spa";
    load_with("auto");
    check(settings().lang == "es", "Automatic with the game in Spanish (spa): es (" + settings().lang + ")");
    g_game_lang = "fre";
    load_with("auto");
    check(settings().lang == "en" && you() == "You", "Automatic with the game in French (no file): English (" + settings().lang + ")");
    g_game_lang.clear();

    // the community's file wins over the shipped one, key by key
    g.files["lang/es.json"] = "{\"You\": \"Usted\"}";
    load_with("es");
    check(you() == "Usted", "the community file overrides one key (" + you() + ")");
    check(std::string(tr(ss::text::lang_of("es"), "LATEST NEWS")) == "\xC3\x9ALTIMAS NOTICIAS", "the other keys stay the shipped ones");

    // a broken community file: the shipped table stays, and the log says where the file broke
    const std::string broken = "{\"You\": \"Usted\",\n \"LATEST NEWS\" \"X\"}";
    g.files["lang/es.json"] = broken;
    load_with("es");
    json::Error perr;
    json::parse(broken, &perr);
    std::string line = ::fake::Game::last_line("lang/es.json: broken");
    check(you() == "T\xC3\xBA", "a broken community file: the shipped Spanish stays (" + you() + ")");
    check(!perr.message.empty() && line.find(perr.message) != std::string::npos, "the log has the parser's message: " + line);
    check(perr.line == 2 && line.find("broken JSON at line " + std::to_string(perr.line) + ", column " + std::to_string(perr.column)) != std::string::npos,
          "and says where the file broke: " + line);
    // JSON that isn't an object of texts: its own line, and the shipped table still in use
    g.files["lang/es.json"] = "[1,2]";
    load_with("es");
    line = ::fake::Game::last_line("lang/es.json: broken");
    check(line.find("not a JSON object") != std::string::npos && line.find("broken JSON at line") == std::string::npos,
          "a community file that is JSON but not an object: the log says so: " + line);
    check(settings().lang == "es" && you() == "T\xC3\xBA" &&
              std::string(tr(ss::text::lang_of("es"), "LATEST NEWS")) == "\xC3\x9ALTIMAS NOTICIAS",
          "and the shipped Spanish stays (" + you() + ")");
    g.files.erase("lang/es.json");

    // a language change at a career load swaps the table, and the old one stays alive
    load_with("es");
    const ss::text::Table *before = ss::text::table_for("es");
    const char *old_you = tr(ss::text::lang_of("es"), "You");
    size_t old_size = before ? before->map.size() : 0;
    load_with("es");
    check(ss::text::table_for("es") == before, "the same files again: the same table (none made for nothing)");
    g.files["lang/es.json"] = "{\"You\": \"Vos\"}";
    load_with("es");
    const ss::text::Table *after = ss::text::table_for("es");
    check(after && after != before && you() == "Vos", "a new community file at the next career load: a new table (" + you() + ")");
    check(before && before->map.size() == old_size && std::string(old_you) == "T\xC3\xBA",
          "the old table and the texts it gave are still there (the render thread may be drawing them)");
    g.files.erase("lang/es.json");

    // the own file: only lang/custom.json
    g.files["lang/custom.json"] = "{\"You\": \"Custom\"}";
    g.files["lang/es.json"] = "{\"LATEST NEWS\": \"no\"}";
    load_with("custom");
    check(settings().lang == "custom" && you() == "Custom", "Own file: lang/custom.json (" + you() + ")");
    check(std::string(tr(ss::text::lang_of(settings().lang), "LATEST NEWS")) == "LATEST NEWS",
          "Own file: what it lacks reads English, not the shipped or community Spanish");
    check(g_ui_font.load() == nullptr, "Own file with Latin-1 letters only: the built-in font");
    g.files.erase("lang/custom.json");
    g.files.erase("lang/es.json");

    // a language the built-in font can't draw: the bundled Exo 2, once
    g.files["data/lang/pl.json"] = "{\"You\": \"Ty\"}";
    g_fonts_loaded.clear();
    g_fake_v5 = true;
    load_with("pl");
    check(settings().lang == "pl" && you() == "Ty", "Polski with its file: Polish (" + settings().lang + ")");
    check(g_fonts_loaded.size() == 1 && g_fonts_loaded[0].first == kFontId && g_fonts_loaded[0].second == "data/fonts/Exo2-SemiBold.ttf",
          "Polski loads the bundled font (" + std::to_string(g_fonts_loaded.size()) + " load_font call(s))");
    check(g_ui_font.load() && std::string(g_ui_font.load()) == kFontId && ui::ts(14).font == kFontId,
          "every overlay text style draws in it");
    load_with("pl");
    check(g_fonts_loaded.size() == 1, "the font loads once");
    load_with("es");
    check(g_ui_font.load() == nullptr && ui::ts(14).font.empty(), "back to Spanish: the built-in font");
    // a core whose overlay can't load fonts: those languages read English, never '?'
    g_fake_v5 = false;
    load_with("pl");
    check(settings().lang == "en" && you() == "You" && g_ui_font.load() == nullptr,
          "Polski on an overlay before version 5: English (" + settings().lang + ")");
    check(::fake::Game::logged("falls back to English") > 0, "the log says so: " + ::fake::Game::last_line("falls back to English"));
    check(::fake::Game::last_line("language: pl -> en").find("(0 texts)") != std::string::npos,
          "and the last line counts the table in use, not the discarded one: " + ::fake::Game::last_line("language: pl -> en"));
    // a language whose file isn't there yet: English, and the log says so
    g_fake_v5 = true;
    load_with("de");
    check(settings().lang == "en", "Deutsch without its file: English (" + settings().lang + ")");
    check(::fake::Game::logged("no file for de") > 0, "the log says so: " + ::fake::Game::last_line("no file for de"));
    g.files.erase("data/lang/pl.json");

    // an own file with letters the built-in font lacks asks for the bundled one
    g.files["lang/custom.json"] = "{\"You\": \"\xD0\xA2\xD1\x8B\"}"; // Ты
    g_fake_v5 = true;
    load_with("custom");
    check(settings().lang == "custom" && you() == "\xD0\xA2\xD1\x8B" && g_ui_font.load() && std::string(g_ui_font.load()) == kFontId,
          "Own file with Cyrillic: the bundled font (" + settings().lang + ")");
    g_fake_v5 = false;
    load_with("custom");
    check(settings().lang == "en" && g_ui_font.load() == nullptr, "Own file with Cyrillic on an overlay before version 5: English");
    g_fake_v5 = true;
    g.files.erase("lang/custom.json");

    // a community file for a code the addon doesn't ship, with letters the built-in font lacks (Hungarian o with double
    // acute, Turkish g with breve): the bundled font is asked for whatever the code
    g.files["lang/hu.json"] = "{\"You\": \"\xC5\x91\"}";
    g.files["lang/tr.json"] = "{\"You\": \"\xC4\x9F\"}";
    g.files["lang/ro.json"] = "{\"You\": \"\xC3\xA9\"}"; // Latin-1 only
    g_fake_v5 = true;
    g_font_state = 0;
    g_fonts_loaded.clear();
    load_with("hu");
    check(settings().lang == "hu" && you() == "\xC5\x91" && g_ui_font.load() && std::string(g_ui_font.load()) == kFontId,
          "a community file for an unlisted code with a letter outside Latin-1: the bundled font (" + settings().lang + ")");
    load_with("tr");
    check(settings().lang == "tr" && g_ui_font.load() && std::string(g_ui_font.load()) == kFontId, "Turkish letters: the bundled font too");
    load_with("ro");
    check(settings().lang == "ro" && g_ui_font.load() == nullptr, "an unlisted code with Latin-1 letters only: the built-in font");
    g_fake_v5 = false;
    load_with("hu");
    check(settings().lang == "en" && g_ui_font.load() == nullptr, "that file on an overlay before version 5: English, never '?'");
    g_fake_v5 = true;
    g.files.erase("lang/hu.json");
    g.files.erase("lang/tr.json");
    g.files.erase("lang/ro.json");

    // a font that fails to load: English, and it stays failed for the session
    g_font_state = 0;
    g_fail_font = true;
    g_fonts_loaded.clear();
    g.files["data/lang/ru.json"] = "{\"You\": \"\xD0\xA2\xD1\x8B\"}";
    load_with("ru");
    check(settings().lang == "en" && g_ui_font.load() == nullptr && g_fonts_loaded.size() == 1,
          "Russian when load_font fails: English (" + settings().lang + ", " + std::to_string(g_fonts_loaded.size()) + " try)");
    load_with("ru");
    check(settings().lang == "en" && g_fonts_loaded.size() == 1, "and the font isn't tried again in the session");
    g_fail_font = false;
    g_font_state = 0;
    g.files.erase("data/lang/ru.json");

    // the stories' language follows the active one on every way a market is built: a new career, one loaded from its
    // save, a reset (Polish here is the Spanish file: enough to tell a table from English)
    g.files["data/lang/pl.json"] = g_es_json;
    g.pick("language", "pl");
    {
        const std::string id = "f1_career_2026.driver_career:{lang-stories}";
        auto stories = [&](const char *what) {
            std::lock_guard lock(g_lock);
            g_state.preview_year = -1; // the preview is told once a year: tell it again
            ss::season_preview(g_state, settings());
            const bool news = !g_state.news.empty();
            check(news && g_state.news.back().lang == "pl" && !g_state.news.back().title_es.empty() &&
                      g_state.news.back().title_es != g_state.news.back().title_en,
                  std::string(what) + ": a story is written in pl, with its Polish text (" +
                      (news ? g_state.news.back().lang + ", " + g_state.news.back().title_es : std::string("no story")) + ")");
        };
        {
            Career c(g, baseline, "f1_career_2026", id, "oscar_piastri");
            c.load();
            c.enter_hub();
            g.frames(0.5);
            check(g_state.local_lang == "pl", "a new career: local_lang pl (" + g_state.local_lang + ")");
            stories("a new career");
            {
                std::lock_guard lock(g_lock);
                reset_market("a test", 0);
            }
            check(g_state.local_lang == "pl", "after a reset: local_lang pl (" + g_state.local_lang + ")");
            stories("after a reset");
            c.unload();
        }
        {
            Career c(g, baseline, "f1_career_2026", id, "oscar_piastri");
            c.load();
            c.enter_hub();
            g.frames(0.5);
            check(g_state.local_lang == "pl", "a career loaded from its save: local_lang pl (" + g_state.local_lang + ")");
            stories("a loaded career");
            c.unload();
        }
    }
    g.files.erase("data/lang/pl.json");

    // back to the default for whatever runs next
    load_with("auto");
    g.lang_t.language = nullptr;
    lang::detail::set_version(0);
    end();
}

// 1.2.6: what the GAME draws (the inbox mails, the news and report pop-ups, the Team HQ rows) is drawn in the game's own font. It
// has no Russian: there those texts go out in English, whole, while the panel stays Russian. The few Czech letters it lacks
// are swapped for the plain ones. Every other language goes out as it is.
std::map<std::string, std::string> g_lang_json; // data/lang/<code>.json, next to the baseline

bool cyrillic(const std::string &s) // U+0400..U+04FF: lead bytes D0..D3
{
    return std::any_of(s.begin(), s.end(), [](char c) { return static_cast<unsigned char>(c) >= 0xD0 && static_cast<unsigned char>(c) <= 0xD3; });
}

// everything the game was given to draw: the mails and names, the pop-ups since `from`, the Team HQ rows
std::vector<std::string> game_drawn(const ::fake::Game &g, size_t from)
{
    std::vector<std::string> out;
    for (const auto &[key, text] : g.texts)
        out.push_back(text);
    for (size_t i = from; i < g.popups.size(); ++i) {
        out.push_back(g.popups[i].first);
        out.push_back(g.popups[i].second);
    }
    for (const auto &r : hq_tab::g_written) {
        out.push_back(r.value);
        out.push_back(r.description);
    }
    return out;
}

std::string first_with(const std::vector<std::string> &texts, const std::vector<std::string> &bad)
{
    for (const std::string &t : texts)
        for (const std::string &b : bad)
            if (size_t at = t.find(b); at != std::string::npos)
                return b + " in: " + t.substr(at > 60 ? at - 60 : 0, 120);
    return {};
}

void game_texts(::fake::Game &g, const json::Value &baseline)
{
    begin("1.2.6: what the game's own font draws");
    g_fake_v5 = true;
    g_font_state = 0;
    for (const auto &[code, text] : g_lang_json)
        g.files["data/lang/" + code + ".json"] = text;
    const std::vector<std::string> menus = {"noticias", "bolsa", "prensa", "f2", "tecnicos", "rumores", "fichajes", "parrilla", "contratos",
                                            "mercado", "historial"};
    const std::string rows_key = "lng_silly_season_mail_preview_body";
    int popups = 0;
    // every report of the menu, one pop-up each
    auto reports = [&] {
        for (const std::string &m : menus) {
            size_t before = g.popups.size();
            g.pick("menu", m);
            g.frames(0.5);
            popups += static_cast<int>(g.popups.size() - before);
            g.pick("menu", "-");
        }
    };
    auto same_mails = [&] {
        return g.texts["lng_silly_season_mail_preview_subject"] == g_state.mail_preview.subject && g.texts[rows_key] == g_state.mail_preview.body &&
               g.texts["lng_silly_season_mail_radar_body"] == g_state.mail_radar.body && g.texts["lng_silly_season_mail_grid_body"] == g_state.mail_grid.body;
    };
    g.pick("news", "todas"); // the news pop-ups too
    for (const std::string code : {"en", "es", "pl", "it", "cy", "de", "cs", "ru"}) {
        g.pick("language", code);
        Career c(g, baseline, "f1_career_2026", "f1_career_2026.driver_career:{game-" + code + "}", "oscar_piastri");
        size_t from = g.popups.size();
        c.load();
        c.enter_hub();
        g.frames(2.5);
        for (int r = 1; r <= 24; ++r)
            c.weekend(false);
        g.frames(5);
        reports();
        const std::vector<std::string> drawn = game_drawn(g, from);
        std::lock_guard lock(g_lock);
        check(settings().lang == code && g_state.view_lang == code && !g.texts[rows_key].empty() && g.popups.size() > from + menus.size(),
              code + ": the panel is in it; " + std::to_string(g.popups.size() - from) + " pop-ups");
        if (code == "ru") {
            std::string bad;
            for (const std::string &t : drawn)
                if (bad.empty() && cyrillic(t))
                    bad = t.substr(0, 160);
            check(bad.empty(), "ru: nothing the game draws has Cyrillic: " + bad);
            const std::string you = tr(ss::text::lang_of("ru"), "You");
            check(cyrillic(g_state.news.back().title) && cyrillic(hq_tab::build(g_state, settings())[hq_tab::R_VALUE].description) && g_state.player_name == you &&
                      g_ov.news.size() && cyrillic(g_ov.news[0].title),
                  "ru: the panel's stories stay Russian: " + g_state.news.back().title);
            check(g.texts[rows_key].find(ss::text::mail_sign(ss::text::Lang{})) != std::string::npos &&
                      g.texts["lng_silly_season_mail_grid_body"].find("(You)") != std::string::npos,
                  "ru: the mails are whole in English, \"You\" too: " + g.texts["lng_silly_season_mail_grid_body"].substr(0, 200));
            std::string mixed;
            for (const ss::NewsItem &n : g_state.news)
                if (cyrillic(n.title_en) || cyrillic(n.body_en))
                    mixed = n.kind + ": " + n.body_en;
            check(mixed.empty(), "ru: the stories' English has no Russian name for the player: " + mixed);
        } else if (code == "cs") {
            const std::string bad = first_with(drawn, {"ů", "Ů", "ď", "Ď", "ť", "Ť", "×", "‚"});
            check(bad.empty(), "cs: none of the letters the game's font lacks: " + bad);
            bool keeps = true;
            for (const char *l : {"ě", "ř", "š", "č", "ž", "ý"})
                keeps = keeps && !first_with(drawn, {l}).empty();
            check(keeps, "cs: the letters it has stay");
        } else {
            check(same_mails(), code + ": the mails go out as they are");
            const auto rows = hq_tab::build(g_state, settings());
            check(hq_tab::g_written[hq_tab::R_VALUE].description == rows[hq_tab::R_VALUE].description &&
                      hq_tab::g_written[hq_tab::R_MARKET].description == rows[hq_tab::R_MARKET].description,
                  code + ": and the Team HQ rows: " + rows[hq_tab::R_MARKET].description);
            check(first_with(drawn, {"‚", "×"}).empty() && (code == "en") == (g.texts[rows_key].find(ss::text::mail_sign(ss::text::Lang{})) != std::string::npos),
                  code + ": in its own language");
        }
        c.unload();
    }
    check(popups >= static_cast<int>(8 * menus.size()), "every report was a pop-up (" + std::to_string(popups) + ")");

    g.pick("news", "ninguna");

    // the language changed between two loads of one career, and a table that gains or loses letters
    {
        Career c(g, baseline, "f1_career_2026", "f1_career_2026.driver_career:{game-switch}", "oscar_piastri");
        auto visit_in = [&](const char *code) {
            g.pick("language", code);
            size_t from = g.popups.size();
            c.load();
            c.enter_hub();
            g.frames(2.5);
            c.weekend(false);
            g.frames(3);
            reports();
            const std::vector<std::string> drawn = game_drawn(g, from);
            const bool any = std::any_of(drawn.begin(), drawn.end(), cyrillic);
            c.unload();
            return !any;
        };
        auto spanish = [&] { return g.texts[rows_key].find(ss::text::mail_sign(ss::text::lang_of("es"))) != std::string::npos; };
        auto english = [&] { return g.texts[rows_key].find(ss::text::mail_sign(ss::text::Lang{})) != std::string::npos; };
        check(visit_in("es"), "Spanish first");
        check(visit_in("ru"), "then Russian: the game still draws no Cyrillic");
        check(visit_in("es"), "back to Spanish: the stories written in the Russian weeks read English there, without Cyrillic");
        // a community file on top of the shipped Spanish with one text in Greek
        g.files["lang/es.json"] = "{\"You\": \"\xCE\x95\xCF\x83\xCF\x8D\"}"; // Esy, in Greek
        {
            g.pick("language", "es");
            c.load();
            c.enter_hub();
            g.frames(2.5);
            check(english() && !spanish() && !cyrillic(g_state.player_name) && g_state.player_name != "You",
                  "a table with Greek in it: the mails are in English, the panel keeps the file (" + g_state.player_name + ")");
            c.unload();
        }
        g.files.erase("lang/es.json");
        c.load();
        c.enter_hub();
        g.frames(2.5);
        check(spanish() && !english(), "without that file: Spanish mails again");
        c.unload();
    }

    // a market put back from its snapshot, or started again: that same visit's mails are in the player's language, whole
    auto whole = [&](const char *what) {
        std::lock_guard lock(g_lock);
        std::string bad;
        int told = 0;
        for (const ss::NewsItem &n : g_state.news) {
            if (n.lang != "pl" || n.title_es == n.title_en)
                continue;
            ++told;
            if (n.title != n.title_es || n.body != n.body_es || g.texts[rows_key].find("\n" + n.title_en + "\n") != std::string::npos ||
                g.texts[rows_key].find("• " + n.title_en) != std::string::npos)
                bad = n.title_en;
        }
        check(g_state.view_lang == "pl" && told > 0 && bad.empty(), std::string(what) + ": the visit's mail is whole in Polish (" + g_state.view_lang + ", " +
                                                                       std::to_string(told) + " stories; in English: " + bad + ")");
    };
    g.pick("language", "pl");
    {
        Career c(g, baseline, "f1_career_2025", "f1_career_2025.driver_career:{game-restore}", "lando_norris");
        c.load();
        c.enter_hub();
        g.frames(2.5);
        for (int r = 1; r <= 6; ++r)
            c.weekend(false);
        c.unload();
        while (::fake::sessions.size() > 4) {
            ::fake::sessions.pop_back();
            ::fake::records.pop_back();
        }
        ::fake::publish_standings();
        g.round = 5;
        size_t from = ::fake::log_lines.size();
        c.load();
        c.enter_hub();
        g.frames(0.1);
        check(::fake::Game::logged("the market goes back to its snapshot of round 4", from) == 1, "(set up: a restored backup)");
        whole("after a restored backup");
        c.unload();
    }
    {
        Career c(g, baseline, "f1_career_2026", "f1_career_2026.driver_career:{game-twins}", "oscar_piastri");
        c.load();
        c.enter_hub();
        g.frames(2.5);
        for (int i = 0; i < 3; ++i)
            c.weekend(false);
        c.unload();
        ::fake::sessions.clear();
        ::fake::records.clear();
        c.rng.seed(999);
        for (int r = 0; r < 3; ++r)
            ::fake::add_round(race_order(c));
        ::fake::publish_standings();
        size_t from = ::fake::log_lines.size();
        c.load();
        c.enter_hub();
        g.frames(0.1);
        check(::fake::Game::logged("a new market starts", from) == 1, "(set up: a market started again)");
        whole("after a market started again");
        c.unload();
    }
    for (const auto &[code, text] : g_lang_json)
        g.files.erase("data/lang/" + code + ".json");
    g.pick("language", "auto");
    g_font_state = 0;
    end();
}

} // namespace

int main(int argc, char **argv)
{
    if (argc < 3) {
        std::printf("plugin_test <baseline.json> <swofty.json> [verbose | bench]\n");
        return 2;
    }
    std::string mode = argc > 3 ? argv[3] : "";
    g_verbose = mode == "verbose";
    ::fake::log_quiet = !g_verbose;
    // the core's stand-in, next to this exe: the SDK's typed events and the pause query look for its exports
    wchar_t exe[MAX_PATH] = {};
    GetModuleFileNameW(nullptr, exe, MAX_PATH);
    std::wstring dll(exe);
    dll.resize(dll.find_last_of(L"\\/") + 1);
    char exe_a[MAX_PATH] = {};
    GetModuleFileNameA(nullptr, exe_a, MAX_PATH);
    g_saves_dir = exe_a;
    g_saves_dir.resize(g_saves_dir.find_last_of("\\/") + 1);
    g_saves_dir += "saves";
    dll += L"swofty_core.dll";
    if (!LoadLibraryW(dll.c_str())) {
        std::printf("swofty_core.dll (the core's stand-in) is missing next to the exe: build.bat plugin builds it\n");
        return 2;
    }
    std::string baseline_text = read_file(argv[1]);
    json::Error err;
    json::Value baseline = json::parse(baseline_text, &err), manifest = json::parse(read_file(argv[2]), &err);
    if (!baseline.is_object() || !manifest.is_object()) {
        std::printf("the baseline or the manifest can't be read\n");
        return 2;
    }

    ::fake::Game g(manifest);
    g.files["data/baseline.json"] = baseline_text;
    SwoftyAddonRegister(&g.api);
    if (!SwoftyAddonInit(&g.api)) {
        std::printf("SwoftyAddonInit failed\n");
        return 1;
    }
    for (void (*fn)() : g.on_load)
        fn();

    if (mode == "bench") {
        bench(g, baseline);
        return 0;
    }
    registration(g);
    // 1.1.3 (15 Nov): on-track reputation is experimental and off by default; the scenarios below switch it on
    begin("on-track reputation: off by default, experimental");
    check(!settings().on_track, "on-track reputation is off until the player switches it on");
    end();
    g.toggle("on_track", true);
    whole_season(g, baseline);
    for (unsigned seed : {1u, 2u, 3u})
        saves_never_lose(g, baseline, seed, 400);
    track_events(g, baseline);
    my_team(g, baseline);
    for (int career = 1; career <= 6; ++career)
        refused_seats(g, baseline, career);
    cheap_formats();
    seat_order(g, baseline);
    timing_lines(g, baseline);
    f2_revamp_without_service(g, baseline);
    borrowed_identity(g, baseline);
    created_driver_ratings(g, baseline); // 1.2.7
    created_driver_identity(g, baseline);
    created_driver_identity_unread(g, baseline); // 1.2.8
    race_before_a_restart(g, baseline);
    player_contract(g, baseline);
    card_points(g, baseline);
    created_driver_results(g, baseline); // 1.2.9
    progressive_not_todays_market(g, baseline);
    results_before_the_first_race(g, baseline);
    progressive_career(g, baseline);
    progressive_my_team(g, baseline);
    // 1.1.3, 13 Nov
    shorter_standings(g, baseline);
    first_race_replaces_the_table(g, baseline);
    progressive_switch(g, baseline);
    restores_winter_grid(g, baseline);
    standin_stays_out_when_rows_disagree(g, baseline);
    seats_confirmed(g, baseline);
    flashback_without_events(g, baseline);
    breakdown_keeps_form(g, baseline);
    overlays_across_careers(g, baseline);
    // 1.1.3, the audit of 15 Nov
    another_career_same_id(g, baseline);
    sessions_before_the_race(g, baseline);
    late_standings(g, baseline);
    several_rounds_at_once(g, baseline);
    first_visit_of_a_season(g, baseline);
    rejected_grid(g, baseline);
    provisional_until_read_back(g, baseline);
    copies_on_load(g, baseline);
    older_save(g, baseline);
    two_provisionals(g, baseline);
    continue_keeps_slot(g, baseline);
    standings_from_the_launcher(g);
    lights_out_counts_the_round(g, baseline);
    track_attempts(g, baseline);
    banner_cursor();
    press_key(g, baseline);
    hq_tab_rows(g, baseline);
    // 1.1.4: the F7 panel and the overlays
    overlay_hand_over();
    panel_sections();
    grid_seat_states(g, baseline);
    grid_renew(g, baseline);
    edited_identities(g, baseline);
    // 1.2.2
    my_team_edited_grid(g, baseline);
    standin_shown_late(g, baseline);
    followed_teams(g, baseline);
    // 1.2.3
    restored_backup(g, baseline);
    seat_audit(g, baseline);
    my_team_from_telemetry(g, baseline);
    roster_recovery(g, baseline);
    my_team_stock_driver(g, baseline);
    hq_tab_outside_hq(g, baseline);
    // 1.2.6
    {
        std::string dir = argv[1];
        dir.resize(dir.find_last_of("\\/") + 1);
        g_es_json = read_file((dir + "lang/es.json").c_str());
        for (const char *code : {"es", "pl", "ru", "it", "cy", "de", "cs"})
            g_lang_json[code] = read_file((dir + "lang/" + code + ".json").c_str());
    }
    languages(g, baseline);
    game_texts(g, baseline);
    esc_stays_with_the_panel(g, baseline);

    std::printf("\n%s\n", failures ? "plugin_test: FAILURES" : "all plugin checks passed");
    return failures ? 1 : 0;
}
