// 1.4.0: the milestones, the rivalries and the stories that remember (plan-ss-1.4.0, player.hpp has the data).
// Its own draws come from side_rng(), never from the market's shared one. A story is told only from what this career
// holds: what isn't known for sure (an earlier career in the real F1, a team that can't be told) is left out.

// what stays when a driver has more than kMilestones: a title or a first win is never pushed out by less
constexpr int kTitle = 10, kFirstWin = 9, kFarewell = 8, kDebut = 7, kSacked = 6, kLeft = 5, kRivalry = 4;
// State::recalled also says when the memory began: with the career's first race, or with a career already running
constexpr const char *kFromStart = "whole|", *kFromLater = "since|";
constexpr const char *kRacedBefore = "raced|"; // a stand-in of the real seasons: his first full season isn't his debut
constexpr const char *kMovedEarly = "moved|"; // he drove for his new team before that season was over
constexpr const char *kStories[] = {"back|", "beat|", "mates|", "year|", "champion|", "first|", "out|"};
constexpr int kStoriesASeason = 6, kStoryGap = 2; // at most, and the rounds between two that could wait

// Jules Bianchi's seat wasn't lost in any market: nothing is told of it
bool left_for_no_story(const std::string &id) { return id == "sw14_bianchi"; }

bool starts_with(const std::string &s, const char *what) { return s.rfind(what, 0) == 0; }

const Milestone *milestone(const Driver &d, const char *kind)
{
    for (const Milestone &m : d.milestones)
        if (m.kind == kind)
            return &m;
    return nullptr;
}

// remember(), for a round that isn't this one. Oldest first, whatever order they come in
void keep_milestone(Driver &d, Milestone m)
{
    d.milestones.push_back(std::move(m));
    std::stable_sort(d.milestones.begin(), d.milestones.end(), [](const Milestone &a, const Milestone &b) {
        return a.year != b.year ? a.year < b.year : a.round < b.round;
    });
    if (d.milestones.size() > kMilestones)
        d.milestones.erase(std::min_element(d.milestones.begin(), d.milestones.end(),
                                            [](const Milestone &a, const Milestone &b) { return a.weight < b.weight; }));
}

// the real seasons change the teams' names (Toro Rosso, AlphaTauri): a milestone keeps the one of its year
std::string name_then(const State &st, const std::string &team) { return st.real && st.team(team) ? st.team(team)->name : std::string(); }
std::string known_team(const State &st, const std::string &team) { return st.team(team) ? team : std::string(); }
std::string team_then(const State &st, const Milestone &m)
{
    if (!m.about.empty() && m.about != "standin" && m.kind != "rivalry" && m.kind != "deal_off")
        return m.about;
    const Team *t = st.team(m.team);
    return t ? t->name : std::string();
}

int raced_at(const Driver &d, int round) // his place (-1 not classified), 0 when he didn't race
{
    return round >= 1 && static_cast<size_t>(round) <= d.race_pos.size() ? d.race_pos[static_cast<size_t>(round - 1)] : 0;
}
std::string raced_for(const Driver &d, int round)
{
    return round >= 1 && static_cast<size_t>(round) <= d.race_team.size() ? d.race_team[static_cast<size_t>(round - 1)] : std::string();
}

bool moved_this(const State &st, int year, const std::string &driver, const char *kind, const std::string &from, const std::string &to)
{
    return std::any_of(st.history.begin(), st.history.end(), [&](const Move &m) {
        return m.year == year && m.driver == driver && m.kind == kind && (from.empty() || m.from == from) && (to.empty() || m.to == to);
    });
}

// his first race of this career is his first in F1: the market knows how he came to the grid
bool rookie(const State &st, const Driver &d)
{
    if (d.kind == "legend" || st.recalled.count(kRacedBefore + d.id))
        return false;
    if (d.kind == "player") // a created driver, in a career followed from its first race
        return st.recalled.count(kFromStart) > 0;
    if (d.seasons > 0 || d.name == d.id) // or a driver the market only knows by his number
        return false;
    if (d.kind != "f1")
        return true; // Silly Season's own, F2 and the reserves (a free agent of the game's comes with a season done)
    if (!st.real && st.season_index == 0)
        return st.recalled.count(kFromStart) > 0;
    // a driver of the real seasons: the calendar brought him in as a newcomer last winter
    return moved_this(st, st.year - 1, d.id, "promotion", "", d.team);
}

// nothing won before this career: only then can a first win or a first title be called that
bool never_before(const State &st, const Driver &d, bool title)
{
    if (d.regen || milestone(d, "debut") || d.kind == "f2" || d.kind == "reserve")
        return true;
    if (d.kind == "player")
        return st.recalled.count(kFromStart) > 0;
    // the grid's drivers who had never won a race, and those who had never won a title, when the game's careers begin
    static const std::set<std::string_view> no_win{"lance_stroll", "alex_albon", "nico_hulkenberg", "liam_lawson", "isack_hadjar",
                                                   "oliver_bearman", "gabriel_bortoleto", "franco_colapinto", "andrea-kimi_antonelli",
                                                   "arvid_lindblad", "yuki_tsunoda"};
    static const std::set<std::string_view> no_title{"oscar_piastri", "george_russell", "charles_leclerc", "carlos_sainz-jr",
                                                     "esteban_ocon", "pierre_gasly", "sergio_perez", "valtteri_bottas"};
    return no_win.count(d.id) > 0 || (title && no_title.count(d.id) > 0);
}

// the team he ended that season with, from the moves the market kept; empty when they don't agree
std::string team_in(const State &st, const Driver &d, int year)
{
    if (d.id == st.player)
        return {}; // his own moves were not kept before 1.4.0
    std::string before, after;
    bool gone = false, later = false;
    for (const Move &m : st.history) {
        if (m.driver != d.id || m.kind == "renewal")
            continue;
        const bool at_once = m.kind == "replaced" || m.kind == "promoted" || m.kind == "demoted" || m.kind == "sacked";
        if (m.year + (at_once ? 0 : 1) <= year) {
            before = m.to;
            gone = m.to.empty();
        } else if (!later) {
            later = true;
            after = m.from;
        }
    }
    if (!later)
        after = d.team;
    if (gone || (!before.empty() && !after.empty() && before != after))
        return {};
    return known_team(st, before.empty() ? after : before);
}

// a career already running meets the memory: only what its save proves, once
void memory_begins(State &st, int round)
{
    if (st.recalled.count(kFromStart) || st.recalled.count(kFromLater))
        return;
    const bool raced = std::any_of(st.drivers.begin(), st.drivers.end(), [&](const auto &x) {
        const Driver &d = x.second;
        if (d.c_starts > 0)
            return true;
        for (int i = 1; i < round; ++i)
            if (raced_at(d, i) != 0)
                return true;
        return false;
    });
    const bool whole = st.season_index == 0 && st.round_base == 0 && round == 1 && !raced && st.awards.empty();
    st.recalled[whole ? kFromStart : kFromLater] = st.year;
    if (whole)
        return;
    for (const State::Award &a : st.awards) {
        Driver *d = a.key == "champion" ? st.driver(a.who) : nullptr;
        // the award keeps the name of the person who won it: a new talent may live under the same id today
        if (d && a.year < st.year && d->titles > 0 && (!d->regen || a.name == d->name))
            keep_milestone(*d, {"title", team_in(st, *d, a.year), "", a.year, st.rounds, kTitle});
    }
    for (auto &[id, d] : st.drivers) {
        if (d.kind == "legend" || d.kind == "player" || id == st.player)
            continue;
        if (d.c_starts == 0 && d.seasons == 0) { // this season, already under way
            int first = 1;
            while (first < round && raced_at(d, first) == 0)
                ++first;
            if (first < round && (st.round_base == 0 || first > st.round_base + 1) && (d.kind != "f1" || st.season_index > 0) && rookie(st, d))
                keep_milestone(d, {"debut", known_team(st, raced_for(d, first)), name_then(st, raced_for(d, first)), st.year, first, kDebut});
            continue;
        }
        // earlier: the move that brought him in, when every season he has done comes after it
        const Move *in = nullptr;
        bool broken = false;
        for (const Move &m : st.history) {
            if (m.driver != id || m.kind == "renewal" || (d.regen && m.year < d.born + 17))
                continue;
            if (!in)
                in = &m;
            broken = broken || (in != &m && m.to.empty());
        }
        if (in && in->kind == "promotion" && !broken && !d.team.empty() && d.c_starts > 0 && d.seasons == st.year - in->year - 1 && !st.real)
            keep_milestone(d, {"debut", known_team(st, in->to), "", in->year + 1, 1, kDebut});
    }
}

void round_milestones(State &st, int round)
{
    for (auto &[id, d] : st.drivers) {
        const int place = raced_at(d, round);
        if (place == 0)
            continue;
        bool raced = d.c_starts > 0, won = d.c_wins > 0;
        for (int i = 1; i < round; ++i) {
            raced = raced || raced_at(d, i) != 0;
            won = won || raced_at(d, i) == 1;
        }
        const std::string team = raced_for(d, round);
        if (!raced && !milestone(d, "debut") && rookie(st, d))
            keep_milestone(d, {"debut", known_team(st, team), name_then(st, team), st.year, round, kDebut});
        if (place == 1 && !won && !milestone(d, "win") && never_before(st, d, false))
            keep_milestone(d, {"win", known_team(st, team), name_then(st, team), st.year, round, kFirstWin});
    }
    for (const Move &m : st.history) {
        Driver *d = m.year == st.year && m.kind == "sacked" ? st.driver(m.driver) : nullptr;
        if (d && d->id != st.player && d->team != m.from &&
            std::none_of(d->milestones.begin(), d->milestones.end(),
                         [&](const Milestone &x) { return x.kind == "sacked" && x.year == m.year && x.team == m.from; }))
            keep_milestone(*d, {"sacked", m.from, name_then(st, m.from), m.year, std::min(m.round, round), kSacked});
    }
    for (const State::RealChange &c : st.real_changes)
        if (const Driver *in = st.driver(c.in); c.told && c.kind != "replace" && in && in->c_starts == 0 && in->starts == 0 && in->seasons == 0)
            st.recalled[kRacedBefore + c.in] = st.year;
}

// ---------------------------------------------------------------------------------------------------
// The stories that remember: one a round at most, and each memory at most once in three seasons

struct Recall {
    int weight = 0;    // the best one of the round is told
    bool now = false;  // about today's race or the title: it can't wait
    std::string key;   // State::recalled: "what|who"
    Words title, body;
    std::string driver, to, from;
};

// how he came to the team he drives for now, this season or over last winter: the first round he raced for it
int arrived(const State &st, const Driver &d, const Move **how = nullptr)
{
    int from = 0;
    if (d.team.empty())
        return from;
    for (const Move &m : st.history) {
        if (m.year < st.year - 1 || m.driver != d.id || m.to != d.team || m.from == m.to || m.kind == "renewal")
            continue;
        const bool in_season = m.kind == "replaced" || m.kind == "promoted" || m.kind == "demoted";
        if (in_season ? m.year != st.year : m.year != st.year - 1 && !(m.year == st.year && d.id == st.player && !st.finalised))
            continue;
        from = m.year == st.year ? m.round + 1 : 1;
        if (how)
            *how = &m;
    }
    return from;
}

// he finished ahead of both of that team's cars. strict: all of them classified; else a rival who stopped counts too
bool ahead_of_both(const State &st, const Driver &d, const std::string &team, int round, bool strict)
{
    const int mine = raced_at(d, round);
    if (mine <= 0)
        return false;
    int cars = 0;
    for (const auto &[id, o] : st.drivers) {
        if (&o == &d || raced_for(o, round) != team)
            continue;
        const int his = raced_at(o, round);
        if (his == 0)
            continue;
        if (his > 0 ? his < mine : strict)
            return false;
        ++cars;
    }
    return cars >= (strict ? 2 : 1);
}

// the last time that team (any, when empty) showed him the door, between those seasons
const Milestone *let_go(const Driver &d, const std::string &team, int since, int until)
{
    const Milestone *last = nullptr;
    for (const Milestone &m : d.milestones)
        if ((m.kind == "sacked" || m.kind == "left") && !m.team.empty() && m.year >= since && m.year <= until && (team.empty() || m.team == team))
            last = &m;
    return last;
}

// a team signed him after that
bool seated_since(const State &st, const Driver &d, const Milestone &out)
{
    return std::any_of(st.history.begin(), st.history.end(), [&](const Move &m) {
        return m.driver == d.id && !m.to.empty() && m.kind != "renewal" && (m.year > out.year || (m.year == out.year && m.round > out.round));
    });
}

int place_of(const State &st, const Driver &d)
{
    int place = 1;
    for (const auto &[id, o] : st.drivers)
        place += o.points > d.points || (o.points == d.points && (o.wins > d.wins || (o.wins == d.wins && o.id < d.id))) ? 1 : 0;
    return place;
}

std::vector<Recall> recalls(const State &st, int round, bool closing, int told)
{
    std::vector<Recall> out;
    const int pick = st.next_news_id;
    for (const auto &[id, d] : st.drivers) {
        if (d.retired || d.kind == "legend" || (d.team.empty() && d.milestones.empty()))
            continue;
        const bool you = id == st.player;
        const std::string name = driver_name(st, id), now = d.team.empty() ? std::string() : team_name(st, d.team);
        const Move *how = nullptr;
        const int since = arrived(st, d, &how);
        // a title for one a team let go in the last three seasons
        if (closing && !d.team.empty()) {
            const Milestone *title = nullptr, *out_at = nullptr;
            for (const Milestone &m : d.milestones)
                if (m.kind == "title" && m.year == st.year)
                    title = &m;
            for (const Milestone &m : d.milestones)
                if ((m.kind == "sacked" || m.kind == "left") && m.team != d.team && m.year >= st.year - 3 && m.year < st.year && !team_then(st, m).empty())
                    out_at = &m;
            if (title && out_at && !you) {
                const std::string old_team = team_then(st, *out_at);
                const int year = out_at->year;
                out.push_back({100, true, "champion|" + id, [=](text::Lang l) { return text::h_unwanted(l, pick, name, old_team); },
                               [=](text::Lang l) { return text::unwanted(l, pick, name, old_team, year, now); }, id, d.team, out_at->team});
            }
        }
        if (how && raced_at(d, round) > 0 && round >= since && st.round_base == 0 && raced_for(d, round) == d.team) {
            // ahead of the team he left, the first time: when they let him go, when their car is the better one, when he
            // wins, or in a season with little else to remember
            std::string old_id = how->from;
            const Milestone *gone = let_go(d, "", st.year - 1, st.year - 1);
            if (old_id.empty() && gone)
                old_id = gone->team;
            const Team *old_team = st.team(old_id), *mine = st.team(d.team);
            const bool win = raced_at(d, round) == 1;
            auto early = st.recalled.find(kMovedEarly + id);
            const bool known = early == st.recalled.end() || early->second != st.year - 1; // all his races against them were this season
            if (known && old_team && mine && old_team != mine && ahead_of_both(st, d, old_id, round, true)) {
                bool first = true;
                for (int i = since; i < round && first; ++i)
                    first = !ahead_of_both(st, d, old_id, i, false);
                const bool worth = you || win || how->kind == "demoted" || (gone && gone->team == old_id) ||
                                   old_team->performance >= mine->performance + 3.0f || (told < 2 && round * 4 >= st.rounds);
                if (first && worth) {
                    const std::string was = old_team->name;
                    out.push_back({(you ? 90 : 60) + (win ? 10 : 0) + (gone ? 5 : 0), true, "beat|" + id,
                                   [=](text::Lang l) { return text::h_beats_old(l, pick, name, was, win, you); },
                                   [=](text::Lang l) { return text::beats_old(l, pick, name, was, now, win, you); }, id, d.team, old_id});
                }
            }
        }
        // back with the team that let him go
        if (how && round >= since && round <= since + 8)
            if (const Milestone *gone = let_go(d, d.team, 0, st.year - 1)) {
                const std::string was = team_then(st, *gone);
                const int year = gone->year;
                const bool sacked = gone->kind == "sacked";
                out.push_back({sacked ? 58 : 50, false, "back|" + id, [=](text::Lang l) { return text::h_back_again(l, pick, name, was); },
                               [=](text::Lang l) { return text::back_again(l, pick, name, was, year, sacked); }, id, d.team, ""});
            }
        for (const Milestone &m : d.milestones) {
            // a year since the sacking
            if (m.kind == "sacked" && m.year == st.year - 1 && round >= m.round && round <= m.round + 6 && d.team != m.team && !d.retiring &&
                !team_then(st, m).empty() && (!d.team.empty() || !seated_since(st, d, m))) {
                const std::string was = team_then(st, m);
                out.push_back({40, false, "year|" + id, [=](text::Lang l) { return text::h_year_after(l, pick, name, was); },
                               [=](text::Lang l) { return text::year_after(l, pick, name, was, now); }, id, d.team, m.team});
            }
            // in a season with little else to remember: who isn't here any more. Not in the real seasons: what those
            // drivers did next is their own life, not this market's
            if (m.kind == "left" && m.year == st.year - 1 && d.team.empty() && !d.released && d.kind != "player" && !st.real && told < 2 && round * 3 >= st.rounds &&
                !team_then(st, m).empty() && !seated_since(st, d, m)) {
                const std::string was = team_then(st, m);
                const bool elsewhere = !d.away.empty();
                out.push_back({20, false, "out|" + id, [=](text::Lang l) { return text::h_missing(l, pick, name); },
                               [=](text::Lang l) { return text::missing(l, pick, name, was, elsewhere); }, id, "", m.team});
            }
            // a year since a first title
            if (m.kind == "title" && m.year == st.year - 1 && d.titles == 1 && !d.team.empty() && round * 10 >= st.rounds * 6 &&
                d.points > 0 && never_before(st, d, true)) {
                const int place = place_of(st, d);
                out.push_back({you ? 45 : 30, false, "first|" + id, [=](text::Lang l) { return text::h_first_title(l, pick, name, you); },
                               [=](text::Lang l) { return text::first_title(l, pick, name, place, you); }, id, d.team, ""});
            }
        }
    }
    // two rivals who now share a garage
    for (const Rivalry &x : st.rivalries) {
        if (x.year >= st.year)
            continue; // it began or grew this season, maybe as team-mates already: nothing "again" about it
        const bool swap = x.b == st.player; // the player first: "you and..."
        const Driver *a = st.driver(swap ? x.b : x.a), *b = st.driver(swap ? x.a : x.b);
        if (!a || !b || a->team.empty() || a->team != b->team)
            continue;
        const int since = std::max(arrived(st, *a), arrived(st, *b));
        if (since == 0 || round < since || round > since + 8)
            continue;
        const bool you = a->id == st.player, again = x.cause == "mates";
        const std::string an = driver_name(st, a->id), bn = driver_name(st, b->id), team = team_name(st, a->team);
        out.push_back({you ? 85 : 55, false, "mates|" + x.a + "|" + x.b,
                       [=](text::Lang l) { return text::h_rivals_mates(l, pick, an, bn, team, you); },
                       [=](text::Lang l) { return text::rivals_mates(l, pick, an, bn, team, again, you); }, a->id, a->team, ""});
    }
    return out;
}

void tell_memory(State &st, int round, bool closing)
{
    int told = 0;
    for (const auto &[key, year] : st.recalled)
        if (year == st.year && std::any_of(std::begin(kStories), std::end(kStories), [&](const char *k) { return starts_with(key, k); }))
            ++told;
    if (told >= kStoriesASeason)
        return;
    int last = -100;
    for (const NewsItem &n : st.news)
        if (n.kind == "memory" && n.year == st.year)
            last = std::max(last, n.round);
    if (last >= round)
        return;
    std::vector<Recall> found = recalls(st, round, closing, told);
    const Recall *best = nullptr;
    for (const Recall &x : found) {
        auto it = st.recalled.find(x.key);
        if ((it != st.recalled.end() && st.year - it->second <= 2) || (!x.now && round - last <= kStoryGap))
            continue;
        if (!best || x.weight > best->weight)
            best = &x;
    }
    if (!best)
        return;
    st.recalled[best->key] = st.year;
    add_news(st, round, "memory", best->title, best->body, false);
    tag_news(st, best->driver, best->to, best->from);
}

// ---------------------------------------------------------------------------------------------------
// The rivalries

constexpr const char *kClash = "clash|"; // State::track_told, this season's: "clash|a|b|n", the n-th contact of a pair
constexpr int kNewClashes = 3;           // rivalries that begin on track in a season, at most (the player's apart)
constexpr double kSeatHurts = 0.3;       // how often a lost seat turns into one

struct Pair { // the names as a story says them, the player first
    std::string a, b;
    bool you = false;
};
Pair names_of(const State &st, const std::string &a, const std::string &b)
{
    const bool swap = b == st.player;
    return {driver_name(st, swap ? b : a), driver_name(st, swap ? a : b), !st.player.empty() && (a == st.player || swap)};
}

void tell_worst(State &st, const std::string &a, const std::string &b, int round)
{
    const Pair p = names_of(st, a, b);
    const int pick = st.next_news_id;
    add_news(st, round, "feud", [&](text::Lang l) { return text::h_no_way_back(l, pick, p.a, p.b, p.you); },
             [&](text::Lang l) { return text::no_way_back(l, pick, p.a, p.b, p.you); }, false);
    tag_news(st, p.you ? st.player : a, st.driver(a)->team);
}

// a seat lost to somebody: the season's dropped and sacked drivers, and who has their car
void seat_rivalries(State &st)
{
    Rng r = side_rng(st, 0x5ea7ull);
    bool told = false;
    auto hurts = [&](const std::string &out, const std::string &in, const Team &t) {
        const Driver *a = st.driver(out), *b = st.driver(in);
        if (!a || !b || a == b || a->retiring || a->retired || a->kind == "legend" || b->kind == "legend" || !r.chance(kSeatHurts))
            return;
        const int level = stir(st, out, in, "seat");
        if (told)
            return; // one of these a season is enough news
        told = true;
        if (level >= 3) {
            tell_worst(st, out, in, st.round);
            return;
        }
        const bool you = in == st.player;
        const std::string on = driver_name(st, out), wn = driver_name(st, in), tn = t.name;
        const int pick = st.next_news_id;
        add_news(st, st.round, "feud", [&](text::Lang l) { return text::h_seat_taken(l, pick, on, wn, tn, you); },
                 [&](text::Lang l) { return text::seat_taken(l, pick, on, wn, tn, you); }, false);
        tag_news(st, out, t.id);
    };
    for (const Team &t : st.teams) {
        for (size_t k = 0; k < 2; ++k)
            if (auto it = st.next_grid.find(t.id); it != st.next_grid.end()) {
                const std::string &out = t.seats[k], &in = it->second[k];
                if (!out.empty() && !in.empty() && out != st.player && in != t.seats[0] && in != t.seats[1] && moved_this(st, st.year, out, "left", t.id, ""))
                    hurts(out, in, t);
            }
        for (const Move &m : st.history)
            if (m.year == st.year && m.kind == "sacked" && m.from == t.id && m.driver != st.player)
                for (const Move &x : st.history)
                    if (x.year == m.year && x.round == m.round && x.kind == "replaced" && x.to == t.id && x.driver != m.driver) {
                        hurts(m.driver, x.driver, t);
                        break;
                    }
    }
}

// a season without a new reason takes a level off; at none they are at peace
void cool_rivalries(State &st)
{
    const Rivalry *best = nullptr;
    std::vector<Rivalry> over;
    for (auto it = st.rivalries.begin(); it != st.rivalries.end();) {
        const Driver *a = st.driver(it->a), *b = st.driver(it->b);
        if (!a || !b || a->retired || b->retired) {
            it = st.rivalries.erase(it);
            continue;
        }
        if (it->year < st.year - 1 && --it->level <= 0) {
            const bool you = it->a == st.player || it->b == st.player;
            if (!a->team.empty() && !b->team.empty() && (you || it->cause != "seat")) // a grudge over a seat fades unnoticed
                over.push_back(*it);
            it = st.rivalries.erase(it);
            continue;
        }
        ++it;
    }
    for (const Rivalry &x : over) // one story: the player's first
        if (!best || x.a == st.player || x.b == st.player)
            best = &x;
    if (!best)
        return;
    const Pair p = names_of(st, best->a, best->b);
    const int pick = st.next_news_id;
    add_news(st, st.round, "feud", [&](text::Lang l) { return text::h_peace(l, pick, p.a, p.b, p.you); },
             [&](text::Lang l) { return text::peace(l, pick, p.a, p.b, p.you); }, false);
    tag_news(st, p.you ? st.player : best->a, "");
}

void memory_round(State &st, const Settings &, int round, double)
{
    memory_begins(st, round);
    settle_milestones(st);
    round_milestones(st, round);
    if (round < st.rounds) // the last race's story is told with the title
        tell_memory(st, round, false);
}

// next season's grid is settled
void memory_closing(State &st, const Settings &)
{
    memory_begins(st, st.round + 1);
    for (const State::Award &a : st.awards)
        if (Driver *d = a.year == st.year && a.key == "champion" ? st.driver(a.who) : nullptr) {
            const std::string team = !d->team.empty() ? d->team : raced_for(*d, st.round);
            keep_milestone(*d, {"title", known_team(st, team), name_then(st, team), st.year, st.round, kTitle});
        }
    for (const Move &m : st.history)
        if (const Driver *d = m.year == st.year && m.kind == "transfer" ? st.driver(m.driver) : nullptr)
            if (const std::string last = raced_for(*d, st.round); m.round < st.round || (!last.empty() && last != m.from))
                st.recalled[kMovedEarly + d->id] = st.year;
    for (const Move &m : st.history)
        if (Driver *d = m.year == st.year && m.kind == "left" ? st.driver(m.driver) : nullptr; d && d->id != st.player && !left_for_no_story(d->id))
            keep_milestone(*d, {"left", m.from, name_then(st, m.from), st.year, st.round, kLeft});
    for (auto &[id, d] : st.drivers)
        if (d.retiring && !d.team.empty() && id != st.player && d.kind != "legend")
            keep_milestone(d, {"farewell", d.team, name_then(st, d.team), st.year, st.round, kFarewell});
    if (!st.real) // the real seasons' changes made no enemies that this market knows of
        seat_rivalries(st);
    tell_memory(st, st.round, true);
}

// the new season is on
void memory_turned(State &st, const Settings &)
{
    cool_rivalries(st);
    for (auto it = st.recalled.begin(); it != st.recalled.end();) {
        const bool stays = it->first == kFromStart || it->first == kFromLater || starts_with(it->first, "leap|") || starts_with(it->first, "stall|") || // growth.inl: once a career
                            (starts_with(it->first, kRacedBefore) && st.year - it->second <= 8);
        it = !stays && st.year - it->second > 2 ? st.recalled.erase(it) : std::next(it);
    }
}

} // namespace

int rivalry_level(const State &st, const std::string &a, const std::string &b)
{
    for (const Rivalry &x : st.rivalries)
        if ((x.a == a && x.b == b) || (x.a == b && x.b == a))
            return x.level;
    return 0;
}

int stir(State &st, const std::string &a, const std::string &b, const char *cause)
{
    if (a == b || !st.driver(a) || !st.driver(b))
        return 0;
    const std::string &lo = std::min(a, b), &hi = std::max(a, b);
    auto it = std::find_if(st.rivalries.begin(), st.rivalries.end(), [&](const Rivalry &x) { return x.a == lo && x.b == hi; });
    if (it == st.rivalries.end()) {
        st.rivalries.push_back({lo, hi, cause, 1, st.year});
        return 1;
    }
    it->cause = cause;
    it->year = st.year;
    if (it->level >= 3)
        return 3;
    if (++it->level == 3)
        for (const auto &[who, other] : {std::pair{lo, hi}, std::pair{hi, lo}})
            keep_milestone(*st.driver(who), {"rivalry", "", other, st.year, st.round, kRivalry});
    return it->level;
}

void clashed(State &st, const std::string &a, const std::string &b, int round)
{
    const std::string pair = std::min(a, b) + "|" + std::max(a, b), key = kClash + pair + "|";
    int n = 1;
    while (st.track_told.count(key + std::to_string(n)))
        ++n;
    if (n > 3)
        return; // counted enough this season
    st.track_told.insert(key + std::to_string(n));
    const bool you = a == st.player || b == st.player;
    const Driver *x = st.driver(a), *y = st.driver(b);
    const int was = rivalry_level(st, a, b);
    // twice is enough for team-mates, for old rivals and for the player; other pairs of cars meet by chance now and then
    const int enough = you || was > 0 || (x && y && !x->team.empty() && x->team == y->team) ? 2 : 3;
    if (n != enough)
        return;
    if (was == 0) {
        const std::string fresh = you ? "clashes|you|" : "clashes|";
        int begun = 0;
        while (st.track_told.count(fresh + std::to_string(begun)))
            ++begun;
        if (begun >= kNewClashes)
            return;
        st.track_told.insert(fresh + std::to_string(begun));
    }
    if (stir(st, a, b, "incident") >= 3 && was < 3) {
        tell_worst(st, a, b, round);
        return;
    }
    const Pair p = names_of(st, a, b);
    const int pick = st.next_news_id;
    add_news(st, round, "feud", [&](text::Lang l) { return text::h_clash(l, pick, p.a, p.b, p.you); },
             [&](text::Lang l) { return text::clash(l, pick, p.a, p.b, p.you); }, false);
    tag_news(st, p.you ? st.player : a, "");
}

void take_old_feuds(State &st)
{
    for (auto &[id, d] : st.drivers) {
        for (const std::string &other : d.feuds) {
            const Driver *o = st.driver(other);
            if (o && o != &d && !d.retired && !o->retired && rivalry_level(st, id, other) == 0)
                st.rivalries.push_back({std::min(id, other), std::max(id, other), "", 3, st.year - 1}); // cools from the next season on
        }
        d.feuds.clear();
    }
}

std::string rivalry_line(text::Lang l, const State &st, const Rivalry &x)
{
    const Pair p = names_of(st, x.a, x.b);
    return text::rivalry_line(l, p.a, p.b, x.cause, x.level, p.you);
}

std::vector<const Rivalry *> rivalries_of(const State &st, const std::string &driver)
{
    std::vector<const Rivalry *> out;
    for (const Rivalry &x : st.rivalries)
        if (x.a == driver || x.b == driver)
            out.push_back(&x);
    std::stable_sort(out.begin(), out.end(), [](const Rivalry *a, const Rivalry *b) { return a->level != b->level ? a->level > b->level : a->year > b->year; });
    return out;
}

bool in_feud(const State &st, const std::string &driver)
{
    return std::any_of(st.rivalries.begin(), st.rivalries.end(), [&](const Rivalry &x) { return x.level >= 2 && (x.a == driver || x.b == driver); });
}

const Promise *promise_to_ask(const State &st)
{
    if (!player_market(st))
        return nullptr;
    for (auto p = st.me.promises.rbegin(); p != st.me.promises.rend(); ++p) {
        if (p->state != "open" || p->year != st.year || p->team != st.player_team || (p->kind != "stay" && p->kind != "renew") || st.round < p->round + 3)
            continue;
        auto asked = st.recalled.find("promise|" + p->kind + "|" + p->team);
        if (asked == st.recalled.end() || asked->second != st.year)
            return &*p;
    }
    return nullptr;
}

// 0 he stands by it, 1 he takes it back (now, and not when he signs elsewhere: it costs trust, and leaves no grudge), 2 silence
void answer_promise(State &st, const Settings &s, const State::Press &p, int choice)
{
    if (p.options.size() < 2)
        return;
    const bool boss = s.boss && player_market(st);
    if (choice == 1) {
        settle_promises(st, p.options[0].c_str(), p.options[1], false);
        st.player_loyalty = std::clamp(st.player_loyalty - 1, -2, 2);
    }
    if (boss)
        trust(st, choice == 0 ? 3 : choice == 1 ? -8 : -2, choice == 0 ? "word_kept" : choice == 1 ? "word_back" : "word_silent", p.options[1]);
    else if (choice != 2)
        st.team_comfort = std::clamp(st.team_comfort + (choice == 0 ? 1 : -1), -2, 2);
}

std::string milestone_title(text::Lang l, const State &st, const Driver &, const Milestone &m)
{
    const Driver *o = st.driver(m.about);
    const bool who = m.kind == "rivalry";
    return text::milestone_title(l, m.kind, team_then(st, m), who ? (o ? o->name : m.about) : std::string(),
                                 who && !st.player.empty() && m.about == st.player);
}

std::string milestone_line(text::Lang l, const State &st, const Driver &, const Milestone &m)
{
    return text::milestone_line(l, m.kind, team_then(st, m), m.round, m.about == "standin");
}

// the game turned a sacking or a retirement down, or never took it: it didn't happen
void settle_milestones(State &st)
{
    for (auto &[id, d] : st.drivers)
        std::erase_if(d.milestones, [&](const Milestone &m) {
            if (m.kind == "sacked" && m.year == st.year)
                return d.team == m.team || !moved_this(st, m.year, d.id, "sacked", m.team, "");
            if (m.kind == "left" && m.year == st.year - 1)
                return d.team == m.team && !moved_this(st, st.year, d.id, "replaced", "", m.team);
            return m.kind == "farewell" && m.year == st.year - 1 && !d.team.empty();
        });
}

void stood_in(State &st, const std::string &driver, const std::string &team, int round)
{
    Driver *d = st.driver(driver);
    if (d && d->c_starts == 0 && d->starts == 0 && !milestone(*d, "debut") && rookie(st, *d))
        keep_milestone(*d, {"debut", team, "standin", st.year, round, kDebut});
}

// a new talent takes the place (and the id) of a driver nobody uses any more: nothing of the old one is his
void forget_person(State &st, Driver &d)
{
    for (auto &[id, o] : st.drivers)
        for (Milestone &m : o.milestones)
            if (m.kind == "rivalry" && m.about == d.id)
                m.about = d.name; // the others remember a person, not an id
    d.milestones.clear();
    d.c_starts = d.c_wins = d.c_podiums = d.c_points = d.titles = 0;
    std::erase_if(st.rivalries, [&](const Rivalry &x) { return x.a == d.id || x.b == d.id; });
    std::erase_if(st.recalled, [&](const auto &x) { return ("|" + x.first + "|").find("|" + d.id + "|") != std::string::npos; });
}

void follow_person(State &st, const std::string &from, const std::string &to)
{
    for (auto &[id, o] : st.drivers)
        for (Milestone &m : o.milestones)
            if (m.kind == "rivalry" && m.about == from)
                m.about = to;
    // his rivalries carry the new name already: none with himself, and one a pair
    std::vector<Rivalry> kept;
    for (const Rivalry &x : st.rivalries) {
        auto same = std::find_if(kept.begin(), kept.end(), [&](const Rivalry &y) { return y.a == x.a && y.b == x.b; });
        if (x.a == x.b)
            continue;
        if (same == kept.end())
            kept.push_back(x);
        else if (x.level > same->level)
            *same = x;
    }
    st.rivalries = std::move(kept);
    std::map<std::string, int> recalled;
    for (const auto &[key, year] : st.recalled) {
        std::string now = key;
        for (size_t at = 0; (at = now.find('|', at)) != std::string::npos; ++at)
            if (now.compare(at + 1, from.size(), from) == 0 && (at + 1 + from.size() == now.size() || now[at + 1 + from.size()] == '|'))
                now.replace(at + 1, from.size(), to);
        recalled[now] = std::max(recalled[now], year);
    }
    st.recalled = std::move(recalled);
}

namespace {
