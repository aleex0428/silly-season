// 1.4.2: the yearbook: each season kept as one page (player.hpp, Yearbook), with what the career really had. It reads the market
// and never touches it. Names are kept as they were that season, teams by their id.
// Included by market.cpp inside its anonymous namespace, after memory.inl.

// the moves of that season: the signing, the surprise, who goes and who comes. Written again when the season turns: in My
// Team the winter's moves are the game's, and come after the last race
void book_market(const State &st, Yearbook &b)
{
    b.signing = b.surprise = b.goodbye = b.fresh = {};
    float best = -1, leap = 0, veteran = -1, kid = -1;
    for (const Move &m : st.history) {
        if (m.year != b.year)
            continue;
        const Driver *d = st.driver(m.driver);
        if (!d || m.driver == st.player)
            continue;
        const Team *from = st.team(m.from), *to = st.team(m.to);
        if (m.kind == "retirement") {
            if (m.round <= 0 && m.from.empty())
                continue; // a free driver who stops quietly
            const int seasons = std::max(career_totals(st, *d).seasons, 1);
            if (static_cast<float>(seasons) > veteran) {
                veteran = static_cast<float>(seasons);
                b.goodbye = {d->name, m.from, seasons};
            }
        } else if (m.kind == "promotion" && to) {
            if (d->potential() > kid) {
                kid = d->potential();
                b.fresh = {d->name, m.to, d->age(b.year)};
            }
        } else if ((m.kind == "transfer" || m.kind == "comeback") && to) {
            if (value(*d) > best) {
                best = value(*d);
                b.signing = {d->name, m.to, 0};
            }
        }
    }
    for (const Move &m : st.history) { // the longest step up of the rest
        if (m.year != b.year || m.kind != "transfer" || m.driver == st.player)
            continue;
        const Driver *d = st.driver(m.driver);
        const Team *from = st.team(m.from), *to = st.team(m.to);
        if (d && from && to && d->name != b.signing.who && to->attraction() - from->attraction() > std::max(leap, 6.0f)) {
            leap = to->attraction() - from->attraction();
            b.surprise = {d->name, m.to, 0};
        }
    }
}

void book_moments(const State &st, const std::vector<const Driver *> &field, Yearbook &b)
{
    struct Seen {
        BookMoment m;
        int weight = 0;
    };
    std::vector<Seen> all;
    if (const Driver *me = b.mine ? st.driver(st.player) : nullptr) {
        int best = 0, at = 0;
        for (size_t i = 0; i < me->race_pos.size(); ++i)
            if (const int p = me->race_pos[i]; p > 0 && (!best || p < best)) {
                best = p;
                at = static_cast<int>(i) + 1;
            }
        // called a first only when nothing can have come before this career
        const bool followed = me->regen || milestone(*me, "debut") || (me->kind == "player" && st.recalled.count(kFromStart) > 0);
        const bool first_win = best == 1 && me->c_wins == 0 && never_before(st, *me, false), first_podium = best > 0 && best <= 3 && me->c_podiums == 0 && followed;
        if (best > 0)
            all.push_back({{first_win ? "win" : first_podium ? "podium" : "best", "", b.my_team, at, best}, 100});
    }
    if (b.top.size() > 1) {
        const bool his = b.mine && field[0]->id == st.player;
        all.push_back({{his ? "my_title" : "title", b.top[0].who, b.top[0].team, st.round, b.top[0].value - b.top[1].value}, 90});
    }
    for (const auto &[id, d] : st.drivers)
        for (const Milestone &m : d.milestones)
            if (m.year == b.year && m.kind == "win" && id != st.player)
                all.push_back({{"first_win", d.name, m.team, m.round, 0}, 70});
    for (const NewsItem &n : st.news) {
        if (n.year != b.year || n.driver.empty() || n.driver == st.player || !st.driver(n.driver))
            continue;
        const std::string &who = st.driver(n.driver)->name;
        if (n.kind == "sacking" && n.topic.empty())
            all.push_back({{"sacked", who, n.from, n.round, 0}, 60});
        else if (n.kind == "collapse" && n.big)
            all.push_back({{"torn", who, n.from, n.round, 0}, 80});
        else if (n.kind == "official" && n.big && !n.to.empty())
            all.push_back({{"bomb", who, n.to, n.round, 0}, 75});
    }
    std::stable_sort(all.begin(), all.end(), [](const Seen &x, const Seen &y) { return x.weight > y.weight; });
    std::set<std::string> kinds;
    for (const Seen &x : all) // three different ones
        if (b.moments.size() < 3 && kinds.insert(x.m.kind).second)
            b.moments.push_back(x.m);
    std::stable_sort(b.moments.begin(), b.moments.end(), [](const BookMoment &x, const BookMoment &y) { return x.round < y.round; });
}

void yearbook_closing(State &st, const Settings &s)
{
    if (!s.yearbook || std::any_of(st.books.begin(), st.books.end(), [&](const Yearbook &b) { return b.year == st.year; }))
        return;
    std::vector<const Driver *> field;
    for (const auto &[id, d] : st.drivers)
        if (d.starts > 0)
            field.push_back(&d);
    if (field.size() < 4)
        return;
    std::sort(field.begin(), field.end(), [](const Driver *a, const Driver *b) {
        return a->points != b->points ? a->points > b->points : a->wins != b->wins ? a->wins > b->wins : a->id < b->id;
    });
    if (field[0]->points <= 0)
        return;
    const std::string own = st.team(st.player_team) ? st.player_team : "#own";
    auto team_of = [&](const Driver &d) { return d.id == st.player || (!st.own_mate.empty() && d.id == st.own_mate) ? own : d.team; };
    Yearbook b;
    b.year = st.year;
    b.season = st.season_index + 1;
    b.wins = field[0]->wins;
    for (size_t i = 0; i < field.size() && i < 5; ++i)
        b.top.push_back({field[i]->name, team_of(*field[i]), field[i]->points});
    for (size_t i = 0; i < field.size(); ++i)
        if (field[i]->id == st.player && !st.player.empty()) {
            const Driver &me = *field[i];
            const HeadToHead h = head_to_head(st, me);
            b.mine = true;
            b.my_team = own;
            b.place = static_cast<int>(i) + 1;
            b.points = me.points;
            b.podiums = me.podiums;
            b.my_wins = me.wins;
            b.ahead = h.ahead;
            b.behind = h.behind;
            if (const Driver *mate = st.driver(h.mate))
                b.mate = mate->name;
        }
    book_market(st, b);
    book_moments(st, field, b);
    st.books.push_back(std::move(b));
    if (st.books.size() > kBooks)
        st.books.erase(st.books.begin());
}

void yearbook_turned(State &st)
{
    if (st.observer && !st.books.empty() && st.books.back().year == st.year - 1)
        book_market(st, st.books.back());
}

} // namespace

std::vector<Yearbook> past_books(const State &st)
{
    std::vector<Yearbook> out;
    for (const State::Award &a : st.awards) {
        auto has = [&](const std::vector<Yearbook> &list) { return std::any_of(list.begin(), list.end(), [&](const Yearbook &b) { return b.year == a.year; }); };
        if (a.key != "champion" || a.year >= st.year || has(st.books) || has(out))
            continue;
        Yearbook b;
        b.year = a.year;
        b.season = std::max(0, st.season_index + 1 - (st.year - a.year));
        b.top.push_back({a.name, "", 0}); // his points are in the award's own line
        book_market(st, b);
        out.push_back(std::move(b));
    }
    return out;
}

// a signing it tells never happened: the game turned it down
void unwrite_signing(State &st, const std::string &driver, const std::string &team)
{
    const Driver *d = st.driver(driver);
    if (!d || st.books.empty())
        return;
    Yearbook &b = st.books.back();
    for (BookRow *r : {&b.signing, &b.surprise, &b.fresh})
        if (r->who == d->name && r->team == team)
            *r = {};
    std::erase_if(b.moments, [&](const BookMoment &m) { return m.kind == "bomb" && m.who == d->name && m.team == team; });
}

namespace {
