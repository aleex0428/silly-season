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
        v["me"] = std::move(o);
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
