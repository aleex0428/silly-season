// 1.4.0, growth.inl: Silly Season's own drivers. Only what the engine shows is used, so a test can't lean on its insides.

namespace growth {

static float model(const ss::Driver &d) { return 0.40f * d.pace + 0.25f * d.racecraft + 0.20f * d.awareness + 0.15f * d.experience; }

static void play(ss::State &st, const ss::Settings &s)
{
    for (int r = st.round + 1; r <= 24; ++r) {
        ss::complete_round(st, s, r, 24);
        ss::take_pending(st);
        st.press.reset();
    }
}

static std::string person(const ss::Driver &d) { return d.id + "/" + std::to_string(d.born) + "/" + d.name; }

// the first own driver of a career, made if there is none yet
static ss::Driver *own(ss::State &st, const ss::Settings &s)
{
    ss::season_preview(st, s);
    for (auto &[id, d] : st.drivers)
        if (d.regen && !d.retired && d.team.empty())
            return &d;
    return nullptr;
}

// puts him in a team's car, for as long as the test needs
static void hire(ss::State &st, ss::Driver &d, const std::string &team, int seat, int until)
{
    ss::Team &t = *st.team(team);
    if (ss::Driver *out = st.driver(t.seats[static_cast<size_t>(seat)])) {
        out->team.clear();
        out->seat = -1;
        out->contract = 0;
    }
    if (ss::Team *old = st.team(d.team))
        old->seats[static_cast<size_t>(d.seat)].clear();
    t.seats[static_cast<size_t>(seat)] = d.id;
    d.team = team;
    d.seat = seat;
    d.contract = until;
    d.salary = 1;
}

static void rate(ss::Driver &d, float now, float peak, int age, int year)
{
    d.pace = d.racecraft = d.awareness = now;
    d.pace_peak = d.racecraft_peak = d.awareness_peak = peak;
    d.experience_peak = 80;
    d.born = year - age;
}

// each winter's driving (without the experience) of a driver of that arc in a good car
static std::map<int, float> life(int arc, float now, float peak, int from, int to, float *most = nullptr)
{
    ss::Settings s;
    s.midseason = false;
    ss::State st = career(77, "williams_26", 80, 9);
    ss::Driver *d = own(st, s);
    const std::string id = d->id;
    rate(*d, now, peak, from, st.year);
    d->arc = arc;
    std::map<int, float> out{{from, now}};
    for (int age = from; age < to; ++age) {
        d = st.driver(id);
        if (d->team != "ferrari_26")
            hire(st, *d, "ferrari_26", 0, st.year + 20);
        d->wants_out = false;
        d->contract = st.year + 20;
        d->clause_rank = 0;
        play(st, s);
        d->retiring = false; // the test wants to see him old
        const std::array<float, 4> was = {d->pace, d->racecraft, d->awareness, d->experience};
        st.next_grid["ferrari_26"][0] = id;
        ss::start_new_season(st, s);
        d = st.driver(id);
        const std::array<float, 4> is = {d->pace, d->racecraft, d->awareness, d->experience};
        for (size_t i = 0; i < 4 && most; ++i)
            *most = std::max(*most, std::abs(is[i] - was[i]));
        out[d->age(st.year)] = (d->pace + d->racecraft + d->awareness) / 3.0f;
    }
    return out;
}

static void arcs()
{
    std::printf("growth: the four arcs\n");
    ss::Settings s;
    // the shares, over everyone born in 120 careers
    std::map<int, int> n;
    int born = 0;
    for (uint64_t seed = 1; seed <= 120; ++seed) {
        ss::State st = career(seed, "williams_26", 80, 9);
        for (int y = 0; y < 8; ++y) {
            st.talents_year = 0;
            ss::season_preview(st, s);
            for (const auto &[id, d] : st.drivers)
                if (d.regen && d.born >= st.year - 19 && d.seasons == 0 && st.year - d.born <= 19 && st.talents_year == st.year && d.arc) {
                    ++n[d.arc];
                    ++born;
                }
            ++st.year;
        }
    }
    auto share = [&](int arc) { return 100.0 * n[arc] / std::max(1, born); };
    std::printf("       %d drivers: early %.0f%%, steady %.0f%%, late %.0f%%, never %.0f%%\n", born, share(1), share(2), share(3), share(4));
    check(born > 500 && std::abs(share(1) - 25) < 5 && std::abs(share(2) - 40) < 5 && std::abs(share(3) - 20) < 5 && std::abs(share(4) - 15) < 5,
          "the arcs come out about 25, 40, 20 and 15 in a hundred");

    float most = 0;
    auto early = life(1, 70, 90, 19, 37, &most), steady = life(2, 66, 90, 19, 37, &most), late = life(3, 64, 90, 19, 37, &most),
         never = life(4, 66, 90, 19, 30, &most);
    for (const auto &[name, l] : {std::pair{"early", &early}, {"steady", &steady}, {"late", &late}, {"never", &never}}) {
        std::printf("       %-6s", name);
        for (const auto &[age, v] : *l)
            std::printf(" %d:%.0f", age, v);
        std::printf("\n");
    }
    check(early[23] >= 86, "an early one is close to his ceiling at 23");
    check(steady[23] < early[23] - 4 && steady[27] >= 87, "a steady one gets there at 26 or 27");
    check(late[24] <= 75 && late[28] >= 85 && late[28] - late[24] >= 12, "a late one looks ordinary at 24 and takes off after");
    check(never[29] <= 80 && never[29] >= 70 && never[29] - never[24] < 4, "one who never makes it stops half-way");
    check(steady[32] - steady[36] >= 2 && steady[36] >= 70, "from 33 they fade, little by little");
    check(most <= 5.001f && most > 3, "no rating moves more than 5 points in a winter");
}

static void four_ways()
{
    std::printf("growth: with the old progression option on and off\n");
    float gain[2][2];
    std::map<std::string, std::array<float, 4>> after[2][2];
    std::vector<ss::RatingChange> told[2][2];
    bool told_right = true;
    for (int growth = 0; growth < 2; ++growth)
        for (int old = 0; old < 2; ++old) {
            ss::Settings s;
            s.midseason = false;
            s.talent_growth = growth;
            s.progression = old;
            ss::State st = career(5, "williams_26", 80, 9);
            ss::Driver *d = own(st, s);
            const std::string id = d->id;
            rate(*d, 65, 85, 22, st.year);
            d->experience = 40;
            d->arc = growth ? 2 : 0;
            hire(st, *d, "ferrari_26", 0, st.year + 5);
            play(st, s);
            const float was = model(*st.driver(id));
            ss::start_new_season(st, s, &told[growth][old]);
            gain[growth][old] = model(*st.driver(id)) - was;
            for (const auto &[who, x] : st.drivers)
                if (x.regen)
                    after[growth][old][who] = {x.pace, x.racecraft, x.awareness, x.experience};
            // what goes to the game is what the market keeps, once a driver, and only for those with a seat
            std::map<std::string, ss::RatingChange> kept;
            for (const ss::RatingChange &c : ss::talent_ratings(st))
                kept[c.driver] = c;
            std::set<std::string> once;
            for (const ss::RatingChange &c : told[growth][old])
                told_right = told_right && once.insert(c.driver).second && kept.count(c.driver) && kept[c.driver].pace == c.pace &&
                             kept[c.driver].experience == c.experience && kept[c.driver].racecraft == c.racecraft && kept[c.driver].awareness == c.awareness;
            if (growth)
                told_right = told_right && once.count(id);
        }
    std::printf("       a winter at 22 in a Ferrari: %.1f off/off, %.1f off/old, %.1f on/off, %.1f on/old\n", gain[0][0], gain[0][1], gain[1][0], gain[1][1]);
    check(gain[0][0] == 0 && gain[0][1] > 1, "without it, as before: he only grows with the old option");
    check(gain[1][0] > 2 && after[1][0] == after[1][1], "with it, the old option changes nothing for them: they never grow twice");
    check(told[0][0].empty() && told_right, "the game gets each of them once, with the market's own numbers");
}

static void nineteen_at_the_top()
{
    std::printf("growth: signed by a top team at 19\n");
    ss::Settings s;
    s.midseason = false;
    bool fine = true;
    for (int arc = 1; arc <= 4; ++arc) {
        ss::State st = career(9, "williams_26", 80, 9);
        ss::Driver *d = own(st, s);
        const std::string id = d->id;
        rate(*d, 72, 93, 19, st.year);
        d->arc = arc;
        hire(st, *d, "mclaren_26", 1, st.year + 6);
        for (int y = 0; y < 5; ++y) {
            const float was = model(*st.driver(id));
            play(st, s);
            ss::start_new_season(st, s);
            const float is = model(*st.driver(id));
            fine = fine && is >= was - 0.01f && is - was <= 5.001f && is < 94;
        }
    }
    check(fine, "whatever his arc, he grows step by step and never past his ceiling");
}

static void from_1_3()
{
    std::printf("growth: a career saved by 1.3.x\n");
    ss::Settings old;
    old.talent_growth = old.offers = old.boss = false;
    ss::State st = career(21, "williams_26", 80, 20);
    ss::season_preview(st, old);
    for (int y = 0; y < 7; ++y) {
        play(st, old);
        ss::start_new_season(st, old);
    }
    // one of them is 27 and races, another without a seat too
    ss::Driver *racing = nullptr, *waiting = nullptr;
    for (auto &[id, d] : st.drivers)
        if (d.regen && !d.retired)
            (d.team.empty() ? waiting : racing) = &d;
    check(racing && waiting, "it has some of ours already, racing and waiting");
    if (!racing || !waiting)
        return;
    racing->born = waiting->born = st.year - 27;
    racing->contract = st.year + 3;
    const std::string who = person(*racing);
    ss::State back;
    std::string text = ss::dump_save(ss::to_json(st));
    check(text.find("\"arc\"") == std::string::npos, "the old save says nothing of arcs");
    check(ss::from_json(back, json::parse(text, nullptr)), "it loads");
    std::map<std::string, std::array<float, 4>> was;
    for (const auto &[id, d] : back.drivers)
        if (d.regen)
            was[person(d)] = {d.pace, d.racecraft, d.awareness, d.experience};
    ss::Settings s;
    play(back, s);
    ss::start_new_season(back, s);
    float most = 0;
    bool drawn = true;
    std::map<std::string, int> arcs;
    for (const auto &[id, d] : back.drivers)
        if (auto it = was.find(person(d)); d.regen && it != was.end()) {
            const std::array<float, 4> is = {d.pace, d.racecraft, d.awareness, d.experience};
            for (size_t i = 0; i < 4; ++i)
                most = std::max(most, std::abs(is[i] - it->second[i]));
            drawn = drawn && (d.retired || (d.arc >= 1 && d.arc <= 4));
            arcs[person(d)] = d.arc;
        }
    check(arcs.count(who) > 0, "the one who was 27 and racing goes on");
    check(drawn && most <= 5.001f, "each gets his arc, and nobody jumps: 5 points at most");
    play(back, s);
    ss::start_new_season(back, s);
    bool same = true;
    for (const auto &[id, d] : back.drivers)
        if (auto it = arcs.find(person(d)); it != arcs.end())
            same = same && (d.arc == it->second || d.retired);
    check(same, "and keeps it");
}

static void saved_and_loaded()
{
    ss::Settings s;
    ss::State a = career(31, "williams_26", 80, 20);
    ss::season_preview(a, s);
    for (int y = 0; y < 4; ++y) {
        play(a, s);
        ss::start_new_season(a, s);
    }
    ss::State b;
    ss::from_json(b, json::parse(ss::dump_save(ss::to_json(a)), nullptr));
    b.player_name = a.player_name;
    for (ss::State *st : {&a, &b}) {
        play(*st, s);
        ss::start_new_season(*st, s);
    }
    check(ss::dump_save(ss::to_json(a)) == ss::dump_save(ss::to_json(b)), "a career saved and loaded goes on exactly the same");
}

static void long_careers()
{
    std::printf("growth: ten and twenty seasons\n");
    int empty_before = 0;
    for (int rows : {0, 2, 1}) { // 1, 2: with the game's rows known, only the drivers it takes can race; 2: without the growth
        ss::Settings s;
        s.talent_growth = rows != 2;
        int empty = 0, first_empty = 99, seasons = 0, born = 0, dry = 0, dry_run = 0, worst_run = 0, twice = 0, stars = 0, shared = 0, unseatable = 0, left = 0, wrong_left = 0;
        size_t most_free = 0, first_free = 0;
        float low = 100, high = 0;
        for (uint64_t seed = 1; seed <= 6; ++seed) {
            ss::State st = career(seed * 101, "williams_26", 80, 30);
            ss::season_preview(st, s);
            std::set<std::string> known;
            std::map<std::string, std::string> name_of;
            for (int y = 0; y < 20; ++y, ++seasons) {
                int now = 0;
                size_t free = 0;
                for (const auto &[id, d] : st.drivers) {
                    if (d.regen && known.insert(person(d)).second) {
                        ++now;
                        stars += d.potential() >= 89.4f;
                        // nobody on the grid, and none of ours, has his first name
                        const std::string first = d.name.substr(0, d.name.find(' '));
                        for (const auto &[other, o] : st.drivers)
                            if (other != id && (!o.team.empty() || (o.regen && !o.retired)) && (" " + o.name).find(" " + first + " ") != std::string::npos)
                                ++shared;
                        if (d.age(st.year) > 19 || d.seasons || d.titles || d.c_starts || d.game_overall > 0)
                            ++twice;
                        for (const ss::Move &m : st.history)
                            twice += m.driver == id;
                    }
                    free += d.team.empty() && !d.retired;
                    if (d.regen)
                        for (float v : {d.pace, d.racecraft, d.awareness, d.experience}) {
                            low = std::min(low, v);
                            high = std::max(high, v);
                        }
                }
                born += now;
                dry += now == 0;
                dry_run = now ? 0 : dry_run + 1;
                worst_run = std::max(worst_run, dry_run);
                if (y == 0)
                    first_free = std::max(first_free, free);
                most_free = std::max(most_free, free);
                std::map<std::string, int> seats;
                for (const ss::Team &t : st.teams)
                    if (t.active)
                        for (const std::string &who : t.seats) {
                            empty += who.empty();
                            if (who.empty())
                                first_empty = std::min(first_empty, y + 1);
                            twice += !who.empty() && ++seats[who] > 1;
                        }
                if (rows) {
                    st.game_rows_known = true;
                    st.game_seatable.clear();
                    for (const auto &[id, d] : st.drivers)
                        if (!d.team.empty() || d.kind == "f1" || d.kind == "pool" || (d.regen && d.id.size() % 2))
                            st.game_seatable.insert(id);
                }
                const std::set<std::string> seatable = st.game_seatable;
                play(st, s);
                for (const auto &[id, d] : st.drivers) // those who make room for the next ones: never a boy, nor a star
                    if (d.regen && d.retiring && d.exit_reason == "quiet") {
                        ++left;
                        wrong_left += d.age(st.year) < 26 || d.overall() > 87 || d.seasons < 3;
                    }
                ss::start_new_season(st, s);
                if (rows)
                    for (const ss::Team &t : st.teams)
                        for (const std::string &who : t.seats)
                            unseatable += !who.empty() && !seatable.count(who);
            }
        }
        if (rows == 2) {
            empty_before = empty;
            std::printf("       the game's rows, as before: %d empty seats, the first in season %d\n", empty, first_empty);
            continue;
        }
        std::printf("       %s: %d seasons, %.2f born a year (%d without, %d in a row at most), %d stars, %zu free at most (%zu at the start), ratings %.0f-%.0f\n",
                    rows ? "the game's rows" : "all of them", seasons, static_cast<double>(born) / seasons, dry, worst_run, stars, most_free, first_free, low, high);
        if (empty || twice)
            std::printf("       empty seats %d, the first in season %d; twice or left over %d\n", empty, first_empty, twice);
        check(empty <= empty_before && twice == 0, "every seat has a driver (or as many as before), nobody sits in two, and the new ones carry nothing of the driver before");
        check(born >= seasons && worst_run <= 5, "new drivers keep coming");
        check(wrong_left == 0 && (rows || left > 0), "when there is no place for them somebody makes room, and never a boy or a star (" + std::to_string(left) + " did)");
        check(most_free <= first_free + 2, "and the free ones don't pile up");
        check(low >= 30 && high <= 99, "the ratings stay where they belong");
        check(shared == 0, "no new driver shares a first name with the grid or with another of ours");
        check(stars >= seasons / 6, "every two or three seasons one is born with a ceiling of 90 to 94 (while there are places)");
        if (rows)
            check(unseatable == 0, "only drivers the game takes get a seat");
    }
}

static void what_shows()
{
    std::printf("growth: what the panel shows\n");
    ss::Settings s;
    // the same boy with each arc: the ceiling on the card is the same until he is 28
    bool same = true;
    for (int age = 20; age <= 27; ++age) {
        std::set<int> shown;
        for (int arc = 1; arc <= 4; ++arc) {
            ss::State st = career(3, "williams_26", 80, 9);
            ss::Driver *d = own(st, s);
            const std::string id = d->id;
            rate(*d, 70, 88, age, st.year);
            d->arc = arc;
            hire(st, *d, "ferrari_26", 0, st.year + 5);
            play(st, s);
            ss::start_new_season(st, s);
            shown.insert(static_cast<int>(std::lround(st.driver(id)->potential())));
        }
        same = same && shown.size() == 1;
    }
    check(same, "the ceiling on his card doesn't tell his arc");
    // the game's row of a driver of ours can still hold last winter's numbers when the game reads it
    ss::State st = career(3, "williams_26", 80, 9);
    ss::Driver *d = own(st, s);
    const float pace = d->pace;
    ss::observe_rating(st, d->id, 3, 51);
    check(d->pace == pace, "what the game still has in his row doesn't undo a winter");
    d->game_overall = 61; // read before he was one of ours
    play(st, s);
    ss::start_new_season(st, s);
    check(st.driver(d->id)->overall() == model(*st.driver(d->id)) + st.driver(d->id)->rating_shift, "and an old reading doesn't hide it");
    ss::observe_rating(st, "lando_norris", 3, 91);
    check(st.driver("lando_norris")->pace == 91, "the game's own drivers are read as before");
}

static void where_not()
{
    ss::Settings s;
    for (const char *mode : {"My Team", "a single season", "a real season"}) {
        std::string end[2];
        for (int on = 0; on < 2; ++on) {
            s.talent_growth = on;
            ss::State a = career(12, "williams_26", 80, 9);
            a.observer = std::string(mode) == "My Team";
            a.single = std::string(mode) == "a single season";
            a.real = std::string(mode) == "a real season";
            ss::season_preview(a, s);
            for (int y = 0; y < 3; ++y) {
                play(a, s);
                ss::start_new_season(a, s);
            }
            end[on] = ss::dump_save(ss::to_json(a));
        }
        check(end[0] == end[1], std::string("in ") + mode + " nothing changes");
    }
    s.talent_growth = true;
    // the player's ratings are the game's, whoever he plays
    ss::State st = career(12, "williams_26", 80, 9);
    ss::Driver *d = own(st, s);
    const std::string id = d->id;
    rate(*d, 65, 85, 22, st.year);
    hire(st, *d, "williams_26", 0, st.year + 5);
    st.player = id;
    play(st, s);
    ss::start_new_season(st, s);
    check(st.driver(id) && st.driver(id)->pace == 65, "nor the player, if he drives as one of them");
}

static void stories()
{
    std::printf("growth: the stories\n");
    ss::Settings s;
    s.midseason = false;
    auto of = [](const ss::State &st, const std::string &id) {
        return static_cast<int>(std::count_if(st.news.begin(), st.news.end(), [&](const ss::NewsItem &x) { return x.kind == "growth" && x.driver == id; }));
    };
    // a late one takes off and passes his team-mate
    {
        ss::State st = career(4, "williams_26", 80, 9);
        ss::Driver *d = own(st, s);
        const std::string id = d->id;
        rate(*d, 80, 93, 24, st.year);
        d->experience = 70;
        d->arc = 3;
        d->seasons = 3;
        hire(st, *d, "haas_26", 0, st.year + 5);
        ss::Driver *mate = st.driver(st.team("haas_26")->seats[1]);
        mate->contract = st.year + 5;
        mate->pace = mate->racecraft = mate->awareness = mate->experience = 80;
        for (int y = 0; y < 3; ++y) {
            play(st, s);
            ss::start_new_season(st, s);
        }
        int n = 0;
        for (const ss::NewsItem &x : st.news)
            if (x.kind == "growth" && x.driver == id && x.official) {
                ++n;
                check(!x.title.empty() && x.body.find(st.driver(id)->name) != std::string::npos && x.to == "haas_26" && x.body.find('%') == std::string::npos, "the leap is told, about him: " + x.title);
            }
        check(n == 1, "once, whatever was said of him before");
    }
    // one who doesn't go on
    {
        ss::State st = career(4, "williams_26", 80, 9);
        ss::Driver *d = own(st, s);
        const std::string id = d->id;
        rate(*d, 75, 90, 24, st.year);
        d->experience = 94;
        d->arc = 4;
        d->seasons = 3;
        hire(st, *d, "haas_26", 0, st.year + 5);
        for (int y = 0; y < 3; ++y) {
            play(st, s);
            ss::start_new_season(st, s);
        }
        check(of(st, id) == 1, "a career that stops is told once");
    }
    // his first title, and only the first
    {
        ss::State st = career(4, "williams_26", 80, 9);
        ss::Driver *d = own(st, s);
        const std::string id = d->id;
        rate(*d, 98, 98, 26, st.year);
        d->experience = 98;
        d->arc = 2;
        hire(st, *d, "mclaren_26", 1, st.year + 5);
        st.team("mclaren_26")->performance = 98;
        int titles = 0, told = 0;
        for (int y = 0; y < 2; ++y) {
            play(st, s);
            titles = st.driver(id)->titles;
            told = of(st, id);
            if (y == 0)
                check(titles == 1 && told == 1, "his first title is told when the season closes");
            ss::start_new_season(st, s);
        }
        check(titles == 2 && told == 1, "the second one isn't a first");
    }
}

// the measure the design asks for, small: the scratch program does the 600 seasons
static void titles()
{
    std::printf("growth: who wins\n");
    int won[2] = {0, 0}, seasons = 0;
    for (int on = 0; on < 2; ++on) {
        ss::Settings s;
        s.talent_growth = on;
        for (uint64_t seed = 1; seed <= 24; ++seed) {
            ss::State st = career(seed * 7919 + 13, "renault_26", 80, 30);
            ss::season_preview(st, s);
            for (int y = 1; y <= 10; ++y) {
                play(st, s);
                if (y >= 8) {
                    seasons += on;
                    for (const ss::State::Award &a : st.awards)
                        if (a.year == st.year && a.key == "champion")
                            won[on] += st.driver(a.who) && st.driver(a.who)->regen;
                }
                ss::start_new_season(st, s);
            }
        }
    }
    std::printf("       titles of ours from the 8th season on: %d of %d (%d without it)\n", won[1], seasons, won[0]);
    check(won[0] <= 1 && won[1] * 100 >= seasons * 5 && won[1] * 100 <= seasons * 33, "they win now and then, and don't take over");
}

} // namespace growth

static void growth_tests()
{
    growth::arcs();
    growth::four_ways();
    growth::nineteen_at_the_top();
    growth::from_1_3();
    growth::saved_and_loaded();
    growth::long_careers();
    growth::what_shows();
    growth::where_not();
    growth::stories();
    growth::titles();
}
