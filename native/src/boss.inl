// 1.4.0: his team principal, what he asks and what he promises (plan-ss-1.4.0, player.hpp has the data).
// Its own draws come from side_rng(), never from the market's shared one.
// Included by market.cpp inside its anonymous namespace, which it closes for what market.hpp declares.

constexpr float kTrustPull = 0.07f;     // the way back towards 50, a race
constexpr int kGoalPlace = 2, kGoalMate = 2, kGoalAsked = 4, kWordTrust = 10, kPressTrust = 6;
constexpr float kMuchBetter = 4.0f;     // a team-mate this far above him isn't somebody he's asked to beat

// --- small things ---------------------------------------------------------------------------------------------

Boss &his_boss(State &st) { return st.me.boss; }

const Driver *his_mate(const State &st)
{
    const Team *t = st.team(st.player_team);
    if (!t)
        return nullptr;
    for (const std::string &who : t->seats)
        if (!who.empty() && who != st.player)
            return st.driver(who);
    return nullptr;
}

bool outclassed(const State &st) // by his team-mate
{
    const Driver *me = st.driver(st.player), *mate = his_mate(st);
    return me && mate && value(*mate) >= value(*me) + kMuchBetter;
}

// topic: what it tells, for the bell and the screen (v13/notices_data.inl)
void boss_story(State &st, const std::string &topic, const Words &title, const Words &body, const std::string &from = {})
{
    add_news(st, st.round, "player", title, body, true);
    tag_news(st, st.player, st.player_team, from);
    st.news.back().topic = topic;
}

// trust, but the races one after another in the same direction stay in one line of the log, or they'd fill it: its change
// adds up and `about` counts them
void race_trust(State &st, int change)
{
    const char *why = change > 0 ? "race_up" : "race_down";
    std::vector<TrustChange> &log = his_boss(st).log;
    TrustChange run;
    if (!log.empty() && log.back().why == why && log.back().year == st.year) {
        run = log.back();
        log.pop_back();
    }
    trust(st, change, why, std::to_string(std::atoi(run.about.c_str()) + 1));
    log.back().change += run.change;
}

// --- each race --------------------------------------------------------------------------------------------------

// his result against what the car gives, -2..+2. The car's rank says where it belongs (races are never as tidy as the cars'
// order, so the ends count a little less), and his team-mate how it went that day
int race_change(const State &st, const Driver &me, size_t i)
{
    if (i >= me.race_pos.size() || i >= me.race_team.size() || me.race_pos[i] == 0 || me.race_team[i] != st.player_team ||
        me.failed_round == static_cast<int>(i) + 1) // the car let him down
        return 0;
    if (me.race_pos[i] < 0)
        return -1;
    int cars = 0, out = 0;
    for (const auto &[id, d] : st.drivers)
        if (i < d.race_pos.size() && d.race_pos[i] != 0) {
            ++cars;
            out += d.race_pos[i] < 0;
        }
    const float n = static_cast<float>(std::max(cars, 2 * static_cast<int>(by_car(st).size())));
    const float middle = (n + 1) / 2, place = 2.0f * static_cast<float>(car_rank(st, *st.team(st.player_team))) - 0.5f;
    const float due = (middle + (place - middle) * 0.8f) * (1.0f - static_cast<float>(out) / n);
    const float step = clampf(std::min(due, n + 1 - due) * 0.35f, 1.75f, 2.5f); // places are dearer at both ends of the field
    const float mine = static_cast<float>(me.race_pos[i]);
    float score = clampf((due - mine) / step, -2.5f, 2.5f);
    const Driver *mate = his_mate(st);
    if (mate && i < mate->race_pos.size() && i < mate->race_team.size() && mate->race_pos[i] > 0 && mate->race_team[i] == st.player_team &&
        mate->failed_round != static_cast<int>(i) + 1) {
        float duel = clampf((static_cast<float>(mate->race_pos[i]) - mine) / step, -2.5f, 2.5f);
        if (outclassed(st))
            duel = std::max(duel, 0.0f);
        score = 0.6f * score + 0.4f * duel;
    }
    const int size = std::fabs(score) >= 1.7f ? 2 : std::fabs(score) >= 1.0f ? 1 : 0;
    return score < 0 ? -size : size;
}

// 1 he finished ahead of his team-mate, -1 behind; 0 when they didn't both race for the team or a car failed
int duel_change(const State &st, const Driver &me, size_t i)
{
    const Driver *mate = his_mate(st);
    if (!mate || i >= me.race_pos.size() || i >= mate->race_pos.size() || i >= me.race_team.size() || i >= mate->race_team.size() ||
        me.race_pos[i] == 0 || mate->race_pos[i] == 0 || me.race_team[i] != st.player_team || mate->race_team[i] != st.player_team ||
        me.failed_round == static_cast<int>(i) + 1 || mate->failed_round == static_cast<int>(i) + 1)
        return 0;
    const int a = me.race_pos[i] > 0 ? me.race_pos[i] : 99, b = mate->race_pos[i] > 0 ? mate->race_pos[i] : 99;
    return a < b ? 1 : a > b ? -1 : 0;
}

void after_race(State &st, int round)
{
    Boss &b = his_boss(st);
    const Driver *me = st.driver(st.player);
    // the way back to the middle never shows in the log: it isn't something he did
    b.trust += (50.0f - b.trust) * kTrustPull;
    const size_t i = static_cast<size_t>(std::max(1, round) - 1);
    if (const int change = race_change(st, *me, i))
        race_trust(st, change);
    b.duel += duel_change(st, *me, i);
    if (round % 5 == 0) {
        // one race more than the other out of five says little
        int count = b.duel > 0 ? std::min(3, b.duel - 1) : std::max(-3, std::min(0, b.duel + 1));
        if (outclassed(st))
            count = std::max(count, -1);
        const Driver *mate = his_mate(st);
        if (count != 0 && mate)
            trust(st, count, count > 0 ? "duel_up" : "duel_down", mate->id);
        b.duel = 0;
    }
}

// --- the season's goal ------------------------------------------------------------------------------------------

struct GoalLook {
    bool place = false, mate = false;       // the parts it has that can be judged
    bool place_ok = false, mate_ok = false; // and how they stand
    int now = 0;
    HeadToHead duel;
    int parts() const { return place + mate; }
    int good() const { return (place && place_ok) + (mate && mate_ok); }
};

GoalLook look_at_goal(const State &st)
{
    const Boss &b = st.me.boss;
    GoalLook g;
    g.now = team_rank(st, st.player_team);
    g.place = b.goal_place > 0 && anyone_scored(st);
    g.place_ok = g.now <= b.goal_place;
    g.duel = head_to_head(st, *st.driver(st.player));
    g.mate = b.goal_mate && g.duel.ahead + g.duel.behind > 0;
    g.mate_ok = g.duel.ahead >= g.duel.behind;
    return g;
}

std::string goal_facts(text::Lang l, const State &st, const GoalLook &g, bool over, bool duel)
{
    std::string s;
    if (g.place)
        s += " " + text::boss_standing(l, team_name(st, st.player_team), g.now, st.me.boss.goal_place, over);
    if (duel)
        s += " " + text::boss_duel(l, driver_name(st, g.duel.mate), g.duel.ahead, g.duel.behind, over);
    return s;
}

// how strong a team is over a season: mostly the car, as in the market's own races (simulate_race), and more its better
// driver than the other, for the points go to the front
float team_strength(const State &st, const Team &t)
{
    float sum = 0;
    for (const std::string &who : t.seats) {
        const Driver *d = st.driver(who);
        sum += std::exp((d ? d->overall() : 70.0f) / 10.0f);
    }
    return 0.7f * t.performance + 5.0f * std::log(sum / 2);
}

// what the principal asks of this season, or of what's left of it
void set_goal(State &st, double progress)
{
    Boss &b = his_boss(st);
    b.goal_year = st.year;
    b.goal_place = 0;
    b.goal_mate = false;
    b.goal_told = 1;
    if (st.rounds - st.round < 3) { // too late to ask for anything
        b.goal_told = 3;
        return;
    }
    // where the car and its two drivers belong; one place lower when the next team is about as good
    const Team &t = *st.team(st.player_team);
    const float ours = team_strength(st, t);
    int teams = 0, place = 1;
    bool close = false;
    for (const Team &x : st.teams) {
        teams += x.active;
        if (!x.active || &x == &t)
            continue;
        const float theirs = team_strength(st, x);
        place += theirs > ours;
        close = close || (theirs <= ours && ours - theirs < 2.0f);
    }
    place += close;
    const int car = car_rank(st, t); // but believable for the car, whoever drives the others
    place = std::clamp(place, std::max(1, car - 1), car + (car <= 3 ? 1 : 2));
    const bool late = progress >= 0.2 && anyone_scored(st);
    if (late) // where the team already is weighs more the less there is left
        place = static_cast<int>(std::lround(place * (1.0 - progress) + rank_of(st, t) * progress));
    const Driver *me = st.driver(st.player), *mate = his_mate(st);
    if (mate && mate->kind != "legend" && value(*me) >= value(*mate)) {
        const HeadToHead h = head_to_head(st, *me);
        b.goal_mate = h.ahead + (st.rounds - st.round) / 2 >= h.behind; // still in reach
    }
    if (place >= teams) // last with the worst car asks nothing of anybody
        place = b.goal_mate ? 0 : teams - 1;
    b.goal_place = std::clamp(place, 0, 20);
    if (progress >= 0.4) // no half-way report on a goal this new
        b.goal_told = 2;
}

void goal_story(State &st, bool late, bool new_boss, int before)
{
    const Boss &b = his_boss(st);
    const std::string boss = b.name, team = team_name(st, st.player_team);
    const Driver *m = b.goal_mate ? his_mate(st) : nullptr;
    const std::string mate = m ? driver_name(st, m->id) : std::string();
    const bool goal = b.goal_place > 0 || !mate.empty();
    if (!goal && !new_boss)
        return;
    const int pick = st.next_news_id, place = b.goal_place;
    boss_story(st, "boss_goal", [&](text::Lang l) { return new_boss ? text::h_new_boss(l, pick, boss) : text::h_boss_goal(l, pick, team); },
               [&](text::Lang l) {
                   std::string s = new_boss ? text::new_boss(l, pick, boss, team, before) : std::string();
                   if (goal)
                       s += (s.empty() ? "" : " ") + text::boss_goal_set(l, pick, boss, team, place, mate, late);
                   return s;
               });
}

void goal_half_way(State &st)
{
    Boss &b = his_boss(st);
    b.goal_told = 2;
    const GoalLook g = look_at_goal(st);
    if (g.parts() == 0)
        return;
    const int pick = st.next_news_id;
    boss_story(st, "boss_half", [&](text::Lang l) { return text::h_boss_half(l, pick); },
               [&](text::Lang l) { return text::boss_half(l, pick, b.name, g.good() == g.parts()) + goal_facts(l, st, g, false, g.mate); });
}

bool raced_enough(const State &st) // for his team, to be judged by it
{
    const Driver *me = st.driver(st.player);
    int raced = 0;
    for (size_t i = 0; i < me->race_pos.size() && i < me->race_team.size(); ++i)
        raced += me->race_pos[i] != 0 && me->race_team[i] == st.player_team;
    return raced >= std::min(3, st.rounds);
}

// the place in the standings his team expected of him this season when he said yes to them: once, as the season ends
void judge_first_year(State &st, const Settings &s)
{
    for (Promise &p : st.me.promises) {
        if (p.kind != "deal" || p.state != "kept" || p.goal <= 0 || p.year != st.year - 1)
            continue;
        const int goal = std::exchange(p.goal, 0);
        if (!s.offers || p.team != st.player_team || !raced_enough(st) || !anyone_scored(st))
            return;
        const int now = place_of(st, *st.driver(st.player));
        const int met = now <= goal ? 2 : now <= goal + std::max(1, goal / 4) ? 1 : 0;
        if (met != 1 && boss_on(st, s) && st.me.boss.team == st.player_team)
            trust(st, met ? kGoalAsked : -kGoalAsked, met ? "asked_met" : "asked_missed", p.team);
        const int pick = st.next_news_id;
        const std::string team = team_name(st, st.player_team);
        boss_story(st, "boss_first_year", [&](text::Lang l) { return text::h_first_year(l, pick, team, met); },
                   [&](text::Lang l) { return text::first_year(l, pick, team, goal, now, met); });
        return;
    }
}

void judge_goal(State &st)
{
    Boss &b = his_boss(st);
    if (b.goal_year != st.year || b.goal_told >= 3)
        return;
    b.goal_told = 3;
    const GoalLook g = look_at_goal(st);
    if (g.parts() == 0 || !raced_enough(st)) // it can't be laid at his door
        return;
    int met = g.good() == g.parts() ? 2 : g.good() > 0 ? 1 : 0;
    // the team's place alone: whether it came from him or from the other car
    if (!g.mate && met == 2 && g.duel.behind > 2 * g.duel.ahead)
        met = 3;
    else if (!g.mate && met == 0 && g.duel.ahead > 2 * g.duel.behind)
        met = 4;
    if (met == 0 || met == 2) {
        const int size = (g.place ? kGoalPlace : 0) + (g.mate ? kGoalMate : 0);
        trust(st, met ? size : -size, met ? "goal_met" : "goal_missed", "");
    }
    const int pick = st.next_news_id;
    const std::string team = team_name(st, st.player_team);
    const bool leaving = st.player_deal() != nullptr;
    boss_story(st, "boss_verdict", [&](text::Lang l) { return text::h_boss_verdict(l, pick, team, met); },
               [&](text::Lang l) { return text::boss_verdict(l, pick, b.name, team, met, leaving) + goal_facts(l, st, g, true, g.mate || met >= 3); });
}

// --- what he asks for -------------------------------------------------------------------------------------------

bool refused(const Request &q) { return q.state.rfind("no_", 0) == 0; }

bool proven(const Driver &d) { return d.seasons > 0 && d.kind != "f2" && d.kind != "reserve" && value(d) >= 78.0f; }

// what the team can spend on one driver: about what each pays its best one today
bool can_pay(const State &st, const Settings &s, const Team &t, const Driver &d)
{
    const float most = t.budget * 0.4f * (1.0f + 0.05f * goodwill(st, s));
    return estimate_salary(d, &t) - d.backing <= most;
}

// he drives for somebody next season: a contract, or a signing already made public
bool taken(const State &st, const Driver &d, const std::string &team)
{
    if (d.contract > st.year && !d.wants_out && !d.released && !d.team.empty() && d.team != team)
        return true;
    return std::any_of(st.deals.begin(), st.deals.end(),
                       [&](const Deal &x) { return x.driver == d.id && x.team != team && !x.fake && x.stage == Stage::official; });
}

// the seat beside him has an owner for next season: that driver, or nullptr
const Driver *seat_owner(const State &st, const Settings &s)
{
    for (const Deal &x : st.deals)
        if (x.team == st.player_team && x.driver != st.player && !x.fake && x.stage == Stage::official)
            return st.driver(x.driver);
    const Driver *mate = his_mate(st);
    if (!mate || mate->retiring || mate->released || mate->wants_out)
        return nullptr;
    return s.protect_teammate || mate->contract > st.year ? mate : nullptr;
}

std::string answer_to(const State &st, const Settings &s, const Request &q, Rng &r)
{
    const Team &t = *st.team(st.player_team);
    const float will = goodwill(st, s);
    const double luck = r.uniform(); // one draw whatever the answer
    const std::string plan = s.strategies ? t.strategy : std::string("contend");
    const Driver *owner = seat_owner(st, s);
    if (q.kind == "signing") {
        if (owner && owner == his_mate(st)) // signed for next season, or only protected (Settings::protect_teammate)
            return owner->contract > st.year || taken(st, *owner, "") ? "no_contract" : "no_plan";
        if (owner)
            return proven(*owner) ? "trying" : "no_plan"; // the one who comes may be what he asked for
        bool any = false, affordable = false;
        for (const auto &[id, d] : st.drivers)
            if (eligible(d, st, s) && proven(d) && d.kind != "legend" && d.team != t.id && !taken(st, d, t.id)) {
                any = true;
                affordable = affordable || can_pay(st, s, t, d);
            }
        if (any && !affordable)
            return "no_money";
        const double no = (plan == "youth" ? 0.75 : plan == "rebuild" ? 0.45 : 0.15) - 0.12 * will;
        return !any || luck < std::clamp(no, 0.0, 0.95) ? "no_plan" : "trying";
    }
    const Driver *d = st.driver(q.about);
    if (!d || d->retired || d->retiring)
        return "failed";
    if (taken(st, *d, t.id))
        return "no_contract";
    if (owner && owner != d)
        return "no_plan";
    if (!can_pay(st, s, t, *d))
        return "no_money";
    const int age = d->age(st.year + 1);
    const bool odd = ((plan == "youth" || plan == "rebuild") && age >= 31) || (plan == "title" && value(*d) < 82.0f);
    return luck < std::clamp((odd ? 0.8 : 0.15) - 0.12 * will, 0.0, 0.95) ? "no_plan" : "trying";
}

void request_story(State &st, const Request &q, const std::string &name)
{
    const std::string boss = his_boss(st).name, team = team_name(st, st.player_team);
    const bool signing = q.kind == "signing";
    const int pick = st.next_news_id;
    boss_story(st, "boss_" + (refused(q) ? std::string("no") : q.state), [&](text::Lang l) { return text::h_request(l, pick, team, q.state); },
               [&](text::Lang l) { return text::request_answer(l, pick, signing, q.state, boss, team, name); });
}

// what came of a request: done, failed, or "" while it's still open. final: next season's grid is settled
std::string outcome(const State &st, Request &q, bool final)
{
    std::vector<std::string> beside; // who drives next to him next season, as far as it's official
    if (final) {
        if (auto it = st.next_grid.find(st.player_team); it != st.next_grid.end() && !st.player_deal())
            beside.assign(it->second.begin(), it->second.end());
    } else {
        for (const Deal &x : st.deals)
            if (x.team == st.player_team && !x.fake && x.stage == Stage::official)
                beside.push_back(x.driver);
    }
    if (q.kind == "mate") {
        if (std::find(beside.begin(), beside.end(), q.about) != beside.end())
            return "done";
        const Driver *d = st.driver(q.about);
        if (!d || d->retired || d->retiring || taken(st, *d, st.player_team))
            return "failed";
        return final || !beside.empty() ? "failed" : "";
    }
    const Driver *mate = his_mate(st);
    for (const std::string &who : beside) {
        const Driver *d = st.driver(who);
        if (!d || who == st.player || d == mate)
            continue;
        if (proven(*d)) {
            q.about = who; // now it has a name
            return "done";
        }
        return "failed";
    }
    return final || !beside.empty() ? "failed" : "";
}

// what he asked for: an answer one or two rounds later, and how it ended as soon as it's public
void requests_round(State &st, const Settings &s, int round)
{
    if (st.player_deal()) { // he leaves: whoever comes, it isn't for him
        for (Request &q : st.me.requests)
            if (q.state == "asked" || q.state == "trying")
                q.state = "failed";
        return;
    }
    const bool last = round >= st.rounds; // the season's grid is settled right after: season_closing tells the rest
    for (Request &q : st.me.requests) {
        if (q.year != st.year)
            continue;
        if (q.state == "asked") {
            Rng r = side_rng(st, 0xb055a11ull ^ hash_str(q.kind + q.about));
            const bool today = r.chance(0.5);
            if (!last && (round <= q.asked || (round == q.asked + 1 && !today)))
                continue;
            q.state = answer_to(st, s, q, r);
            q.answered = round;
            if (last && q.state == "trying")
                continue;
            std::string name = q.about.empty() ? std::string() : driver_name(st, q.about);
            if (q.kind == "signing" && q.state == "no_contract")
                name = driver_name(st, his_mate(st)->id);
            request_story(st, q, name);
        } else if (q.state == "trying" && !last) {
            if (const std::string end = outcome(st, q, false); !end.empty()) {
                q.state = end;
                request_story(st, q, q.about.empty() ? std::string() : driver_name(st, q.about));
            }
        }
    }
}

void asked_for(State &st, const Settings &s, const char *kind, const std::string &about)
{
    if (!boss_on(st, s) || st.finalised || st.round >= st.rounds)
        return; // next season's grid is settled: there's nothing left to ask for
    std::vector<Request> &all = st.me.requests;
    for (const Request &q : all)
        if (q.year == st.year && q.kind == kind && (q.about == about || !std::strcmp(kind, "signing")))
            return; // one answer a season
    // another name: he no longer wants the last one, unless it already had its no
    std::erase_if(all, [&](const Request &q) { return q.kind == kind && (q.state == "asked" || q.state == "trying"); });
    if (all.size() >= 8)
        all.erase(all.begin());
    all.push_back({kind, about, "asked", st.year, st.round, 0});
}

// --- what he says -----------------------------------------------------------------------------------------------

// an answer to the press his team hears: one step of the old scale, or 6 of trust
void press_heard(State &st, const Settings &s, int step, const char *why)
{
    if (!boss_on(st, s)) {
        st.team_comfort = std::clamp(st.team_comfort + step, -2, 2);
        return;
    }
    boss_met(st, s);
    trust(st, kPressTrust * step, why, "");
}

void gave_word(State &st, const Settings &s, const char *kind)
{
    if (boss_on(st, s))
        promised(st, kind, st.player_team);
}

bool his_word(const Promise &p) { return p.state == "open" && (p.kind == "stay" || p.kind == "renew"); } // a deal is offers.inl's

// he drives for another team: what he told the ones before is broken
void word_broken(State &st)
{
    std::map<std::string, Promise> teams; // the latest thing he told each
    for (const Promise &p : st.me.promises)
        if (his_word(p) && p.team != st.player_team)
            teams[p.team] = p;
    for (const auto &[team, p] : teams) {
        settle_promises(st, "stay", team, false);
        settle_promises(st, "renew", team, false);
        if (!st.team(team))
            continue;
        hold_grudge(st, team);
        st.me.grudges[team] = p.year + 3; // three seasons after the one he said it in
        const int pick = st.next_news_id;
        const std::string from = team_name(st, team), to = team_name(st, st.player_team);
        const bool renew = p.kind == "renew";
        const int round = p.round;
        boss_story(st, "word_broken", [&](text::Lang l) { return text::h_promise(l, pick, from, false); },
                   [&](text::Lang l) { return text::promise_broken(l, pick, renew, from, to, round); }, team);
    }
}

void word_kept(State &st)
{
    bool any = false;
    for (Promise &p : st.me.promises)
        if (his_word(p) && p.team == st.player_team && p.year < st.year) {
            p.state = "kept";
            any = true;
        }
    if (!any)
        return;
    trust(st, kWordTrust, "promise_kept", st.player_team); // once, however often he said it
    const int pick = st.next_news_id;
    const std::string boss = his_boss(st).name, team = team_name(st, st.player_team);
    boss_story(st, "word_kept", [&](text::Lang l) { return text::h_promise(l, pick, team, true); }, [&](text::Lang l) { return text::promise_kept(l, pick, boss, team); });
}

// --- where the market calls it --------------------------------------------------------------------------------

void boss_round(State &st, const Settings &s, int round, double progress)
{
    const Boss was = st.me.boss;
    boss_met(st, s);
    if (s.grid_known)
        word_kept(st); // what a season's turn without the game's grid left
    const bool replaced = was.team == st.player_team && !was.name.empty() && was.name != st.me.boss.name;
    after_race(st, round);
    if (st.me.boss.goal_year != st.year) {
        set_goal(st, progress);
        goal_story(st, progress >= 0.2, replaced, was.trust > 60 ? 1 : was.trust < 40 ? -1 : 0);
    } else if (progress >= 0.5 && st.me.boss.goal_told == 1) {
        goal_half_way(st);
    }
    if (replaced)
        for (Request &q : st.me.requests) // the new one answers, with the same time to think
            if (q.state == "asked")
                q.asked = round;
    requests_round(st, s, round);
}

void boss_closing(State &st, const Settings &s)
{
    if (player_market(st))
        judge_first_year(st, s);
    if (!boss_on(st, s) || st.me.boss.team != st.player_team)
        return;
    judge_goal(st);
    for (Request &q : st.me.requests) {
        if (q.year != st.year || q.state == "done" || q.state == "failed")
            continue;
        const bool no = refused(q);
        const std::string end = outcome(st, q, true);
        if (no && end != "done")
            continue; // it had its answer
        q.state = end;
        if (!no && !st.player_deal()) // a seat beside somebody else now: not his business any more
            request_story(st, q, q.about.empty() ? std::string() : driver_name(st, q.about));
    }
}

void boss_turned(State &st, const Settings &s)
{
    if (!boss_on(st, s))
        return;
    boss_met(st, s);
    st.me.boss.duel = 0;
    if (s.grid_known) // else he may not be there any more: the next round says
        word_kept(st);
}

} // namespace

bool boss_on(const State &st, const Settings &s) { return s.boss && player_market(st); }

void boss_met(State &st, const Settings &s)
{
    if (!boss_on(st, s))
        return;
    const Team &t = *st.team(st.player_team);
    Boss &b = st.me.boss;
    if (b.team == t.id && (b.name.empty() || t.tp_name.empty()))
        b.name = t.tp_name;
    if (b.team == t.id && b.name == t.tp_name)
        return;
    if (b.team == t.id) { // a new principal: half of what he had with the last one
        const float was = b.trust;
        Boss next{t.id, t.tp_name, 50.0f + (was - 50.0f) / 2};
        next.duel = b.duel;
        next.log.push_back({st.year, st.round, static_cast<int>(std::lround(next.trust - was)), "new_boss", t.tp_name});
        b = next;
        return;
    }
    // a team he comes to, or a 1.3.x save, where the press's old scale tells how he stood
    const bool started = st.season_index == 0 && st.round <= 1 && st.team_comfort == 0;
    const bool arrived = std::any_of(st.history.begin(), st.history.end(), [&](const Move &m) {
        return m.driver == st.player && m.year == st.year && m.to == t.id && m.from != m.to && m.kind == "transfer";
    });
    const bool fresh = !b.team.empty() || started || arrived;
    b = Boss{t.id, t.tp_name, fresh ? 55.0f : 50.0f + 15.0f * static_cast<float>(st.team_comfort)};
    word_broken(st);
}

int team_mood(const State &st, const Settings &s)
{
    return !boss_on(st, s) || st.me.boss.team.empty() ? st.team_comfort : trust_step(st);
}

float goodwill(const State &st, const Settings &s)
{
    if (!boss_on(st, s) || st.me.boss.team.empty())
        return static_cast<float>(st.team_comfort);
    const float t = confidence(st, s);
    return clampf((t > 60 ? t - 60 : t < 40 ? t - 40 : 0.0f) / 10, -2.5f, 2.5f);
}

bool turned_down(const State &st, const Settings &s, const char *kind, const std::string &about)
{
    return boss_on(st, s) && std::any_of(st.me.requests.begin(), st.me.requests.end(), [&](const Request &q) {
               return q.year == st.year && q.kind == kind && (q.about == about || about.empty()) && refused(q);
           });
}

std::string trust_reason(text::Lang l, const State &st, const TrustChange &c)
{
    const bool races = c.why == "race_up" || c.why == "race_down";
    return text::trust_line(l, c.why, races ? std::string() : st.driver(c.about) ? driver_name(st, c.about) : st.team(c.about) ? team_name(st, c.about) : c.about, races ? std::atoi(c.about.c_str()) : 0);
}

std::string boss_goal(text::Lang l, const State &st)
{
    const Boss &b = st.me.boss;
    if (b.goal_year != st.year || b.team != st.player_team || b.team.empty())
        return {};
    const Driver *mate = b.goal_mate ? his_mate(st) : nullptr;
    return text::goal_line(l, b.goal_place, mate ? driver_name(st, mate->id) : std::string());
}

std::string request_line(text::Lang l, const State &st, const Request &q)
{
    return text::request_line(l, q.kind == "signing", q.state, q.about.empty() ? std::string() : driver_name(st, q.about));
}

std::string agreed_goal(text::Lang l, const State &st)
{
    for (const Promise &p : st.me.promises)
        if (p.kind == "deal" && p.state == "kept" && p.goal > 0 && p.year == st.year - 1 && p.team == st.player_team)
            return text::agreed_goal(l, p.goal);
    return {};
}

std::string promise_line(text::Lang l, const State &st, const Promise &p) { return text::promise_line(l, p.kind, p.state, team_name(st, p.team)); }

namespace {
