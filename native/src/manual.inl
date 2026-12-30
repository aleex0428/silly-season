// 1.4.2: signings by hand (State::picks, player.hpp): the player says who takes a seat next season, and the market moves
// around it. Included by market.cpp after offers.inl. Its own draws come from side_rng(), never from the market's shared
// one: with nothing picked, the market is the one it always was.
//
// A pick rules next season's plan from the moment it is made (plan_market, projected_grid), but what it breaks (the deals of
// that driver elsewhere, whoever was coming to that seat) breaks at the next race: until then it can be taken back and
// nothing has happened.

// renew.inl
void renewals_round(State &st, const Settings &s);
void renewals_signed(State &st);
void undo_renewal(State &st, const std::string &driver, bool tell);
void shelve_renewal(State &st, const std::string &driver, Pick &by);
void unshelve(State &st, const std::vector<Renewal> &list);
const Pick *swapped_with(const State &st, const Pick &p);
// exits.inl
const Exit *exit_of(const State &st, const std::string &driver);
bool talked_round(const State &st, const std::string &driver);
void drop_exits(State &st, const Settings &s);

const Pick *pick_at(const State &st, const std::string &team, int seat)
{
    for (const Pick &p : st.picks)
        if (p.team == team && p.seat == seat)
            return &p;
    return nullptr;
}

// he loses this team's seat to a pick: his contract, or his deal to come, gives him nothing there
bool pushed_out(const State &st, const std::string &driver, const std::string &team)
{
    for (const Pick &p : st.picks)
        if (p.team == team && (std::find(p.out.begin(), p.out.end(), driver) != p.out.end() || std::find(p.dropped.begin(), p.dropped.end(), driver) != p.dropped.end()))
            return !pick_for(st, driver) || pick_for(st, driver)->team != team;
    return false;
}

// he goes where the pick says, whatever he has signed
bool picked_elsewhere(const State &st, const std::string &driver, const std::string &team)
{
    const Pick *p = pick_for(st, driver);
    return p && p->team != team;
}

// the seat he has can't be touched (the player's own, a protected team-mate): he stays in it
bool put_there(const State &st, const Settings &s, const std::string &driver)
{
    for (const Team &t : st.teams)
        for (int k = 0; k < 2; ++k)
            if (t.seats[static_cast<size_t>(k)] == driver && st.held(t, k, s))
                return true;
    return false;
}

// the picks go into next season's plan, right after the seats nobody can touch
void plan_picks(const State &st, const Settings &s, uint64_t seed, Plan &plan, std::set<std::string> &assigned)
{
    for (const Pick &p : st.picks) {
        const Team *t = st.team(p.team);
        const Driver *d = st.driver(p.driver);
        if (!t || !t->active || !d || !eligible(*d, st, s) || !st.seatable(d->id) || assigned.count(d->id))
            continue;
        auto &g = plan.grid[t->id];
        size_t k = static_cast<size_t>(p.seat);
        if (!g[k].empty() && !pick_at(st, t->id, 1 - p.seat))
            k = 1 - k;
        if (!g[k].empty())
            continue;
        g[k] = d->id;
        assigned.insert(d->id);
        if (d->team == t->id && d->contract > st.year)
            continue; // his contract runs on: nothing to sign
        plan.kind[d->id] = move_kind(st, *d, *t);
        Rng lr(mix(seed, hash_str(d->id)));
        plan.until[d->id] = st.year + contract_length(lr, *d, st.year + 1, s.personality);
        for (const Deal &x : st.deals) // the years already told stay
            if (x.driver == d->id && x.team == t->id && !x.fake && x.stage != Stage::collapsed && x.until > st.year)
                plan.until[d->id] = x.until;
        if (p.until && !announced(st, d->id, t->id)) // 1.4.3: the ones he said, until it is official
            plan.until[d->id] = p.until;
    }
}

template <class T, class B>
void pick_news(State &st, const char *kind, const std::string &driver, const std::string &to, const std::string &from, const T &title, const B &body, bool big)
{
    add_news(st, st.round, kind, title, body, big);
    tag_news(st, driver, to, from, 0, big);
}

// a deal the player's hand breaks. by_team: the team changes its mind, not the driver
void break_deal(State &st, const Settings &s, Deal &x, bool by_team)
{
    const Stage was = x.stage;
    const bool fake = x.fake, stayed = x.kind == "renewal";
    x.stage = Stage::collapsed;
    x.waits.clear();
    const std::string who = driver_name(st, x.driver), team = team_name(st, x.team), driver = x.driver, to = x.team;
    const int pick = st.next_news_id;
    if (was == Stage::official && !fake) // it had been announced: a bombshell
        pick_news(st, "collapse", driver, "", to, [&](text::Lang l) { return text::h_torn_up(l, pick, who, team, by_team); },
                  [&](text::Lang l) { return text::torn_up(l, pick, who, team, by_team, stayed); }, true);
    else if (was != Stage::rumour && !fake && s.rumours != Rumours::off)
        pick_news(st, "collapse", driver, to, "", [&](text::Lang l) { return text::h_collapse(l, pick, who, team, false); },
                  [&](text::Lang l) { return std::string(text::collapse(l, pick, who, team, false)); }, false);
}

void break_deal(State &st, const Settings &s, Deal &x, bool by_team);

// who would have each seat given by hand, from the contracts and the deals as they stand now
void refresh_outs(State &st, const Settings &s)
{
    std::map<std::string, std::array<std::string, 2>> had; // team -> its seats without his hand
    for (const Pick &p : st.picks)
        if (!had.count(p.team))
            had[p.team] = grid_as(st, s, p.team)[p.team];
    for (Pick &p : st.picks) {
        p.out.clear();
        const std::string &who = had[p.team][static_cast<size_t>(p.seat)];
        const Driver *d = st.driver(who);
        // once told, what was coming to it has been broken: a deal made since then is for the other car
        const bool his_car = d && d->team == p.team && d->contract > st.year;
        if (d && who != p.driver && who != st.player && !picked_elsewhere(st, who, p.team) && (his_car || !p.told))
            p.out.push_back(who);
        // also the one who has that car under contract and is only close to going elsewhere: he hasn't gone
        if (const Team *t = st.team(p.team))
            if (const std::string &now = t->seats[static_cast<size_t>(p.seat)]; now != who && now != p.driver && now != st.player)
                if (const Driver *o = st.driver(now); o && o->contract > st.year && !o->retiring && !o->released && !pick_for(st, now) &&
                    std::none_of(st.deals.begin(), st.deals.end(), [&](const Deal &x) { return x.driver == now && x.team != p.team && !x.fake && x.stage == Stage::official; }))
                    p.out.push_back(now);
        if (!p.told && pick_at(st, p.team, 1 - p.seat)) // both cars given: nobody else who was coming fits
            for (const Deal &x : st.deals)
                if (x.team == p.team && !x.fake && x.stage != Stage::collapsed && x.driver != p.driver && (!pick_for(st, x.driver) || pick_for(st, x.driver)->team != p.team) &&
                    std::find(p.out.begin(), p.out.end(), x.driver) == p.out.end())
                    p.out.push_back(x.driver);
    }
}

// a team with more people coming than seats: the deals not announced yet give way, the weakest first
void break_overflow(State &st, const Settings &s, const std::string &team)
{
    const Team *t = st.team(team);
    if (!t)
        return;
    const std::vector<std::string> in = settled_there(st, *t, false);
    size_t room = in.size() >= 2 ? 0 : 2 - in.size();
    std::vector<int> agreed;
    for (const Deal &x : st.deals)
        if (!x.fake && x.stage == Stage::agreed && x.team == team && st.driver(x.driver) && std::find(in.begin(), in.end(), x.driver) == in.end())
            agreed.push_back(x.id); // a deal of a driver who is gone takes no seat
    std::stable_sort(agreed.begin(), agreed.end(), [&](int a, int b) { return value(*st.driver(deal_by_id(st, a)->driver)) > value(*st.driver(deal_by_id(st, b)->driver)); });
    for (size_t i = room; i < agreed.size(); ++i)
        break_deal(st, s, *deal_by_id(st, agreed[i]), true);
}

// a seat goes back to the market: what was signed for it ends here. A rumour or some talks may still come true: the market decides
// later: who doesn't fit any more is told so at the next race (exits_round)
void take_back(State &st, const Settings &s, const std::string &team, int seat, bool later = false)
{
    const Pick *had = pick_at(st, team, seat);
    if (!had)
        return;
    const Pick p = *had;
    std::erase_if(st.picks, [&](const Pick &x) { return x.team == team && x.seat == seat; });
    settle_exits(st); // 1.4.5: his last year was in that seat
    if (p.told) {
        std::vector<int> off;
        for (const Deal &x : st.deals) // a renewal stays: the market does the same; not one with the years he said (1.4.3)
            if (x.driver == p.driver && x.team == team && !x.fake && (x.kind != "renewal" || p.until) && (x.stage == Stage::agreed || x.stage == Stage::official))
                off.push_back(x.id);
        for (int id : off)
            break_deal(st, s, *deal_by_id(st, id), true);
    }
    refresh_outs(st, s);
    unshelve(st, p.shelved); // 1.4.3
    if (later)
        return;
    break_overflow(st, s, team);
    if (const Driver *d = st.driver(p.driver); d && !d->team.empty() && d->team != team)
        break_overflow(st, s, d->team);
}

// what a pick breaks, at the race after it was made
void pick_strikes(State &st, const Settings &s)
{
    for (Pick &p : st.picks) {
        p.told = true;
        std::vector<int> gone, unwanted;
        for (const Deal &x : st.deals) {
            if (x.stage == Stage::collapsed)
                continue;
            if (x.driver == p.driver && x.team != p.team)
                gone.push_back(x.id);
            else if (x.team == p.team && pushed_out(st, x.driver, x.team))
                unwanted.push_back(x.id);
        }
        for (int id : gone)
            break_deal(st, s, *deal_by_id(st, id), false);
        for (int id : unwanted)
            break_deal(st, s, *deal_by_id(st, id), true);
    }
}

// picks that make no sense any more
void tidy_picks(State &st, const Settings &s, bool tell)
{
    if (st.picks.empty())
        return;
    if (!s.manual || st.observer || st.real || st.single) {
        while (!st.picks.empty())
            take_back(st, s, st.picks.back().team, st.picks.back().seat);
        return;
    }
    const Offer *deal = st.player_deal();
    auto worth = [&](const Pick &p) { return st.driver(p.driver) ? value(*st.driver(p.driver)) : -1.0f; };
    for (const Pick &p : std::vector<Pick>(st.picks)) {
        const Team *t = st.team(p.team);
        const Driver *d = st.driver(p.driver);
        const Pick *other = pick_at(st, p.team, 1 - p.seat);
        // the player signed there in the game with both seats given: the weaker one goes
        const bool his = deal && t && deal->team == t->id && other && (worth(p) != worth(*other) ? worth(p) < worth(*other) : p.seat == 1);
        if (t && t->active && d && eligible(*d, st, s) && st.seatable(d->id) && !st.held(*t, p.seat, s) && !put_there(st, s, d->id) && !his)
            continue;
        take_back(st, s, p.team, p.seat);
        if (!tell || !t || !d)
            continue;
        const int pick = st.next_news_id;
        const std::string who = driver_name(st, p.driver), team = t->name;
        add_news(st, st.round, "player", [&](text::Lang l) { return text::h_pick_off(l, team); },
                 [&](text::Lang l) { return text::pick_off(l, pick, who, team); }, true);
        tag_news(st, d->id, t->id);
        st.news.back().topic = "pick_off";
    }
}

// the race weekends after a pick: it is told as any other signing, a rumour first, and it is official before the season ends
// it is signed: who had the seat under contract is let go, and the one who comes has left his own team for good. From here
// nobody has an old contract to go back to, also if he changes his mind
void seal(State &st, Pick &p)
{
    if (p.sealed)
        return;
    p.sealed = true;
    const Team *t = st.team(p.team);
    for (const std::string &who : std::vector<std::string>(p.out)) {
        Driver *d = st.driver(who);
        const bool signed_elsewhere = std::any_of(st.deals.begin(), st.deals.end(), [&](const Deal &x) { return x.driver == who && x.team != p.team && !x.fake && (x.stage == Stage::official || x.stage == Stage::agreed); });
        if (!d || !t || d->team != t->id || d->contract <= st.year || d->retiring || pick_for(st, who))
            continue; // only who had a contract: anybody else was leaving
        d->contract = st.year;
        p.dropped.push_back(who);
        if (signed_elsewhere)
            continue; // he has somewhere to go: that is the story
        const int pick = st.next_news_id;
        const std::string name = driver_name(st, who), team = t->name;
        pick_news(st, "sacking", who, "", t->id, [&](text::Lang l) { return text::h_shown_out(l, pick, name, team); },
                  [&](text::Lang l) { return text::shown_out(l, pick, name, team); }, false);
        st.news.back().topic = "shown_out";
        st.news.back().official = true;
    }
    if (Driver *d = st.driver(p.driver); d && t && !d->team.empty() && d->team != t->id && d->contract > st.year)
        d->contract = st.year;
}

void manual_round(State &st, const Settings &s, int round, double progress)
{
    exits_round(st, s); // 1.4.5
    renewals_round(st, s); // 1.4.3
    if (st.picks.empty())
        return;
    tidy_picks(st, s, true);
    refresh_outs(st, s);
    pick_strikes(st, s);
    refresh_outs(st, s);
    const int left = st.rounds - round;
    std::vector<std::pair<int, std::string>> opened;
    Rng r = side_rng(st, 0x3a2d1ull);
    // 1.4.3: two who change places go step by step together, and it is told once
    std::map<std::string, int> step; // where each one is before this race: 0 nothing yet, 1 a rumour, 2 talks, 3 agreed, 4 official
    for (const Pick &p : st.picks) {
        const Deal *x = find_deal(st, p.driver);
        step[p.driver] = !x || x->fake ? 0 : x->stage == Stage::rumour ? 1 : x->stage == Stage::talks ? 2 : x->stage == Stage::agreed ? 3 : 4;
    }
    std::map<std::string, bool> together; // the two of them, once: whether they move on
    const int news_before = st.next_news_id;
    for (Pick &p : st.picks) {
        const Driver *d = st.driver(p.driver);
        const Team *t = st.team(p.team);
        if (!d || !t)
            continue;
        if (d->team == t->id) { // he stays: his contract, or a renewal like the others. Whoever had that car goes
            if (progress >= 0.45 && (left <= 3 || r.chance(0.4)))
                seal(st, p);
            continue;
        }
        const std::string who = driver_name(st, d->id), team = t->name, from = d->team.empty() ? std::string() : team_name(st, d->team), from_id = d->team;
        Deal *deal = find_deal(st, d->id);
        const int pick = r.range(0, 9);
        const bool quiet = s.rumours == Rumours::off;
        if (deal && deal->stage == Stage::official)
            continue;
        if (deal && !deal->fake && p.until)
            deal->until = p.until;
        const Pick *with = swapped_with(st, p);
        if (with && step[p.driver] > step[with->driver])
            continue; // the other one catches up first
        if (!deal || deal->fake) {
            if (deal)
                deal->stage = Stage::collapsed;
            Rng lr(mix(plan_seed(st, false), hash_str(d->id)));
            Deal x{d->id, t->id, move_kind(st, *d, *t), st.year + 1, p.until ? p.until : st.year + contract_length(lr, *d, st.year + 1, s.personality),
                   quiet || left <= 2 ? Stage::talks : Stage::rumour, false, round};
            if (x.stage == Stage::rumour)
                x.source = pick_outlet(st, r, false);
            const int source = x.source;
            const bool rumour = x.stage == Stage::rumour;
            add_deal(st, x);
            if (quiet)
                continue;
            if (rumour)
                pick_news(st, "rumour", d->id, t->id, from_id, [&](text::Lang l) { return text::h_rumour(l, pick, who, team); },
                          [&](text::Lang l) {
                              return std::string(text::outlet_label(l, source, outlet_rating(st, source)) + ": " + text::rumour(l, pick, who, team, from));
                          }, false);
            else
                pick_news(st, "talks", d->id, t->id, "", [&](text::Lang l) { return text::h_talks(l, pick, who, team); },
                          [&](text::Lang l) { return std::string(text::talks(l, pick, who, team)); }, false);
            continue;
        }
        if (with && step[p.driver] == step[with->driver]) {
            const std::string both = std::min(p.driver, with->driver);
            if (!together.count(both))
                together[both] = left <= 3 || r.chance(0.6);
            if (!together[both])
                continue;
        } else if (left > 3 && !r.chance(0.6)) {
            continue;
        }
        if (deal->stage == Stage::rumour) {
            deal->stage = Stage::talks;
            if (!quiet)
                pick_news(st, "talks", d->id, t->id, "", [&](text::Lang l) { return text::h_talks(l, pick, who, team); },
                          [&](text::Lang l) { return std::string(text::talks(l, pick, who, team)); }, false);
        } else if (deal->stage == Stage::talks) {
            deal->stage = Stage::agreed;
        } else if (progress >= 0.45) {
            const int id = deal->id;
            announce_official(st, s, r, *deal, round);
            if (!from_id.empty())
                opened.push_back({id, from_id});
            seal(st, p);
        }
    }
    tell_swaps(st, news_before);
    if (!opened.empty())
        dominoes(st, s, r, plan_market(st, s, plan_seed(st, false)), opened, round, 1);
}

// the season is over: what wasn't signed yet is signed now
void manual_settled(State &st, const Settings &s)
{
    renewals_round(st, s); // 1.4.3
    if (st.picks.empty())
        return;
    refresh_outs(st, s);
    for (Pick &p : st.picks)
        seal(st, p);
    renewals_signed(st);
}

} // namespace

const Pick *pick_for(const State &st, const std::string &driver)
{
    for (const Pick &p : st.picks)
        if (p.driver == driver)
            return &p;
    return nullptr;
}

// his signing for that team is official already: it can be broken, not changed
bool announced(const State &st, const std::string &driver, const std::string &team)
{
    return std::any_of(st.deals.begin(), st.deals.end(), [&](const Deal &x) { return x.driver == driver && x.team == team && !x.fake && x.stage == Stage::official; });
}

bool manual_on(const State &st, const Settings &s) { return s.manual && player_market(st) && !st.finalised; }

bool seat_pickable(const State &st, const Settings &s, const std::string &team, int seat)
{
    const Team *t = st.team(team);
    if (!manual_on(st, s) || !t || !t->active || seat < 0 || seat > 1 || st.held(*t, seat, s))
        return false;
    const Offer *deal = st.player_deal();
    return !deal || deal->team != team || player_deal_seat(st, *t) != seat;
}

namespace {
// who has that seat of next season as things stand
std::string seat_taken_by(const State &st, const Settings &s, const std::string &team, int seat)
{
    const auto g = projected_grid(st, s);
    const auto it = g.find(team);
    return it == g.end() ? std::string() : it->second[static_cast<size_t>(seat)];
}

PickView view_of(const State &st, const Settings &s, const std::string &driver, const std::string &team, const std::string &has_it)
{
    PickView v;
    v.driver = driver;
    const Driver *d = st.driver(driver);
    if (!d || d->retired || driver == st.player || d->kind == "player" || left_out(*d, st, s) || st.shielded(driver) || put_there(st, s, driver))
        return v; // not on the list
    if (d->retiring || !st.seatable(driver)) {
        v.state = d->retiring ? "retiring" : "reserve";
        if (const Team *r = d->retiring ? nullptr : reserve_team_of(st, driver))
            v.team = r->id;
        return v;
    }
    v.ok = true;
    if (has_it == driver) {
        v.state = "here";
        return v;
    }
    if (talked_round(st, driver)) { // 1.4.5: one more year, and there
        v.ok = false;
        v.state = "last";
        v.team = d->team;
        return v;
    }
    const Deal *best = nullptr;
    for (const Deal &x : st.deals)
        if (x.driver == driver && !x.fake && x.stage != Stage::collapsed && x.stage != Stage::rumour && (!best || x.stage > best->stage))
            best = &x;
    if (best && best->team == d->team && best->stage != Stage::talks) { // he has renewed there
        v.state = "contract";
        v.team = d->team;
        v.until = std::max(best->until, st.year + 1);
    } else if (best && best->team != team) {
        v.state = best->stage == Stage::official ? "official" : best->stage == Stage::agreed ? "agreed" : "talks";
        v.team = best->team;
    } else if (!d->team.empty()) {
        v.state = d->contract > st.year && !d->released && !d->wants_out ? "contract" : "ending";
        v.team = d->team;
        v.until = d->contract;
    } else {
        v.state = d->kind == "f2" ? "f2" : "free";
    }
    return v;
}
} // namespace

PickView pick_view(const State &st, const Settings &s, const std::string &team, int seat, const std::string &driver)
{
    PickView none;
    none.driver = driver;
    return seat_pickable(st, s, team, seat) ? view_of(st, s, driver, team, seat_taken_by(st, s, team, seat)) : none;
}

std::vector<PickView> pick_pool(const State &st, const Settings &s)
{
    std::vector<PickView> out;
    if (!manual_on(st, s))
        return out;
    for (const auto &[id, d] : st.drivers)
        if (PickView v = view_of(st, s, id, {}, {}); !v.state.empty())
            out.push_back(std::move(v));
    std::stable_sort(out.begin(), out.end(), [&](const PickView &a, const PickView &b) { return value(*st.driver(a.driver)) > value(*st.driver(b.driver)); });
    return out;
}

std::vector<PickView> pick_list(const State &st, const Settings &s, const std::string &team, int seat)
{
    std::vector<PickView> out;
    if (!seat_pickable(st, s, team, seat))
        return out;
    const std::string has_it = seat_taken_by(st, s, team, seat);
    for (const auto &[id, d] : st.drivers)
        if (PickView v = view_of(st, s, id, team, has_it); !v.state.empty())
            out.push_back(std::move(v));
    std::stable_sort(out.begin(), out.end(), [&](const PickView &a, const PickView &b) { return value(*st.driver(a.driver)) > value(*st.driver(b.driver)); });
    return out;
}

bool pick_seat(State &st, const Settings &s, const std::string &team, int seat, const std::string &driver, int years)
{
    if (!pick_view(st, s, team, seat, driver).ok)
        return false;
    const Driver &d = *st.driver(driver);
    const bool signs = d.team != team || d.contract <= st.year; // otherwise his contract runs on: nothing to sign
    const int until = signs && years > 0 ? st.year + std::min(years, kHandYears) : 0;
    for (Pick &had : st.picks)
        if (had.team == team && had.seat == seat && had.driver == driver) { // the same one: only the years can change
            if (!until || had.until == until || announced(st, driver, team))
                return false;
            had.until = until;
            return true;
        }
    Pick p;
    if (d.team != team)
        shelve_renewal(st, driver, p); // 1.4.3: his longer contract, of this same season
    std::vector<Renewal> freed; // what the picks that go had put aside
    for (const Pick &x : st.picks)
        if (x.driver == driver || (x.team == team && x.seat == seat))
            freed.insert(freed.end(), x.shelved.begin(), x.shelved.end());
    p.until = until;
    p.team = team;
    p.seat = seat;
    p.driver = driver;
    p.round = st.round;
    if (const Pick *before = pick_at(st, team, seat)) {
        p.dropped = before->dropped;
        if (before->told) // the paddock had heard of him: he loses it now
            p.dropped.push_back(before->driver);
    }
    std::erase(p.dropped, driver);
    std::erase_if(st.picks, [&](const Pick &x) { return x.driver == driver || (x.team == team && x.seat == seat); });
    st.picks.push_back(std::move(p));
    refresh_outs(st, s);
    for (const std::string &who : std::vector<std::string>(st.picks.back().out)) // the seat of one renewed this season
        shelve_renewal(st, who, st.picks.back());
    unshelve(st, freed);
    settle_exits(st); // 1.4.5
    return true;
}

bool unpick_seat(State &st, const Settings &s, const std::string &team, int seat)
{
    if (!pick_at(st, team, seat) || st.finalised)
        return false;
    take_back(st, s, team, seat);
    return true;
}

void drop_picks(State &st, const Settings &s)
{
    if (!st.finalised)
        drop_exits(st, s); // 1.4.5
    while (!st.finalised && !st.picks.empty())
        take_back(st, s, st.picks.back().team, st.picks.back().seat);
    if (!st.finalised) // 1.4.3
        for (const Renewal &x : std::vector<Renewal>(st.renewals))
            undo_renewal(st, x.driver, true);
}

// what a pick would do besides, for the panel: the player's offers that go with it
std::vector<std::string> offers_lost(const State &st, const Settings &s, const std::string &team, int seat, const std::string &driver)
{
    std::vector<std::string> out;
    State then = st;
    if (!pick_seat(then, s, team, seat, driver))
        return out;
    for (const Offer &o : st.me.offers)
        if (!o.own && (o.state == "open" || o.state == "asked") && offer_impossible(then, o) && !offer_impossible(st, o))
            out.push_back(o.team);
    return out;
}

// the driver joins that team's academy (its family's), or none
bool can_join_academy(const State &st, const Settings &s, const std::string &driver)
{
    const Driver *d = st.driver(driver);
    return s.manual && s.academies && player_market(st) && d && d->team.empty() && !d->retired && !d->retiring && d->kind != "legend" && d->kind != "player" &&
           driver != st.player && d->age(st.year) <= 25 && !st.shielded(driver);
}

std::vector<std::string> academies(const State &st)
{
    std::vector<std::string> out;
    for (const Team *t : academy_teams(st))
        out.push_back(t->id);
    return out;
}

bool move_academy(State &st, const Settings &s, const std::string &driver, const std::string &team)
{
    Driver *d = st.driver(driver);
    const Team *t = team.empty() ? nullptr : st.team(team);
    if (!can_join_academy(st, s, driver) || (!team.empty() && !t))
        return false;
    const std::string family = t ? t->family : std::string();
    if (d->academy == family)
        return false;
    d->academy = family;
    // moved twice in one visit: only the last one is told
    std::erase_if(st.news, [&](const NewsItem &n) { return n.topic == "academy_hand" && n.driver == driver && n.year == st.year && n.round == st.round; });
    if (t) {
        const int n = st.next_news_id % 10, age = d->age(st.year);
        const std::string name = d->name, where = t->name;
        add_news(st, st.round, "academy", [&](text::Lang l) { return text::h_academy(l, name, where, n); },
                 [&](text::Lang l) { return text::academy(l, n, name, where, age); }, false);
        tag_news(st, driver, t->id);
        st.news.back().topic = "academy_hand";
    }
    return true;
}

namespace {
