// 1.4.0, the player's boss (boss.inl): trust, the season's goal, what he asks and what he promises.
// With SS_LAB set it prints the whole distributions (100 careers a case) and sample stories.
#include <cstdlib>
#include <functional>
#include <random>

namespace boss_lab {

using ss::Settings;
using ss::State;

constexpr int kNatural = -2; // his place comes out of the race, as everybody's

int car_place(const State &st, const std::string &team) // 1: the best car
{
    int place = 1;
    for (const ss::Team &t : st.teams)
        place += t.active && t.id != team && t.performance > st.team(team)->performance;
    return place;
}

// one race and its round: the car, the driver and the day. The player finishes `edge` places ahead of that (behind: below 0).
// place: his result instead (0 he didn't race, -1 not classified)
void race(State &st, const Settings &s, int round, std::mt19937_64 &rng, int edge = 0, int place = kNatural, int rounds = 24)
{
    std::uniform_real_distribution<double> u(0, 1);
    std::vector<std::pair<double, std::string>> order;
    for (const ss::Team &t : st.teams)
        for (const std::string &who : t.seats)
            if (const ss::Driver *d = st.driver(who)) {
                if (who == st.player && place != kNatural)
                    continue;
                const double day = u(rng) * 18.0, out = u(rng) < 0.06 ? 100.0 : 0.0;
                order.push_back({t.performance * 0.7 + d->overall() * 0.5 + day - out, who});
            }
    std::sort(order.begin(), order.end(), [](const auto &a, const auto &b) { return a.first > b.first; });
    if (const auto me = std::find_if(order.begin(), order.end(), [&](const auto &x) { return x.second == st.player; });
        edge && me != order.end() && me->first > 0) {
        const auto mine = *me;
        const int at = std::clamp(static_cast<int>(me - order.begin()) - edge, 0, static_cast<int>(order.size()) - 1);
        order.erase(me);
        order.insert(order.begin() + at, {at > 0 ? std::max(0.0, order[static_cast<size_t>(at - 1)].first) : mine.first, mine.second});
    }
    if (place > 0)
        order.insert(order.begin() + std::min<size_t>(static_cast<size_t>(place - 1), order.size()), {1.0, st.player});
    if (place == -1)
        order.push_back({-1.0, st.player});
    auto &in = st.incoming[round];
    for (size_t i = 0; i < order.size(); ++i)
        in.push_back({order[i].second, order[i].first < 0 ? 0 : static_cast<int>(i + 1)});
    ss::complete_round(st, s, round, rounds);
}

// a created driver as good as the two who race for the team
float level_of(const std::string &team)
{
    State st;
    ss::init(st, g_base, "f1_career_2026", 1, nullptr);
    const ss::Team *t = st.team(team);
    return (st.driver(t->seats[0])->overall() + st.driver(t->seats[1])->overall()) / 2;
}

Settings quiet() // only the boss: the press asks nothing here
{
    Settings s;
    s.offers = false;
    s.press = false;
    return s;
}

int stories(const State &st, int after) // the player's own since that news id
{
    int n = 0;
    for (const ss::NewsItem &x : st.news)
        n += x.id > after && x.kind == "player" && x.driver == st.player && !st.player.empty();
    return n;
}
int last_id(const State &st) { return st.next_news_id - 1; }
bool said(const State &st, int after, const std::string &what)
{
    return std::any_of(st.news.begin(), st.news.end(), [&](const ss::NewsItem &x) { return x.id > after && x.body_en.find(what) != std::string::npos; });
}
std::string rest_of_grid(const State &st, const std::string &team) // somebody who races for another team
{
    for (const ss::Team &t : st.teams)
        if (t.id != team)
            return t.seats[0];
    return {};
}
void question(State &st, const char *topic, std::vector<std::string> options = {}, const std::string &subject = {})
{
    State::Press p;
    p.id = st.next_press_id++;
    p.topic = topic;
    p.subject = subject;
    p.answers = p.answers_en = p.answers_es = {"a", "b", "c"};
    p.options = std::move(options);
    p.asked = st.round;
    st.press = p;
}
// the player is seen in another team's car (its first seat), as the game shows it after he signs
void move_to(State &st, const std::string &team)
{
    std::vector<ss::GridCar> cars;
    const std::string left = st.player_team, out = st.team(team)->seats[0];
    for (const ss::Team &t : st.teams)
        for (int k = 0; k < 2; ++k) {
            std::string who = t.seats[static_cast<size_t>(k)];
            if (who == st.player)
                who = out;
            else if (t.id == team && k == 0)
                who = st.player;
            cars.push_back({who, t.id, who == st.player, k});
        }
    ss::sync_grid(st, cars);
}
// a driver the team can sign with nothing in the way: free, proven, cheap and young enough for any plan
std::string good_wish(State &st, float overall = 80)
{
    for (auto &[id, d] : st.drivers)
        if (d.team.empty() && d.kind == "f1" && !d.retired && id != st.player) {
            d.pace = d.racecraft = d.awareness = d.experience = overall;
            d.pace_peak = d.racecraft_peak = d.awareness_peak = d.experience_peak = overall;
            d.born = st.year - 27;
            d.contract = 0;
            d.money = 0.3f;
            d.seasons = 5;
            d.retiring = false;
            return id;
        }
    return {};
}
ss::Request *request(State &st, const char *kind)
{
    for (ss::Request &q : st.me.requests)
        if (q.kind == kind)
            return &q;
    return nullptr;
}
int promises(const State &st, const char *state)
{
    return static_cast<int>(std::count_if(st.me.promises.begin(), st.me.promises.end(), [&](const ss::Promise &p) { return p.state == state; }));
}

struct Spread {
    std::vector<float> v;
    void add(float x) { v.push_back(x); }
    float at(double q)
    {
        std::sort(v.begin(), v.end());
        return v[static_cast<size_t>(q * static_cast<double>(v.size() - 1))];
    }
    float mean() const
    {
        double t = 0;
        for (float x : v)
            t += x;
        return static_cast<float>(t / static_cast<double>(std::max<size_t>(1, v.size())));
    }
    double inside(float lo, float hi) const
    {
        return static_cast<double>(std::count_if(v.begin(), v.end(), [&](float x) { return x >= lo && x <= hi; })) / static_cast<double>(v.size());
    }
};

// where the trust is after a season
void distributions(int careers, bool print)
{
    const Settings s = quiet();
    struct Case { const char *name; int edge; float lo, hi; }; // five places are a car and a half or two
    for (const Case &c : {Case{"what the car gives", 0, 42, 58}, Case{"clearly above it", 5, 65, 85}, Case{"clearly below it", -5, 15, 35}})
        for (const char *team : {"gm_cadillac_26", "williams_26", "mclaren_26"}) {
            Spread end, places;
            for (int k = 0; k < careers; ++k) {
                State st = career(1000 + static_cast<uint64_t>(k) * 7, team, 82);
                // two drivers like the rest of the grid: the car says where they belong
                if (ss::Driver *mate = st.driver(st.team(team)->seats[1]))
                    mate->pace = mate->racecraft = mate->awareness = mate->experience = 82;
                std::mt19937_64 rng(77 + static_cast<uint64_t>(k));
                for (int r = 1; r <= 24; ++r)
                    race(st, s, r, rng, c.edge);
                end.add(st.me.boss.trust);
                for (int p : st.driver(st.player)->race_pos)
                    if (p > 0)
                        places.add(static_cast<float>(p));
            }
            if (print)
                std::printf("       %-18s %-14s P%4.1f on average; trust: mean %4.1f  min %4.1f  p5 %4.1f  p25 %4.1f  p50 %4.1f  p75 %4.1f  p95 %4.1f  max %4.1f  in %.0f-%.0f: %3.0f%%\n",
                            c.name, team, places.mean(), end.mean(), end.at(0), end.at(0.05), end.at(0.25), end.at(0.5), end.at(0.75), end.at(0.95), end.at(1), c.lo,
                            c.hi, 100 * end.inside(c.lo, c.hi));
            check(end.mean() >= c.lo && end.mean() <= c.hi && end.inside(c.lo, c.hi) >= 0.65,
                  std::string("trust after 24 races, ") + c.name + ", " + team);
        }
}

// the goals a driver as good as his car reaches, in every team
void goals(int careers, bool print)
{
    const Settings s = quiet();
    int set = 0, met = 0, part = 0, with_mate = 0, places = 0, place_ok = 0;
    State names;
    ss::init(names, g_base, "f1_career_2026", 1, nullptr);
    for (const ss::Team &t : names.teams) {
        if (t.optional)
            continue;
        const float level = level_of(t.id);
        int n = 0, ok = 0, half = 0, mates = 0;
        std::map<int, int> asked;
        for (int k = 0; k < careers; ++k) {
            State st = career(500 + static_cast<uint64_t>(k) * 13, t.id, level);
            std::mt19937_64 rng(9 + static_cast<uint64_t>(k));
            for (int r = 1; r <= 24; ++r)
                race(st, s, r, rng);
            const ss::Boss &b = st.me.boss;
            if (b.goal_year != st.year || (b.goal_place == 0 && !b.goal_mate))
                continue;
            ++n;
            ++asked[b.goal_place];
            mates += b.goal_mate;
            const ss::HeadToHead h = ss::head_to_head(st, *st.driver(st.player));
            const bool a = b.goal_place == 0 || ss::team_rank(st, t.id) <= b.goal_place, m = !b.goal_mate || h.ahead >= h.behind;
            ok += a && m;
            half += b.goal_place > 0 && b.goal_mate && a != m;
            places += b.goal_place > 0;
            place_ok += b.goal_place > 0 && a;
        }
        if (print) {
            std::printf("       %-16s car %2d, goals %3d, met %3d, one of two %3d, with the team-mate %3d, places asked:", t.name.c_str(),
                        car_place(names, t.id), n, ok, half, mates);
            for (const auto &[p, c] : asked)
                std::printf(" P%d x%d", p, c);
            std::printf("\n");
        }
        set += n;
        met += ok;
        part += half;
        with_mate += mates;
    }
    if (print)
        std::printf("       all: %d goals, %.0f%% met whole, %.0f%% one of two, %.0f%% of the places reached, %.0f%% with the team-mate\n", set,
                    100.0 * met / std::max(1, set), 100.0 * part / std::max(1, set), 100.0 * place_ok / std::max(1, places),
                    100.0 * with_mate / std::max(1, set));
    check(set > 0 && met >= set * 0.6, "at least 60% of the goals are met by a driver as good as his car (" +
                                           std::to_string(100 * met / std::max(1, set)) + "%)");
}

} // namespace boss_lab

static void boss_tests()
{
    using namespace boss_lab;
    std::printf("boss\n");
    const bool lab = std::getenv("SS_LAB") != nullptr;
    const std::string williams = "williams_26";
    const float level = level_of(williams);

    { // the first time
        const Settings s = quiet();
        State st = career(1, williams, level);
        ss::boss_met(st, s);
        check(st.me.boss.team == williams && st.me.boss.name == st.team(williams)->tp_name && !st.me.boss.name.empty() && st.me.boss.trust == 55,
              "a new career: his principal by name, trust 55");
        const float was[] = {20, 35, 50, 65, 80};
        bool all = true, same = true;
        for (int c = -2; c <= 2; ++c) {
            State old = career(1, williams, level);
            std::mt19937_64 rng(3);
            Settings off = s;
            off.boss = false;
            for (int r = 1; r <= 10; ++r)
                race(old, off, r, rng);
            old.team_comfort = c;
            State in;
            ss::from_json(in, json::parse(ss::dump_save(ss::to_json(old)), nullptr));
            same = same && ss::trust_step(in) == 0 && std::fabs(ss::confidence(in, s) - was[c + 2]) < 0.01f;
            ss::boss_met(in, s);
            all = all && std::fabs(in.me.boss.trust - was[c + 2]) < 0.01f;
        }
        check(all, "a 1.3.x save in mid-season: -2..+2 become 20, 35, 50, 65, 80");
        check(same, "and before he is met the panel reads the same");
    }
    { // a 1.3.x save goes on
        Settings s = quiet(), off = s;
        off.boss = false;
        State st = career(5, williams, level);
        std::mt19937_64 rng(5);
        for (int r = 1; r <= 8; ++r)
            race(st, off, r, rng);
        st.team_comfort = 2;
        const int before = last_id(st);
        race(st, s, 9, rng);
        const ss::Boss &b = st.me.boss;
        check(b.trust > 72 && b.trust < 84 && b.goal_year == st.year && b.goal_told >= 1 && stories(st, before) == 1, "a 1.3.x save goes on: trust near 80 and a goal, in one story");
        for (int r = 10; r <= 24; ++r)
            race(st, s, r, rng);
        check(b.goal_told == 3, "and the goal is judged at the end");
    }
    { // each race
        const Settings s = quiet();
        auto change = [&](int place) {
            State st = career(2, williams, level);
            std::mt19937_64 rng(2);
            race(st, s, 1, rng, 0, place);
            return st.me.boss.trust - 55;
        };
        const float best = change(1), worst = change(22), none = change(0), out = change(-1);
        check(best > 1 && best <= 2, "a win with a midfield car: up, by 2 at most");
        check(worst < -1 && worst >= -2.5f, "last with it: down, by 2 at most");
        check(none < 0 && none > -0.6f && out < none, "no race: only the pull towards 50; not classified: a little down");
        State st = career(2, williams, level);
        std::mt19937_64 rng(2);
        st.driver(st.player)->failed_round = 1;
        race(st, s, 1, rng, 0, -1);
        check(std::fabs(st.me.boss.trust - 55 - none) < 0.01f, "a mechanical failure isn't his fault");
        // the log
        State up = career(2, williams, level);
        for (int r = 1; r <= 4; ++r)
            race(up, s, r, rng, 0, 1);
        const auto &log = up.me.boss.log;
        check(log.size() == 1 && log[0].why == "race_up" && log[0].change == 8 && log[0].round == 4 && log[0].about == "4", "a run of good races is one line of the log");
        race(up, s, 5, rng, 0, 1);
        check(up.me.boss.log.size() == 2 && up.me.boss.log[1].why == "duel_up" && up.me.boss.log[1].change == 3 && up.me.boss.duel == 0,
              "every five races the duel with the team-mate counts, 3 at most");
        State calm = career(2, williams, level);
        for (int r = 1; r <= 24; ++r)
            race(calm, s, r, rng, 0, 0);
        check(calm.me.boss.log.empty() && calm.me.boss.trust > 49 && calm.me.boss.trust < 51.5f && calm.me.boss.goal_told == 3,
              "a season without racing: back near 50, nothing in the log, no verdict on him");
        check(stories(calm, 0) <= 2, "and no judgement is told");
    }
    { // 0-100 whatever happens
        const Settings s = quiet();
        bool inside = true;
        for (int place : {1, 22}) {
            State st = career(8, williams, level);
            std::mt19937_64 rng(8);
            for (int year = 0; year < 4; ++year) {
                for (int r = 1; r <= 24; ++r) {
                    race(st, s, r, rng, 0, place);
                    ss::trust(st, place == 1 ? 20 : -20, "test", "");
                    inside = inside && st.me.boss.trust >= 0 && st.me.boss.trust <= 100;
                }
                ss::start_new_season(st, s);
            }
        }
        check(inside, "trust never leaves 0-100");
    }
    { // the goal through two years
        const Settings s = quiet();
        State st = career(11, williams, level);
        std::mt19937_64 rng(11);
        bool first = true, half = true, end = true;
        for (int year = 0; year < 2; ++year) {
            int before = last_id(st);
            race(st, s, 1, rng);
            const ss::Boss &b = st.me.boss;
            first = first && b.goal_year == st.year && b.goal_told == 1 && stories(st, before) == 1 &&
                    (b.goal_place == 0 || std::abs(b.goal_place - car_place(st, williams)) <= 2);
            for (int r = 2; r <= 11; ++r)
                race(st, s, r, rng);
            before = last_id(st);
            race(st, s, 12, rng);
            half = half && st.me.boss.goal_told == 2 && stories(st, before) == 1;
            for (int r = 13; r <= 23; ++r)
                race(st, s, r, rng);
            before = last_id(st);
            race(st, s, 24, rng);
            end = end && st.me.boss.goal_told == 3 && stories(st, before) == 1;
            ss::start_new_season(st, s);
        }
        check(first, "the first round of each year: a goal the car can reach");
        check(half, "half-way: how he stands");
        check(end, "at the end: the verdict, once");
        check(st.me.boss.duel == 0, "a new year starts the duel again");
    }
    { // met and missed move the trust
        const Settings s = quiet();
        auto finish = [&](int place) {
            State st = career(12, williams, level);
            std::mt19937_64 rng(12);
            for (int r = 1; r <= 24; ++r) {
                if (r == 24) {
                    st.me.boss.goal_mate = true;
                    st.me.boss.goal_place = place == 1 ? 9 : 1;
                }
                race(st, s, r, rng, 0, place);
            }
            return st.me.boss.log.empty() ? ss::TrustChange{} : st.me.boss.log.back();
        };
        const ss::TrustChange good = finish(1), bad = finish(22);
        check(good.why == "goal_met" && good.change > 0 && bad.why == "goal_missed" && bad.change < 0, "a met goal earns trust, a missed one costs it");
    }
    { // the team's place alone: whether it was his doing
        const Settings s = quiet();
        auto verdict = [&](int place, int mate_place, int goal) {
            State st = career(12, williams, level);
            std::mt19937_64 rng(12);
            const std::string mate = st.team(williams)->seats[1];
            for (int r = 1; r <= 24; ++r) {
                st.me.boss.goal_mate = r == 1 && st.me.boss.goal_mate;
                if (r > 1)
                    st.me.boss.goal_place = goal;
                st.incoming[r].clear();
                race(st, s, r, rng, 0, place);
                st.driver(mate)->race_pos.back() = mate_place;
            }
            std::string told; // the principal's verdict: another piece's story can come after it
            for (const ss::NewsItem &n : st.news)
                if (n.kind == "player" && n.year == st.year && n.round == 24 && n.body_en.find("in races against") != std::string::npos)
                    told = n.body_en;
            return std::pair{st.me.boss.log.empty() ? std::string() : st.me.boss.log.back().why, told};
        };
        const auto carried = verdict(20, 3, 11), alone = verdict(3, 20, 1);
        check(carried.first != "goal_met" && carried.second.find("in races against") != std::string::npos, "a goal the other car met earns him nothing");
        check(alone.first != "goal_missed" && alone.second.find("in races against") != std::string::npos, "one missed when he did his share costs him nothing");
    }
    { // a team-mate much better than him
        const Settings s = quiet();
        State st = career(13, "mclaren_26", 70);
        std::mt19937_64 rng(13);
        race(st, s, 1, rng);
        check(st.me.boss.goal_year == st.year && !st.me.boss.goal_mate && st.me.boss.goal_place > 0, "he isn't asked to beat a team-mate much better than him");
        State up = career(13, "gm_cadillac_26", 90);
        race(up, s, 1, rng);
        check(up.me.boss.goal_mate, "he is asked to beat a weaker one");
    }
    { // his team-mate changes in mid-season
        const Settings s = quiet();
        State st = career(14, williams, 90);
        std::mt19937_64 rng(14);
        for (int r = 1; r <= 23; ++r)
            race(st, s, r, rng);
        const std::string out = st.team(williams)->seats[1], in = good_wish(st);
        st.team(williams)->seats[1] = in;
        st.driver(out)->team.clear();
        st.driver(in)->team = williams;
        st.driver(in)->seat = 1;
        race(st, s, 24, rng);
        check(st.me.boss.goal_told == 3, "a new team-mate for the last race: the verdict comes all the same");
    }
    { // another principal, with a request and a promise open
        const Settings s = quiet();
        for (float had : {80.0f, 20.0f}) {
            State st = career(15, williams, level);
            std::mt19937_64 rng(15);
            for (int r = 1; r <= 13; ++r)
                race(st, s, r, rng);
            const std::string wish = good_wish(st);
            st.driver(st.team(williams)->seats[1])->contract = st.year;
            question(st, "wish", {wish, wish, wish});
            ss::answer_press(st, s, 0);
            question(st, "future");
            ss::answer_press(st, s, 0);
            st.me.boss.trust = had;
            st.team(williams)->tp_name = "Nova Prova";
            const int before = last_id(st);
            race(st, s, 14, rng, 0, 0);
            const ss::Boss &b = st.me.boss;
            const float want = 50 + (had - 50) / 2;
            check(b.name == "Nova Prova" && b.trust > want - 2.5f && b.trust < want + 2.5f, "a new principal: half-way between 50 and what there was");
            check(b.goal_year == st.year && b.goal_told >= 1 && b.log.size() == 1 && b.log[0].why == "new_boss", "with a goal of his own and a clean log");
            check(said(st, before, "Nova Prova") && stories(st, before) == 1, "told in one story");
            for (const ss::NewsItem &x : st.news)
                if (lab && x.id > before && x.kind == "player" && x.driver == st.player)
                    std::printf("       [%s] %s\n", x.title_en.c_str(), x.body_en.c_str());
            check(promises(st, "open") == 1 && request(st, "mate") && request(st, "mate")->state == "asked", "the promise and the request stay");
            race(st, s, 15, rng, 0, 0);
            race(st, s, 16, rng, 0, 0);
            check(request(st, "mate") && request(st, "mate")->state != "asked", "the new one answers it");
        }
    }
    { // the press
        const Settings s = quiet();
        State st = career(16, williams, level);
        std::mt19937_64 rng(16);
        for (int r = 1; r <= 5; ++r)
            race(st, s, r, rng, 0, 0);
        auto moves = [&](const char *topic, int choice) {
            const float was = st.me.boss.trust;
            question(st, topic, {}, rest_of_grid(st, williams));
            ss::answer_press(st, s, choice);
            return static_cast<int>(std::lround(st.me.boss.trust - was));
        };
        check(moves("deadline", 0) == 6 && moves("deadline", 1) == -6 && moves("deadline", 2) == 0, "the press, deadline day: 6 up, 6 down, nothing");
        check(moves("rival", 0) == 6 && moves("rival", 1) == 0 && moves("renewal", 0) == 6 && moves("renewal", 1) == -6, "a rival and his renewal: the same 6");
        check(st.team_comfort == 0, "and the old scale stays put");
        check(st.me.requests.size() == 1 && request(st, "signing"), "asking for reinforcements twice is one request");
        check(promises(st, "open") == 1 && st.me.promises[0].kind == "renew" && st.me.promises[0].team == williams, "\"close to a deal\" is a promise");
        question(st, "future");
        ss::answer_press(st, s, 0);
        question(st, "future");
        ss::answer_press(st, s, 0);
        check(promises(st, "open") == 2 && st.me.promises[1].kind == "stay", "\"I'm staying\" is another, once");
        // before the first race of a career
        State fresh = career(16, williams, level);
        question(fresh, "renewal");
        ss::answer_press(fresh, s, 0);
        check(fresh.me.boss.trust == 61 && fresh.me.boss.name == fresh.team(williams)->tp_name, "an answer before the first round meets the boss first");
    }
    { // what he asks: every answer
        const Settings s = quiet();
        auto ask = [&](const std::function<void(State &, ss::Driver &)> &set, float trust, uint64_t seed, bool busy = false) {
            State st = career(seed, williams, level);
            std::mt19937_64 rng(seed);
            for (int r = 1; r <= 5; ++r)
                race(st, s, r, rng, 0, 0);
            std::string wish = good_wish(st);
            st.deals.clear();
            st.driver(st.team(williams)->seats[1])->contract = st.year;
            st.team(williams)->strategy = "contend";
            if (busy) // somebody who races for another team, and goes on there
                wish = rest_of_grid(st, williams);
            set(st, *st.driver(wish));
            question(st, "wish", {wish, wish, wish});
            ss::answer_press(st, s, 0);
            st.me.boss.trust = trust;
            int answered = 0;
            for (int r = 6; r <= 7; ++r) {
                const int before = last_id(st);
                race(st, s, r, rng, 0, 0);
                st.me.boss.trust = trust;
                const ss::Request *q = request(st, "mate");
                if (q && q->state != "asked" && !answered) {
                    answered = r;
                    if (stories(st, before) < 1 || q->answered != r)
                        return std::string("untold");
                }
            }
            return answered ? request(st, "mate")->state : std::string("no answer");
        };
        std::map<std::string, int> plain, low, dear, signed_up, old;
        const int n = 30;
        for (uint64_t k = 1; k <= n; ++k) {
            ++plain[ask([](State &, ss::Driver &) {}, 85, k)];
            ++low[ask([](State &, ss::Driver &) {}, 20, k)];
            ++dear[ask([](State &, ss::Driver &d) { d.pace = d.racecraft = d.awareness = d.experience = 96; }, 50, k)];
            ++signed_up[ask([](State &st, ss::Driver &d) { d.contract = st.year + 1; }, 85, k, true)];
            ++old[ask([](State &st, ss::Driver &d) { d.born = st.year - 37; st.team("williams_26")->strategy = "youth"; }, 50, k)];
        }
        if (lab)
            for (const auto &[name, m] : {std::pair{"trust 85", plain}, {"trust 20", low}, {"too dear", dear}, {"under contract", signed_up}, {"37, youth plan", old}}) {
                std::printf("       a wish, %-15s", name);
                for (const auto &[state, c] : m)
                    std::printf(" %s x%d", state.c_str(), c);
                std::printf("\n");
            }
        check(plain["trying"] + plain["done"] >= n * 0.9, "a principal who trusts him says yes to a fair wish");
        check(low["trying"] + low["done"] < plain["trying"] + plain["done"] && low["no_plan"] > 0, "one who doesn't says no more often");
        check(dear["no_money"] == n, "a driver the team can't pay: no_money");
        check(signed_up["no_contract"] == n, "a driver under contract: no_contract");
        check(old["no_plan"] >= n * 0.6, "a veteran in a team that wants youth: no_plan, mostly");
        check(!plain.count("untold") && !plain.count("no answer") && !low.count("no answer"), "an answer always comes, in one or two rounds, and is told");
    }
    { // a refused wish loses its weight; one they are working on keeps it
        const Settings s = quiet();
        int none = 0, trying = 0, refused = 0, off = 0;
        for (uint64_t k = 1; k <= 60; ++k) {
            State st = career(k, williams, level);
            std::mt19937_64 rng(k);
            for (int r = 1; r <= 3; ++r)
                race(st, s, r, rng, 0, 0);
            const std::string wish = good_wish(st, 80);
            st.deals.clear();
            st.driver(st.team(williams)->seats[1])->contract = st.year;
            auto lands = [&](const char *state, const Settings &with) {
                State x = st;
                x.teammate_wish = *state ? wish : "";
                if (*state)
                    x.me.requests.push_back({"mate", wish, state, x.year, 3, 3});
                ss::finalise_season(x, with);
                const auto g = x.next_grid.at(williams);
                return g[0] == wish || g[1] == wish;
            };
            Settings no = s;
            no.boss = false;
            none += lands("", s);
            trying += lands("trying", s);
            refused += lands("no_plan", s);
            off += lands("no_plan", no);
        }
        if (lab)
            std::printf("       the wish lands: not asked %d, trying %d, refused %d, boss off %d of 60\n", none, trying, refused, off);
        check(trying > none && refused == none && off >= trying, "a refused wish weighs nothing, with the boss off it weighs as before");
    }
    { // a request to its end
        const Settings s = quiet();
        int done = 0, failed = 0, left = 0, told = 0, n = 0;
        for (uint64_t k = 1; k <= 24; ++k) {
            State st = career(k * 3, williams, level);
            std::mt19937_64 rng(k);
            for (int r = 1; r <= 12; ++r)
                race(st, s, r, rng, 0, 0);
            const std::string wish = good_wish(st);
            question(st, k % 2 ? "wish" : "rival", {wish, wish, wish}, rest_of_grid(st, williams));
            ss::answer_press(st, s, k % 2 ? 0 : 1);
            st.me.boss.trust = 85;
            for (int r = 13; r <= 23; ++r)
                race(st, s, r, rng, 0, 0);
            if (st.me.requests.empty())
                continue;
            const bool open = st.me.requests[0].state == "trying";
            const int before = last_id(st);
            race(st, s, 24, rng, 0, 0);
            const std::string &state = st.me.requests[0].state;
            ++n;
            done += state == "done";
            failed += state == "failed";
            left += state == "trying" || state == "asked";
            told += !open || stories(st, before) >= 1;
            if (state == "done" && k % 2)
                left += st.next_grid[williams][0] != wish && st.next_grid[williams][1] != wish;
        }
        if (lab)
            std::printf("       requests at the end: %d done, %d failed of %d\n", done, failed, n);
        check(n >= 20 && done > 0 && left == 0 && told == n, "every request ends in done or failed (or a no), and it's told");
    }
    { // asked in the last races
        const Settings s = quiet();
        State st = career(21, williams, level);
        std::mt19937_64 rng(21);
        for (int r = 1; r <= 23; ++r)
            race(st, s, r, rng, 0, 0);
        question(st, "deadline");
        ss::answer_press(st, s, 1);
        race(st, s, 24, rng, 0, 0);
        check(request(st, "signing") && request(st, "signing")->state != "asked" && request(st, "signing")->state != "trying", "asked with one race left: answered all the same");
        question(st, "deadline");
        ss::answer_press(st, s, 1);
        check(st.me.requests.size() == 1, "once the grid is settled there is nothing to ask for");
    }
    { // he changes his mind, and he retires
        const Settings s = quiet();
        State st = career(26, williams, 0); // a driver of the game
        std::mt19937_64 rng(26);
        for (int r = 1; r <= 5; ++r)
            race(st, s, r, rng);
        const std::string one = good_wish(st), two = rest_of_grid(st, williams);
        question(st, "wish", {one, two, two});
        ss::answer_press(st, s, 0);
        question(st, "wish", {one, two, two});
        ss::answer_press(st, s, 1);
        check(st.me.requests.size() == 1 && st.me.requests[0].about == two && st.teammate_wish == two, "another name takes the first one's place");
        st.driver(st.player)->retired = true;
        for (int r = 6; r <= 24; ++r)
            race(st, s, r, rng, 0, r > 15 ? 0 : kNatural);
        ss::start_new_season(st, s);
        check(st.me.boss.trust >= 0 && st.me.boss.trust <= 100 && st.me.requests.empty() && promises(st, "open") == 0, "a player who stops racing in mid-season leaves nothing open");
    }
    { // reinforcements
        const Settings s = quiet();
        auto ask = [&](const std::function<void(State &, ss::Driver &)> &set) { // on his team-mate
            State st = career(25, williams, level);
            std::mt19937_64 rng(25);
            for (int r = 1; r <= 5; ++r)
                race(st, s, r, rng, 0, 0);
            st.deals.clear();
            ss::Driver &mate = *st.driver(st.team(williams)->seats[1]);
            mate.contract = st.year;
            st.team(williams)->strategy = "contend";
            set(st, mate);
            question(st, "rival", {}, rest_of_grid(st, williams));
            ss::answer_press(st, s, 1);
            st.me.boss.trust = 90;
            race(st, s, 6, rng, 0, 0);
            race(st, s, 7, rng, 0, 0);
            return st.me.requests.empty() ? std::string() : st.me.requests[0].state;
        };
        check(ask([](State &, ss::Driver &) {}) == "trying", "reinforcements: a principal on his side looks for a proven driver");
        check(ask([](State &st, ss::Driver &m) { m.contract = st.year + 1; }) == "no_contract", "with his team-mate under contract: no_contract");
        check(ask([](State &st, ss::Driver &m) {
                  ss::Deal d{m.id, st.player_team, "renewal", st.year + 1, st.year + 2, ss::Stage::official};
                  d.id = st.next_deal_id++;
                  st.deals.push_back(d);
              }) == "no_contract", "or already renewed: the same");
        check(ask([](State &st, ss::Driver &) { st.team("williams_26")->budget = 1; }) == "no_money", "with no money: no_money");
    }
    { // a promise kept
        const Settings s = quiet();
        State st = career(22, williams, level, 2);
        std::mt19937_64 rng(22);
        for (int r = 1; r <= 24; ++r) {
            race(st, s, r, rng);
            if (r == 6 || r == 8) {
                question(st, r == 6 ? "future" : "renewal");
                ss::answer_press(st, s, 0);
            }
        }
        check(promises(st, "open") == 2, "two promises open at the end of the season");
        const float was = st.me.boss.trust;
        const int before = last_id(st);
        ss::start_new_season(st, s);
        check(promises(st, "kept") == 2 && std::fabs(st.me.boss.trust - std::min(100.0f, was + 10)) < 0.01f && stories(st, before) == 1,
              "still there: kept, 10 of trust and one story");
        check(st.me.grudges.empty(), "no grudge");
    }
    { // the season turns without the game's grid, and he had left
        Settings s = quiet();
        State st = career(22, williams, level);
        std::mt19937_64 rng(22);
        for (int r = 1; r <= 24; ++r) {
            race(st, s, r, rng);
            if (r == 10)
                ss::promised(st, "stay", williams);
        }
        s.grid_known = false;
        ss::start_new_season(st, s);
        check(promises(st, "kept") == 0 && promises(st, "open") == 1, "nobody says that he kept his word before knowing where he is");
        s.grid_known = true;
        State there = st;
        race(there, s, 1, rng);
        check(promises(there, "kept") == 1, "still there at the next visit: kept");
        move_to(st, "haas_26");
        race(st, s, 1, rng);
        check(promises(st, "broken") == 1 && st.me.grudges.count(williams) == 1, "gone: broken, and held against him");
    }
    { // he promised to stay and left, with a request open
        const Settings s = quiet();
        State st = career(23, williams, level);
        std::mt19937_64 rng(23);
        for (int r = 1; r <= 24; ++r) {
            race(st, s, r, rng);
            if (r == 9) {
                question(st, "future");
                ss::answer_press(st, s, 0);
            }
        }
        const int said_in = st.year;
        move_to(st, "haas_26");
        const int before = last_id(st);
        ss::start_new_season(st, s);
        check(st.player_team == "haas_26" && promises(st, "open") == 0 && promises(st, "broken") == 1, "he left: the promise is broken, none stays open");
        check(st.me.grudges.count(williams) && st.me.grudges[williams] == said_in + 3, "his old team holds it for three seasons");
        check(stories(st, before) == 1 && said(st, before, "Williams") && said(st, before, "round 9"), "told, with what he said and when");
        check(st.me.boss.team == "haas_26" && st.me.boss.trust == 55 && st.me.boss.name == st.team("haas_26")->tp_name, "the new boss starts at 55");
        check(st.me.requests.empty(), "and nothing he asked for goes with him");
        const int at = last_id(st);
        race(st, s, 1, rng);
        check(st.me.boss.goal_year == st.year && st.me.boss.goal_told == 1 && stories(st, at) == 1, "with a goal at the first round");
    }
    { // he leaves in mid-season
        const Settings s = quiet();
        State st = career(24, williams, level);
        std::mt19937_64 rng(24);
        for (int r = 1; r <= 12; ++r)
            race(st, s, r, rng, 0, 0);
        const std::string wish = good_wish(st);
        question(st, "wish", {wish, wish, wish});
        ss::answer_press(st, s, 0);
        question(st, "renewal");
        ss::answer_press(st, s, 0);
        move_to(st, "haas_26");
        const int before = last_id(st);
        race(st, s, 13, rng);
        const ss::Boss &b = st.me.boss;
        check(promises(st, "broken") == 1 && promises(st, "open") == 0 && st.me.requests.empty() && st.me.grudges[williams] == st.year + 3,
              "in mid-season too: no request and no promise goes with him");
        check(b.team == "haas_26" && b.trust > 52 && b.trust < 58 && b.goal_year == st.year && stories(st, before) == 2, "a new boss, with a goal for what's left");
        for (int r = 14; r <= 24; ++r)
            race(st, s, r, rng);
        check(b.goal_told == 3, "judged at the end");
    }
    { // no boss where the player isn't in the market, nor with the option off
        for (int mode = 0; mode < 4; ++mode) {
            Settings s = quiet();
            s.press = true;
            State st = career(30 + static_cast<uint64_t>(mode), williams, level);
            st.observer = mode == 0;
            st.real = mode == 1;
            st.single = mode == 2;
            s.boss = mode != 3;
            std::mt19937_64 rng(30);
            const int read = st.me.contract_read;
            for (int year = 0; year < 2; ++year) {
                for (int r = 1; r <= 24; ++r) {
                    race(st, s, r, rng);
                    if (ss::press_pending(st))
                        ss::answer_press(st, s, r % 3);
                }
                ss::start_new_season(st, s);
            }
            ss::PlayerCareer fresh;
            fresh.contract_read = read;
            check(st.me == fresh, std::string("no boss: ") + (mode == 0 ? "My Team" : mode == 1 ? "real seasons" : mode == 2 ? "single season" : "option off"));
            question(st, "deadline");
            const int was = st.team_comfort;
            ss::answer_press(st, s, was > 0 ? 1 : 0);
            check(st.team_comfort == was + (was > 0 ? -1 : 1), "  and the press moves the old scale");
        }
    }
    { // the interest of his own team
        const Settings s = quiet();
        State st = career(40, williams, level);
        ss::boss_met(st, s);
        auto own = [&](const Settings &with) {
            for (const ss::Suitor &x : ss::player_suitors(st, with))
                if (x.status == "own")
                    return x.interest;
            return -1;
        };
        Settings off = s;
        off.boss = false;
        const int plain = own(off);
        st.me.boss.trust = 42;
        const int low = own(s);
        st.me.boss.trust = 58;
        check(low == plain && own(s) == plain, "between 40 and 60 his team's interest is the ordinary");
        st.me.boss.trust = 75;
        const int up = own(s);
        st.me.boss.trust = 20;
        const int down = own(s);
        st.team_comfort = -2;
        check(up > plain && down < plain && own(off) == down, "more trust, more interest; 20 is what -2 was");
    }
    { // a driver of the game, and a save in the middle of everything
        const Settings s = quiet();
        State st = career(41, williams, 0);
        std::mt19937_64 rng(41);
        for (int r = 1; r <= 14; ++r) {
            race(st, s, r, rng);
            if (r == 12) {
                const std::string wish = good_wish(st);
                question(st, "wish", {wish, wish, wish});
                ss::answer_press(st, s, 0);
                question(st, "future");
                ss::answer_press(st, s, 0);
            }
        }
        State back;
        check(ss::from_json(back, json::parse(ss::dump_save(ss::to_json(st)), nullptr)) && back.me == st.me && !st.me.requests.empty(), "the save keeps all of it");
        std::mt19937_64 again = rng;
        for (int r = 15; r <= 24; ++r) {
            race(st, s, r, rng);
            race(back, s, r, again);
        }
        check(back.me == st.me && back.news.back().body_en == st.news.back().body_en, "and goes on the same after loading");
    }
    { // the words
        const Settings s;
        const ss::text::Lang en;
        std::set<std::string> bad;
        int lines = 0, seen = 0, told = 0;
        std::map<std::string, std::set<std::string>> samples;
        for (uint64_t k = 1; k <= 12; ++k) {
            State st = career(k * 17, k % 3 == 0 ? "haas_26" : k % 3 == 1 ? "williams_26" : "ferrari_26", 78 + static_cast<float>(k % 12));
            std::mt19937_64 rng(k);
            for (int year = 0; year < 3; ++year) {
                for (int r = 1; r <= 24; ++r) {
                    const int before = last_id(st);
                    race(st, s, r, rng, k % 2 ? 4 : -4);
                    told += stories(st, before);
                    if (ss::press_pending(st))
                        ss::answer_press(st, s, static_cast<int>((k + static_cast<uint64_t>(r)) % 2));
                    std::vector<std::string> shown;
                    for (const ss::TrustChange &c : st.me.boss.log)
                        shown.push_back(ss::trust_reason(en, st, c));
                    for (const ss::Request &q : st.me.requests)
                        shown.push_back(ss::request_line(en, st, q));
                    for (const ss::Promise &p : st.me.promises)
                        shown.push_back(ss::promise_line(en, st, p));
                    if (st.me.boss.goal_place > 0 || st.me.boss.goal_mate)
                        shown.push_back(ss::boss_goal(en, st));
                    for (const std::string &line : shown) {
                        ++lines;
                        if (line.empty() || line.size() > 90 || line.back() != '.' || line.find('%') != std::string::npos)
                            bad.insert("line: " + line);
                    }
                }
                if (year == 1)
                    move_to(st, st.player_team == "haas_26" ? "renault_26" : "haas_26");
                ss::start_new_season(st, s);
            }
            for (const ss::NewsItem &n : st.news)
                if (n.kind == "player" && n.driver == st.player) {
                    ++seen;
                    samples[n.title_en].insert(n.body_en);
                    const std::string w = " " + n.body_en + " ";
                    for (const char *no : {"%", " he ", " she ", " his ", " her ", " him ", " He ", "\xe2\x80\x94", "  P", "_26", " years"})
                        if (w.find(no) != std::string::npos)
                            bad.insert("story: " + n.body_en);
                    if (n.title_en.empty() || n.body_en.empty())
                        bad.insert("empty story");
                }
        }
        for (const std::string &b : bad)
            std::printf("       %s\n", b.c_str());
        check(seen > 60 && lines > 1000 && bad.empty(), "every story and every line of the panel reads whole");
        if (lab)
            std::printf("       his boss's stories in the rounds: %.1f a season, always answering the press\n", told / 36.0);
        if (lab)
            for (const auto &[title, bodies] : samples)
                for (const std::string &b : bodies) {
                    std::printf("       [%s] %s\n", title.c_str(), b.c_str());
                    break;
                }
    }
    distributions(lab ? 100 : 12, lab);
    goals(lab ? 100 : 6, lab);
}
