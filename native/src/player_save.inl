// 1.4.0: player.hpp in the career's save. Nothing is written while it holds its first value, so a career that never used
// any of it saves as 1.3.x did; whatever a damaged save says is brought back to what the market can work with.
namespace {

std::string one_of(const Value &v, std::initializer_list<const char *> known, const char *other)
{
    const std::string s(v.as_string());
    for (const char *k : known)
        if (s == k)
            return s;
    return other;
}
int whole(const Value &v, int lo, int hi, int other = 0)
{
    return v.is_number() ? static_cast<int>(std::clamp<int64_t>(v.as_int(other), lo, hi)) : other;
}
constexpr int kAnyYear = 9999, kAnyRound = 99;

// 1.4.2: his agent
Value save_agent(const Agent &a)
{
    Value o = Value::object({{"aim", a.aim}});
    put(o, "team", a.team);
    put(o, "since", a.since);
    if (!a.work.empty()) {
        Value w = Value::object();
        for (const auto &[team, n] : a.work)
            w[team] = n;
        o["work"] = std::move(w);
    }
    Value log = Value::array(), told = Value::array();
    for (const AgentNote &n : a.log) {
        Value e = Value::object({{"kind", n.kind}, {"round", n.round}});
        put(e, "team", n.team);
        put(e, "change", n.change);
        log.push_back(std::move(e));
    }
    for (const std::string &x : a.told)
        told.push_back(x);
    put(o, "log", std::move(log));
    put(o, "told", std::move(told));
    put(o, "leak_team", a.leak_team);
    put(o, "leak_year", a.leak_year);
    put(o, "leak_round", a.leak_round);
    put(o, "leak_judged", a.leak_judged);
    return o;
}
Agent load_agent(const State &st, const Value &o)
{
    Agent a;
    a.aim = one_of(o["aim"], {"listen", "team", "better", "stay"}, "listen");
    a.team = std::string(o["team"].as_string());
    if (!st.team(a.team))
        a.team.clear();
    if (a.aim == "team" && a.team.empty())
        a.aim = "listen";
    a.since = whole(o["since"], 0, kAnyRound);
    if (const json::Object *w = o["work"].if_object())
        for (const auto &[team, n] : *w)
            if (const int x = whole(n, 0, kAgentMost); x > 0 && st.team(team))
                a.work[std::string(team)] = x;
    if (const json::Array *l = o["log"].if_array())
        for (const Value &e : *l)
            if (a.log.size() < kAgentLog)
                a.log.push_back({std::string(e["kind"].as_string()), std::string(e["team"].as_string()), whole(e["round"], 0, kAnyRound), whole(e["change"], -100, 100)});
    if (const json::Array *l = o["told"].if_array())
        for (const Value &e : *l)
            if (a.told.size() < 40)
                a.told.push_back(std::string(e.as_string()));
    a.leak_team = std::string(o["leak_team"].as_string());
    a.leak_year = whole(o["leak_year"], 0, kAnyYear);
    a.leak_round = whole(o["leak_round"], 0, kAnyRound);
    a.leak_judged = o["leak_judged"].as_bool();
    return a;
}

// 1.4.2: the yearbook. Short keys: there is one of these a season
Value save_row(const BookRow &r) { return Value::array({r.who, r.team, r.value}); }
BookRow load_row(const Value &v)
{
    BookRow r;
    if (const json::Array *a = v.if_array(); a && a->size() == 3)
        r = {std::string((*a)[0].as_string()), std::string((*a)[1].as_string()), whole((*a)[2], 0, 100000)};
    return r;
}
Value save_book(const Yearbook &b)
{
    Value o = Value::object({{"year", b.year}, {"season", b.season}, {"wins", b.wins}});
    Value top = Value::array(), moments = Value::array();
    for (const BookRow &r : b.top)
        top.push_back(save_row(r));
    o["top"] = std::move(top);
    if (b.mine) {
        o["me"] = Value::array({b.place, b.points, b.podiums, b.my_wins, b.ahead, b.behind});
        o["my_team"] = b.my_team;
        put(o, "mate", b.mate);
    }
    for (const auto &[key, row] : {std::pair{"signing", &b.signing}, std::pair{"surprise", &b.surprise}, std::pair{"goodbye", &b.goodbye}, std::pair{"fresh", &b.fresh}})
        if (!row->who.empty())
            o[key] = save_row(*row);
    for (const BookMoment &m : b.moments)
        moments.push_back(Value::array({m.kind, m.who, m.team, m.round, m.value}));
    put(o, "moments", std::move(moments));
    return o;
}
Yearbook load_book(const Value &o)
{
    Yearbook b;
    b.year = whole(o["year"], 0, kAnyYear);
    b.season = whole(o["season"], 0, 1000);
    b.wins = whole(o["wins"], 0, 100);
    if (const json::Array *a = o["top"].if_array())
        for (const Value &e : *a)
            if (b.top.size() < 5)
                b.top.push_back(load_row(e));
    if (const json::Array *a = o["me"].if_array(); a && a->size() == 6) {
        b.mine = true;
        int *const to[] = {&b.place, &b.points, &b.podiums, &b.my_wins, &b.ahead, &b.behind};
        for (size_t i = 0; i < 6; ++i)
            *to[i] = whole((*a)[i], 0, 100000);
        b.my_team = std::string(o["my_team"].as_string());
        b.mate = std::string(o["mate"].as_string());
    }
    b.signing = load_row(o["signing"]);
    b.surprise = load_row(o["surprise"]);
    b.goodbye = load_row(o["goodbye"]);
    b.fresh = load_row(o["fresh"]);
    if (const json::Array *a = o["moments"].if_array())
        for (const Value &e : *a)
            if (const json::Array *m = e.if_array(); m && m->size() == 5 && b.moments.size() < 3)
                b.moments.push_back({std::string((*m)[0].as_string()), std::string((*m)[1].as_string()), std::string((*m)[2].as_string()), whole((*m)[3], 0, kAnyRound),
                                     whole((*m)[4], 0, 100000)});
    return b;
}

Value save_deal(const Deal &d)
{
    return Value::object({{"driver", d.driver}, {"team", d.team}, {"kind", d.kind}, {"year", d.year},
                          {"until", d.until}, {"stage", stage_name(d.stage)}, {"fake", d.fake},
                          {"opened", d.opened}, {"source", d.source}, {"clause", d.clause}, {"id", d.id},
                          {"chain", d.chain}, {"waits", d.waits}, {"scored", d.scored}});
}
Deal load_deal(const Value &o)
{
    Deal d{std::string(o["driver"].as_string()), std::string(o["team"].as_string()),
           std::string(o["kind"].as_string()), static_cast<int>(o["year"].as_int()),
           static_cast<int>(o["until"].as_int()), stage_of(o["stage"].as_string()),
           o["fake"].as_bool(), static_cast<int>(o["opened"].as_int()),
           static_cast<int>(o["source"].as_int(-1)), static_cast<int>(o["clause"].as_int())};
    d.id = static_cast<int>(o["id"].as_int());
    d.chain = static_cast<int>(o["chain"].as_int());
    d.waits = std::string(o["waits"].as_string());
    // a deal saved before the outlets kept a record: settled already, so it isn't scored again
    d.scored = o["scored"].is_bool() ? o["scored"].as_bool() : d.stage == Stage::official || d.stage == Stage::collapsed;
    return d;
}

void save_player(const State &st, Value &v)
{
    const PlayerCareer &me = st.me, fresh;
    if (!(me == fresh)) {
        Value o = Value::object();
        Value offers = Value::array(), requests = Value::array(), promises = Value::array(), log = Value::array();
        for (const Offer &x : me.offers) {
            Value e = Value::object({{"id", x.id}, {"team", x.team}, {"role", x.role}, {"made", x.made}, {"until", x.until}, {"state", x.state}});
            put(e, "mate", x.mate);
            put(e, "goal", x.goal);
            put(e, "ask", x.ask);
            put(e, "own", x.own);
            put(e, "used", x.used);
            put(e, "warned", x.warned);
            offers.push_back(std::move(e));
        }
        put(o, "offers", std::move(offers));
        if (me.next_offer != fresh.next_offer)
            o["next_offer"] = me.next_offer;
        if (const Boss &b = me.boss; !(b == fresh.boss)) {
            Value e = Value::object({{"team", b.team}, {"name", b.name}, {"trust", b.trust}});
            put(e, "goal_year", b.goal_year);
            put(e, "goal_place", b.goal_place);
            put(e, "goal_mate", b.goal_mate);
            put(e, "goal_told", b.goal_told);
            put(e, "duel", b.duel);
            for (const TrustChange &c : b.log)
                log.push_back(Value::object({{"year", c.year}, {"round", c.round}, {"change", c.change}, {"why", c.why}, {"about", c.about}}));
            put(e, "log", std::move(log));
            o["boss"] = std::move(e);
        }
        for (const Request &x : me.requests)
            requests.push_back(Value::object({{"kind", x.kind}, {"about", x.about}, {"state", x.state}, {"year", x.year}, {"asked", x.asked}, {"answered", x.answered}}));
        put(o, "requests", std::move(requests));
        for (const Promise &x : me.promises) {
            Value e = Value::object({{"kind", x.kind}, {"team", x.team}, {"state", x.state}, {"year", x.year}, {"round", x.round}});
            put(e, "goal", x.goal);
            promises.push_back(std::move(e));
        }
        put(o, "promises", std::move(promises));
        Value met = Value::array();
        for (const std::string &team : me.met)
            met.push_back(team);
        put(o, "met", std::move(met));
        if (!me.grudges.empty()) {
            Value g = Value::object();
            for (const auto &[team, year] : me.grudges)
                g[team] = year;
            o["grudges"] = std::move(g);
        }
        if (me.contract_read != fresh.contract_read)
            o["contract_read"] = me.contract_read;
        put(o, "contract_broken", me.contract_broken);
        put(o, "signed_team", me.signed_team);
        put(o, "signed_year", me.signed_year);
        put(o, "signed_round", me.signed_round);
        if (!(me.agent == fresh.agent))
            o["agent"] = save_agent(me.agent);
        v["me"] = std::move(o);
    }
    if (!st.books.empty()) {
        Value a = Value::array();
        for (const Yearbook &b : st.books)
            a.push_back(save_book(b));
        v["books"] = std::move(a);
    }
    put(v, "book_shown", st.book_shown);
    auto save_renewals = [](const std::vector<Renewal> &list) {
        Value a = Value::array();
        for (const Renewal &x : list) {
            Value one = Value::object({{"driver", x.driver}, {"team", x.team}, {"until", x.until}, {"before", x.before}, {"year", x.year}, {"clause", x.clause}, {"wanted_out", x.wanted_out}, {"told", x.told}});
            put(one, "older", x.older);
            a.push_back(std::move(one));
        }
        return a;
    };
    auto save_picks = [&](const std::vector<Pick> &list) {
        Value a = Value::array();
        for (const Pick &p : list) {
            Value out = Value::array();
            for (const std::string &who : p.out)
                out.push_back(who);
            Value dropped = Value::array();
            for (const std::string &who : p.dropped)
                dropped.push_back(who);
            Value one = Value::object({{"team", p.team}, {"seat", p.seat}, {"driver", p.driver}, {"out", std::move(out)}, {"dropped", std::move(dropped)}, {"round", p.round}, {"told", p.told}, {"sealed", p.sealed}});
            put(one, "until", p.until);
            if (!p.swap.empty())
                one["swap"] = p.swap;
            if (!p.shelved.empty())
                one["shelved"] = save_renewals(p.shelved);
            a.push_back(std::move(one));
        }
        return a;
    };
    if (!st.picks.empty())
        v["picks"] = save_picks(st.picks);
    if (!st.renewals.empty())
        v["renewals"] = save_renewals(st.renewals);
    if (!st.exits.empty()) { // 1.4.5
        Value a = Value::array();
        for (const Exit &x : st.exits) {
            Value one = Value::object({{"driver", x.driver}, {"team", x.team}, {"year", x.year}, {"hand", x.hand}, {"told", x.told}, {"back", x.back}, {"heard", x.heard}});
            put(one, "reason", x.reason);
            if (!x.deals.empty()) {
                Value deals = Value::array();
                for (const Deal &d : x.deals)
                    deals.push_back(save_deal(d));
                one["deals"] = std::move(deals);
            }
            if (!x.shelved.empty())
                one["shelved"] = save_renewals(x.shelved);
            if (!x.seat.empty())
                one["seat"] = save_picks(x.seat);
            a.push_back(std::move(one));
        }
        v["exits"] = std::move(a);
    }
    if (!st.rivalries.empty()) {
        Value a = Value::array();
        for (const Rivalry &x : st.rivalries)
            a.push_back(Value::object({{"a", x.a}, {"b", x.b}, {"cause", x.cause}, {"level", x.level}, {"year", x.year}}));
        v["rivalries"] = std::move(a);
    }
    if (!st.recalled.empty()) {
        Value o = Value::object();
        for (const auto &[what, year] : st.recalled)
            o[what] = year;
        v["recalled"] = std::move(o);
    }
}

void load_player(State &st, const Value &v)
{
    if (const Value &o = v["me"]; o.is_object()) {
        PlayerCareer &me = st.me;
        if (const json::Array *a = o["offers"].if_array())
            for (const Value &e : *a) {
                Offer x;
                x.id = whole(e["id"], 0, 1 << 30);
                x.team = std::string(e["team"].as_string());
                x.role = one_of(e["role"], {"first", "equal", "second"}, "equal");
                x.mate = std::string(e["mate"].as_string());
                x.goal = whole(e["goal"], 0, 40);
                x.made = whole(e["made"], 0, kAnyRound);
                x.until = whole(e["until"], 0, kAnyRound);
                x.state = one_of(e["state"], {"open", "asked", "accepted", "declined", "expired", "withdrawn", "signed", "closed"}, "expired");
                x.ask = one_of(e["ask"], {"role", "goal"}, "");
                x.own = e["own"].as_bool();
                x.used = e["used"].as_bool();
                x.warned = e["warned"].as_bool();
                if (st.team(x.team) && me.offers.size() < 20)
                    me.offers.push_back(std::move(x));
            }
        me.next_offer = whole(o["next_offer"], 1, 1 << 30, 1);
        for (const Offer &x : me.offers)
            me.next_offer = std::max(me.next_offer, x.id + 1);
        if (const Value &e = o["boss"]; e.is_object()) {
            Boss &b = me.boss;
            b.team = std::string(e["team"].as_string());
            b.name = std::string(e["name"].as_string());
            const double trust = e["trust"].as_double(50);
            b.trust = std::isfinite(trust) ? clampf(static_cast<float>(trust), 0, 100) : 50.0f;
            b.goal_year = whole(e["goal_year"], 0, kAnyYear);
            b.goal_place = whole(e["goal_place"], 0, 20);
            b.goal_mate = e["goal_mate"].as_bool();
            b.goal_told = whole(e["goal_told"], 0, 3);
            b.duel = whole(e["duel"], -kAnyRound, kAnyRound);
            if (const json::Array *a = e["log"].if_array())
                for (const Value &c : *a)
                    if (b.log.size() < kTrustLog)
                        b.log.push_back({whole(c["year"], 0, kAnyYear), whole(c["round"], 0, kAnyRound), whole(c["change"], -100, 100),
                                         std::string(c["why"].as_string()), std::string(c["about"].as_string())});
        }
        if (const json::Array *a = o["requests"].if_array())
            for (const Value &e : *a)
                if (me.requests.size() < 12)
                    me.requests.push_back({one_of(e["kind"], {"mate", "signing"}, "signing"), std::string(e["about"].as_string()),
                                           one_of(e["state"], {"asked", "trying", "no_contract", "no_money", "no_plan", "done", "failed"}, "failed"),
                                           whole(e["year"], 0, kAnyYear), whole(e["asked"], 0, kAnyRound), whole(e["answered"], 0, kAnyRound)});
        if (const json::Array *a = o["promises"].if_array())
            for (const Value &e : *a)
                if (me.promises.size() < kPromises)
                    me.promises.push_back({one_of(e["kind"], {"stay", "renew", "deal"}, "stay"), std::string(e["team"].as_string()),
                                           one_of(e["state"], {"open", "kept", "broken"}, "kept"), whole(e["year"], 0, kAnyYear),
                                           whole(e["round"], 0, kAnyRound), whole(e["goal"], 0, 40)});
        if (const json::Array *a = o["met"].if_array())
            for (const Value &e : *a)
                if (std::string team(e.as_string()); st.team(team) && std::find(me.met.begin(), me.met.end(), team) == me.met.end())
                    me.met.push_back(std::move(team));
        if (const json::Object *g = o["grudges"].if_object())
            for (const auto &[team, year] : *g)
                if (st.team(team))
                    me.grudges[std::string(team)] = whole(year, 0, kAnyYear);
        me.contract_read = whole(o["contract_read"], -1, 200, -1);
        me.contract_broken = o["contract_broken"].as_bool();
        me.signed_team = std::string(o["signed_team"].as_string());
        me.signed_year = whole(o["signed_year"], 0, kAnyYear);
        me.signed_round = whole(o["signed_round"], 0, kAnyRound);
        if (const Value &a = o["agent"]; a.is_object())
            me.agent = load_agent(st, a);
    }
    if (const json::Array *a = v["books"].if_array())
        for (const Value &e : *a)
            if (Yearbook b = load_book(e); b.year > 0 && !b.top.empty() && st.books.size() < kBooks)
                st.books.push_back(std::move(b));
    st.book_shown = whole(v["book_shown"], 0, kAnyYear);
    auto load_renewals = [&](const Value &list, std::vector<Renewal> &out) {
        const json::Array *a = list.if_array();
        for (size_t i = 0; a && i < a->size(); ++i) {
            const Value &e = (*a)[i];
            Renewal x;
            x.driver = std::string(e["driver"].as_string());
            x.team = std::string(e["team"].as_string());
            x.until = whole(e["until"], 0, kAnyYear);
            x.before = whole(e["before"], 0, kAnyYear);
            x.year = whole(e["year"], 0, kAnyYear);
            x.older = whole(e["older"], 0, kAnyYear);
            x.clause = whole(e["clause"], 0, 40);
            x.wanted_out = e["wanted_out"].as_bool();
            x.told = e["told"].as_bool();
            const bool twice = std::any_of(out.begin(), out.end(), [&](const Renewal &y) { return y.driver == x.driver; });
            if (!twice && st.driver(x.driver) && st.team(x.team) && x.until > 0 && out.size() < 60)
                out.push_back(std::move(x));
        }
    };
    auto load_picks = [&](const Value &from, std::vector<Pick> &into) {
        const json::Array *a = from.if_array();
        for (size_t i = 0; a && i < a->size(); ++i) {
            const Value &e = (*a)[i];
            Pick p;
            p.team = std::string(e["team"].as_string());
            p.seat = whole(e["seat"], 0, 1);
            p.driver = std::string(e["driver"].as_string());
            p.round = whole(e["round"], 0, kAnyRound);
            p.told = e["told"].as_bool();
            p.sealed = e["sealed"].as_bool();
            p.until = whole(e["until"], 0, kAnyYear);
            if (p.until <= st.year || p.until > st.year + 6)
                p.until = 0;
            if (std::string with(e["swap"].as_string()); st.driver(with))
                p.swap = std::move(with);
            load_renewals(e["shelved"], p.shelved);
            for (const auto &[key, list] : {std::pair{"out", &p.out}, std::pair{"dropped", &p.dropped}})
                if (const json::Array *o = e[key].if_array())
                    for (const Value &who : *o)
                        if (st.driver(std::string(who.as_string())) && list->size() < 24)
                            list->push_back(std::string(who.as_string()));
            const bool twice = std::any_of(into.begin(), into.end(), [&](const Pick &x) { return x.driver == p.driver || (x.team == p.team && x.seat == p.seat); });
            if (!twice && st.team(p.team) && st.driver(p.driver) && p.driver != st.player)
                into.push_back(std::move(p));
        }
    };
    load_picks(v["picks"], st.picks);
    load_renewals(v["renewals"], st.renewals);
    if (const json::Array *a = v["exits"].if_array()) // 1.4.5
        for (const Value &e : *a) {
            Exit x;
            x.driver = std::string(e["driver"].as_string());
            x.team = std::string(e["team"].as_string());
            x.year = whole(e["year"], 0, kAnyYear);
            x.hand = e["hand"].as_bool();
            x.told = e["told"].as_bool();
            x.back = e["back"].as_bool();
            x.heard = e["heard"].as_bool();
            x.reason = std::string(e["reason"].as_string());
            if (const json::Array *deals = e["deals"].if_array())
                for (const Value &o : *deals)
                    if (Deal d = load_deal(o); d.driver == x.driver && st.team(d.team) && x.deals.size() < 20)
                        x.deals.push_back(std::move(d));
            load_renewals(e["shelved"], x.shelved);
            load_picks(e["seat"], x.seat);
            if (x.driver == st.player && st.driver(x.driver))
                st.driver(x.driver)->retiring = false;
            const bool twice = std::any_of(st.exits.begin(), st.exits.end(), [&](const Exit &y) { return y.driver == x.driver; });
            if (!twice && st.driver(x.driver) && st.team(x.team) && x.driver != st.player && x.year == st.year)
                st.exits.push_back(std::move(x));
        }
    if (const json::Array *a = v["rivalries"].if_array())
        for (const Value &e : *a) {
            Rivalry x{std::string(e["a"].as_string()), std::string(e["b"].as_string()), std::string(e["cause"].as_string()),
                      whole(e["level"], 1, 3, 1), whole(e["year"], 0, kAnyYear)};
            if (x.b < x.a)
                std::swap(x.a, x.b);
            if (x.a != x.b && st.driver(x.a) && st.driver(x.b) && st.rivalries.size() < 200)
                st.rivalries.push_back(std::move(x));
        }
    if (const json::Object *o = v["recalled"].if_object())
        for (const auto &[what, year] : *o)
            st.recalled[std::string(what)] = whole(year, 0, kAnyYear);
}

void save_milestones(const Driver &d, Value &o)
{
    put(o, "arc", d.arc);
    Value a = Value::array();
    for (const Milestone &m : d.milestones) {
        Value e = Value::object({{"kind", m.kind}, {"team", m.team}, {"year", m.year}, {"round", m.round}, {"weight", m.weight}});
        put(e, "about", m.about);
        a.push_back(std::move(e));
    }
    put(o, "milestones", std::move(a));
}

void load_milestones(Driver &d, const Value &o)
{
    const int arc = static_cast<int>(o["arc"].as_int(0));
    d.arc = arc >= 0 && arc <= 4 ? arc : 0;
    if (const json::Array *a = o["milestones"].if_array())
        for (const Value &e : *a)
            if (d.milestones.size() < kMilestones)
                d.milestones.push_back({std::string(e["kind"].as_string()), std::string(e["team"].as_string()), std::string(e["about"].as_string()),
                                        whole(e["year"], 0, kAnyYear), whole(e["round"], 0, kAnyRound), whole(e["weight"], 1, 10, 1)});
}

} // namespace
