// 1.4.0: the milestones, the rivalries and the stories that remember (memory.inl)
namespace mem {

static ss::Settings quiet() // no offers, no boss: the memory alone
{
    ss::Settings s;
    s.offers = s.boss = s.talent_growth = false;
    return s;
}
static ss::State again(const ss::State &st)
{
    ss::State back;
    ss::from_json(back, json::parse(ss::dump_save(ss::to_json(st)), nullptr));
    return back;
}
static const ss::Milestone *has(const ss::State &st, const std::string &id, const std::string &kind, int year = 0)
{
    const ss::Driver *d = st.driver(id);
    if (d)
        for (const ss::Milestone &m : d->milestones)
            if (m.kind == kind && (!year || m.year == year))
                return &m;
    return nullptr;
}
static int count(const ss::State &st, const std::string &id, const std::string &kind)
{
    const ss::Driver *d = st.driver(id);
    return d ? static_cast<int>(std::count_if(d->milestones.begin(), d->milestones.end(), [&](const ss::Milestone &m) { return m.kind == kind; })) : 0;
}
// a race with this order at the front, the rest of the grid behind as it stands
static void race(ss::State &st, int round, std::vector<std::string> front)
{
    std::vector<std::string> order = front;
    for (const ss::Team &t : st.teams)
        for (const std::string &who : t.seats)
            if (!who.empty() && std::find(order.begin(), order.end(), who) == order.end())
                order.push_back(who);
    for (size_t i = 0; i < order.size(); ++i)
        ss::record_result(st, order[i], static_cast<int>(i + 1), round);
}
static std::vector<const ss::NewsItem *> stories(const ss::State &st, const std::string &kind = "memory")
{
    std::vector<const ss::NewsItem *> out;
    for (const ss::NewsItem &n : st.news)
        if (n.kind == kind)
            out.push_back(&n);
    return out;
}
static void put(ss::State &st, const std::string &team, int seat, const std::string &who) // the game's grid, one seat changed
{
    std::vector<ss::GridCar> cars;
    for (const ss::Team &t : st.teams)
        for (int k = 0; k < 2; ++k) {
            const std::string &now = t.seats[static_cast<size_t>(k)];
            const std::string id = t.id == team && k == seat ? who : now == who ? std::string() : now;
            if (!id.empty())
                cars.push_back({id, t.id, id == st.player, k});
        }
    ss::sync_grid(st, cars);
}

static void milestones()
{
    std::printf("memory: the milestones\n");
    const ss::Settings s = quiet();
    ss::State st = career(21, "williams_26", 80, 2);
    const std::string kid = "arvid_lindblad", old_hand = "nico_hulkenberg", champion = "max_verstappen";
    race(st, 1, {champion, old_hand, kid});
    ss::complete_round(st, s, 1, 24);
    check(has(st, kid, "debut") && has(st, kid, "debut")->team == "tororosso_26" && has(st, kid, "debut")->round == 1, "a rookie's first race");
    check(has(st, "player", "debut"), "and a created player's");
    check(!has(st, old_hand, "debut") && !has(st, champion, "debut"), "nobody else's: they raced before this career");
    check(!has(st, champion, "win"), "Verstappen's win is not his first one");
    race(st, 2, {old_hand, champion});
    ss::complete_round(st, s, 2, 24);
    check(has(st, old_hand, "win") && has(st, old_hand, "win")->round == 2, "a first win for one who never had any");
    race(st, 3, {old_hand, "player"});
    ss::complete_round(st, s, 3, 24);
    check(count(st, old_hand, "win") == 1, "the second win is not a first one");
    // several rounds at once, their results waiting: each its own round
    st.incoming[4] = {{champion, 1}, {"player", 2}};
    st.incoming[5] = {{"player", 1}, {champion, 2}};
    st.incoming[6] = {{"player", 1}, {champion, 2}};
    ss::complete_round(st, s, 6, 24);
    check(count(st, "player", "win") == 1 && has(st, "player", "win")->round == 5, "three rounds at once: the first win on its own round, once");
    const ss::Driver &me = *st.driver("player");
    check(ss::milestone_title({}, st, me, *has(st, "player", "win")) == "First win" &&
              ss::milestone_line({}, st, me, *has(st, "player", "win")) == "With Williams, in round 5.",
          "in words for the panel");

    // too many: what matters stays
    ss::State full = st;
    for (int i = 0; i < 12; ++i)
        ss::remember(full, old_hand, i % 2 ? "sacked" : "left", "haas_26", "", i % 2 ? 6 : 5);
    check(full.driver(old_hand)->milestones.size() == ss::kMilestones && has(full, old_hand, "win"), "a first win is never pushed out by small things");

    // sacked, the game says no, sacked again elsewhere
    ss::State sack = st;
    sack.history.push_back({sack.year, 7, "lance_stroll", "forceindia_26", "", "sacked"});
    sack.history.push_back({sack.year, 7, "jak_crawford", "", "forceindia_26", "replaced"});
    put(sack, "forceindia_26", sack.driver("lance_stroll")->seat, "jak_crawford");
    ss::complete_round(sack, s, 7, 24);
    check(has(sack, "lance_stroll", "sacked") && has(sack, "lance_stroll", "sacked")->team == "forceindia_26", "a sacking is remembered");
    ss::complete_round(sack, s, 9, 24);
    check(count(sack, "lance_stroll", "sacked") == 1, "once");
    ss::State undone = sack;
    std::erase_if(undone.history, [](const ss::Move &m) { return m.driver == "lance_stroll"; });
    ss::settle_milestones(undone);
    check(!has(undone, "lance_stroll", "sacked"), "a sacking the game turned down never happened");
    // sacked and signed by another team the same year: both stay true
    sack.history.push_back({sack.year, 10, "lance_stroll", "", "haas_26", "replaced"});
    put(sack, "haas_26", 0, "lance_stroll");
    ss::complete_round(sack, s, 11, 24);
    check(count(sack, "lance_stroll", "sacked") == 1, "signed elsewhere the same year, the sacking stays");
}

static void begins_late()
{
    std::printf("memory: a career already running\n");
    ss::Settings s = quiet();
    ss::State st = career(33, "haas_26", 0, 2);
    for (int year = 0; year < 3; ++year) {
        ss::complete_round(st, s, 24, 24);
        ss::start_new_season(st, s);
    }
    const ss::State kept = st;
    for (auto &[id, d] : st.drivers) // as 1.3.x left it
        d.milestones.clear();
    st.recalled.clear();
    st.rivalries.clear();
    ss::complete_round(st, s, 1, 24);
    int titles = 0, wrong = 0, debuts = 0, invented = 0;
    for (const auto &[id, d] : st.drivers)
        for (const ss::Milestone &m : d.milestones) {
            const ss::Driver &was = *kept.driver(id);
            const bool true_one = std::any_of(was.milestones.begin(), was.milestones.end(), [&](const ss::Milestone &x) {
                return x.kind == m.kind && x.year == m.year && (m.team.empty() || x.team == m.team);
            });
            titles += m.kind == "title";
            debuts += m.kind == "debut" && m.year < st.year;
            wrong += m.year < st.year && !true_one;
            invented += m.year < st.year && m.kind != "title" && m.kind != "debut";
        }
    std::printf("  three seasons in: %d titles and %d debuts filled in\n", titles, debuts);
    check(titles == 3 && debuts > 3, "its titles and debuts are filled in");
    check(wrong == 0 && invented == 0, "each one as it was, and nothing else");
    const int before = titles + debuts;
    std::string winner; // one who had never won before this career, and did before the memory began
    for (const char *id : {"alex_albon", "liam_lawson", "isack_hadjar", "oliver_bearman", "gabriel_bortoleto", "andrea-kimi_antonelli", "arvid_lindblad"})
        if (!st.driver(id)->team.empty() && !has(st, id, "win"))
            winner = id;
    check(!winner.empty(), "one of them still races");
    ss::State fresh = st; // the same win, when it is the first
    st.driver(winner)->c_wins = 1;
    fresh.driver(winner)->c_wins = 0;
    race(st, 2, {winner});
    race(fresh, 2, {winner});
    ss::complete_round(fresh, s, 2, 24);
    check(has(fresh, winner, "win"), "his first win counts in a career already running");
    ss::complete_round(st, s, 2, 24);
    st = again(st);
    ss::complete_round(st, s, 3, 24);
    int after = 0;
    for (const auto &[id, d] : st.drivers)
        for (const ss::Milestone &m : d.milestones)
            after += m.kind == "title" || (m.kind == "debut" && m.year < st.year);
    check(after == before, "once");
    check(!has(st, winner, "win"), "a win after the ones nobody wrote down is not called the first");
}

static void recycled()
{
    std::printf("memory: a driver recycled as a new one\n");
    ss::State st = career(5, "haas_26", 0, 2);
    ss::Driver &d = *st.driver("howard_clarke");
    const std::string name = d.name;
    d.titles = 2;
    d.c_starts = 40;
    ss::remember(st, d.id, "title", "haas_26", "", 10);
    ss::remember(st, "lance_stroll", "rivalry", "", d.id, 4);
    st.rivalries.push_back({d.id, "lance_stroll", "mates", 3, st.year});
    st.recalled["mates|howard_clarke|lance_stroll"] = st.recalled["back|howard_clarke"] = st.recalled["back|lance_stroll"] = st.year;
    ss::forget_person(st, d);
    d.name = "Somebody Else";
    check(d.milestones.empty() && d.titles == 0 && d.c_starts == 0 && st.rivalries.empty(), "he keeps nobody's past");
    check(st.recalled.size() == 1 && st.recalled.count("back|lance_stroll"), "nor what was told of the old one");
    check(ss::milestone_title({}, st, *st.driver("lance_stroll"), *has(st, "lance_stroll", "rivalry")) == "Rivalry with " + name,
          "and the others remember the person they knew");
    // through the market itself: over many seasons nobody has a milestone from before he was made
    int people = 0, wrong = 0;
    for (uint64_t seed = 1; seed <= 6; ++seed) {
        ss::State c = career(seed * 77, "haas_26", 0, 2);
        std::map<std::string, std::pair<std::string, int>> made; // id -> name, the year it was given
        for (int y = 0; y < 10; ++y) {
            ss::complete_round(c, quiet(), 24, 24);
            ss::start_new_season(c, quiet());
            ss::season_preview(c, quiet());
            for (const auto &[id, x] : c.drivers)
                if (x.regen && made[id].first != x.name) {
                    made[id] = {x.name, c.year};
                    ++people;
                }
        }
        for (const auto &[id, x] : c.drivers)
            for (const ss::Milestone &m : x.milestones)
                wrong += x.regen && m.year < made[id].second;
    }
    std::printf("  %d new drivers made in 60 seasons\n", people);
    check(people > 60 && wrong == 0, "no milestone is older than the driver");
}

static void rivalries()
{
    std::printf("memory: the rivalries\n");
    const ss::Settings s = quiet();
    ss::State st = career(9, "williams_26", 80, 2);
    ss::complete_round(st, s, 1, 24);
    check(ss::stir(st, "oscar_piastri", "lando_norris", "mates") == 1 && st.rivalries[0].a == "lando_norris", "one begins at level 1, its names in order");
    check(ss::stir(st, "lando_norris", "oscar_piastri", "incident") == 2 && st.rivalries.size() == 1 && !has(st, "lando_norris", "rivalry"),
          "another reason takes it up");
    check(ss::stir(st, "lando_norris", "oscar_piastri", "press") == 3 && ss::stir(st, "lando_norris", "oscar_piastri", "press") == 3, "to 3 at most");
    check(count(st, "lando_norris", "rivalry") == 1 && count(st, "oscar_piastri", "rivalry") == 1, "and that is a milestone for both, once");
    check(ss::stir(st, "lando_norris", "lando_norris", "press") == 0 && ss::stir(st, "lando_norris", "nobody", "press") == 0, "never with himself or with nobody");
    ss::stir(st, "alex_albon", "lando_norris", "press");
    const auto his = ss::rivalries_of(st, "lando_norris");
    check(his.size() == 2 && his[0]->level == 3 && ss::rivalries_of(st, "alex_albon").size() == 1, "the panel reads the worst first");
    check(ss::rivalry_line({}, st, *his[0]) == "What was said to the press between Lando Norris and Oscar Piastri is not forgotten. It is as bad as it gets.",
          "in words");
    ss::State back = again(st);
    check(back.rivalries == st.rivalries, "a save keeps every pair");

    // they cool down one level a season, and end in peace
    ss::State cool = career(9, "williams_26", 80, 9);
    cool.rivalries = {{"alex_albon", "player", "incident", 3, cool.year}};
    std::string levels;
    int peace = 0, last = 0;
    for (int y = 0; y < 5; ++y) {
        ss::complete_round(cool, s, 24, 24);
        ss::start_new_season(cool, s);
        ss::Driver *a = cool.driver("alex_albon");
        a->retired = false;
        levels += std::to_string(ss::rivalry_level(cool, "alex_albon", "player"));
        for (const ss::NewsItem &n : cool.news)
            if (n.id > last) {
                last = n.id;
                peace += n.kind == "feud" && n.driver == "player" && n.round == 0;
            }
    }
    std::printf("  level at each new season: %s, peace told %d time(s)\n", levels.c_str(), peace);
    check(levels.rfind("321", 0) == 0 && levels.back() == '0', "a season without a reason takes a level off, the first one after it none");

    // what a level costs: five points a level in a seat's score, so the grid needs a stronger reason each time
    ss::State old = career(9, "williams_26", 80, 2);
    json::Value save = ss::to_json(old);
    std::string text = ss::dump_save(save);
    const std::string mark = "\"lando_norris\":{";
    const size_t at = text.find(mark);
    check(at != std::string::npos, "the save has him");
    text.insert(at + mark.size(), "\"feuds\":[\"oscar_piastri\",\"nobody\"],");
    ss::State migrated;
    check(ss::from_json(migrated, json::parse(text, nullptr)) && migrated.rivalries.size() == 1 && migrated.rivalries[0].level == 3 &&
              migrated.rivalries[0].cause.empty() && migrated.rivalries[0].b == "oscar_piastri",
          "an old save's feud is a rivalry at its worst");
    check(migrated.driver("lando_norris")->feuds.empty() && again(migrated).driver("lando_norris")->feuds.empty(), "and only that");
    const json::Value kept = ss::to_json(migrated); // 1.3 reads them there
    check(kept["drivers"]["lando_norris"]["feuds"].size() == 1 && kept["drivers"]["oscar_piastri"]["feuds"].size() == 1, "the worst ones are written where 1.3 has them too");
    check(!has(migrated, "lando_norris", "rivalry"), "with no milestone made up");
    check(again(migrated).rivalries == migrated.rivalries, "it loads again the same");

    // on track: three contacts between two cars, two with the player; one story, not one a contact
    ss::State track = career(9, "williams_26", 80, 2);
    ss::Settings on = s;
    ss::complete_round(track, s, 1, 24);
    auto hit = [&](const char *a, const char *b, int round) { ss::apply_track_events(track, on, {{"collision", a, b, 0}}, round); };
    hit("lance_stroll", "esteban_ocon", 2);
    hit("esteban_ocon", "lance_stroll", 3);
    hit("player", "pierre_gasly", 2);
    check(track.rivalries.empty(), "one contact is a race incident");
    hit("esteban_ocon", "lance_stroll", 4);
    hit("player", "pierre_gasly", 4);
    check(ss::rivalry_level(track, "lance_stroll", "esteban_ocon") == 1 && ss::rivalry_level(track, "player", "pierre_gasly") == 1, "a habit is a rivalry");
    hit("esteban_ocon", "lance_stroll", 5);
    hit("player", "pierre_gasly", 5);
    check(track.rivalries.size() == 2 && track.rivalries[0].level == 1 && stories(track, "feud").size() == 2, "once a season for the same two");
    const char *others[][2] = {{"max_verstappen", "charles_leclerc"}, {"george_russell", "lewis_hamilton"}, {"liam_lawson", "oliver_bearman"}, {"sergio_perez", "alex_albon"}};
    for (auto &p : others)
        for (int r = 6; r < 9; ++r)
            hit(p[0], p[1], r);
    check(track.rivalries.size() == 4, "and three between other drivers a season at most");

    // only the worst of them sets a driver free
    auto freed = [&](int level) {
        ss::State f = career(12, "williams_26", 80, 2);
        ss::Driver &a = *f.driver("oliver_bearman");
        a.contract = f.year + 3;
        a.form = -1;
        f.driver("esteban_ocon")->contract = f.year + 3;
        ss::Settings none = s;
        none.midseason = false;
        ss::complete_round(f, none, 23, 24);
        f.rivalries = {{"esteban_ocon", "oliver_bearman", "mates", level, f.year}};
        ss::complete_round(f, none, 24, 24);
        int out = 0;
        for (const ss::NewsItem &n : f.news)
            out += n.kind == "feud" && n.official;
        return out;
    };
    check(freed(2) == 0 && freed(3) == 1, "only at level 3 does it free him from his contract");
}

static void renamed()
{
    std::printf("memory: the created player under his own name\n");
    ss::State st = career(4, "williams_26", 0, 2);
    const std::string was = st.player;
    ss::complete_round(st, quiet(), 3, 24);
    ss::stir(st, was, "max_verstappen", "press");
    ss::stir(st, was, "max_verstappen", "press");
    ss::stir(st, was, "max_verstappen", "press");
    st.recalled["beat|" + was] = st.year;
    ss::hand_over(st, was, "player");
    st.player = "player";
    check(ss::rivalry_level(st, "player", "max_verstappen") == 3 && ss::rivalry_level(st, was, "max_verstappen") == 0, "his rivalries go with him");
    check(has(st, "player", "rivalry") && !has(st, was, "rivalry") && has(st, "max_verstappen", "rivalry")->about == "player", "his milestones, and the ones that name him");
    check(st.recalled.count("beat|player") && !st.recalled.count("beat|" + was), "and what was told of him");
    check(ss::milestone_title({}, st, *st.driver("max_verstappen"), *has(st, "max_verstappen", "rivalry")) == "Rivalry with you", "the panel says you");
}

static void recalls_true()
{
    std::printf("memory: the stories that remember\n");
    const ss::Settings s = quiet();
    // the player changes teams, and beats the old one
    ss::State st = career(14, "williams_26", 80, 0);
    ss::complete_round(st, s, 24, 24);
    put(st, "haas_26", 0, "player");
    ss::start_new_season(st, s);
    put(st, "haas_26", 0, "player");
    const std::string a = st.team("williams_26")->seats[0], b = st.team("williams_26")->seats[1];
    ss::State stopped = st; // ahead of them once already, when one of the two didn't finish
    for (const auto &[who, place] : std::map<std::string, int>{{"player", 1}, {a, 2}, {b, 0}})
        ss::record_result(stopped, who, place, 1);
    ss::complete_round(stopped, s, 1, 24);
    race(stopped, 2, {"player", a, b});
    ss::complete_round(stopped, s, 2, 24);
    race(st, 1, {a, "player", b});
    ss::complete_round(st, s, 1, 24);
    auto told = [&](const ss::State &x) {
        int n = 0;
        for (const ss::NewsItem *i : stories(x))
            n += i->driver == "player";
        return n;
    };
    check(told(stopped) == 0, "a first time that wasn't the first is not told");
    check(st.player_team == "haas_26" && told(st) == 0, "ahead of one of their cars is not enough");
    race(st, 2, {"player", a, b});
    ss::complete_round(st, s, 2, 24);
    check(told(st) == 1 && stories(st).back()->from == "williams_26" && stories(st).back()->body_en.find("Williams") != std::string::npos, "ahead of both: it is told, with the right team");
    st = again(st);
    for (int r = 3; r < 9; ++r) {
        race(st, r, {"player", a, b});
        ss::complete_round(st, s, r, 24);
    }
    check(told(st) == 1, "the first time only, also after a save");

    // two rivals: only when they were rivals before they shared the garage
    ss::State pair = career(15, "williams_26", 80, 0);
    ss::complete_round(pair, s, 24, 24);
    ss::start_new_season(pair, s);
    const std::string one = pair.team("haas_26")->seats[0], two = pair.team("haas_26")->seats[1];
    auto together = [&](int year) {
        ss::State p = pair;
        std::erase_if(p.history, [&](const ss::Move &m) { return m.driver == one || m.driver == two; });
        p.history.push_back({p.year - 1, 24, two, "renault_26", "haas_26", "transfer"});
        p.rivalries = {{std::min(one, two), std::max(one, two), "mates", 1, year}};
        ss::complete_round(p, s, 6, 24);
        int n = 0;
        for (const auto &[key, when] : p.recalled)
            n += key.rfind("mates|", 0) == 0;
        return n;
    };
    check(together(pair.year - 1) == 1 && together(pair.year) == 0, "two rivals share a garage: told when they were rivals before it, and only then");

    // over a hundred careers: one a round at most, a few a season, nothing twice in three seasons, and every one true
    std::map<int, int> a_season;
    int seasons = 0, sum = 0, crowded = 0, repeated = 0, untrue = 0;
    size_t biggest = 0;
    for (uint64_t seed = 1; seed <= 100; ++seed) {
        ss::State c = career(seed * 911, seed % 2 ? "williams_26" : "mclaren_26", seed % 3 ? 0.0f : 84.0f, 3);
        std::map<std::string, int> when;
        int last = 0;
        for (int y = 0; y < 6; ++y) {
            int here = 0;
            std::map<int, int> rounds;
            for (int r = 1; r <= 24; ++r) {
                ss::complete_round(c, s, r, 24);
                for (const ss::NewsItem &n : c.news)
                    if (n.id > last) {
                        last = n.id;
                        if (n.kind != "memory")
                            continue;
                        ++here;
                        crowded += ++rounds[n.round] > 1;
                        untrue += !c.driver(n.driver) || (!n.from.empty() && (!c.team(n.from) || n.from == n.to));
                    }
            }
            std::map<std::string, int> now;
            for (const auto &[key, year] : c.recalled)
                if (year == c.year && key.rfind("whole|", 0) != 0 && key.rfind("promise|", 0) != 0) {
                    repeated += when.count(key) && year - when[key] <= 2;
                    now[key] = year;
                }
            for (const auto &[key, year] : now)
                when[key] = year;
            if (y > 0) {
                ++a_season[here];
                ++seasons;
                sum += here;
            }
            ss::start_new_season(c, s);
            if (y == 2)
                c = again(c);
        }
        biggest = std::max(biggest, c.recalled.size());
    }
    std::printf("  stories a season after the first:");
    for (const auto &[n, times] : a_season)
        std::printf(" %d: %d", n, times);
    std::printf(", %.2f on average; recalled holds %zu at most\n", static_cast<double>(sum) / seasons, biggest);
    check(crowded == 0, "one a round at most");
    check(repeated == 0, "the same memory never twice in three seasons");
    check(untrue == 0, "each with its driver and its teams");
    check(sum >= 2 * seasons && sum <= 6 * seasons && a_season.rbegin()->first <= 6, "two to six a season on average, six at most");
}

static void other_careers()
{
    std::printf("memory: the real seasons, and a career where only the game moves the drivers\n");
    const ss::Settings s = quiet();
    ss::State st = career(6, "williams_26", 0, 2);
    ss::RealSeason now, next;
    now.year = 2018;
    next.year = 2019;
    for (const ss::Team &t : st.teams)
        now.grid[t.id] = next.grid[t.id] = t.seats;
    now.names["haas_26"] = {"First Name", "FST"};
    next.names["haas_26"] = {"Second Name", "SND"};
    now.grid["haas_26"] = {"real_veteran", "real_other"};
    next.grid["haas_26"] = {"real_rookie", "real_other"};
    ss::RealContext ctx;
    ctx.people = {{"real_veteran", {"Old Hand", "italy", 1990}}, {"real_rookie", {"New Man", "italy", 1999}}, {"real_other", {"Other Man", "italy", 1994}}};
    ctx.earlier = {"real_veteran", "real_other"};
    ctx.later = {"real_veteran"};
    st.year = 2018;
    ss::real_season(st, now, &next, ctx);
    int out_of_place = 0;
    auto play = [&] {
        for (int r = 1; r <= 24; ++r)
            ss::complete_round(st, s, r, 24);
        for (const ss::NewsItem &n : st.news)
            out_of_place += n.kind == "feud" || (n.kind == "memory" && n.driver == "real_veteran");
    };
    play();
    check(!has(st, "real_veteran", "debut") && !has(st, "real_other", "debut"), "who was already there has no first race");
    check(has(st, "real_veteran", "left") && ss::milestone_title({}, st, *st.driver("real_veteran"), *has(st, "real_veteran", "left")) == "Out at First Name",
          "who lost his seat, with the team's name of that year");
    ss::start_new_season(st, s);
    ss::RealSeason after = next;
    after.year = 2020;
    after.names["haas_26"] = {"Third Name", "THD"};
    ss::real_season(st, next, &after, ctx);
    play();
    ss::start_new_season(st, s);
    ss::real_season(st, after, nullptr, ctx);
    const ss::Milestone *m = has(st, "real_rookie", "debut");
    check(m && m->year == 2019 && ss::milestone_line({}, st, *st.driver("real_rookie"), *m) == "With Second Name, in round 1.", "and the newcomer's first race");
    check(out_of_place == 0, "nothing invented about what real people felt or did next");

    ss::State mine = career(7, "williams_26", 80, 2);
    mine.observer = true;
    int wrong = 0;
    for (int y = 0; y < 4; ++y) {
        for (int r = 1; r <= 24; ++r)
            ss::complete_round(mine, s, r, 24);
        ss::start_new_season(mine, s);
    }
    int titles = 0;
    for (const auto &[id, d] : mine.drivers)
        for (const ss::Milestone &x : d.milestones) {
            wrong += x.kind == "sacked" || x.kind == "left";
            titles += x.kind == "title";
        }
    check(wrong == 0 && titles == 4, "an observed market sacks nobody, and has its champions");
}

static void the_word()
{
    std::printf("memory: the press and the player's word\n");
    ss::Settings s;
    auto asked = [&](bool with_boss, int choice) {
        s.boss = with_boss;
        ss::State st = career(3, "williams_26", 80, 2);
        st.round = 5;
        ss::promised(st, "stay", "williams_26");
        ss::trust(st, 0, "start", "");
        check(!ss::promise_to_ask(st), "not the day he said it");
        for (int r = 6; r < 22 && !(st.press && st.press->topic == "promise"); ++r) {
            st.press.reset();
            ss::complete_round(st, s, r, 24);
        }
        if (check(st.press && st.press->topic == "promise", "the press ask about it later"); !st.press)
            return st;
        st = again(st);
        check(st.press->answers.size() == 3 && st.press->question.find("Williams") != std::string::npos && !ss::promise_to_ask(st), "with three answers, and once");
        st.me.boss.trust = 50;
        ss::answer_press(st, s, choice);
        return st;
    };
    ss::State kept = asked(true, 0), back = asked(true, 1), silent = asked(true, 2), no_boss = asked(false, 1);
    check(kept.me.boss.trust == 53 && kept.me.promises[0].state == "open", "standing by it earns trust, and he is still bound by it");
    check(back.me.boss.trust == 42 && back.me.promises[0].state == "broken" && back.player_loyalty == -1, "taking it back costs trust and ends it");
    check(silent.me.boss.trust == 48 && silent.me.promises[0].state == "open", "silence costs a little");
    check(no_boss.team_comfort == -1 && no_boss.me.boss.trust == 50, "with the boss off, the old scale moves");
    // without a promise, the market's draws are the ones they were
    ss::State a = career(8, "williams_26", 80, 2), b = a;
    ss::promised(b, "stay", "haas_26"); // of another team: not something to ask
    for (int r = 1; r <= 20; ++r) {
        ss::complete_round(a, quiet(), r, 24);
        ss::complete_round(b, quiet(), r, 24);
    }
    check(a.rng == b.rng && a.press.has_value() == b.press.has_value(), "no promise to ask about, no draw more");
}

} // namespace mem

static void memory_tests()
{
    mem::milestones();
    mem::begins_late();
    mem::recycled();
    mem::rivalries();
    mem::renamed();
    mem::recalls_true();
    mem::other_careers();
    mem::the_word();
}
