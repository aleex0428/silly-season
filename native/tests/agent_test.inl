// 1.4.2: the player's agent and the yearbook (agent.inl, yearbook.inl). Included by pieces_test.cpp.
namespace agent_test {

using manual_test::saved;
using offers_test::race_to;
using offers_test::told_topic;
using offers_test::turn;

int interest(const ss::State &st, const ss::Settings &s, const std::string &team)
{
    for (const ss::Suitor &x : ss::player_suitors(st, s))
        if (x.team == team)
            return x.interest;
    return -1;
}

void rules()
{
    const ss::Settings s;
    std::printf("agent: what he can ask for\n");
    {
        ss::State st = career(2, "haas_26", 84);
        check(ss::agent_on(st, s) && !ss::agent_name(st).empty() && ss::agent_name(st) == ss::agent_name(st), "he has an agent, with a name");
        check(st.me.agent.aim == "listen", "who only listens until he asks for something");
        check(!ss::ask_agent(st, s, "listen") && !ss::ask_agent(st, s, "team", "haas_26") && !ss::ask_agent(st, s, "team", "nowhere") && !ss::ask_agent(st, s, "win"), "not what he already does, his own team, nowhere, or nonsense");
        check(ss::ask_agent(st, s, "team", "williams_26") && st.me.agent.team == "williams_26", "a team");
        ss::State o = st;
        o.observer = true;
        check(!ss::agent_on(o, s) && !ss::ask_agent(o, s, "better"), "not in My Team");
        ss::Settings no = s;
        no.agent = false;
        check(!ss::agent_on(st, no) && interest(st, no, "williams_26") == interest(career(2, "haas_26", 84), no, "williams_26"), "nor with the option off");
        ss::complete_round(st, no, 1, 24);
        check(st.me.agent == ss::Agent{}, "turned off, he forgets it all");
    }
    std::printf("agent: the work\n");
    {
        int most = 0, moved = 0, none = 0, wrong = 0, faded = 0, saves = 0;
        for (uint64_t seed = 1; seed <= 12; ++seed) {
            ss::State st = career(seed, "haas_26", 86, seed % 2 ? 0 : 1);
            ss::ask_agent(st, s, "team", "williams_26");
            race_to(st, s, 14);
            const int work = st.me.agent.work.count("williams_26") ? st.me.agent.work.at("williams_26") : 0;
            most = std::max(most, work);
            none += work == 0;
            ss::State bare = st;
            bare.me.agent = {};
            const int with = interest(st, s, "williams_26"), without = interest(bare, s, "williams_26");
            wrong += with != std::clamp(without + work, 2, 98) && without > 2 && without < 98;
            moved += with > without;
            ss::State copy;
            saves += !ss::from_json(copy, ss::to_json(st)) || !(copy.me == st.me) || saved(copy) != saved(st);
            if (ss::ask_agent(st, s, "stay")) {
                race_to(st, s, 20);
                faded += st.me.agent.work.empty();
            }
        }
        std::printf("    %d at most, %d of 12 moved, %d got nothing\n", most, moved, none);
        check(most <= ss::kAgentMost && moved >= 9, "it adds up, and never past its most");
        check(wrong == 0, "what it adds is what the interest shows");
        check(faded == 12, "asked for something else, it is lost");
        check(saves == 0, "and it comes back from the save as it was");
    }
    std::printf("agent: something better, and staying\n");
    {
        int up = 0, asked = 0;
        float with = 0, without = 0;
        for (uint64_t seed = 1; seed <= 16; ++seed) {
            ss::State st = career(seed, "gm_cadillac_26", 85);
            ss::ask_agent(st, s, "better");
            race_to(st, s, 12);
            if (!st.me.agent.team.empty()) {
                ++asked;
                up += st.team(st.me.agent.team)->attraction() > st.team("gm_cadillac_26")->attraction();
            }
            ss::State a = career(seed, "williams_26", 78), b = career(seed, "williams_26", 78);
            ss::ask_agent(a, s, "stay");
            race_to(a, s, 20);
            race_to(b, s, 20);
            with += a.me.boss.trust;
            without += b.me.boss.trust;
        }
        std::printf("    better: %d of %d up; trust %.1f with it, %.1f without\n", up, asked, with / 16, without / 16);
        check(asked >= 14 && up == asked, "it always looks up");
        check(with > without + 16 && with < without + 16 * 9, "his boss trusts him a little more");
    }
    std::printf("agent: the leak\n");
    {
        int caught = 0, woke = 0, twice = 0;
        for (uint64_t seed = 1; seed <= 60; ++seed) {
            ss::State st = career(seed, "haas_26", 84);
            race_to(st, s, 8);
            const int before = interest(st, s, "williams_26");
            if (!ss::agent_leak(st, s))
                continue;
            woke += interest(st, s, "williams_26") >= std::min(98, before + 1) || before >= 98;
            twice += ss::agent_leak(st, s) || ss::can_leak(st, s);
            race_to(st, s, 9);
            caught += told_topic(st, "agent_caught");
        }
        std::printf("    %d of 60 caught, %d woke the others\n", caught, woke);
        check(woke == 60 && twice == 0, "the others wake up, once a season");
        check(caught >= 15 && caught <= 39, "and his boss finds out about half of the time");
        ss::State longer = career(4, "haas_26", 84, 2);
        race_to(longer, s, 8);
        check(!ss::can_leak(longer, s), "not while his contract runs on");
    }
    std::printf("agent: true or smoke\n");
    {
        int right = 0, all = 0, quiet = 0;
        for (uint64_t seed = 1; seed <= 200; ++seed) {
            ss::State st = career(1, "haas_26", 84);
            st.seed = seed;
            ss::Deal d;
            d.id = static_cast<int>(seed);
            d.driver = st.team("ferrari_26")->seats[0];
            d.team = "haas_26";
            d.fake = seed % 2 == 0;
            const int say = ss::agent_word(st, s, d);
            ++all;
            right += say == (d.fake ? -1 : 1);
            d.team = "williams_26";
            quiet += ss::agent_word(st, s, d) == 0;
        }
        std::printf("    right %d of %d\n", right, all);
        check(right > all * 80 / 100 && right < all * 96 / 100, "right nearly always, not always");
        check(quiet == all, "and only about what touches him");
    }
}

// his seat in danger: he hears it from his agent, once, whatever he asked for
void danger()
{
    std::printf("agent: his seat in danger\n");
    const ss::Settings s;
    int warned = 0, twice = 0, calm = 0, contract = 0;
    for (uint64_t seed = 1; seed <= 12; ++seed) {
        for (int kind = 0; kind < 3; ++kind) { // no trust, trust, and a contract that runs on
            ss::State st = career(seed, "haas_26", 80, kind == 2 ? 2 : 0);
            race_to(st, s, 3);
            for (int r = 4; r <= 20; ++r) {
                st.me.boss.trust = kind == 1 ? 55.0f : 20.0f;
                ss::complete_round(st, s, r, 24);
            }
            const auto n = std::count_if(st.news.begin(), st.news.end(), [](const ss::NewsItem &x) { return x.topic == "agent_warn"; });
            (kind == 0 ? warned : kind == 1 ? calm : contract) += n > 0;
            twice += n > 1;
        }
    }
    std::printf("    warned %d of 12, for nothing %d and %d, twice %d\n", warned, calm, contract, twice);
    check(warned >= 11 && twice == 0, "his agent tells him, once");
    check(calm == 0 && contract == 0, "and not when nothing threatens it");
}

// how much it is worth: offers of the team he asks for, with and without it
void worth()
{
    std::printf("agent: what it is worth\n");
    const ss::Settings s;
    int with = 0, without = 0, n = 0, same = 0, warned = 0, danger = 0;
    for (uint64_t seed = 1; seed <= 90; ++seed) {
        const std::string mine = offers_test::kTeams[seed % 2], team = seed % 3 ? "williams_26" : "haas_26";
        if (mine == team)
            continue;
        ++n;
        ss::State a = career(seed, mine, 84), b = career(seed, mine, 84);
        ss::ask_agent(a, s, "team", team);
        race_to(a, s, 24);
        race_to(b, s, 24);
        auto from = [&](const ss::State &st) { return std::any_of(st.me.offers.begin(), st.me.offers.end(), [&](const ss::Offer &o) { return o.team == team; }); };
        with += from(a);
        without += from(b);
        // listening changes nothing of the market
        ss::Settings no = s;
        no.agent = false;
        ss::State c = career(seed, mine, 84);
        race_to(c, no, 24);
        auto offers = [](const ss::State &st) { std::string x; for (const ss::Offer &o : st.me.offers) x += o.team + o.state + o.role + std::to_string(o.goal) + ","; return x; };
        same += c.next_grid == b.next_grid && offers(c) == offers(b) && c.me.boss == b.me.boss && c.history.size() == b.history.size();
        const bool low = b.me.boss.trust < 40;
        danger += low;
        warned += told_topic(b, "agent_warn");
    }
    std::printf("    %d careers: an offer from the team in %d with it, %d without; %d low trust, %d warned\n", n, with, without, danger, warned);
    check(with > without && with < n * 7 / 10, "more offers from the team he wants, and never for sure");
    check(same == n, "while it listens, the same market");
}

// what the review of 27 Dec found
void reviewed()
{
    std::printf("agent and yearbook: what the review found\n");
    const ss::Settings s;
    int stuck = 0, caught = 0, first = 0, drift = 0, refused = 0, refused_n = 0, old = 0;
    for (uint64_t seed = 1; seed <= 20; ++seed) {
        ss::State st = career(seed, "haas_26", 84);
        ss::ask_agent(st, s, "team", "williams_26");
        race_to(st, s, 9);
        ss::agent_leak(st, s);
        offers_test::game_puts_him(st, "williams_26", 0); // he moves there in mid-season
        race_to(st, s, 12);
        stuck += st.me.agent.aim != "listen" || !st.me.agent.team.empty() || std::any_of(st.me.agent.log.begin(), st.me.agent.log.end(), [](const ss::AgentNote &n) { return n.kind == "full"; });
        caught += told_topic(st, "agent_caught");
        ss::State real = career(seed, "redbull_26"); // a driver of the game, with wins of his own before
        race_to(real, s, 24);
        for (const ss::BookMoment &m : real.books.empty() ? std::vector<ss::BookMoment>{} : real.books.back().moments)
            first += (m.kind == "win" || m.kind == "podium") && real.player != "isack_hadjar";
        if (real.books.empty())
            continue;
        const ss::Yearbook at_gala = real.books.back();
        turn(real, s, real.player_team, static_cast<size_t>(real.driver(real.player)->seat));
        drift += !(real.books.back() == at_gala);
        if (!at_gala.signing.who.empty())
            for (const auto &[id, d] : std::map<std::string, ss::Driver>(real.drivers))
                if (d.name == at_gala.signing.who) {
                    ++refused_n;
                    ss::season_change_refused(real, at_gala.signing.team, id, false);
                    refused += real.books.back().signing.who == d.name;
                    break;
                }
        ss::State before = real; // a career from before the yearbooks
        before.books.clear();
        const auto past = ss::past_books(before);
        old += past.size() != 1 || past[0].year != before.year - 1 || past[0].top[0].who != at_gala.top[0].who;
    }
    std::printf("    stuck %d, caught %d, first %d, changed %d, refused %d of %d, old %d\n", stuck, caught, first, drift, refused, refused_n, old);
    check(stuck == 0 && caught == 0, "he moves to the team he wanted: the agent has done, and the new boss knows nothing of the leak");
    check(first == 0, "no first win for somebody who had won before");
    check(drift == 0 && refused == 0 && refused_n > 5, "the yearbook stays as it was at the gala, but for a signing the game refuses");
    check(old == 0, "a season from before the yearbooks has its champion and its moves");
}

void book()
{
    std::printf("yearbook\n");
    const ss::Settings s;
    int missing = 0, wrong = 0, many = 0, saves = 0, seasons = 0, holes = 0;
    size_t most = 0;
    for (uint64_t seed = 1; seed <= 6; ++seed) {
        ss::State st = career(seed, offers_test::kTeams[seed % 4], 84);
        if (seed == 5)
            st.observer = true;
        for (int i = 0; i < 4; ++i, ++seasons) {
            const int year = st.year;
            race_to(st, s, 24);
            if (st.books.empty() || st.books.back().year != year) {
                ++missing;
            } else {
                const ss::Yearbook &b = st.books.back();
                int ahead = 0;
                for (const auto &[id, d] : st.drivers)
                    ahead += d.points > st.driver(st.player)->points;
                wrong += !b.mine || b.points != st.driver(st.player)->points || b.place <= ahead || b.top.size() != 5 || b.top[0].value < b.top[1].value || b.season != i + 1;
                many += b.moments.size() > 3 || b.moments.empty();
                holes += seed != 5 && b.signing.who.empty() && b.fresh.who.empty() && b.goodbye.who.empty();
                for (const ss::BookMoment &m : b.moments)
                    holes += ss::text::book_moment({}, m.kind, m.who, m.team, m.value).empty();
            }
            ss::State copy;
            saves += !ss::from_json(copy, ss::to_json(st)) || copy.books != st.books || saved(copy) != saved(st);
            if (seed == 5) {
                ss::start_new_season(st, s, nullptr);
            } else {
                const auto t = turn(st, s, st.player_team, static_cast<size_t>(st.driver(st.player)->seat));
                holes += t.twice + t.holes;
            }
        }
        ss::State bare = st;
        bare.books.clear();
        most = std::max(most, (saved(st).size() - saved(bare).size()) / st.books.size());
    }
    std::printf("    %d seasons, %zu bytes a season at most\n", seasons, most);
    check(missing == 0 && wrong == 0, "one each season, with his own year right");
    check(many == 0 && holes == 0, "one to three moments, and every line has words");
    check(saves == 0 && most < 1100, "it comes back from the save, and it is small");
    ss::Settings no = s;
    no.yearbook = false;
    ss::State off = career(1, "haas_26", 84);
    race_to(off, no, 24);
    check(off.books.empty(), "not with the option off");
}

} // namespace agent_test

void agent_tests()
{
    agent_test::rules();
    agent_test::danger();
    agent_test::worth();
    agent_test::reviewed();
    agent_test::book();
}
