// 1.4.3: two drivers change places, and contracts made longer by hand (player.hpp has the data). Included by market.cpp after
// manual.inl. A swap is two picks that name each other. A longer contract is in the driver's own contract from the moment it is
// made, so the whole market counts with it; what it was before stays in State::renewals, for him to change his mind that season.
// Nothing here draws from the market's shared randomness.

// the pick of the driver he changes places with, while both are still in it
const Pick *swapped_with(const State &st, const Pick &p)
{
    const Pick *x = p.swap.empty() ? nullptr : pick_for(st, p.swap);
    if (!x || x->swap != p.driver)
        return nullptr;
    // one of them goes back to where he drives now: he signs nothing, and there is nothing to tell together
    const Driver *a = st.driver(p.driver), *b = st.driver(x->driver);
    return a && b && a->team != p.team && b->team != x->team ? x : nullptr;
}

// what was told twice in the same visit (from that story on) is told as what it is: one exchange
void tell_swaps(State &st, int since)
{
    for (const Pick &p : st.picks) {
        const Pick *q = swapped_with(st, p);
        if (!q || q->driver < p.driver)
            continue;
        for (const char *kind : {"rumour", "talks", "official"}) {
            auto story = [&](const std::string &who) {
                return std::find_if(st.news.begin(), st.news.end(), [&](const NewsItem &n) { return n.id >= since && n.kind == kind && n.driver == who && n.topic.empty(); });
            };
            const auto a = story(p.driver), b = story(q->driver);
            if (a == st.news.end() || b == st.news.end())
                continue;
            const bool signed_ = std::string_view(kind) == "official";
            // it is told of the better of the two
            const Driver *x = st.driver(p.driver), *y = st.driver(q->driver);
            const bool first = !x || !y || value(*x) >= value(*y);
            const Pick &one = first ? p : *q, &two = first ? *q : p;
            const NewsItem kept = first ? *a : *b;
            const int id_a = a->id, id_b = b->id, pick = st.next_news_id;
            const std::string who = driver_name(st, one.driver), other = driver_name(st, two.driver), team = team_name(st, one.team), back = team_name(st, two.team);
            std::erase_if(st.news, [&](const NewsItem &n) { return n.id == id_a || n.id == id_b; });
            if (signed_)
                add_news(st, kept.round, kind, [&](text::Lang l) { return text::h_trade(l, pick, who, other); }, [&](text::Lang l) { return text::trade(l, pick, who, team, other, back); }, true);
            else
                add_news(st, kept.round, kind, [&](text::Lang l) { return text::h_trade_talk(l, pick, who, other); }, [&](text::Lang l) { return text::trade_talk(l, pick, who, team, other, back); }, false);
            NewsItem &n = st.news.back();
            n.driver = kept.driver, n.from = kept.from, n.to = kept.to, n.until = kept.until, n.big = kept.big, n.official = kept.official;
        }
    }
}

// a contract made longer by hand that still holds him
bool tied(const State &st, const std::string &driver)
{
    for (const Renewal &x : st.renewals)
        if (x.driver == driver) {
            const Driver *d = st.driver(driver);
            return d && d->team == x.team && d->contract == x.until && x.until > st.year;
        }
    return false;
}

bool kept_by_hand(const State &st, const std::string &driver)
{
    return tied(st, driver) && std::any_of(st.renewals.begin(), st.renewals.end(), [&](const Renewal &x) { return x.driver == driver && x.year == st.year; });
}

// in the drivers' order, whatever was done and undone
void keep_renewal(State &st, Renewal x)
{
    std::erase_if(st.renewals, [&](const Renewal &y) { return y.driver == x.driver; });
    st.renewals.insert(std::find_if(st.renewals.begin(), st.renewals.end(), [&](const Renewal &y) { return y.driver > x.driver; }), std::move(x));
}

// a seat given by hand leaves this season's longer contract of a driver without effect: it is kept with that seat
void shelve_renewal(State &st, const std::string &driver, Pick &by)
{
    for (const Renewal &x : std::vector<Renewal>(st.renewals))
        if (x.driver == driver && kept_by_hand(st, driver)) {
            by.shelved.push_back(x);
            undo_renewal(st, driver, false);
        }
}

// the one that holds him now is the older one it was made on top of
bool goes_on_from(const State &st, const Renewal &x)
{
    return x.older && std::any_of(st.renewals.begin(), st.renewals.end(), [&](const Renewal &y) { return y.driver == x.driver && y.year == x.older; });
}

// the seat is back on the market: the contracts it had put aside count again, unless another seat given by hand is in the way
void unshelve(State &st, const std::vector<Renewal> &list)
{
    for (const Renewal &x : list) {
        Driver *d = st.driver(x.driver);
        if (!d || d->team != x.team || d->contract != x.before || d->retiring || (tied(st, x.driver) && !goes_on_from(st, x)) || x.year != st.year)
            continue; // what it touched is signed: there is no way back
        Pick *by = nullptr;
        for (Pick &p : st.picks)
            if ((p.driver == x.driver && p.team != x.team) || (p.team == x.team && p.driver != x.driver && std::find(p.out.begin(), p.out.end(), x.driver) != p.out.end()))
                by = &p;
        if (by) {
            if (std::none_of(by->shelved.begin(), by->shelved.end(), [&](const Renewal &y) { return y.driver == x.driver; }))
                by->shelved.push_back(x);
            continue;
        }
        d->contract = x.until;
        d->clause_rank = 0;
        d->wants_out = false;
        keep_renewal(st, x);
    }
}

void tell_goes_on(State &st, const std::string &driver, const std::string &team, int until); // exits.inl

// this season's, back to the contract he had
void undo_renewal(State &st, const std::string &driver, bool tell)
{
    const auto it = std::find_if(st.renewals.begin(), st.renewals.end(), [&](const Renewal &x) { return x.driver == driver && x.year == st.year; });
    if (it == st.renewals.end())
        return;
    const Renewal x = *it;
    const bool held = tied(st, driver);
    st.renewals.erase(it);
    Driver *d = st.driver(driver);
    if (!d || !held)
        return; // it had ended in some other way
    d->contract = x.before;
    d->clause_rank = x.clause;
    d->wants_out = x.wanted_out;
    if (x.older) // the one he had was made longer by hand too
        keep_renewal(st, {x.driver, x.team, x.before, x.before, x.older, 0, x.clause, x.wanted_out, true});
    if (!tell || !x.told)
        return;
    const int pick = st.next_news_id, until = x.before;
    const std::string who = driver_name(st, driver), team = team_name(st, x.team);
    pick_news(st, "collapse", driver, x.team, "", [&](text::Lang l) { return text::h_renewal_off(l, who, team); }, [&](text::Lang l) { return text::renewal_off(l, pick, who, team, until); }, false);
}

// the race after: the paddock hears of them, and whoever was talking to him gives up
void renewals_round(State &st, const Settings &s)
{
    if (st.renewals.empty())
        return;
    const bool off = !s.manual || st.observer || st.real || st.single;
    for (const Renewal &old : std::vector<Renewal>(st.renewals)) {
        if (old.year != st.year)
            continue;
        if (off || !tied(st, old.driver)) {
            undo_renewal(st, old.driver, off);
            continue;
        }
        std::vector<int> gone;
        for (const Deal &x : st.deals)
            if (x.driver == old.driver && x.team != old.team && x.stage != Stage::collapsed && x.stage != Stage::official)
                gone.push_back(x.id);
        for (int id : gone)
            break_deal(st, s, *deal_by_id(st, id), false);
        break_overflow(st, s, old.team); // one too many now: who hasn't been announced
        if (old.told)
            continue;
        for (Renewal &x : st.renewals)
            if (x.driver == old.driver)
                x.told = true;
        const int pick = st.next_news_id;
        const std::string who = driver_name(st, old.driver), team = team_name(st, old.team);
        if (talked_round(st, old.driver)) { // 1.4.5: that is the story
            tell_goes_on(st, old.driver, old.team, old.until);
            continue;
        }
        pick_news(st, "official", old.driver, old.team, old.team, [&](text::Lang l) { return text::h_renewal(l, pick, who, team); },
                  [&](text::Lang l) { return std::string(text::renewal(l, pick, who, team, old.until)); }, false);
        st.news.back().until = old.until;
    }
}

// the season is over: who renewed because he was given his own seat is held by it as the others
void renewals_signed(State &st)
{
    for (const Pick &p : st.picks)
        if (const Driver *d = st.driver(p.driver); d && d->team == p.team && d->contract <= st.year) {
            int until = p.until;
            for (const Deal &x : st.deals)
                if (x.driver == p.driver && x.team == p.team && !x.fake && x.stage == Stage::official)
                    until = x.until;
            std::erase_if(st.renewals, [&](const Renewal &x) { return x.driver == p.driver; });
            if (p.until)
                keep_renewal(st, {p.driver, p.team, until, d->contract, st.year, 0, 0, false, true});
        }
}

// the new season is on: the ones that ended, or that he left behind, are forgotten
void renewals_turned(State &st)
{
    std::erase_if(st.renewals, [&](const Renewal &x) {
        const Driver *d = st.driver(x.driver);
        return !d || d->team != x.team || d->contract != x.until;
    });
    for (Renewal &x : st.renewals) // from here on it is simply his contract
        x.before = x.until, x.older = x.clause = 0, x.wanted_out = false;
}

} // namespace

int market_years(const State &st, const Settings &s, const std::string &driver)
{
    const Driver *d = st.driver(driver);
    if (!d)
        return 1;
    Rng lr(mix(plan_seed(st, false), hash_str(driver)));
    return std::clamp(contract_length(lr, *d, st.year + 1, s.personality), 1, kHandYears);
}

// how long a contract of his would run, with what he has signed
int runs_until(const State &st, const Settings &s, const std::string &driver)
{
    const Driver *d = st.driver(driver);
    if (!d)
        return 0;
    if (const Pick *p = pick_for(st, driver); p && p->until && !announced(st, driver, p->team))
        return p->until; // the years he had said for him
    for (const Deal &x : st.deals)
        if (x.driver == driver && !x.fake && (x.stage == Stage::official || x.stage == Stage::agreed) && x.until > st.year)
            return x.until;
    return d->contract > st.year ? d->contract : st.year + market_years(st, s, driver);
}

SeatGrid sitting_grid(const State &st, const Settings &s) { return sitting_grid(st, projected_grid(st, s)); }
SeatGrid sitting_grid(const State &st, SeatGrid g)
{
    std::set<std::string> in;
    for (const auto &[id, pair] : g)
        in.insert(pair.begin(), pair.end());
    for (const Team &t : st.teams)
        if (const auto it = g.find(t.id); it != g.end())
            for (size_t k = 0; k < 2; ++k)
                if (it->second[k].empty() && !t.seats[k].empty() && !in.count(t.seats[k]))
                    it->second[k] = t.seats[k];
    return g;
}

SwapView swap_view(const State &st, const Settings &s, const std::string &team, int seat, const std::string &driver)
{
    SwapView v;
    if (!seat_pickable(st, s, team, seat))
        return v;
    const auto g = sitting_grid(st, s);
    const auto here = g.find(team);
    if (here == g.end())
        return v;
    const std::string other = here->second[static_cast<size_t>(seat)];
    const Driver *a = st.driver(driver), *b = st.driver(other);
    if (!a || !b || other == driver || a->team.empty() || b->team.empty()) // the two race now
        return v;
    for (const auto &[id, pair] : g)
        for (int k = 0; k < 2; ++k)
            if (id != team && pair[static_cast<size_t>(k)] == driver) {
                v.team = id;
                v.seat = k;
            }
    if (v.team.empty() || !seat_pickable(st, s, v.team, v.seat) || !view_of(st, s, driver, team, other).ok || !view_of(st, s, other, v.team, driver).ok)
        return v;
    v.ok = true;
    v.other = other;
    v.until = runs_until(st, s, driver);
    v.other_until = runs_until(st, s, other);
    return v;
}

bool swap_seats(State &st, const Settings &s, const std::string &team, int seat, const std::string &driver)
{
    const SwapView v = swap_view(st, s, team, seat, driver);
    if (!v.ok)
        return false;
    State then = st;
    if (!pick_seat(then, s, team, seat, driver) || !pick_seat(then, s, v.team, v.seat, v.other))
        return false;
    for (Pick &p : then.picks) {
        if (p.driver == driver)
            p.swap = v.other, p.until = v.until;
        else if (p.driver == v.other)
            p.swap = driver, p.until = v.other_until;
        else
            continue;
        if (const Driver *d = then.driver(p.driver); d && d->team == p.team && d->contract > then.year)
            p.until = 0; // he goes back to where his contract is
    }
    st = std::move(then);
    return true;
}

namespace {
RenewView contract_view(const State &st, const Settings &s, const std::string &driver, const SeatGrid *projected);
void keep_view(const State &st, const Settings &s, const Driver &d, const Team &t, int seat, const SeatGrid *projected, RenewView &v); // exits.inl
} // namespace

RenewView renew_view(const State &st, const Settings &s, const std::string &driver, const SeatGrid *projected)
{
    RenewView v = contract_view(st, s, driver, projected);
    if (const Exit *x = exit_of(st, driver))
        v.hand = !x->hand || !x->back;
    if (!v.state.empty() && v.state != "held" && v.state != "stop" && v.state != "no_way") {
        v.can_stop = true;
        v.loses = std::any_of(st.deals.begin(), st.deals.end(), [&](const Deal &x) { return x.driver == driver && !x.fake && x.stage == Stage::official && x.team != st.driver(driver)->team; }); // his own renewal goes without a word
    }
    return v;
}

namespace {
RenewView contract_view(const State &st, const Settings &s, const std::string &driver, const SeatGrid *projected)
{
    RenewView v;
    const Driver *d = st.driver(driver);
    const Team *t = d ? st.team(d->team) : nullptr;
    if (!manual_on(st, s) || !t || !t->active || d->retired || driver == st.player || d->kind == "player" || left_out(*d, st, s) || st.shielded(driver))
        return v;
    int k = -1;
    for (int i = 0; i < 2; ++i)
        if (t->seats[static_cast<size_t>(i)] == driver)
            k = i;
    if (k < 0)
        return v;
    v.team = t->id;
    v.from = d->contract;
    const Pick *p = pick_for(st, driver);
    if (p && p->team == t->id)
        k = p->seat;
    v.seat = k;
    const Offer *mine = st.player_deal();
    const Deal *own = nullptr, *away = nullptr;
    for (const Deal &x : st.deals)
        if (x.driver == driver && !x.fake && (x.stage == Stage::official || x.stage == Stage::agreed))
            (x.team == t->id ? own : away) = &x;
    if (st.held(*t, k, s)) {
        v.state = "held";
    } else if (const Exit *x = exit_of(st, driver); d->retiring && x && x->hand && !x->told) { // 1.4.5: nobody knows yet: what he would have
        State then = st;
        keep_driver(then, s, driver);
        v = renew_view(then, s, driver);
        v.stops = true;
        return v;
    } else if (d->retiring) {
        keep_view(st, s, *d, *t, k, projected, v);
    } else if (talked_round(st, driver)) {
        v.state = "stays";
        v.until = d->contract;
        v.can_stop = true;
    } else if (p && p->team != t->id) {
        v.state = "given";
        v.team = p->team;
    } else if (pushed_out(st, driver, t->id)) {
        v.state = "gone";
    } else if (away && !p) {
        v.state = "signed";
        v.team = away->team;
    } else if (mine && mine->team == t->id && player_deal_seat(st, *t) == k) {
        v.state = "yours";
    } else if (d->contract <= st.year) { // his own seat, with a contract of so many years
        if (own && own->stage == Stage::official) {
            v.state = p && p->until ? "done" : "renewed";
            v.until = own->until;
            return v;
        }
        if (!seat_pickable(st, s, t->id, k))
            return v;
        v.state = "can";
        v.most = kHandYears;
        v.until = p ? p->until : 0;
        const auto known = projected ? projected->find(t->id) : SeatGrid::const_iterator{};
        const std::string has = projected && known != projected->end() ? known->second[static_cast<size_t>(k)] : seat_taken_by(st, s, t->id, k);
        v.breaks = has != driver && announced(st, has, t->id);
    } else if (own && own->stage == Stage::official) { // the market has done it already
        v.state = "renewed";
        v.until = own->until;
    } else if (std::vector<std::string> in = settled_there(st, *t, false); std::erase(in, driver), in.size() >= 2) {
        v.state = "taken"; // his team has announced two others: he was on his way out
    } else {
        for (const Renewal &x : st.renewals)
            if (x.driver == driver && x.year == st.year) {
                v.from = x.before;
                v.until = x.until;
            }
        v.most = std::clamp(st.year + 4 - v.from, 0, kHandYears);
        v.state = v.most > 0 ? "can" : "long";
    }
    return v;
}
} // namespace

bool renew(State &st, const Settings &s, const std::string &driver, int years)
{
    const RenewView v = renew_view(st, s, driver);
    if (v.state != "can" || v.stops || years < 1 || years > v.most || v.until == v.from + years)
        return false;
    Driver &d = *st.driver(driver);
    if (d.contract <= st.year)
        return pick_seat(st, s, std::string(d.team), v.seat, driver, years);
    auto it = std::find_if(st.renewals.begin(), st.renewals.end(), [&](const Renewal &x) { return x.driver == driver; });
    if (it == st.renewals.end() || it->year != st.year) {
        const int older = tied(st, driver) ? it->year : 0; // this one goes on from it
        keep_renewal(st, {driver, d.team, 0, d.contract, st.year, older, d.clause_rank, d.wants_out, false});
        it = std::find_if(st.renewals.begin(), st.renewals.end(), [&](const Renewal &x) { return x.driver == driver; });
    }
    it->until = it->before + years;
    it->told = false;
    d.contract = it->until;
    d.clause_rank = 0;
    d.wants_out = false;
    return true;
}

bool renew_costs(const State &st, const Settings &s, const std::string &driver)
{
    const Driver *d = st.driver(driver);
    for (const Offer &o : st.me.offers)
        if (d && o.team == d->team && !o.own && (o.state == "open" || o.state == "asked") && !offer_impossible(st, o)) {
            State then = st;
            return renew(then, s, driver, 1) && offer_impossible(then, o);
        }
    return false;
}

bool unrenew(State &st, const Settings &s, const std::string &driver)
{
    const Driver *d = st.driver(driver);
    if (!d || !manual_on(st, s) || d->retiring || talked_round(st, driver))
        return false;
    if (const Pick *p = pick_for(st, driver); p && p->team == d->team && p->until)
        return unpick_seat(st, s, std::string(p->team), p->seat);
    if (std::none_of(st.renewals.begin(), st.renewals.end(), [&](const Renewal &x) { return x.driver == driver && x.year == st.year; }))
        return false;
    undo_renewal(st, driver, true);
    return true;
}

namespace {
