// 1.1.0 phase 2: history mode for Progressive Career on the Swofty Seasons (swofty.swofty-seasons-progressive).
// Included by plugin.cpp inside its anonymous namespace, after the real-grid reader.

json::Value g_real;                                      // Progressive's data/years.json
bool g_real_ok = false;
std::map<int, std::set<uint32_t>> g_real_looks;          // year -> the stat ids of that year's looks on the grid
std::map<int, std::string> g_real_slots;                 // career slot -> the market's team
int g_real_first = 0, g_real_last = 0;                   // the real years the data covers

// drivers of the real seasons the baseline doesn't have (the season addons' own and the ones who left before 2025)
const std::map<std::string, ss::RealPerson> &real_people()
{
    static const std::map<std::string, ss::RealPerson> people = {
        {"daniel_ricciardo", {"Daniel Ricciardo", "australia", 1989}}, {"sw20_kvyat", {"Daniil Kvyat", "russia", 1994}},
        {"kevin_magnussen", {"Kevin Magnussen", "denmark", 1992}},    {"sw21_raikkonen", {"Kimi Räikkönen", "finland", 1979}},
        {"sw20_grosjean", {"Romain Grosjean", "france", 1986}},       {"sw22_vettel", {"Sebastian Vettel", "germany", 1987}},
        {"sw21_giovinazzi", {"Antonio Giovinazzi", "italy", 1993}},   {"sw19_kubica", {"Robert Kubica", "poland", 1984}},
        {"jack_aitken", {"Jack Aitken", "britain", 1995}},            {"sw22_latifi", {"Nicholas Latifi", "canada", 1995}},
        {"sw22_schumacher", {"Mick Schumacher", "germany", 1999}},    {"sw21_mazepin", {"Nikita Mazepin", "russia", 1999}},
        {"guanyu_zhou", {"Guanyu Zhou", "china", 1999}},              {"sw23_devries", {"Nyck de Vries", "netherlands", 1995}},
        {"logan_sargeant", {"Logan Sargeant", "usa", 2000}},          {"jack_doohan", {"Jack Doohan", "australia", 2003}},
        {"valtteri_bottas", {"Valtteri Bottas", "finland", 1989}},    {"sergio_perez", {"Sergio Pérez", "mexico", 1990}},
        {"arvid_lindblad", {"Arvid Lindblad", "britain", 2007}},        {"yuki_tsunoda", {"Yuki Tsunoda", "japan", 2000}},
        // 2016 to 2018 (the Swofty Seasons 2016, 2017 and 2018)
        {"sw16_rosberg", {"Nico Rosberg", "germany", 1985}},          {"sw16_gutierrez", {"Esteban Gutiérrez", "mexico", 1991}},
        {"sw16_haryanto", {"Rio Haryanto", "indonesia", 1993}},       {"sw16_nasr", {"Felipe Nasr", "brazil", 1992}},
        {"sw17_massa", {"Felipe Massa", "brazil", 1981}},             {"sw17_palmer", {"Jolyon Palmer", "britain", 1991}},
        {"sw17_wehrlein", {"Pascal Wehrlein", "germany", 1994}},      {"sw18_ericsson", {"Marcus Ericsson", "sweden", 1990}},
        {"sw18_hartley", {"Brendon Hartley", "new_zealand", 1989}},   {"sw18_sirotkin", {"Sergey Sirotkin", "russia", 1995}},
        {"sw18_vandoorne", {"Stoffel Vandoorne", "belgium", 1992}},
        // 2015 (the Swofty Seasons 2015)
        {"sw15_maldonado", {"Pastor Maldonado", "venezuela", 1985}},  {"sw15_merhi", {"Roberto Merhi", "spain", 1991}},
        {"sw15_stevens", {"Will Stevens", "britain", 1991}},
        // 2014 (Progressive 0.5.0 and the Swofty Seasons 2014, 15 Nov)
        {"sw14_bianchi", {"Jules Bianchi", "france", 1989}},           {"sw14_chilton", {"Max Chilton", "britain", 1991}},
        {"sw14_kobayashi", {"Kamui Kobayashi", "japan", 1986}},        {"sw14_sutil", {"Adrian Sutil", "germany", 1983}},
        {"sw14_vergne", {"Jean-Éric Vergne", "france", 1990}},
        // 2012 and 2013 (Progressive's data starts in 2012 since 20 Nov)
        {"sw13_pic", {"Charles Pic", "france", 1990}},                 {"sw13_webber", {"Mark Webber", "australia", 1976}},
        {"sw13_di_resta", {"Paul di Resta", "scotland", 1986}},       {"sw13_van_der_garde", {"Giedo van der Garde", "netherlands", 1985}},
        {"sw12_bruno_senna", {"Bruno Senna", "brazil", 1983}},         {"sw12_heikki_kovalainen", {"Heikki Kovalainen", "finland", 1981}},
        {"sw12_vitaly_petrov", {"Vitaly Petrov", "russia", 1984}},     {"sw12_timo_glock", {"Timo Glock", "germany", 1982}},
        {"sw12_pedro_de_la_rosa", {"Pedro de la Rosa", "spain", 1971}}, {"michael_schumacher", {"Michael Schumacher", "germany", 1969}},
        // 2010 and 2011 (Progressive 0.8.0 and the Swofty Seasons 2010 and 2011, 24 Nov)
        {"sw11_rubens_barrichello", {"Rubens Barrichello", "brazil", 1972}}, {"sw11_nick_heidfeld", {"Nick Heidfeld", "germany", 1977}},
        {"sw11_jarno_trulli", {"Jarno Trulli", "italy", 1974}},       {"sw11_vitantonio_liuzzi", {"Vitantonio Liuzzi", "italy", 1981}},
        {"sw11_sebastien_buemi", {"Sébastien Buemi", "switzerland", 1988}}, {"sw11_jaime_alguersuari", {"Jaime Alguersuari", "spain", 1990}},
        {"sw11_jerome_dambrosio", {"Jérôme d'Ambrosio", "belgium", 1985}}, {"sw10_lucas_di_grassi", {"Lucas di Grassi", "brazil", 1984}},
        {"sw10_karun_chandhok", {"Karun Chandhok", "india", 1984}},       {"sw12_narain_karthikeyan", {"Narain Karthikeyan", "india", 1977}},
        {"sw09_giancarlo_fisichella", {"Giancarlo Fisichella", "italy", 1973}}, {"sw09_kazuki_nakajima", {"Kazuki Nakajima", "japan", 1985}},
        {"sw09_nelson_piquet-jr", {"Nelson Piquet Jr.", "brazil", 1985}}, {"sw09_sebastien_bourdais", {"Sébastien Bourdais", "france", 1979}},
        {"sw08_takuma_sato", {"Takuma Sato", "japan", 1977}},             {"sw08_anthony_davidson", {"Anthony Davidson", "britain", 1979}},
    };
    return people;
}

bool load_real_data()
{
    if (g_real_ok)
        return true;
    std::vector<std::string> paths = {dll_dir() + "\\..\\..\\swofty.swofty-seasons-progressive\\data\\years.json"};
    if (const char *la = std::getenv("LOCALAPPDATA"))
        paths.push_back(std::string(la) + "\\Swofty\\addons\\swofty.swofty-seasons-progressive\\data\\years.json");
    for (const std::string &path : paths) {
        std::ifstream f(path, std::ios::binary);
        if (!f)
            continue;
        std::stringstream text;
        text << f.rdbuf();
        json::Error err;
        json::Value v = json::parse(text.str(), &err);
        if (!v["seasons"].is_object() || !v["slots"].is_array())
            continue;
        g_real = std::move(v);
        g_real_ok = true;
        log("[silly-season] history: Progressive's line-ups read from %s", path.c_str());
        break;
    }
    if (!g_real_ok) {
        log("[silly-season] history: Progressive's data/years.json was not found; Silly Season stays out of this career");
        return false;
    }
    for (const json::Value &s : *g_real["slots"].if_array()) {
        std::string id(s["team"].as_string());
        if (id.empty())
            continue;
        g_real_slots[static_cast<int>(s["slot"].as_int())] = id;
        json::Value &grid = g_baseline["careers"][kRealGroup]["grid"];
        if (!grid[id].is_array()) {
            grid[id] = json::Array{"", ""};
            g_baseline["teams"][id] = json::Object{{"stat", s["team_stat_id"].as_int(-1)}, {"optional", true}};
        }
    }
    // 1.1.3: the drivers' own stat ids and their looks' are two tables. A career row holds both (+0x50 and +0x54);
    // 1.1.0-1.1.2 kept them in one and matched the rows' drivers against the looks, so no year was ever recognised
    auto look = [](const json::Value &v, const std::string &id) {
        if (v.is_int() && !id.empty())
            g_real_look_ids[static_cast<uint32_t>(v.as_int())] = id;
    };
    if (const json::Array *pool = g_real["pool"].if_array())
        for (const json::Value &p : *pool) {
            std::string id(p["driver"].as_string());
            if (p["stat_id"].is_int() && !id.empty())
                g_real_stats.emplace(static_cast<uint32_t>(p["stat_id"].as_int()), id);
            look(p["default_look"]["stat_id"], id);
            if (const json::Object *looks = p["looks"].if_object())
                for (const auto &[year, l] : *looks)
                    look(l["stat_id"], id);
        }
    for (const auto &[ytext, season] : *g_real["seasons"].if_object()) {
        int year = std::atoi(ytext.c_str());
        g_real_first = g_real_first ? std::min(g_real_first, year) : year;
        g_real_last = std::max(g_real_last, year);
        if (const json::Array *teams = season["teams"].if_array())
            for (const json::Value &t : *teams)
                if (const json::Array *drivers = t["drivers"].if_array())
                    for (const json::Value &d : *drivers)
                        if (d["look"]["stat_id"].is_int()) {
                            uint32_t s = static_cast<uint32_t>(d["look"]["stat_id"].as_int());
                            look(d["look"]["stat_id"], std::string(d["driver"].as_string()));
                            g_real_looks[year].insert(s);
                        }
        if (const json::Array *changes = season["changes"].if_array()) // a stand-in's look for his rounds
            for (const json::Value &c : *changes)
                look(c["look"]["stat_id"], std::string(c["in"].as_string()));
    }
    log("[silly-season] history: %d to %d, %zu driver look(s) and %zu driver stat id(s) known", g_real_first, g_real_last,
        g_real_look_ids.size(), g_real_stats.size());
    return true;
}

// the year's real season as the market takes it
ss::RealSeason real_season_of(int year)
{
    ss::RealSeason y;
    y.year = year;
    const json::Value &sv = g_real["seasons"][std::to_string(year)];
    if (const json::Array *teams = sv["teams"].if_array())
        for (const json::Value &t : *teams) {
            auto slot = g_real_slots.find(static_cast<int>(t["slot"].as_int()));
            if (slot == g_real_slots.end())
                continue;
            const std::string &id = slot->second;
            y.names[id] = {std::string(t["name"].as_string()), std::string(t["code"].as_string())};
            if (t["pace"]["gap_pct"].is_number())
                y.gap[id] = static_cast<float>(t["pace"]["gap_pct"].as_double());
            auto &seats = y.grid[id];
            seats = {"", ""};
            if (const json::Array *drivers = t["drivers"].if_array())
                for (const json::Value &d : *drivers) {
                    int k = static_cast<int>(d["position"].as_int());
                    if (k >= 0 && k < 2)
                        seats[static_cast<size_t>(k)] = std::string(d["driver"].as_string());
                }
        }
    if (const json::Array *changes = sv["changes"].if_array())
        for (const json::Value &c : *changes) {
            auto slot = g_real_slots.find(static_cast<int>(c["slot"].as_int()));
            if (slot == g_real_slots.end())
                continue;
            ss::RealSeason::Change ch;
            ch.round = static_cast<int>(c["round"].as_int());
            ch.rounds = static_cast<int>(c["real_round_count"].as_int(24));
            ch.team = slot->second;
            ch.seat = static_cast<int>(c["seat"].as_int());
            ch.out = std::string(c["out"].as_string());
            ch.in = std::string(c["in"].as_string());
            ch.kind = std::string(c["kind"].as_string());
            ch.until = static_cast<int>(c["until_round"].as_int());
            // a change names its drivers by the season addon's label ("sw21_raikkonen"): the pool's id is the same
            y.changes.push_back(ch);
        }
    if (const json::Object *ratings = g_real["ratings"]["years"][std::to_string(year)].if_object())
        for (const auto &[id, r] : *ratings)
            y.ratings[id] = {static_cast<float>(r["experience"].as_double(60)), static_cast<float>(r["racecraft"].as_double(70)),
                             static_cast<float>(r["awareness"].as_double(70)), static_cast<float>(r["pace"].as_double(70))};
    return y;
}

// where a driver raced in a real year ("" when he didn't)
std::string real_team_of(int year, const std::string &driver)
{
    static std::map<int, std::map<std::string, std::string>> cache;
    auto &m = cache[year];
    if (m.empty()) {
        ss::RealSeason y = real_season_of(year);
        for (const auto &[team, pair] : y.grid)
            for (const std::string &id : pair)
                if (!id.empty())
                    m[id] = team;
        m[""] = ""; // the year is read
    }
    auto it = m.find(driver);
    return it == m.end() ? std::string() : it->second;
}

// how long each driver stays: his last season in the team he races for in `year` (past the data: one more)
int real_until(int year, const std::string &driver, const std::string &team)
{
    int y = year;
    while (y + 1 <= g_real_last && real_team_of(y + 1, driver) == team)
        ++y;
    return y >= g_real_last ? y + 1 : y;
}

ss::RealContext real_context(const ss::RealSeason &now, const ss::RealSeason *next)
{
    ss::RealContext ctx;
    ctx.people = real_people();
    for (const auto &[team, pair] : now.grid)
        for (const std::string &id : pair)
            if (!id.empty())
                ctx.until_now[id] = real_until(now.year, id, team);
    if (next)
        for (const auto &[team, pair] : next->grid)
            for (const std::string &id : pair)
                if (!id.empty())
                    ctx.until_next[id] = real_until(next->year, id, team);
    for (int y = g_real_first; y <= g_real_last; ++y) {
        ss::RealSeason other = real_season_of(y);
        for (const auto &[team, pair] : other.grid)
            for (const std::string &id : pair) {
                if (id.empty())
                    continue;
                if (y < now.year)
                    ctx.earlier.insert(id);
                if (next && y > next->year)
                    ctx.later.insert(id);
            }
    }
    return ctx;
}

// every driver of the real seasons is in the market from the start, with his name
void real_people_in(ss::State &st)
{
    const auto &people = real_people();
    if (const json::Array *pool = g_real["pool"].if_array())
        for (const json::Value &p : *pool) {
            std::string id(p["driver"].as_string());
            if (id.empty() || st.driver(id))
                continue;
            ss::Driver d;
            d.id = id;
            d.kind = "f1";
            auto it = people.find(id);
            d.name = it != people.end() ? it->second.name : name_from_label(id);
            d.nat = it != people.end() ? it->second.nat : "";
            d.born = it != people.end() ? it->second.born : st.year - 27;
            if (p["stat_id"].is_int())
                d.stat = static_cast<int>(p["stat_id"].as_int());
            st.drivers.emplace(id, d);
        }
}

#ifdef SILLY_SEASON_PREVIEW
int g_single_season_test = -1; // the tests' answer: -1 unknown, 0 no, 1 yes
#endif

// the real year the career is in, from the looks of the drivers on its grid (0: can't tell). 1.1.3: the look is the
// row's own field (RealSeat::look). A row without a look counts by its driver field, in case it holds the look there
// (a layout not seen yet); a row with one never does, since drivers' stat ids and looks' overlap in number
int detect_real_year(bool quiet = false)
{
    int best = 0;
    size_t best_n = 0, second_n = 0, looks_read = 0;
    for (const RealSeat &s : g_last_seats)
        looks_read += s.look != kNoLook ? 1 : 0;
    for (const auto &[year, looks] : g_real_looks) {
        size_t n = 0;
        for (const RealSeat &s : g_last_seats)
            n += looks.count(s.look != kNoLook ? s.look : s.driver);
        if (n > best_n) {
            second_n = best_n;
            best_n = n;
            best = year;
        } else if (n > second_n) {
            second_n = n;
        }
    }
    // 1.1.3 (15 Nov): a clear year only: at least 6 cars, at least 60% of the cars read, and 4 more than the next
    // year. Six for 2015, six for 2016 and eight unknown cars gave 2015 before; now the market waits for a clearer read.
    size_t cars = g_last_seats.size();
    bool clear = best_n >= 6 && best_n * 10 >= cars * 6 && best_n >= second_n + 4;
    if (!quiet)
        log("[silly-season] history: the grid's looks match %d best (%zu of %zu cars; %zu look(s) read; the next year %zu)%s",
            best, best_n, cars, looks_read, second_n, clear || !best_n ? "" : ": not clear enough, the year waits");
    return clear ? best : 0;
}

// Progressive's own list of its careers says which are "Single season". It knows them by a number of the game's we can't
// read, so the one that counts is the last one used, when it is this driver's and starts in this year. -1: it doesn't say
int single_season_told(int year)
{
#ifdef SILLY_SEASON_PREVIEW
    return g_single_season_test;
#endif
    // while the game runs the file is in the game's folder, next to Progressive's; the launcher keeps it in its own after
    const std::string addon = "swofty.swofty-seasons-progressive\\", file = "sw_careers.json";
    std::vector<std::string> paths = {dll_dir() + "\\..\\..\\" + addon + file, dll_dir() + "\\..\\..\\" + addon + "native\\" + file,
                                      dll_dir() + "\\..\\..\\..\\addon-storage\\" + addon + file};
    if (const char *la = std::getenv("LOCALAPPDATA"))
        paths.push_back(std::string(la) + "\\Swofty\\addon-storage\\" + addon + file);
    for (const std::string &path : paths) {
        std::ifstream f(path, std::ios::binary);
        if (!f)
            continue;
        std::stringstream text;
        text << f.rdbuf();
        const json::Value v = json::parse(text.str());
        const json::Array *list = v["careers"].if_array();
        if (!list)
            continue;
        const json::Value *last = nullptr;
        for (const json::Value &c : *list)
            if (!last || c["used"].as_int() > (*last)["used"].as_int())
                last = &c;
        if (!last || !(*last)["single"].is_bool() || (*last)["start"].as_int() != year || (*last)["driver"].as_int(-1) != static_cast<int64_t>(g_player_stat))
            return -1;
        return (*last)["single"].as_bool() ? 1 : 0;
    }
    return -1;
}

// a season before 2025 in a career of the real years: the market's reserves, academies, F2 and invented drivers are 2026's,
// and none of them belongs in it. In a Single season career the first year comes again and again, whatever the market's own
// year says
bool past_season(const ss::State &st)
{
    const int year = st.single ? st.year - std::max(0, st.season_index) : st.year;
    return (st.real || st.single) && year < 2025;
}

// 1.3.1: a driver of today in such a season: a child then, or one of 2026's who never raced in the real years nor in this
// career
bool of_today(const ss::State &st, const ss::Driver &d)
{
    if (!past_season(st) || !d.team.empty() || d.kind == "player" || d.id == st.player || d.id == st.own_mate || d.last_raced > 0 || d.starts > 0)
        return false;
    return (d.born > 0 && d.age(st.year) < 18) || ((d.kind == "reserve" || d.kind == "pool" || d.kind == "f2") && !real_people().count(d.id));
}

// 1.3.1: a slot no team races in has a name of its own in Progressive's data ("Cadillac" in 2009). A team that comes to it
// next year is told by its real name
void name_coming_teams(ss::State &st)
{
    if (!st.real || st.year >= g_real_last)
        return;
    ss::RealSeason next;
    for (ss::Team &t : st.teams) {
        const auto it = st.real_next.find(t.id);
        if (!t.seats[0].empty() || !t.seats[1].empty() || it == st.real_next.end() || (it->second[0].empty() && it->second[1].empty()))
            continue;
        if (!next.year)
            next = real_season_of(st.year + 1);
        if (const auto name = next.names.find(t.id); name != next.names.end()) {
            t.name = name->second.first.empty() ? t.name : name->second.first;
            t.code = name->second.second.empty() ? t.code : name->second.second;
        }
    }
}

// a Single season career: drivers who weren't 18 yet, and those of today, leave it (the real years bring each one when he
// was really there), and so does a slot no team races in: nobody signs for it
void keep_grown_ups(ss::State &st)
{
    if (past_season(st))
        for (ss::Team &t : st.teams)
            if (t.seats[0].empty() && t.seats[1].empty()) {
                t.optional = true; // back if the game's grid ever shows it
                t.active = false;
            }
    std::set<std::string> gone;
    for (auto it = st.drivers.begin(); it != st.drivers.end();) {
        const ss::Driver &d = it->second;
        const bool child = d.team.empty() && d.born > 0 && d.age(st.year) < 18 && d.kind != "player" && it->first != st.player;
        if ((child || of_today(st, d)) && !st.shielded(it->first)) {
            gone.insert(it->first);
            it = st.drivers.erase(it);
        } else {
            ++it;
        }
    }
    if (gone.empty())
        return;
    for (ss::Team &t : st.teams)
        if (gone.count(t.reserve))
            t.reserve.clear();
    auto left = [&](const std::string &id) { return gone.count(id) > 0; };
    st.f2_table.erase(std::remove_if(st.f2_table.begin(), st.f2_table.end(), left), st.f2_table.end());
    st.deals.erase(std::remove_if(st.deals.begin(), st.deals.end(), [&](const ss::Deal &d) { return left(d.driver); }), st.deals.end());
}

// g_lock held: this career plays `year` again and again: the market follows the game from here on
void follow_single_season(int year, const char *how)
{
    ss::State &st = g_state;
    log("[silly-season] history: a Single season career of %d (%s): the game moves the drivers here, and the market only tells it", year, how);
    st.single = st.observer = true;
    st.real = g_real_now = false;
    st.real_moves.clear();
    st.real_changes.clear();
    st.real_next.clear();
    st.pending.clear();
    st.standins.clear();
    // deals of a real year that never comes
    st.deals.erase(std::remove_if(st.deals.begin(), st.deals.end(), [&](const ss::Deal &d) { return d.year > st.year; }), st.deals.end());
    for (auto &[id, d] : st.drivers)
        d.retiring = false;
    if (st.year != year) // the second season had already taken the next year's teams
        for (const auto &[id, name] : real_season_of(year).names)
            if (ss::Team *t = st.team(id)) {
                t->name = name.first.empty() ? t->name : name.first;
                t->code = name.second.empty() ? t->code : name.second;
            }
    keep_grown_ups(st);
}

// The real season's line-up is the one on paper: it doesn't know the player. The visit that starts it had already read the
// cars of this career, so they go back on top at once: before, until the next Team HQ, the driver whose seat the player has
// was still in it (Ricciardo at Red Bull in 2014) and the player was nowhere (1.3.3, a player's report)
void seat_the_games_cars(int year)
{
    if (g_last_cars.empty() || g_last_seats_owner != rows_owner())
        return;
    if (g_grid_valid_now && detect_real_year(true) == year) {
        ss::sync_grid(g_state, g_last_cars);
        return;
    }
    // the game still shows last year's line-up (Progressive changes it later): only the player's own seat is sure
    auto me = std::find_if(g_last_cars.begin(), g_last_cars.end(), [](const ss::GridCar &c) { return c.human; });
    if (me == g_last_cars.end() || me->driver.empty() || !g_state.team(me->team))
        return;
    const int mine = me->seat == 0 ? 0 : 1;
    std::vector<ss::GridCar> cars{{me->driver, me->team, true, mine}};
    for (const ss::Team &t : g_state.teams)
        for (int k = 0; k < 2; ++k)
            if (const std::string &who = t.seats[static_cast<size_t>(k)]; !who.empty() && who != me->driver && !(t.id == me->team && k == mine))
                cars.push_back({who, t.id, false, k});
    ss::sync_grid(g_state, cars);
}

// g_lock held: the market takes the real season `year` (its rounds from the game's calendar)
void start_real_season(int year, int rounds)
{
    g_state.rounds = rounds;
    ss::RealSeason now = real_season_of(year);
    bool has_next = year < g_real_last;
    ss::RealSeason next = has_next ? real_season_of(year + 1) : ss::RealSeason{};
    ss::RealContext ctx = real_context(now, has_next ? &next : nullptr);
    ss::real_season(g_state, now, has_next ? &next : nullptr, ctx);
    seat_the_games_cars(year);
    name_coming_teams(g_state);
    g_real_now = g_state.real;
    log("[silly-season] history: %d, %zu real move(s) to tell before %d, %zu mid-season change(s)%s", year, g_state.real_moves.size(),
        year + 1, g_state.real_changes.size(), has_next ? "" : "; from here on the market is Silly Season's own");
}
