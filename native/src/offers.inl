// 1.4.0: the offers teams make the player, and what becomes of the one he accepts (plan-ss-1.4.0, player.hpp has the data).
// Its own draws come from side_rng(), never from the market's shared one.
//
// The deal he accepts lives twice: as an offer, for the plan of next season's grid (State::player_deal), and as an open
// "deal" promise, which is what the new season judges. Offers go when the season turns; the promise stays until the game's
// grid says where he is, so a visit that couldn't read it only leaves the judgement for later.
// His own team's offer that was never made ("no new deal for you") is kept as an own offer in state "withdrawn".

constexpr double kOffersFrom = 0.35, kRenewalTo = 0.60, kNoRenewalAt = 0.70;
constexpr int kOffersMax = 2;            // other teams', a season
constexpr double kOfferChance = 0.05, kOfferEager = 0.11; // a round, for each team that could call: just keen, and what 98% adds
constexpr int kUsedAnnoys = 6;
constexpr float kMeeting = 10.0f;        // interest, for the season, from a secret meeting of the game's own

bool offer_live(const Offer &o) { return o.state == "open" || o.state == "asked"; }

Offer *offer_by_id(State &st, int id)
{
    for (Offer &o : st.me.offers)
        if (o.id == id)
            return &o;
    return nullptr;
}
const Offer *own_offer(const State &st)
{
    for (const Offer &o : st.me.offers)
        if (o.own && o.team == st.player_team)
            return &o;
    return nullptr;
}

int cars_racing(const State &st)
{
    int n = 0;
    for (const Team &t : st.teams)
        n += t.active ? 2 : 0;
    return n;
}

// the drivers next season's seats of a team are settled for, the player apart: a contract that runs on, a deal signed and,
// with `agreed`, a deal agreed
std::vector<std::string> settled_there(const State &st, const Team &t, bool agreed)
{
    auto settles = [&](const Deal &d) {
        return !d.fake && (d.stage == Stage::official || (agreed && d.stage == Stage::agreed));
    };
    std::vector<std::string> out;
    for (const std::string &who : t.seats) {
        const Driver *d = st.driver(who);
        if (!d || who == st.player || d->contract <= st.year || d->retiring || d->retired || d->released || d->wants_out ||
            pushed_out(st, who, t.id) || picked_elsewhere(st, who, t.id)) // HOOK manual
            continue;
        if (std::none_of(st.deals.begin(), st.deals.end(), [&](const Deal &x) { return x.driver == who && x.team != t.id && settles(x); }))
            out.push_back(who);
    }
    for (const Deal &x : st.deals)
        if (const Driver *d = st.driver(x.driver); d && x.team == t.id && settles(x) && !d->retiring && !d->retired && !d->released &&
                                                   !pushed_out(st, x.driver, t.id) && !picked_elsewhere(st, x.driver, t.id) &&
                                                   x.driver != st.player && std::find(out.begin(), out.end(), x.driver) == out.end())
            out.push_back(x.driver);
    for (const Pick &p : st.picks) // HOOK manual
        if (p.team == t.id && std::find(out.begin(), out.end(), p.driver) == out.end())
            out.push_back(p.driver);
    return out;
}

bool grudge_held(const State &st, const std::string &team)
{
    auto it = st.me.grudges.find(team);
    return it != st.me.grudges.end() && it->second >= st.year;
}

// --- what the market asks (HOOKs in market.cpp and phase5.inl) --------------------------------------------------------

// a team that made him its number one signs nobody better to race beside him
float beside_player_at_most(const State &st, const Team &t)
{
    for (const Offer &o : st.me.offers)
        if (o.team == t.id && o.role == "first" && (o.state == "accepted" || o.state == "signed"))
            if (const Driver *me = st.driver(st.player))
                return value(*me);
    return 1e9f;
}

// a team with an offer in front of him (or his yes) doesn't give its last seat to `driver` in the meantime
bool seat_kept_for_player(const State &st, const std::string &team, const std::string &driver)
{
    if (st.me.offers.empty() || team == st.player_team ||
        std::none_of(st.me.offers.begin(), st.me.offers.end(), [&](const Offer &o) {
            return !o.own && o.team == team && (offer_live(o) || o.state == "accepted" || o.state == "signed");
        }))
        return false;
    const Team *t = st.team(team);
    if (!t)
        return false;
    const std::vector<std::string> in = settled_there(st, *t, false);
    return !in.empty() && std::find(in.begin(), in.end(), driver) == in.end();
}

float suitor_mood(const State &st, const Settings &s, const std::string &team)
{
    float mood = grudge_held(st, team) ? -40.0f : 0.0f;
    if (s.offers && std::find(st.me.met.begin(), st.me.met.end(), team) != st.me.met.end())
        mood += kMeeting;
    for (const Offer &o : st.me.offers)
        if (o.team == team && !o.own && o.state == "expired")
            mood -= 20.0f;
    mood += agent_interest(st, s, team); // HOOK agent
    return mood;
}

// --- an offer's terms -------------------------------------------------------------------------------------------------

// nobody better than him is settled in the other car: the team can promise him the first place
bool can_lead(const State &st, const Settings &s, const Team &t)
{
    const Driver *me = st.driver(st.player);
    if (!me)
        return false;
    for (const std::string &who : settled_there(st, t, false))
        if (const Driver *d = st.driver(who); d && value(*d) > value(*me))
            return false;
    if (t.id == st.player_team && s.protect_teammate) // the player keeps him there himself
        for (const std::string &who : t.seats)
            if (const Driver *d = st.driver(who); d && who != st.player && value(*d) > value(*me))
                return false;
    return true;
}

int easier_goal(const State &st, int goal)
{
    return goal <= 0 ? 0 : std::min(goal + std::max(2, goal / 3), std::max(1, cars_racing(st) - 4));
}

int races_to_answer(const State &st, const Offer &o) { return std::max(1, o.until - st.round + 1); }

// three visits to answer, two in the last six races; never past the last race but one
int answer_by(const State &st)
{
    return std::max(st.round, std::min(st.round + (st.rounds - st.round < 6 ? 1 : 2), st.rounds - 1));
}

Offer make_offer(State &st, const Settings &s, const Team &t, bool own)
{
    Offer o;
    o.id = st.me.next_offer++;
    o.team = t.id;
    o.own = own;
    o.made = st.round;
    o.until = answer_by(st);
    o.warned = o.until <= st.round; // it came with one race to answer, and said so
    // next season as the market would have it with him there
    State then = st;
    then.me.offers.clear();
    if (!own) {
        Offer yes;
        yes.team = t.id;
        yes.state = "accepted";
        then.me.offers.push_back(yes);
    }
    const Plan plan = plan_market(then, s, plan_seed(st, false));
    const Driver &me = *st.driver(st.player);
    if (auto it = plan.grid.find(t.id); it != plan.grid.end())
        for (const std::string &who : it->second)
            if (who != st.player)
                o.mate = who;
    const Driver *mate = st.driver(o.mate);
    float gap = mate ? value(me) - value(*mate) : 0.0f;
    if (own)
        gap += (confidence(st, s) - 50.0f) * 0.06f;
    o.role = gap >= 3.0f && can_lead(st, s, t) ? "first" : gap <= -3.0f ? "second" : "equal";
    // where a driver like him finishes with that car, among next season's
    const float mine = me.overall() + 0.5f * (t.performance - 70.0f);
    int better = 0;
    for (const Team &x : st.teams)
        if (auto it = plan.grid.find(x.id); it != plan.grid.end() && x.active)
            for (const std::string &who : it->second)
                if (const Driver *d = st.driver(who); d && who != st.player)
                    better += d->overall() + 0.5f * (x.performance - 70.0f) > mine;
    o.goal = std::clamp(better + 1, 1, std::max(1, cars_racing(st) - 4));
    return o;
}

void better_offer(const State &st, const Settings &s, Offer &o)
{
    const Team *t = st.team(o.team);
    if (o.role == "second")
        o.role = "equal";
    else if (o.role == "equal" && t && can_lead(st, s, *t))
        o.role = "first";
    else
        o.goal = easier_goal(st, o.goal);
}

// what they expect of him goes with the promise: his offers are gone when it is judged
void deal_goal(State &st, const std::string &team, int goal)
{
    for (Promise &p : st.me.promises)
        if (p.kind == "deal" && p.team == team && p.state == "open" && p.year == st.year)
            p.goal = goal;
}

// --- the stories ------------------------------------------------------------------------------------------------------

// topic: what it tells, for the bell and the screen (v13/notices_data.inl)
template <class T, class B> void offer_news(State &st, const char *topic, const std::string &team, const T &title, const B &body)
{
    add_news(st, st.round, "player", title, body, true);
    tag_news(st, st.player, team, team == st.player_team ? std::string() : st.player_team);
    st.news.back().topic = topic;
}

void tell_offer(State &st, const Offer &o)
{
    const int pick = st.next_news_id;
    const std::string team = team_name(st, o.team), mate = st.driver(o.mate) ? st.driver(o.mate)->name : std::string();
    offer_news(st, "offer", o.team, [&](text::Lang l) { return text::h_offer(l, pick, team, o.own); },
               [&](text::Lang l) { return text::offer(l, pick, team, o.role, mate, o.goal, races_to_answer(st, o), o.own); });
}

void tell_gone(State &st, const Offer &o, bool agreed)
{
    const int pick = st.next_news_id;
    const std::string team = team_name(st, o.team);
    offer_news(st, "offer_gone", o.team, [&](text::Lang l) { return text::h_offer_gone(l, pick, team); },
               [&](text::Lang l) { return text::offer_gone(l, pick, team, agreed); });
}

void forget_deal(State &st, const std::string &team)
{
    std::erase_if(st.me.promises, [&](const Promise &p) { return p.kind == "deal" && p.state == "open" && (team.empty() || p.team == team); });
}

// no seat for him there any more
bool offer_impossible(const State &st, const Offer &o)
{
    if (o.own)
        return false;
    const Team *t = st.team(o.team);
    return !t || !t->active || settled_there(st, *t, false).size() >= 2;
}

// the team breaks it, and he owes them nothing
void withdraw(State &st, Offer &o)
{
    const bool agreed = o.state == "accepted";
    o.state = "withdrawn";
    if (agreed)
        forget_deal(st, o.team);
    tell_gone(st, o, agreed);
}

// he said yes: the deals that team had agreed for the seat are off, the best one that still fits apart
void clear_seat(State &st, const Settings &s, const Offer &o)
{
    const Team *t = st.team(o.team);
    const Driver *me = st.driver(st.player);
    if (!t || !me)
        return;
    const std::vector<std::string> in = settled_there(st, *t, false);
    size_t room = in.empty() ? 1 : 0;
    std::vector<int> agreed;
    for (const Deal &d : st.deals)
        if (!d.fake && d.stage == Stage::agreed && d.team == t->id && std::find(in.begin(), in.end(), d.driver) == in.end())
            agreed.push_back(d.id);
    auto worth = [&](int id) {
        const Driver *d = st.driver(deal_by_id(st, id)->driver);
        return d ? value(*d) : 0.0f;
    };
    std::stable_sort(agreed.begin(), agreed.end(), [&](int a, int b) { return worth(a) > worth(b); });
    for (int id : agreed) {
        if (room > 0 && (o.role != "first" || worth(id) <= value(*me))) {
            --room;
            continue;
        }
        Deal &d = *deal_by_id(st, id);
        d.stage = Stage::collapsed;
        d.waits.clear();
        if (s.rumours == Rumours::off)
            continue;
        const int pick = st.next_news_id;
        const std::string who = d.driver, team = d.team;
        add_news(st, st.round, "collapse", [&](text::Lang l) { return text::h_collapse(l, pick, driver_name(st, who), team_name(st, team), false); },
                 [&](text::Lang l) { return std::string(text::collapse(l, pick, driver_name(st, who), team_name(st, team), false)); }, false);
        tag_news(st, who, team);
    }
}

// what they say to the improvement he asked for, the race after
void answer_asked(State &st, const Settings &s, Offer &o)
{
    Rng r = side_rng(st, 0x0ffe2a5cull + static_cast<uint64_t>(o.id));
    int keen = 50;
    if (o.own)
        keen = 60 + static_cast<int>((confidence(st, s) - 40.0f) * 0.6f);
    else
        for (const Suitor &x : player_suitors(st, s))
            if (x.team == o.team)
                keen = x.interest;
    const Team *t = st.team(o.team);
    const double over = std::clamp((keen - 50) / 48.0, 0.0, 1.0); // 66, just keen: a third; 98: 1
    double yes = 0.20 + 0.60 * over + (o.ask == "goal" ? 0.10 : 0.0);
    if (o.ask == "role" && o.role == "equal" && t && !can_lead(st, s, *t))
        yes = 0; // somebody better stays in the other car: it would be an empty word
    const double out = o.own ? 0.0 : 0.22 - 0.20 * over; // his own team doesn't walk away from him for asking
    const double x = r.uniform();
    const std::string result = x < yes ? "yes" : x > 1.0 - out ? "withdrawn" : "no";
    if (result == "yes") {
        if (o.ask == "role")
            o.role = o.role == "second" ? "equal" : "first";
        else
            o.goal = easier_goal(st, o.goal);
    }
    o.state = result == "withdrawn" ? "withdrawn" : "open";
    o.until = std::max(o.until, std::min(st.round + 1, st.rounds - 1)); // time to answer them back
    if (o.until <= st.round)
        o.warned = true;
    const int pick = st.next_news_id;
    const std::string team = team_name(st, o.team);
    offer_news(st, result == "yes" ? "offer_yes" : result == "no" ? "offer_no" : "offer_out", o.team, [&](text::Lang l) { return text::h_offer_answer(l, pick, team, result); },
               [&](text::Lang l) { return text::offer_answer(l, pick, team, result, o.ask, o.role, o.goal, races_to_answer(st, o)); });
}

// he signed in the game this season, as far as it is known (a renewal he broke afterwards doesn't count, nor one signed
// before the first race: that one was for this season)
bool signed_now(const State &st)
{
    const PlayerCareer &me = st.me;
    return !me.signed_team.empty() && me.signed_year == st.year &&
           !(me.signed_team == st.player_team && (me.contract_broken || me.signed_round == 0));
}

// the other teams that could call him now, the keenest first
std::vector<Suitor> callers(const State &st, const Settings &s)
{
    std::vector<Suitor> all = player_suitors(st, s);
    std::erase_if(all, [](const Suitor &x) { return x.status == "own"; });
    std::stable_sort(all.begin(), all.end(), [&](const Suitor &a, const Suitor &b) {
        return a.interest != b.interest ? a.interest > b.interest : st.team(a.team)->attraction() > st.team(b.team)->attraction();
    });
    std::vector<Suitor> out;
    for (const Suitor &x : all) {
        const bool called = std::any_of(st.me.offers.begin(), st.me.offers.end(), [&](const Offer &o) { return o.team == x.team; });
        // a big team wants somebody of its level, however weak the driver he would replace is
        const bool level = value(*st.driver(st.player)) >= team_floor(*st.team(x.team)) - 2.0f;
        if (x.status == "keen" && level && !called && !grudge_held(st, x.team) && settled_there(st, *st.team(x.team), true).size() < 2)
            out.push_back(x);
    }
    return out;
}

// he is up to the seat: nobody the market has in mind for it is clearly better. The panel's interest only looks at who
// drives there now, so a title team with a weak second driver would call anyone
bool worth_the_seat(const State &st, const Settings &s, const Team &t)
{
    const Plan plan = plan_market(st, s, plan_seed(st, false));
    const auto it = plan.grid.find(t.id);
    const std::vector<std::string> in = settled_there(st, t, true);
    float other = 0;
    bool any = false;
    if (it != plan.grid.end())
        for (const std::string &who : it->second)
            if (const Driver *d = st.driver(who); d && std::find(in.begin(), in.end(), who) == in.end()) {
                other = any ? std::min(other, value(*d)) : value(*d);
                any = true;
            }
    return !any || value(*st.driver(st.player)) >= other - 3.0f;
}

// Several rounds at once (the mod was off, or no Team HQ in between): he couldn't answer, so nothing comes or runs out
// before the last one, and what he had on the table still gives him time
void offers_round(State &st, const Settings &s, int round, double progress, int first_taken, int last_taken)
{
    judge_deal(st, s); // one a visit without the game's grid had left
    if (s.follows_real)
        return;
    const bool behind = round < last_taken, caught_up = !behind && first_taken < round;
    if (st.me.contract_broken) { // what he had agreed with his own team went with the contract
        for (Offer &o : st.me.offers)
            if (o.own && o.team == st.player_team && (offer_live(o) || o.state == "accepted" || o.state == "signed")) {
                o.state = "closed";
                forget_deal(st, o.team);
            }
    }
    Driver *me = st.driver(st.player);
    const bool read = st.me.contract_read == st.season_index;
    const bool ends = me->contract <= st.year || st.me.contract_broken;
    // his contract runs on now: he signed again in the game, and the game didn't say so
    if (read && !ends && std::any_of(st.me.offers.begin(), st.me.offers.end(), [](const Offer &o) { return offer_live(o) || o.state == "accepted"; })) {
        if (!signed_now(st)) {
            st.me.signed_team = st.player_team;
            st.me.signed_year = st.year;
            st.me.signed_round = round;
        }
        player_signed(st, st.player_team);
    }
    const bool last = round >= st.rounds; // the season is over: offers_closing has the open ones
    for (Offer &o : st.me.offers) {
        if (!offer_live(o) && o.state != "accepted")
            continue;
        if (o.own != (o.team == st.player_team)) { // he changed teams during the season
            o.state = o.own ? "withdrawn" : "signed";
            continue;
        }
        if (offer_impossible(st, o)) {
            withdraw(st, o);
            continue;
        }
        if (o.state == "accepted" || last)
            continue;
        if (behind) {
            o.until = std::max(o.until, std::min(round + 2, st.rounds - 1));
            o.warned = o.until <= round + 1;
            continue;
        }
        if (o.state == "asked") {
            answer_asked(st, s, o);
        } else if (round > o.until) {
            o.state = "expired";
            const int pick = st.next_news_id;
            const std::string team = team_name(st, o.team);
            const bool own = o.own;
            offer_news(st, "offer_expired", o.team, [&](text::Lang l) { return text::h_offer_expired(l, pick, team); },
                       [&](text::Lang l) { return text::offer_expired(l, pick, team, own); });
        } else if (round == o.until && !o.warned) {
            o.warned = true;
            const int pick = st.next_news_id;
            const std::string team = team_name(st, o.team);
            offer_news(st, "offer_last", o.team, [&](text::Lang l) { return text::h_offer_last(l, pick, team); },
                       [&](text::Lang l) { return text::offer_last(l, pick, team); });
        }
    }
    if (behind || last || !read || !ends || progress < kOffersFrom || signed_now(st) ||
        std::any_of(st.me.offers.begin(), st.me.offers.end(), [](const Offer &o) { return o.state == "accepted" || o.state == "signed"; }))
        return;

    // his own team. Not after he broke his contract: he is the one who left. A market that met the career late has the same
    // time to renew him, from there
    if (!own_offer(st) && !st.me.contract_broken) {
        const Team &own = *st.team(st.player_team);
        const double late = st.round_base > 0 ? static_cast<double>(st.round_base + 5) / std::max(1, st.rounds) : 0.0;
        const double to = std::max({kRenewalTo, late, caught_up ? progress : 0.0}), told = to + kNoRenewalAt - kRenewalTo;
        const bool window_ends = static_cast<double>(round + 1) / std::max(1, st.rounds) > to;
        if (progress <= to && confidence(st, s) >= 40.0f - agent_patience(st, s)) { // HOOK agent
            Rng r = side_rng(st, 0x0ffe20fbull);
            if (window_ends || r.chance(0.28)) {
                st.me.offers.push_back(make_offer(st, s, own, true));
                tell_offer(st, Offer(st.me.offers.back()));
            }
        } else if (progress >= told) {
            Offer none = make_offer(st, s, own, true);
            none.state = "withdrawn";
            st.me.offers.push_back(none);
            const int pick = st.next_news_id;
            const std::string team = own.name;
            offer_news(st, "no_renewal", own.id, [&](text::Lang l) { return text::h_no_renewal(l, pick, team); },
                       [&](text::Lang l) { return text::no_renewal(l, pick, team); });
        }
    }

    // the others
    const auto theirs = std::count_if(st.me.offers.begin(), st.me.offers.end(), [](const Offer &o) { return !o.own; });
    if (theirs >= kOffersMax)
        return;
    Rng r = side_rng(st, 0x0ffe2ca11ull);
    std::vector<Suitor> calling = callers(st, s);
    // whether somebody calls goes by the two who want him the most; who does, by everybody's interest: the same two teams
    // have the weakest second drivers in every new career
    bool somebody = false;
    for (size_t i = 0; i < calling.size() && i < 2; ++i)
        somebody = r.chance(kOfferChance + kOfferEager * (calling[i].interest - 66) / 32.0) || somebody;
    while (somebody && !calling.empty()) {
        // a step up calls more often than a step down: a good driver's name isn't on the small teams' lists
        const float here = st.team(st.player_team)->attraction();
        auto weight = [&](const Suitor &x) {
            return (x.interest - 50) * std::exp(std::clamp((st.team(x.team)->attraction() - here) / 8.0f, -2.0f, 1.0f));
        };
        double sum = 0;
        for (const Suitor &x : calling)
            sum += weight(x);
        double at = r.uniform() * sum;
        size_t pick = 0;
        while (pick + 1 < calling.size() && (at -= weight(calling[pick])) >= 0)
            ++pick;
        const Team &t = *st.team(calling[pick].team);
        if (worth_the_seat(st, s, t)) {
            st.me.offers.push_back(make_offer(st, s, t, false));
            tell_offer(st, Offer(st.me.offers.back()));
            break; // one a race
        }
        calling.erase(calling.begin() + static_cast<long>(pick));
    }
}

// the season ends with them on the table: a no, and nobody minds
void offers_closing(State &st, const Settings &)
{
    for (Offer &o : st.me.offers)
        if (offer_live(o))
            o.state = "closed"; // no hard feelings, and the panel doesn't say that he turned it down
}

void offers_turned(State &st, const Settings &s) { judge_deal(st, s); }

} // namespace

bool can_answer(const State &st, const Settings &s, int id, OfferAct act)
{
    if (!s.offers || s.follows_real || !player_market(st) || st.finalised)
        return false;
    const auto it = std::find_if(st.me.offers.begin(), st.me.offers.end(), [&](const Offer &o) { return o.id == id; });
    if (it == st.me.offers.end() || !offer_live(*it))
        return false;
    const bool in_time = st.round + 1 < st.rounds; // they answer after the next race, and there is one left then
    switch (act) {
    case OfferAct::accept:
    case OfferAct::decline: return true;
    case OfferAct::ask_role: return it->state == "open" && it->ask.empty() && it->role != "first" && in_time;
    case OfferAct::ask_goal: return it->state == "open" && it->ask.empty() && easier_goal(st, it->goal) > it->goal && in_time;
    case OfferAct::use: return !it->own && !it->used && !st.me.contract_broken;
    }
    return false;
}

bool answer_offer(State &st, const Settings &s, int id, OfferAct act)
{
    if (!can_answer(st, s, id, act))
        return false;
    Offer &o = *offer_by_id(st, id);
    const int pick = st.next_news_id;
    const std::string team = team_name(st, o.team);
    switch (act) {
    case OfferAct::accept: {
        if (offer_impossible(st, o)) {
            withdraw(st, o);
            return false;
        }
        o.state = "accepted";
        for (Offer &x : st.me.offers)
            if (&x != &o && offer_live(x))
                x.state = "declined";
        promised(st, "deal", o.team);
        deal_goal(st, o.team, o.goal);
        const bool own = o.own, listed = s.any_team;
        if (st.press) // a question about a future he has just settled
            for (const char *t : {"future", "renewal", "promise", "wish", "deadline", "mate"})
                if (st.press && st.press->topic == t)
                    st.press.reset();
        offer_news(st, "offer_accepted", o.team, [&](text::Lang l) { return text::h_offer_accepted(l, pick, team, own); },
                   [&](text::Lang l) { return text::offer_accepted(l, pick, team, own, listed); });
        if (!own)
            clear_seat(st, s, o);
        return true;
    }
    case OfferAct::decline: {
        o.state = "declined";
        const bool own = o.own;
        offer_news(st, "offer_declined", o.team, [&](text::Lang l) { return text::h_offer_declined(l, pick, team); },
                   [&](text::Lang l) { return text::offer_declined(l, pick, team, own); });
        return true;
    }
    case OfferAct::ask_role:
    case OfferAct::ask_goal:
        o.ask = act == OfferAct::ask_role ? "role" : "goal";
        o.state = "asked";
        return true;
    case OfferAct::use: break;
    }
    // his own team hears of it
    o.used = true;
    const std::string own_id = st.player_team, own = team_name(st, own_id);
    if (confidence(st, s) < 40.0f) {
        if (s.boss)
            trust(st, -kUsedAnnoys, "used_offer", o.team);
        offer_news(st, "offer_refused", own_id, [&](text::Lang l) { return text::h_offer_used(l, pick, own, false); },
                   [&](text::Lang l) { return text::offer_used_badly(l, pick, own, team); });
        return true;
    }
    // the renewal comes, or the one he has (or turned down) gets better. `o` ends here: a new one can move the list
    const Offer *had = own_offer(st);
    const bool fresh = !had || had->state == "withdrawn";
    if (!had) {
        st.me.offers.push_back(make_offer(st, s, *st.team(own_id), true));
    } else if (fresh) { // they had said there would be none
        const Offer now = make_offer(st, s, *st.team(own_id), true);
        *offer_by_id(st, own_offer(st)->id) = now;
    }
    Offer &mine = *offer_by_id(st, own_offer(st)->id);
    const std::string had_role = mine.role;
    const int had_goal = mine.goal;
    if (!fresh)
        better_offer(st, s, mine);
    const bool same = !fresh && mine.role == had_role && mine.goal == had_goal; // it was the best they could do
    if (mine.state != "asked") // an answer on its way still comes
        mine.state = "open";
    mine.until = std::max(mine.until, answer_by(st));
    mine.warned = mine.until <= st.round;
    const Offer now = mine;
    const std::string mate = st.driver(now.mate) ? st.driver(now.mate)->name : std::string();
    offer_news(st, "offer_used", own_id, [&](text::Lang l) { return text::h_offer_used(l, pick, own, true); }, [&](text::Lang l) {
        return text::offer_used(l, pick, own, team, fresh, same, now.role, mate, now.goal, races_to_answer(st, now));
    });
    return true;
}

void player_signed(State &st, const std::string &team)
{
    if (!player_market(st) || !st.team(team))
        return;
    const bool own = team == st.player_team;
    if (own && st.round == 0)
        return; // the contract he starts the season with
    Offer *hit = nullptr;
    std::string waiting; // the team he had said yes to, when it isn't this one
    for (Offer &o : st.me.offers) {
        if (o.team == team) {
            hit = &o;
            continue;
        }
        if (o.state == "accepted")
            waiting = o.team;
        if (offer_live(o) || o.state == "accepted" || o.state == "signed")
            o.state = "declined";
    }
    if (hit && hit->state == "signed")
        return; // told already
    if (!hit) { // no offer of ours: the market still has to know where he goes
        Offer o;
        o.id = st.me.next_offer++;
        o.team = team;
        o.own = own;
        o.made = o.until = st.round;
        o.warned = true;
        st.me.offers.push_back(o);
        hit = &st.me.offers.back();
    }
    hit->state = "signed";
    if (waiting.empty())
        for (const Promise &p : st.me.promises) // signed elsewhere before, and now again
            if (p.kind == "deal" && p.state == "open" && p.team != team && p.year == st.year)
                waiting = p.team;
    if (waiting.empty()) {
        promised(st, "deal", team);
        deal_goal(st, team, hit->goal);
    }
    const int pick = st.next_news_id;
    const std::string name = team_name(st, team), other = team_name(st, waiting);
    if (waiting.empty())
        offer_news(st, "offer_signed", team, [&](text::Lang l) { return text::h_offer_signed(l, pick, name); },
                   [&](text::Lang l) { return text::offer_signed(l, pick, name, own); });
    else
        offer_news(st, "offer_elsewhere", waiting, [&](text::Lang l) { return text::h_offer_elsewhere(l, pick, other); },
                   [&](text::Lang l) { return text::offer_elsewhere(l, pick, other, name); });
}

void judge_deal(State &st, const Settings &s)
{
    std::erase_if(st.me.promises, [&](const Promise &p) { return p.kind == "deal" && p.state == "open" && p.year < st.year - 1; }); // too late
    const auto it = std::find_if(st.me.promises.begin(), st.me.promises.end(),
                                 [&](const Promise &p) { return p.kind == "deal" && p.state == "open" && p.year < st.year; });
    if (it == st.me.promises.end())
        return;
    const Promise deal = *it;
    if (!s.offers || s.follows_real) {
        forget_deal(st, deal.team);
        return;
    }
    if (!s.grid_known || !player_market(st))
        return; // where he is can't be told: another visit will
    const std::string waiting = team_name(st, deal.team), now = team_name(st, st.player_team);
    const int pick = st.next_news_id;
    if (st.player_team == deal.team) {
        settle_promises(st, "deal", deal.team, true);
        const int goal = deal.goal;
        bool own = std::none_of(st.history.begin(), st.history.end(), [&](const Move &m) {
            return m.driver == st.player && m.to == deal.team && !m.from.empty() && m.year * 100 + m.round >= deal.year * 100 + deal.round;
        });
        offer_news(st, "deal_kept", deal.team, [&](text::Lang l) { return text::h_deal_kept(l, pick, waiting); },
                   [&](text::Lang l) { return text::deal_kept(l, pick, waiting, own, goal); });
        return;
    }
    const PlayerCareer &me = st.me;
    const bool signed_since = me.signed_year == deal.year && me.signed_round >= deal.round;
    const bool moved = std::any_of(st.history.begin(), st.history.end(), [&](const Move &m) {
        return m.driver == st.player && m.kind == "transfer" && m.to == st.player_team && m.year * 100 + m.round >= deal.year * 100 + deal.round;
    });
    // still where he was: his doing only when he is known to have signed again there while the game offered him every team.
    // At a third team: his doing only when the game offered him every team (1.4.3: without Any Team Transfers it picks two or
    // three itself, and nobody can tell whether the one that waits was there), and it doesn't say that he signed for that one
    const bool blamed = moved ? s.any_team && !(signed_since && me.signed_team == deal.team)
                              : s.any_team && signed_since && me.signed_team == st.player_team;
    if (blamed) {
        settle_promises(st, "deal", deal.team, false);
        hold_grudge(st, deal.team);
        st.me.grudges[deal.team] = deal.year + 3; // three seasons from the new one, however late it is judged
        remember(st, st.player, "deal_off", deal.team, "", 5);
    } else {
        forget_deal(st, deal.team);
    }
    if (moved) {
        offer_news(st, blamed ? "deal_broken" : "deal_off", st.player_team, [&](text::Lang l) { return text::h_deal_surprise(l, pick, now); },
                   [&](text::Lang l) { return text::deal_surprise(l, pick, waiting, now, blamed); });
        st.news.back().from = deal.team; // it is told of the team he is at: the one that waited goes with it
    } else {
        offer_news(st, blamed ? "deal_broken" : "deal_off", deal.team, [&](text::Lang l) { return text::h_deal_not_closed(l, pick, waiting, blamed); },
                   [&](text::Lang l) { return text::deal_not_closed(l, pick, waiting, now, blamed); });
    }
}

namespace {
