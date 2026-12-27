// 1.4.2: the player's agent (player.hpp has the data). He asks for one thing, and the agent works at it race after race. It
// never decides: it adds a little to a team's interest (kAgentMost out of 100), and the offers come as they always did.
// Its draws come from side_rng(). While it only listens, the market is the one it would be without it.
// Included by market.cpp inside its anonymous namespace, after offers.inl.

constexpr int kLeakWakes = 5, kLeakAnnoys = 8;
constexpr float kAgentStay = 5.0f; // the trust his team can be short of, and still offer him a new deal

bool agent_works(const State &st, const Settings &s) { return s.agent && s.offers && !s.follows_real && player_market(st); }

// what its work adds to a team's interest in him (suitor_mood)
float agent_interest(const State &st, const Settings &s, const std::string &team)
{
    const Agent &a = st.me.agent;
    if (!s.agent || !s.offers)
        return 0;
    float add = a.leak_year == st.year && a.leak_year > 0 ? static_cast<float>(kLeakWakes) : 0.0f;
    if (const auto it = a.work.find(team); it != a.work.end())
        add += static_cast<float>(it->second);
    return add;
}

// it speaks well of him to his boss: the bad news weighs less
bool agent_soothes(const State &st) { return st.me.agent.aim == "stay"; }

float agent_patience(const State &st, const Settings &s) { return s.agent && s.offers && agent_soothes(st) ? kAgentStay : 0.0f; }

void agent_note(State &st, const char *kind, const std::string &team, int change)
{
    std::vector<AgentNote> &log = st.me.agent.log;
    log.push_back({kind, team, st.round, change});
    if (log.size() > kAgentLog)
        log.erase(log.begin());
}

template <class T, class B> void agent_story(State &st, const char *topic, const std::string &team, const T &title, const B &body)
{
    add_news(st, st.round, "player", title, body, true);
    tag_news(st, st.player, team, team == st.player_team ? std::string() : st.player_team);
    st.news.back().topic = topic;
}

bool agent_first(State &st, const std::string &what) // the first time this season
{
    std::vector<std::string> &told = st.me.agent.told;
    if (std::find(told.begin(), told.end(), what) != told.end())
        return false;
    told.push_back(what);
    return true;
}

// a team that has a seat it could give him, and would talk to him
bool within_reach(const State &st, const std::string &team)
{
    const Team *t = st.team(team);
    return t && t->active && team != st.player_team && !grudge_held(st, team) && settled_there(st, *t, false).size() < 2;
}

// something better than what he has: how far up it is, and how much they want him already
std::string step_up(const State &st, const Settings &s)
{
    const float here = st.team(st.player_team)->attraction();
    std::string best;
    float score = 0;
    for (const Suitor &x : player_suitors(st, s)) {
        const float up = st.team(x.team)->attraction() - here;
        if (x.status == "own" || up < 2.0f || !within_reach(st, x.team))
            continue;
        const float v = static_cast<float>(x.interest) + std::min(up, 20.0f) * 0.8f + (x.team == st.me.agent.team ? 8.0f : 0.0f); // it doesn't change its mind every week
        if (best.empty() || v > score) {
            best = x.team;
            score = v;
        }
    }
    return best;
}

void agent_round(State &st, const Settings &s, int round, double progress, int last_taken)
{
    Agent &a = st.me.agent;
    if (!s.agent || !s.offers) {
        if (!(a == Agent{}))
            a = {}; // the option is off: as if he had never had one
        return;
    }
    if (!agent_works(st, s))
        return;
    const Driver &me = *st.driver(st.player);
    const bool behind = round < last_taken; // several races at once: it works, and says nothing until the last
    const bool settled = std::any_of(st.me.offers.begin(), st.me.offers.end(), [](const Offer &o) { return o.state == "accepted" || o.state == "signed"; });
    if (a.team == st.player_team && !a.team.empty()) { // he got there during the season
        a.team.clear();
        if (a.aim == "team")
            a.aim = "listen";
    }
    // his boss reads the papers, or he doesn't
    if (a.leak_year == st.year && !a.leak_judged && round > a.leak_round) {
        a.leak_judged = true;
        Rng r = side_rng(st, 0xa9e27ull);
        if (r.chance(0.45) && boss_on(st, s) && a.leak_team == st.player_team) { // without a boss, or with another one, nobody minds
            const float was = confidence(st, s);
            trust(st, -kLeakAnnoys, "leak", "");
            agent_note(st, "caught", st.player_team, static_cast<int>(std::lround(confidence(st, s) - was)));
            const int pick = st.next_news_id;
            const std::string team = team_name(st, st.player_team);
            agent_story(st, "agent_caught", st.player_team, [&](text::Lang l) { return text::h_agent_caught(l, pick, team); },
                        [&](text::Lang l) { return text::agent_caught(l, pick, team); });
        }
    }
    // his seat is in danger: whatever he asked for, this is worth a call
    if (!behind && !settled && !st.finalised && progress >= 0.40 && progress < 0.95 && st.me.contract_read == st.season_index && me.contract <= st.year && !own_offer(st) &&
        confidence(st, s) < 40.0f - agent_patience(st, s) && agent_first(st, "danger")) {
        const int pick = st.next_news_id;
        const std::string team = team_name(st, st.player_team), name = agent_name(st);
        agent_story(st, "agent_warn", st.player_team, [&](text::Lang l) { return text::h_agent_warn(l, pick, team); },
                    [&](text::Lang l) { return text::agent_warn(l, pick, name, team); });
    }
    if (a.aim == "listen" || settled || round >= st.rounds)
        return;
    Rng r = side_rng(st, 0xa9e07ull);
    const int race = race_change(st, me, static_cast<size_t>(std::max(1, round) - 1)); // -2..+2 against what the car gives
    if (a.aim == "stay") {
        if (s.boss && race >= 0 && (round - a.since) % 4 == 3) {
            trust(st, 1, "agent", "");
            agent_note(st, "boss", st.player_team, 1);
        }
    } else {
        if (a.aim == "better") {
            const std::string now = step_up(st, s);
            if (now != a.team && !now.empty() && !(a.work.count(a.team) && within_reach(st, a.team) && r.chance(0.7)))
                a.team = now;
            if (now.empty() && !within_reach(st, a.team))
                a.team.clear();
        }
        if (!a.team.empty() && !within_reach(st, a.team)) {
            if (const Team *t = st.team(a.team); t && settled_there(st, *t, false).size() >= 2 && agent_first(st, "full|" + a.team))
                agent_note(st, "full", a.team, 0);
        } else if (!a.team.empty()) {
            int &work = a.work[a.team];
            const int gain = std::min(kAgentMost - work, race < 0 ? 0 : race == 0 ? (r.chance(0.6) ? 1 : 0) : 1 + (r.chance(0.5) ? 1 : 0) + (race == 2 ? 1 : 0));
            if (gain > 0) {
                work += gain;
                static const char *const quiet[] = {"call", "lunch", "visit"};
                agent_note(st, race > 0 ? (r.chance(0.5) ? "times" : "praise") : quiet[r.range(0, 2)], a.team, gain);
            }
            if (work <= 0)
                a.work.erase(a.team);
        }
    }
    // what it doesn't look after fades
    for (auto it = a.work.begin(); it != a.work.end();) {
        if (it->first != a.team || a.aim == "stay")
            it->second -= 2;
        it = it->second <= 0 ? a.work.erase(it) : std::next(it);
    }
    // they want him now: an offer can come
    if (!behind && a.aim != "stay" && !a.team.empty() && me.contract <= st.year && st.me.contract_read == st.season_index && progress < 0.95 &&
        std::none_of(st.me.offers.begin(), st.me.offers.end(), [&](const Offer &o) { return o.team == a.team; }))
        for (const Suitor &x : player_suitors(st, s))
            if (x.team == a.team && x.status == "keen" && agent_first(st, "close|" + a.team)) {
                const int pick = st.next_news_id;
                const std::string team = team_name(st, a.team), name = agent_name(st);
                agent_story(st, "agent_close", a.team, [&](text::Lang l) { return text::h_agent_close(l, pick, team); },
                            [&](text::Lang l) { return text::agent_close(l, pick, name, team); });
            }
}

// a new season: half of the work is still worth something, and he starts again where he got what he wanted
void agent_turned(State &st)
{
    Agent &a = st.me.agent;
    a.log.clear();
    a.told.clear();
    a.since = 0;
    a.leak_round = 0;
    a.leak_year = 0;
    a.leak_team.clear();
    a.leak_judged = false;
    for (auto it = a.work.begin(); it != a.work.end();) {
        it->second /= 2;
        it = it->second <= 0 || it->first == st.player_team ? a.work.erase(it) : std::next(it);
    }
    if (a.aim == "team" && (a.team == st.player_team || !st.team(a.team) || !st.team(a.team)->active)) {
        a.aim = "listen";
        a.team.clear();
    } else if (a.aim == "better" && a.team == st.player_team) {
        a.team.clear();
    }
}

} // namespace

bool agent_on(const State &st, const Settings &s) { return agent_works(st, s); }

std::string agent_name(const State &st)
{
    static const char *const names[] = {"Nadia Ferrer", "Tom Whitlock", "In\xC3\xAAs Carvalho", "Marco Bellandi", "Greta Lindqvist", "Daniel Osei", "Elif Arslan", "Paul Renshaw"};
    return names[mix(st.seed, 0xa9e17ull) % std::size(names)];
}

bool agent_can(const State &st, const Settings &s, const std::string &aim, const std::string &team)
{
    if (!agent_works(st, s) || st.finalised)
        return false;
    if (aim == "team")
        return within_reach(st, team);
    return aim == "listen" || aim == "better" || aim == "stay";
}

bool ask_agent(State &st, const Settings &s, const std::string &aim, const std::string &team)
{
    Agent &a = st.me.agent;
    if (!agent_can(st, s, aim, team) || (a.aim == aim && (aim != "team" || a.team == team)))
        return false;
    a.aim = aim;
    a.since = st.round;
    a.team = aim == "team" ? team : aim == "better" ? step_up(st, s) : std::string();
    return true;
}

bool can_leak(const State &st, const Settings &s)
{
    const Agent &a = st.me.agent;
    const Driver *me = st.driver(st.player);
    return agent_works(st, s) && !st.finalised && a.leak_year != st.year && st.me.contract_read == st.season_index && me->contract <= st.year && st.round >= 1 && st.round < st.rounds &&
           std::none_of(st.me.offers.begin(), st.me.offers.end(), [](const Offer &o) { return o.state == "accepted" || o.state == "signed"; });
}

bool agent_leak(State &st, const Settings &s)
{
    if (!can_leak(st, s))
        return false;
    Agent &a = st.me.agent;
    a.leak_year = st.year;
    a.leak_round = st.round;
    a.leak_team = st.player_team;
    a.leak_judged = false;
    agent_note(st, "leak", "", kLeakWakes);
    const int pick = st.next_news_id;
    const std::string team = team_name(st, st.player_team);
    agent_story(st, "agent_leak", st.player_team, [&](text::Lang l) { return text::h_agent_leak(l, pick, team); },
                [&](text::Lang l) { return text::agent_leak(l, pick, team); });
    return true;
}

int agent_word(const State &st, const Settings &s, const Deal &d)
{
    if (!agent_works(st, s) || (d.stage != Stage::rumour && d.stage != Stage::talks) || d.driver == st.player)
        return 0;
    const Driver *who = st.driver(d.driver);
    const Agent &a = st.me.agent;
    const bool his = d.team == st.player_team || (who && who->team == st.player_team), target = !a.team.empty() && (d.team == a.team || (who && who->team == a.team));
    if (!his && !target)
        return 0;
    const bool wrong = mix(mix(st.seed, static_cast<uint64_t>(d.id)), 0xa9e37ull) % 100 < 12;
    return d.fake != wrong ? -1 : 1;
}

namespace {
