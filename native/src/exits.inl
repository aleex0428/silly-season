// 1.4.5: who stops and who goes on, by hand (State::exits, player.hpp). Included by market.cpp after renew.inl.
//
// Told to stop, a driver is one of those who retire from that moment on (Driver::retiring), and what he had signed is put aside:
// at the next race it is told and all that breaks. Until then he can be let alone and nothing has happened.
// Who had announced it himself can be talked into one more year: a contract by hand (State::renewals) and his own seat by hand
// (State::picks), and only those. Without that seat he stops after all.
// Nothing here draws from the market's shared randomness.

const Exit *exit_of(const State &st, const std::string &driver)
{
    for (const Exit &x : st.exits)
        if (x.driver == driver)
            return &x;
    return nullptr;
}

// he had said that he stopped, and has one more year in his seat
bool talked_round(const State &st, const std::string &driver)
{
    const Exit *x = exit_of(st, driver);
    return x && !x->hand;
}

// told to stop: he races until the season ends
bool stops_by_hand(const State &st, const std::string &driver)
{
    const Exit *x = exit_of(st, driver);
    return x && x->hand && !x->back;
}

// told to stop and then to go on: this season he doesn't think of it again
bool goes_on_by_hand(const State &st, const std::string &driver)
{
    const Exit *x = exit_of(st, driver);
    return x && x->back;
}

void forget_exit(State &st, const std::string &driver)
{
    std::erase_if(st.exits, [&](const Exit &x) { return x.driver == driver; });
}

void tell_stops(State &st, const std::string &driver, const std::string &team)
{
    const Driver *d = st.driver(driver);
    const int pick = st.next_news_id, age = d->age(st.year), seasons = std::max(d->seasons, 1);
    const std::string who = driver_name(st, driver);
    pick_news(st, "retirement", driver, "", team, [&](text::Lang l) { return text::h_retirement(l, pick, who); },
              [&](text::Lang l) { return std::string(text::retirement(l, pick, who, age, seasons)); }, true);
}

void tell_goes_on(State &st, const std::string &driver, const std::string &team, int until)
{
    const int pick = st.next_news_id;
    const std::string who = driver_name(st, driver), where = team_name(st, team);
    pick_news(st, "official", driver, team, team, [&](text::Lang l) { return text::h_goes_on(l, pick, who); },
              [&](text::Lang l) { return text::goes_on(l, pick, who, where, until); }, false);
    st.news.back().until = until;
    st.news.back().topic = "goes_on";
}

// one more year ends with his seat: he stops, as he had said
void settle_exits(State &st)
{
    for (const Exit &x : std::vector<Exit>(st.exits)) {
        const Pick *p = pick_for(st, x.driver);
        Driver *d = st.driver(x.driver);
        if (x.hand || (d && p && p->team == x.team && d->team == x.team && tied(st, x.driver)))
            continue;
        const bool known = std::any_of(st.renewals.begin(), st.renewals.end(), [&](const Renewal &y) { return y.driver == x.driver && y.year == st.year && y.told; });
        forget_exit(st, x.driver);
        undo_renewal(st, x.driver, false);
        if (!d)
            continue;
        d->retiring = true;
        d->exit_reason = x.reason;
        if (!known)
            continue; // nobody had heard
        const int pick = st.next_news_id;
        const std::string who = driver_name(st, x.driver);
        pick_news(st, "retirement", x.driver, "", x.team, [&](text::Lang l) { return text::h_stops_after_all(l, pick, who); },
                  [&](text::Lang l) { return text::stops_after_all(l, pick, who); }, true);
    }
}

// in the order they were made
void put_back(State &st, const Deal &x)
{
    st.deals.insert(std::find_if(st.deals.begin(), st.deals.end(), [&](const Deal &y) { return y.id > x.id; }), x);
}

// nobody has heard that he stops: all as it was
void never_said(State &st, const Settings &s, const Exit &x)
{
    Driver *d = st.driver(x.driver);
    forget_exit(st, x.driver);
    if (!d)
        return;
    d->retiring = false;
    d->exit_reason = x.reason;
    for (const Deal &y : x.deals)
        put_back(st, y);
    unshelve(st, x.shelved);
    refresh_outs(st, s); // his seat can be somebody else's by hand
    for (const Pick &p : x.seat) {
        if (pick_at(st, p.team, p.seat) || !seat_pickable(st, s, p.team, p.seat) || !pick_seat(st, s, p.team, p.seat, x.driver))
            continue;
        Pick &now = st.picks.back();
        now.dropped = p.dropped, now.sealed = p.sealed, now.round = p.round, now.told = p.told, now.until = p.until, now.swap = p.swap;
        refresh_outs(st, s);
    }
}

// the seat of his team he would have: his car, or the other if somebody comes to his and that one is free. -1: neither
int seat_to_keep(const State &st, const Settings &s, const Team &t, int his, const SeatGrid *projected, bool *breaks)
{
    const SeatGrid now = projected ? SeatGrid{} : projected_grid(st, s);
    const SeatGrid &g = projected ? *projected : now;
    const auto it = g.find(t.id);
    auto free_for_him = [&](int k) { return seat_pickable(st, s, t.id, k) && !pick_at(st, t.id, k); };
    auto taken_by = [&](int k) { return it == g.end() ? std::string() : it->second[static_cast<size_t>(k)]; };
    const std::string &mate = t.seats[static_cast<size_t>(1 - his)];
    if (free_for_him(his) && taken_by(his).empty())
        return his;
    if (free_for_him(1 - his) && taken_by(1 - his).empty() && (mate.empty() || mate == st.player || announced(st, taken_by(his), t.id)))
        return 1 - his;
    if (!free_for_him(his))
        return -1;
    if (breaks)
        *breaks = announced(st, taken_by(his), t.id);
    return his;
}

// next season he is in one of that team's cars, or keeps the one he has
bool seated_at(const State &st, const Settings &s, const std::string &driver, const std::string &team)
{
    if (pushed_out(st, driver, team))
        return false;
    const SeatGrid g = projected_grid(st, s);
    for (const auto &[id, pair] : g)
        if (pair[0] == driver || pair[1] == driver)
            return id == team;
    return false;
}

// he goes on, and where isn't known yet
void tell_wants_on(State &st, const std::string &driver, const std::string &team)
{
    const int pick = st.next_news_id;
    const std::string who = driver_name(st, driver);
    pick_news(st, "collapse", driver, "", team, [&](text::Lang l) { return text::h_goes_on(l, pick, who); }, [&](text::Lang l) { return text::wants_on(l, who); }, false);
}

// a team he leaves or comes back to may have more people coming than cars
void make_room(State &st, const Settings &s, const Exit &x)
{
    break_overflow(st, s, x.team);
    for (const Pick &p : x.seat)
        if (p.team != x.team)
            break_overflow(st, s, p.team);
    for (Exit &y : st.exits)
        if (y.driver == x.driver)
            y.seat.clear();
}

// this season's race: what was said since the last one is told, and what it breaks breaks
void exits_round(State &st, const Settings &s)
{
    if (st.exits.empty())
        return;
    if (!s.manual || st.observer || st.real || st.single) {
        drop_exits(st, s);
        return;
    }
    settle_exits(st);
    for (const Exit &x : std::vector<Exit>(st.exits)) {
        const Driver *d = st.driver(x.driver);
        if (!d || x.driver == st.player || x.year != st.year) {
            forget_exit(st, x.driver);
            if (Driver *me = x.driver == st.player ? st.driver(x.driver) : nullptr)
                me->retiring = false; // he turned out to be the player
            continue;
        }
        if (!x.hand)
            continue; // with his contract (renewals_round)
        if (x.told) {
            if (x.back && !x.heard) {
                for (Exit &y : st.exits)
                    y.heard = y.heard || y.driver == x.driver;
                if (d->team == x.team && seated_at(st, s, x.driver, x.team))
                    tell_goes_on(st, x.driver, x.team, runs_until(st, s, x.driver));
                else
                    tell_wants_on(st, x.driver, x.team);
            }
            make_room(st, s, x);
            continue;
        }
        for (Deal y : x.deals) {
            const bool known = y.stage == Stage::official && !y.fake && y.team != x.team;
            if (!known)
                y.stage = Stage::collapsed, y.waits.clear();
            put_back(st, y);
            if (known)
                break_deal(st, s, *deal_by_id(st, y.id), false);
        }
        tell_stops(st, x.driver, x.team);
        for (Exit &y : st.exits)
            if (y.driver == x.driver) {
                y.told = true;
                y.deals.clear(), y.shelved.clear();
            }
        make_room(st, s, x);
    }
}

// the option is off: nobody stops, and nobody goes on, by his hand
void drop_exits(State &st, const Settings &s)
{
    for (const Exit &x : std::vector<Exit>(st.exits)) {
        Driver *d = st.driver(x.driver);
        if (!d || !x.hand) {
            if (!d)
                forget_exit(st, x.driver);
            else if (const Pick *p = pick_for(st, x.driver))
                take_back(st, s, std::string(p->team), p->seat); // and he stops
            settle_exits(st);
            continue;
        }
        if (!x.told) {
            never_said(st, s, x);
            continue;
        }
        forget_exit(st, x.driver);
        if (!x.heard) {
            d->retiring = false;
            d->exit_reason.clear();
            tell_goes_on(st, x.driver, x.team, std::max(d->contract, st.year + 1));
        }
    }
}

// what talking him round would mean, for the page
void keep_view(const State &st, const Settings &s, const Driver &d, const Team &t, int seat, const SeatGrid *projected, RenewView &v)
{
    const Exit *x = exit_of(st, d.id);
    const bool hand = x && x->hand;
    v.state = "stop";
    v.until = hand && d.contract > st.year ? d.contract : st.year + 1;
    const int k = seat_to_keep(st, s, t, seat, projected, &v.breaks);
    if (k >= 0) {
        v.seat = k;
        return;
    }
    v.state = "no_way"; // his seat is somebody's by hand, or waits for the player
    v.until = 0;
}

} // namespace

bool too_few_free(const State &st)
{
    int leaving = 0; // the seats those who stop leave have to be filled too
    for (const Team &t : st.teams)
        for (const std::string &who : t.seats)
            if (const Driver *d = st.driver(who); d && t.active && d->retiring)
                ++leaving;
    return seatable_free(st) - leaving <= kMinFreePool / 2;
}

bool stop_driver(State &st, const Settings &s, const std::string &driver)
{
    const RenewView v = renew_view(st, s, driver);
    if (!v.can_stop || v.stops)
        return false;
    Driver &d = *st.driver(driver);
    if (v.state == "stays") { // he goes back to what he had said
        const Pick *had = pick_for(st, driver);
        if (!had) { // a save that isn't right
            settle_exits(st);
            return true;
        }
        const Pick p = *had;
        return unpick_seat(st, s, p.team, p.seat);
    }
    if (too_few_free(st))
        return false;
    Exit x;
    if (const Exit *had = exit_of(st, driver); had && !had->heard) // told to stop, and to go on: he stops, and nobody has heard otherwise
        x = *had;
    x.driver = driver, x.team = d.team, x.year = st.year, x.hand = true, x.back = false;
    if (!x.told)
        x.reason = d.exit_reason;
    forget_exit(st, driver);
    for (const Deal &y : st.deals)
        if (y.driver == driver && y.stage != Stage::collapsed)
            x.deals.push_back(y);
    std::erase_if(st.deals, [&](const Deal &y) { return y.driver == driver && y.stage != Stage::collapsed; });
    if (const Pick *p = pick_for(st, driver)) {
        x.seat.push_back(*p);
        take_back(st, s, std::string(p->team), p->seat, true);
    }
    for (const Renewal &y : std::vector<Renewal>(st.renewals))
        if (y.driver == driver && kept_by_hand(st, driver)) {
            x.shelved.push_back(y);
            undo_renewal(st, driver, false);
        }
    Driver &now = *st.driver(driver);
    now.retiring = true;
    now.exit_reason = "hand";
    if (x.told) // the paddock knows already: nothing waits for the next race
        x.deals.clear(), x.shelved.clear();
    st.exits.push_back(std::move(x));
    refresh_outs(st, s);
    return true;
}

bool keep_driver(State &st, const Settings &s, const std::string &driver)
{
    Driver *d = st.driver(driver);
    if (!d || !d->retiring || !manual_on(st, s))
        return false;
    if (const Exit *x = exit_of(st, driver); x && x->hand && !x->told) {
        never_said(st, s, Exit(*x));
        return true;
    }
    const RenewView v = renew_view(st, s, driver);
    if (v.state != "stop")
        return false;
    const std::string team = d->team, reason = d->exit_reason;
    const bool runs = d->contract > st.year;
    d->retiring = false;
    d->exit_reason.clear();
    if (const Exit *x = exit_of(st, driver); x && x->hand) { // it was never his idea: he goes on as any other
        for (Exit &y : st.exits)
            if (y.driver == driver)
                y.back = true;
        if (runs && !v.breaks && v.seat == d->seat)
            return true; // whoever doesn't fit is told at the next race
        return pick_seat(st, s, team, v.seat, driver, runs ? 0 : 1);
    }
    const auto old = std::find_if(st.renewals.begin(), st.renewals.end(), [&](const Renewal &y) { return y.driver == driver; });
    const int older = old != st.renewals.end() && tied(st, driver) ? old->year : 0;
    keep_renewal(st, {driver, team, st.year + 1, d->contract, st.year, older, d->clause_rank, d->wants_out, false});
    d->contract = st.year + 1;
    d->clause_rank = 0;
    d->wants_out = false;
    const bool given = pick_seat(st, s, team, v.seat, driver); // before it counts: without the seat he would stop
    Exit x;
    x.driver = driver, x.team = team, x.year = st.year, x.told = true, x.reason = reason;
    st.exits.push_back(std::move(x));
    settle_exits(st);
    return given;
}

bool keep_costs(const State &st, const Settings &s, const std::string &driver)
{
    const Driver *d = st.driver(driver);
    for (const Offer &o : st.me.offers)
        if (d && o.team == d->team && !o.own && (o.state == "open" || o.state == "asked") && !offer_impossible(st, o)) {
            State then = st;
            return keep_driver(then, s, driver) && offer_impossible(then, o);
        }
    return false;
}

namespace {
