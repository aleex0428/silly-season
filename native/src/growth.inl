// 1.4.0: how Silly Season's own drivers get better and worse (plan-ss-1.4.0, player.hpp has the data).
// Its own draws come from side_rng() or from the driver himself, never from the market's shared one.
//
// Each of them has an arc, drawn at birth and never shown: how far below his ceiling he should be at each age. A winter
// takes him some of the way there, more the more he raced and the better his car, and never more than kWinterMost points.

constexpr float kWinterMost = 5.0f; // no rating moves more in a winter
constexpr int kPatience = 28;       // without a seat, his place goes to a new driver from this age
constexpr int kFadeFrom = 33;
enum Arc { kEarly = 1, kSteady, kLate, kNever };

// whether this career's own drivers develop: not where only the game (My Team, a single season) or the real seasons decide
bool growth_on(const State &st, const Settings &s)
{
    return s.talent_growth && !st.real && !st.single && !st.observer;
}

// one of ours whom the market develops (the player's ratings are the game's, whoever he is)
bool grows_himself(const State &st, const Settings &s, const Driver &d)
{
    return d.regen && d.id != st.player && growth_on(st, s);
}

// his own sequence: the same person, the same draw, however late it is made (his game row is used again: born tells them apart)
Rng own_rng(const State &st, const Driver &d, uint64_t salt)
{
    return Rng(mix(mix(st.seed, hash_str(d.id)), static_cast<uint64_t>(d.born) ^ salt));
}

int arc_of(const State &st, const Driver &d)
{
    if (d.arc >= kEarly && d.arc <= kNever)
        return d.arc;
    const double x = own_rng(st, d, 0xa7cull).uniform();
    return x < 0.25 ? kEarly : x < 0.65 ? kSteady : x < 0.85 ? kLate : kNever;
}

// how far below his ceiling his driving should be at that age (17 to 29)
float still_to_come(int arc, int age)
{
    static constexpr float gap[4][13] = {
        // 17   18    19    20    21    22    23    24    25    26    27    28    29
        {28.0f, 23.0f, 18.0f, 13.0f, 8.0f, 4.0f, 1.5f, 0.0f, 0.0f, 0.0f, 0.0f, 0.0f, 0.0f},         // early
        {31.0f, 27.0f, 23.0f, 19.0f, 15.5f, 12.0f, 9.0f, 6.0f, 3.5f, 1.5f, 0.0f, 0.0f, 0.0f},       // steady
        {32.0f, 29.0f, 26.0f, 23.5f, 21.5f, 20.0f, 19.0f, 18.0f, 13.0f, 8.0f, 3.5f, 0.0f, 0.0f},    // late
        {30.0f, 26.0f, 22.0f, 19.0f, 17.0f, 15.5f, 15.0f, 15.0f, 15.0f, 15.0f, 15.0f, 15.0f, 15.0f}, // never makes it
    };
    return gap[arc - 1][std::clamp(age, 17, 29) - 17];
}

// the last age he takes big steps at; after it, only what is left, little by little
int grows_until(int arc) { return arc == kEarly ? 24 : arc == kSteady ? 27 : arc == kLate ? 28 : 23; }

// every two or three seasons one is born to win titles
bool star_year(const State &st)
{
    Rng r(mix(st.seed, 0x57a2ull));
    int y = 2024;
    while (y < st.year)
        y += r.range(2, 3);
    return y == st.year;
}

// --- the drivers who are born ----------------------------------------------------------------------------

// without a seat, he still waits for his chance (or for another one): his place isn't free
bool growth_waits(const State &st, const Driver &d)
{
    return d.age(st.year) < kPatience || (d.last_raced > 0 && d.last_raced >= st.year - 2) || reserve_team_of(st, d.id);
}

// The game has few places for new drivers (20). When too few are free, those who wait with the least ahead of them give up
void growth_make_room(State &st, std::vector<Driver *> &pool, size_t want)
{
    if (pool.size() >= want)
        return;
    std::vector<std::pair<float, Driver *>> waiting;
    for (auto &[id, d] : st.drivers) {
        if (!d.regen || !d.team.empty() || d.retired || d.contract != 0 || d.age(st.year) < 22 || d.name_keys.size() != 2 || id == st.player ||
            st.shielded(id) || std::find(pool.begin(), pool.end(), &d) != pool.end() ||
            std::any_of(st.standins.begin(), st.standins.end(), [&](const State::Standin &sb) { return sb.in == id; }))
            continue;
        float hope = d.potential() - 1.5f * static_cast<float>(std::max(0, d.age(st.year) - 22));
        if (arc_of(st, d) == kLate && d.age(st.year) < kPatience)
            hope += 8.0f; // nobody knows, but a late one would never show it otherwise
        if (d.last_raced >= st.year - 1)
            hope += 8.0f;
        waiting.push_back({hope, &d});
    }
    std::stable_sort(waiting.begin(), waiting.end(), [](const auto &a, const auto &b) { return a.first < b.first; });
    for (const auto &[hope, d] : waiting) {
        if (pool.size() >= want)
            break;
        pool.push_back(d);
    }
}

std::vector<std::string> name_words(const std::string &name)
{
    std::vector<std::string> out(1);
    for (char c : name)
        if (c == ' ' || c == '-')
            out.emplace_back();
        else
            out.back() += static_cast<char>(std::tolower(static_cast<unsigned char>(c)));
    std::erase(out, std::string());
    return out;
}

// a first name nobody on the grid has, nor any other of ours who is still around; `first` when it is free
std::string growth_first_name(const State &st, const Driver &d, const std::string &first, const std::string &last, const std::set<std::string> &used)
{
    std::set<std::string> taken; // every word of a name but the surname: "Andrea Kimi" is two
    for (const auto &[id, o] : st.drivers)
        if (id != d.id && (!o.team.empty() || (o.regen && !o.retired))) {
            const std::vector<std::string> words = name_words(o.name);
            taken.insert(words.begin(), words.empty() ? words.end() : words.end() - 1);
        }
    auto free = [&](const std::string &name) { return !taken.count(name_words(name)[0]) && !used.count(name + " " + last); };
    if (free(first))
        return first;
    const uint64_t from = side_rng(st, hash_str(d.id) ^ 0xf125ull).next() % 1000;
    for (uint64_t k = 0; k < 24; ++k)
        if (std::string name = names::first(d.nat, d.female, from + k); free(name))
            return name;
    for (uint64_t k = 0; k < 24; ++k)
        if (std::string name = names::spare(d.nat, d.female, from + k); free(name))
            return name;
    return first;
}

// The game never tells us his rating (his row held another driver's): what was read for that one goes, and he is put on the
// same scale as everybody else the game doesn't rate (calibrate_ratings)
void own_scale(const State &st, Driver &d)
{
    d.focus = 0;
    if (d.game_overall <= 0)
        return;
    d.game_overall = 0;
    for (const auto &[id, o] : st.drivers)
        if (o.game_overall <= 0 && id != d.id) {
            d.rating_shift = o.rating_shift;
            return;
        }
}

// a new driver takes the place of one who left: nothing of that one is his
void growth_born(State &st, Driver &d, const std::string &was, bool first_of_the_year)
{
    // what the paddock tells of the one before stays under his name, not under the new one's card
    for (Move &m : st.history)
        if (m.driver == d.id)
            m.driver = was;
    for (State::Award &a : st.awards)
        if (a.who == d.id)
            a.who = a.name;
    for (NewsItem &n : st.news)
        if (n.driver == d.id)
            n.driver = was;
    for (Team &t : st.teams)
        if (t.reserve == d.id)
            t.reserve.clear();
    for (auto &[id, o] : st.drivers)
        std::erase(o.feuds, d.id);
    std::erase_if(st.recalled, [&](const auto &x) { return x.first.ends_with("|" + d.id); });
    own_scale(st, d);
    d.last_raced = 0;
    d.away.clear();
    d.exit_reason.clear();
    d.c_starts = d.c_wins = d.c_podiums = d.c_points = d.titles = 0;
    d.values.clear();
    d.values_last.clear();
    d.last_value = d.trend = 0;

    d.arc = 0;
    d.arc = arc_of(st, d);
    d.experience = std::max(d.experience, 30.0f);
    Rng r = own_rng(st, d, 0xb02ull);
    float ahead = 0;
    if (first_of_the_year && star_year(st)) {
        // a ceiling of 90 to 94 overall, as the panel shows it
        ahead = 5.0f; // and it shows early on
        const float top = 90.0f + static_cast<float>(r.uniform() * 4.0);
        d.experience = std::max(d.experience, 45.0f); // as the game rates the best juniors
        d.experience_peak = 88;
        const float each = (top - 0.15f * d.experience_peak) / 0.85f;
        const float a = static_cast<float>(r.normal()), b = static_cast<float>(r.normal());
        d.racecraft_peak = clampf(each + a, 80, 98);
        d.awareness_peak = clampf(each + b, 80, 98);
        d.pace_peak = clampf((0.85f * each - 0.25f * d.racecraft_peak - 0.20f * d.awareness_peak) / 0.40f, 80, 98);
    }
    // as good as his age and his arc say, give or take
    const float gap = still_to_come(d.arc, d.age(st.year)) + static_cast<float>(r.normal() * 2.0) - ahead;
    auto start = [&](float &v, float peak) { v = std::max(v, clampf(peak - gap, 45, 80)); };
    start(d.pace, d.pace_peak);
    start(d.racecraft, d.racecraft_peak);
    start(d.awareness, d.awareness_peak);
}

// When every place for a new driver is taken by one who races, the next generation would never come: around the summer
// break the one with the least ahead of him decides to leave F1 for another series, and his place is free next winter
void growth_exits(State &st, const Settings &s, int round)
{
    if (!growth_on(st, s) || !s.talents)
        return;
    if (st.game_rows_known && seatable_free(st) <= kMinFreePool / 2)
        return; // the game has hardly anybody left for the seat
    int places = 0, waiting = 0;
    struct Leaver {
        float worth = 0;
        Driver *d = nullptr;
    };
    std::vector<Leaver> racing;
    for (auto &[id, d] : st.drivers) {
        if (d.name_keys.size() != 2 || id == st.player || st.shielded(id) || !d.home.empty())
            continue;
        const Team *t = st.team(d.team);
        if (t && (pick_for(st, id) || kept_by_hand(st, id) || goes_on_by_hand(st, id))) // HOOK manual: he has a seat waiting
            continue;
        if (!t || d.retiring) {
            if (d.regen && !d.retired && !d.retiring)
                waiting += d.age(st.year + 1) >= 22;
            else
                ++places;
            continue;
        }
        const int age = d.age(st.year);
        // nobody leaves a car that wins, nor one the paddock still expects something of
        if (d.regen && age >= 26 && (arc_of(st, d) != kLate || age > kPatience) && d.seasons >= 3 && d.overall() < 86 && t->performance < 84 && !st.locked(*t, d.seat, s) &&
            std::none_of(st.deals.begin(), st.deals.end(), [&](const Deal &x) { return x.driver == id && !x.fake && x.stage >= Stage::agreed && x.stage != Stage::collapsed; }))
            racing.push_back({d.overall() + 1.5f * static_cast<float>(std::max(0, kPatience - age)) + (d.contract > st.year ? 3.0f : 0.0f), &d});
    }
    places += std::max(0, waiting - 2); // two of those who wait will be racing by then
    std::stable_sort(racing.begin(), racing.end(), [](const Leaver &a, const Leaver &b) { return a.worth < b.worth; });
    for (const Leaver &x : racing) {
        if (places++ >= 3)
            return;
        Driver &d = *x.d;
        d.retiring = true;
        d.exit_reason = "quiet";
        for (Deal &deal : st.deals)
            if (deal.driver == d.id && deal.stage != Stage::official)
                deal.stage = Stage::collapsed;
        const int pick = st.next_news_id, age = d.age(st.year), seasons = std::max(d.seasons, 1);
        const std::string team = team_name(st, d.team);
        add_news(st, round, "retirement", [&](text::Lang l) { return text::h_moves_on(l, pick, d.name); },
                 [&](text::Lang l) { return text::moves_on(l, pick, d.name, team, age, seasons); }, true);
        tag_news(st, d.id, "", d.team);
    }
}

// --- every winter ----------------------------------------------------------------------------------------

// how much last season helped him: 0.8 off the F1 grid, up to 1.2 for a full season in a top car
float practice(const State &st, const Driver &d)
{
    const auto raced = std::count_if(d.values_last.begin(), d.values_last.end(), [](float v) { return v > 0; });
    if (raced == 0 || d.last_raced != st.year - 1)
        return 0.8f;
    const Team *car = st.team(d.team);
    for (const Move &m : st.history) // he has moved since: the team he raced for
        if (m.year == st.year - 1 && m.driver == d.id && !m.from.empty() && m.from != m.to)
            if (const Team *t = st.team(m.from))
                car = t;
    const float races = std::min(1.0f, static_cast<float>(raced) / static_cast<float>(std::max(1, st.rounds)));
    return 0.85f + 0.2f * races + 0.15f * clampf(((car ? car->performance : 70.0f) - 70.0f) / 25.0f, -1, 1);
}

// one winter of one driver; how much his overall changed
float growth_winter(const State &st, Driver &d)
{
    const float before = model_overall(d);
    const int age = d.age(st.year);
    const float help = practice(st, d);
    Rng r = own_rng(st, d, 0x317ull + static_cast<uint64_t>(st.year));
    d.arc = arc_of(st, d);
    auto step = [&](float &v, float &peak) {
        const float was = v;
        const float luck = static_cast<float>(r.normal() * 0.5);
        if (age >= kFadeFrom) {
            v -= static_cast<float>(0.3 + r.uniform() * 1.5) * (age >= 36 ? 1.4f : 1.0f);
        } else {
            const float to = peak - still_to_come(d.arc, age);
            const float most = age <= grows_until(d.arc) ? kWinterMost : 1.0f;
            if (to > v)
                v = std::min(std::max(peak, v), v + std::max(0.0f, std::min(most * help, to - v) + luck));
        }
        v = clampf(clampf(v, was - kWinterMost, was + kWinterMost), 30, 99);
        // the ceiling is what the paddock hopes for: from 29 on, for anybody, it comes down to what he shows
        if (age >= 29 && peak > v)
            peak -= (peak - v) / 3.0f;
    };
    step(d.pace, d.pace_peak);
    step(d.racecraft, d.racecraft_peak);
    step(d.awareness, d.awareness_peak);
    // experience comes with the races, whatever the arc
    const bool raced = d.last_raced == st.year - 1;
    if (const float most = raced ? 95.0f : 65.0f; d.experience < most)
        d.experience += std::min({kWinterMost, (most - d.experience) * 0.25f, raced ? 5.0f * std::min(1.0f, help) : 3.0f});
    return model_overall(d) - before;
}

void growth_turned(State &st, const Settings &s, std::vector<RatingChange> *ratings)
{
    if (!growth_on(st, s))
        return;
    struct Told {
        float gain = 0;
        const Driver *d = nullptr;
    } leap, stall;
    for (auto &[id, d] : st.drivers) {
        if (!grows_himself(st, s, d) || d.retired)
            continue;
        own_scale(st, d);
        const float gain = growth_winter(st, d);
        if (d.team.empty())
            continue;
        if (ratings)
            ratings->push_back({d.id, d.experience, d.racecraft, d.awareness, d.pace});
        // the season's stories, one of each at most: the one that shows most
        const Team *t = st.team(d.team);
        const std::string &other = t->seats[static_cast<size_t>(d.seat == 0 ? 1 : 0)];
        const Driver *mate = st.driver(other);
        const int age = d.age(st.year);
        if (gain >= 2.5f && d.overall() >= 80 && d.seasons > 0 && mate && other != st.player && d.overall() > mate->overall() &&
            gain > leap.gain && !st.recalled.count("leap|" + id))
            leap = {gain, &d};
        const float missing = d.potential() - d.overall();
        if (gain < 1.5f && d.seasons >= 2 && age >= 23 && age <= 27 && missing >= 9 && missing > stall.gain && !st.recalled.count("stall|" + id) &&
            !st.recalled.count("leap|" + id))
            stall = {missing, &d};
    }
    const int pick = st.next_news_id;
    for (const Told *x : {&leap, &stall})
        if (const Driver *d = x->d) {
            const bool up = x == &leap;
            st.recalled[(up ? "leap|" : "stall|") + d->id] = st.year;
            const std::string team = team_name(st, d->team);
            const int age = d->age(st.year);
            add_news(st, st.round, "growth", [&](text::Lang l) { return up ? text::h_leap(l, pick, d->name) : text::h_stall(l, pick, d->name); },
                     [&](text::Lang l) { return up ? text::leap(l, pick, d->name, team, age) : text::stall(l, pick, d->name, team, age); }, up);
            tag_news(st, d->id, d->team);
        }
}

// the season is over: the first title of one of them
void growth_closing(State &st, const Settings &s)
{
    if (!growth_on(st, s))
        return;
    for (const State::Award &a : st.awards) {
        if (a.year != st.year || a.key != "champion")
            continue;
        const Driver *d = st.driver(a.who);
        if (!d || !grows_himself(st, s, *d) || d->titles != 1)
            continue;
        const int pick = st.next_news_id, wins = d->wins, age = d->age(st.year);
        const std::string team = team_name(st, d->team);
        add_news(st, st.round, "growth", [&](text::Lang l) { return text::h_first_title(l, pick, d->name); },
                 [&](text::Lang l) { return text::first_title(l, pick, d->name, team, age, wins); }, true);
        tag_news(st, d->id, d->team);
        st.news.back().topic = "first_title";
        return;
    }
}
