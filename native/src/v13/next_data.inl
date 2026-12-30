// 1.4.2: builds what the panel shows of the signings by hand, the agent and the yearbook (next_data.hpp). Flow thread, g_lock
// held; it only reads the market. Included by plugin.cpp after player_data.inl.

namespace home13 {

struct NextBuilder {
    const HomeBuilder &b;
    const ss::State &st;
    const ss::Settings &s;
    const OverlayData &o;
    const char *T(const char *en) const { return tr(o.lang, en); }

    ::v13::UiHandDriver driver(const ss::PickView &v) const
    {
        ::v13::UiHandDriver u;
        const ss::Driver &d = *st.driver(v.driver);
        u.id = v.driver;
        u.name = b.name(v.driver);
        u.state = v.state;
        u.ok = v.ok;
        u.age = d.age(st.year);
        u.value = ss::driver_value(d);
        u.group = !d.team.empty() ? 0 : d.kind == "f2" ? 2 : 1;
        if (const ss::Team *t = st.team(d.team)) {
            u.code = t->code;
            u.col = t->colour;
        }
        if (st.team(v.team))
            u.where = b.team(v.team), u.where_id = v.team;
        if (const ss::Pick *p = ss::pick_for(st, v.driver)) {
            u.given_id = p->team;
            u.given = b.team(p->team);
            u.given_seat = p->seat;
        }
        const std::string &k = v.state;
        if (k == "contract") {
            u.line = ss::text::strf(T("Under contract until %d"), v.until);
            u.note = words(T("%1 would need a driver"), u.where);
        } else if (k == "ending") {
            u.line = T("Contract ends this season");
        } else if (k == "talks") {
            u.line = words(T("Talking to %1"), u.where);
            u.note = T("Those talks would end");
        } else if (k == "agreed") {
            u.line = words(T("Agreed with %1"), u.where);
            u.note = T("That deal would break");
        } else if (k == "official") {
            u.line = words(T("Signed for %1"), u.where);
            u.note = T("It is official, and it would break");
        } else if (k == "last") {
            u.line = words(T("One more year at %1"), u.where);
        } else if (k == "retiring") {
            u.line = T("Retires at the end of the season");
        } else if (k == "reserve") {
            u.line = u.where.empty() ? std::string(T("Reserve")) : std::string(T("Reserve")) + ", " + u.where;
            u.note = T("The game doesn't give him a race seat");
        } else {
            u.line = k == "f2" ? T("Formula 2") : T("Free agent");
            if (d.seasons == 0)
                u.note = T("First season in Formula 1");
        }
        return u;
    }

    ::v13::UiHand hand() const
    {
        ::v13::UiHand u;
        u.on = ss::manual_on(st, s);
        if (!u.on) {
            if (s.manual && !st.finalised && (st.observer || st.real || st.single))
                u.why = st.real ? T("It follows the real season: you can't choose these seats.") : T("The game makes this grid: you can't choose these seats.");
            return u;
        }
        const ss::SeatGrid projected = ss::projected_grid(st, s), sits = ss::sitting_grid(st, projected); // 1.4.3
        std::unordered_map<std::string, std::string> announced; // driver -> the team he has signed for
        for (const ss::Deal &y : st.deals)
            if (y.stage == ss::Stage::official && !y.fake)
                announced[y.driver] = y.team;
        std::unordered_map<std::string, size_t> at; // driver -> his place in u.drivers
        const std::vector<ss::PickView> pool = ss::pick_pool(st, s);
        u.drivers.reserve(pool.size());
        for (const ss::PickView &v : pool) {
            at[v.driver] = u.drivers.size();
            u.drivers.push_back(driver(v));
            ::v13::UiHandDriver &x = u.drivers.back();
            const ss::Driver &d = *st.driver(v.driver);
            x.home = d.team;
            if (d.contract > st.year)
                x.runs_at = d.team;
            if (const auto y = announced.find(v.driver); y != announced.end())
                x.signed_at = y->second;
            if (v.ok) {
                x.years = ss::market_years(st, s, v.driver);
                if (!d.team.empty()) // only who races now can change places
                    x.until = ss::runs_until(st, s, v.driver);
            }
        }
        for (const auto &[id, pair] : sits)
            for (int k = 0; k < 2; ++k)
                if (const auto x = at.find(pair[static_cast<size_t>(k)]); x != at.end())
                    u.drivers[x->second].seat_team = id, u.drivers[x->second].seat_k = k;
        for (const ss::Team &t : st.teams) {
            if (!t.active)
                continue;
            const bool asks = std::any_of(st.me.offers.begin(), st.me.offers.end(), [&](const ss::Offer &x) { return x.team == t.id && !x.own && (x.state == "open" || x.state == "asked"); });
            for (int k = 0; k < 2; ++k) {
                ::v13::UiHandSeat &q = u.seats[t.id][static_cast<size_t>(k)];
                q.can = ss::seat_pickable(st, s, t.id, k);
                if (const auto it = sits.find(t.id); it != sits.end())
                    q.sits = it->second[static_cast<size_t>(k)];
                for (const ss::Pick &p : st.picks)
                    if (p.team == t.id && p.seat == k) {
                        q.yours = true;
                        ++u.picks;
                        const ss::Driver *d = st.driver(p.driver);
                        q.until = p.until ? p.until : d && d->team == t.id && d->contract > st.year ? d->contract : 0;
                        for (const ss::Deal &y : st.deals)
                            if (y.driver == p.driver && y.team == t.id && y.stage == ss::Stage::official && !y.fake)
                                q.until = y.until;
                        q.official = std::any_of(st.deals.begin(), st.deals.end(), [&](const ss::Deal &d) { return d.driver == p.driver && d.team == t.id && d.stage == ss::Stage::official && !d.fake; });
                    }
                if (asks && q.can && !q.yours) // whoever takes it: the first who can
                    for (const ::v13::UiHandDriver &d : u.drivers)
                        if (d.ok && d.code != t.code) {
                            q.costs = !ss::offers_lost(st, s, t.id, k, d.id).empty();
                            break;
                        }
            }
        }
        u.few = ss::too_few_free(st); // 1.4.5
        u.shared = std::string_view(game_market) == "game";
        for (const ss::Team &t : st.teams) // 1.4.3
            for (const std::string &who : t.seats)
                if (const ss::RenewView v = ss::renew_view(st, s, who, &projected); !v.state.empty()) {
                    const ss::Driver &d = *st.driver(who);
                    const auto known = at.find(who);
                    u.renew[who] = {known != at.end() ? u.drivers[known->second].name : b.name(who), b.team(t.id), v.team != t.id && st.team(v.team) ? b.team(v.team) : std::string(), v.state, v.from, v.until, v.most, d.age(st.year), v.breaks, (v.state == "can" && !v.until && ss::renew_costs(st, s, who)) || (v.state == "stop" && ss::keep_costs(st, s, who)), t.colour, ss::driver_value(d), v.can_stop, v.stops, v.loses, v.hand};
                }
        if (s.academies) {
            std::unordered_map<std::string, std::string> of; // family -> team
            for (const std::string &id : ss::academies(st)) {
                const ss::Team *t = st.team(id);
                u.academies.push_back({id, b.team(id), t->code, t->colour});
                of[t->family] = id;
            }
            for (const auto &[id, d] : st.drivers)
                if (ss::can_join_academy(st, s, id))
                    u.young[id] = of.count(d.academy) ? of[d.academy] : std::string();
        }
        return u;
    }

    // 1.4.5
    ::v13::UiGuide guide() const
    {
        ::v13::UiGuide u;
        if (!o.hand.on)
            u.seats = !s.manual ? std::string(T("\"Signings by hand\" is off in the addon's settings.")) : !o.hand.why.empty() ? o.hand.why : st.finalised ? T("Next season's grid is made: come back when the new one starts.") : T("Not in this career.");
        u.contracts = u.seats;
        u.offers = !o.offers.tab ? std::string(T("\"Contract offers\" is off in the addon's settings.")) : !ss::player_market(st) && !o.offers.why.empty() ? o.offers.why + "." : std::string();
        u.agent = o.agent.on;
        u.academies = !o.hand.young.empty();
        u.books = !o.books.empty();
        return u;
    }

    ::v13::UiAgent agent() const
    {
        ::v13::UiAgent u;
        u.tab = s.agent && s.offers;
        if (!u.tab)
            return u;
        u.on = ss::agent_on(st, s);
        if (!u.on) {
            u.why = T("No agent in this career");
            u.why_text = st.real ? T("In the real seasons nobody signs you, so there is nothing for an agent to do.") : T("An agent works in a driver career, where the teams can sign you.");
            return u;
        }
        const ss::Agent &a = st.me.agent;
        const ss::Driver &me = *st.driver(st.player);
        u.name = ss::agent_name(st);
        u.own = b.team(st.player_team);
        u.aim = a.aim;
        u.settled = o.offers.deal || st.finalised;
        if (const ss::Team *t = st.team(a.team)) {
            u.team_id = a.team;
            u.team = b.team(a.team);
            u.col = t->colour;
        } else if (const ss::Team *mine = st.team(st.player_team)) {
            u.col = mine->colour;
        }
        const bool read = st.me.contract_read == st.season_index; // before that, the market only guesses it
        const std::string since = a.since > 0 ? ss::text::strf(T("since Round %d"), a.since) : std::string(T("since the start of the season"));
        u.lead = o.offers.deal                     ? std::string(T("Your next season is settled"))
                 : a.aim == "stay"                 ? words(T("speaking well of you at %1"), u.own)
                 : a.aim == "listen"               ? std::string(T("listening to the paddock"))
                 : u.team.empty()                  ? std::string(T("looking for something better"))
                                                   : words(T("working on %1"), u.team);
        if (a.aim != "listen" && !o.offers.deal)
            u.lead += " " + since;
        const std::map<std::string, std::array<std::string, 2>> grid = ss::projected_grid(st, s);
        for (const ss::Suitor &x : ss::player_suitors(st, s)) {
            const ss::Team *t = st.team(x.team);
            if (x.status == "own" || !t)
                continue;
            ::v13::UiAgentTeam q{x.team, b.team(x.team), t->code, {}, t->colour, x.interest, ss::agent_can(st, s, "team", x.team)};
            const auto it = grid.find(x.team);
            const int open = it == grid.end() ? 0 : it->second[0].empty() + it->second[1].empty();
            q.line = !q.ok && open == 0 ? T("Both seats taken") : !q.ok ? T("They won't talk to you") : open == 2 ? T("Both seats open") : open == 1 ? T("One seat open") : T("A seat could open");
            if (x.team == a.team && a.aim != "listen" && a.aim != "stay") {
                u.interest = x.interest;
                const auto work = a.work.find(x.team);
                u.work = work == a.work.end() ? 0 : work->second;
                seat(u, *t, it == grid.end() ? std::array<std::string, 2>{} : it->second);
                const bool called = std::any_of(st.me.offers.begin(), st.me.offers.end(), [&](const ss::Offer &y) { return y.team == x.team && (y.state == "open" || y.state == "asked"); });
                const bool runs = read && me.contract > st.year;
                u.facts.push_back({T("Your chances"),
                                   called ? T("They have made an offer") : !q.ok ? T("None this season") : x.interest >= 66 ? T("An offer is close") : x.interest >= 50 ? T("They are thinking about it") : x.interest >= 35 ? T("A long way to go") : T("Very few"),
                                   called  ? std::string(T("The answer is yours"))
                                   : !q.ok ? std::string(T("Ask for another team"))
                                   : runs  ? ss::text::strf(T("Your contract runs until %d: they will wait"), me.contract)
                                           : std::string(x.interest >= 66 ? T("One more good race would help") : T("Good results move them more than words"))});
            }
            u.teams.push_back(std::move(q));
        }
        if (a.aim == "stay") {
            const ss::Boss &boss = st.me.boss;
            if (o.boss.on)
                u.facts.push_back({T("Your boss"), std::to_string(static_cast<int>(std::lround(boss.trust))), T("trust, out of 100")});
            const bool had = std::any_of(st.me.offers.begin(), st.me.offers.end(), [](const ss::Offer &x) { return x.own && (x.state == "open" || x.state == "asked"); });
            u.facts.push_back({T("A new deal"), !read ? T("Not yet") : me.contract > st.year ? T("No hurry") : had ? T("They have offered it") : T("Not yet"),
                               read ? ss::text::strf(T("Your contract ends in %d"), me.contract) : std::string(T("Your contract hasn't been read yet"))});
        }
        for (auto it = a.log.rbegin(); it != a.log.rend(); ++it) {
            const auto [title, what] = ss::text::agent_line(o.lang, it->kind, st.team(it->team) ? b.team(it->team) : std::string());
            if (!title.empty())
                u.done.push_back({ss::text::strf(T("Round %d"), it->round), title, what, it->change});
        }
        for (auto it = st.deals.rbegin(); it != st.deals.rend() && u.heard.size() < 4; ++it)
            if (const int say = ss::agent_word(st, s, *it); say && it->year > st.year)
                u.heard.push_back({words(T("%1 to %2"), b.last(it->driver), b.team(it->team)), say < 0});
        u.leak = ss::can_leak(st, s);
        u.leak_note = u.leak                    ? T("Once a season. Other teams wake up, but your boss may find out.")
                      : a.leak_year == st.year  ? T("The press has the story. There won't be another this season.")
                      : !read                   ? T("Your contract hasn't been read yet")
                      : me.contract > st.year   ? T("There is nothing to leak while your contract runs on.")
                      : st.round < 1            ? T("Wait for the first race: nobody is listening yet.")
                                                : "";
        return u;
    }

    // whose seat it would be
    void seat(::v13::UiAgent &u, const ss::Team &t, const std::array<std::string, 2> &next) const
    {
        std::string who, note;
        for (size_t k = 0; k < 2; ++k)
            if (next[k].empty()) // open: who leaves it
                for (const std::string &x : t.seats)
                    if (const ss::Driver *d = st.driver(x); d && x != next[1 - k] && who.empty()) {
                        who = x;
                        const ss::Deal *deal = nullptr;
                        for (const ss::Deal &y : st.deals)
                            if (y.driver == x && y.stage == ss::Stage::official && !y.fake && y.team != t.id)
                                deal = &y;
                        note = d->retiring ? std::string(T("Retires at the end of the season")) : deal ? words(T("Leaving for %1"), b.team(deal->team)) : std::string(T("Contract ends this season"));
                    }
        if (who.empty()) { // the weaker of the two
            const ss::Driver *weak = nullptr;
            for (const std::string &x : next)
                if (const ss::Driver *d = st.driver(x); d && (!weak || ss::driver_value(*d) < ss::driver_value(*weak)))
                    weak = d;
            if (!weak)
                return;
            who = weak->id;
            note = ss::text::strf(T("Under contract until %d"), weak->contract);
        }
        u.facts.push_back({T("The seat"), b.name(who), note});
    }

    // ----- the yearbook -----

    void of_team(const std::string &id, std::string &code, uint32_t &col) const
    {
        if (const ss::Team *t = st.team(id)) {
            code = t->code;
            col = t->colour;
        }
    }
    std::string team_said(const std::string &id) const { return id == "#own" ? std::string(T("My Team")) : st.team(id) ? b.team(id) : std::string(); }
    std::string person(std::string name) const
    {
        b.names->name(name);
        return name;
    }

    ::v13::UiBook book(const ss::Yearbook &x) const
    {
        ::v13::UiBook u;
        u.year = x.year;
        if (x.season > 0)
            u.season = ss::text::strf(T("Your career, season %d"), x.season);
        const ss::BookRow &first = x.top.front();
        std::string code;
        of_team(first.team, code, u.col);
        u.champion = person(first.who);
        u.letters = first_three(surname(u.champion));
        for (const auto &[id, d] : st.drivers)
            if (d.name == first.who)
                u.letters = letters_of(st, id);
        const std::string team = team_said(first.team);
        u.line = (team.empty() ? "" : team + ", ") + ss::text::strf(T("points: %d"), first.value) + ", " + ss::text::strf(T("wins: %d"), x.wins);
        if (first.value <= 0) { // a season from before the yearbooks: what its award says
            u.line.clear();
            for (const UiAward &a : o.awards)
                if (a.year == x.year && a.key == "champion")
                    u.line = a.detail;
        }
        for (size_t i = 1; i < x.top.size(); ++i)
            u.rest.push_back({person(x.top[i].who), std::to_string(x.top[i].value)});
        if (x.mine) {
            u.mine.push_back({"P" + std::to_string(x.place), T("in the championship")});
            u.mine.push_back({std::to_string(x.points), x.points == 1 ? T("yearbook|point") : T("points")});
            if (x.my_wins)
                u.mine.push_back({std::to_string(x.my_wins), x.my_wins == 1 ? T("yearbook|win") : T("yearbook|wins")});
            else
                u.mine.push_back({std::to_string(x.podiums), x.podiums == 1 ? T("yearbook|podium") : T("yearbook|podiums")});
            if (x.ahead + x.behind > 0)
                u.mine.push_back({std::to_string(x.ahead) + "-" + std::to_string(x.behind), words(T("against %1"), x.mate.empty() ? T("your team-mate") : surname(person(x.mate)))});
        }
        auto row = [&](const char *label, const ss::BookRow &r, std::string text) {
            if (r.who.empty())
                return;
            ::v13::UiBook::Row q{label, std::move(text), {}, 0};
            of_team(r.team, q.code, q.col);
            u.market.push_back(std::move(q));
        };
        row(T("Signing of the year"), x.signing, words(T("%1 to %2"), person(x.signing.who), team_said(x.signing.team)));
        row(T("Surprise"), x.surprise, words(T("%1 to %2"), person(x.surprise.who), team_said(x.surprise.team)));
        row(T("Goodbye"), x.goodbye, person(x.goodbye.who) + ", " + (x.goodbye.value == 1 ? std::string(T("1 season")) : ss::text::strf(T("%d seasons"), x.goodbye.value)));
        row(T("New face"), x.fresh, person(x.fresh.who) + ", " + ss::text::strf(T("%d years old"), x.fresh.value));
        for (const ss::BookMoment &m : x.moments)
            if (std::string line = ss::text::book_moment(o.lang, m.kind, m.who.empty() ? m.who : person(m.who), team_said(m.team), m.value); !line.empty())
                u.moments.push_back({ss::text::strf(T("Round %d"), m.round), std::move(line)});
        return u;
    }
};

// after put_player, the grid and the drivers
void put_next(const ss::State &st, const ss::Settings &s, OverlayData &o)
{
    const HomeBuilder b{st, s, o, o.lang, tidy_of(st)};
    const NextBuilder n{b, st, s, o};
    o.hand = n.hand();
    o.agent = n.agent();
    if (s.yearbook) {
        for (const ss::Yearbook &x : st.books)
            o.books.push_back(n.book(x));
        for (const ss::Yearbook &x : ss::past_books(st))
            o.books.push_back(n.book(x));
        std::stable_sort(o.books.begin(), o.books.end(), [](const ::v13::UiBook &a, const ::v13::UiBook &c) { return a.year > c.year; });
    }
    o.guide = n.guide(); // after the yearbooks
    o.book_pending = s.yearbook && st.finalised && !st.books.empty() && st.books.back().year == st.year && st.book_shown != st.year ? st.year : 0;
}

} // namespace home13
