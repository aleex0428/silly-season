// 1.4.0: the player's offers (offers.inl). Included by pieces_test.cpp.
namespace offers_test {

using ss::OfferAct;

const ss::Offer *find(const ss::State &st, int id)
{
    for (const ss::Offer &o : st.me.offers)
        if (o.id == id)
            return &o;
    return nullptr;
}
const ss::Offer *open_offer(const ss::State &st, bool own)
{
    for (const ss::Offer &o : st.me.offers)
        if (o.state == "open" && o.own == own)
            return &o;
    return nullptr;
}
const ss::Offer *own_offer(const ss::State &st)
{
    for (const ss::Offer &o : st.me.offers)
        if (o.own)
            return &o;
    return nullptr;
}
int theirs(const ss::State &st)
{
    return static_cast<int>(std::count_if(st.me.offers.begin(), st.me.offers.end(), [](const ss::Offer &o) { return !o.own; }));
}
bool told_topic(const ss::State &st, const std::string &topic, int since = 0)
{
    return std::any_of(st.news.begin(), st.news.end(), [&](const ss::NewsItem &n) { return n.id >= since && n.topic == topic; });
}
bool told(const ss::State &st, const std::string &part, int since = 0)
{
    return std::any_of(st.news.begin(), st.news.end(), [&](const ss::NewsItem &n) {
        return n.id >= since && (n.body_en.find(part) != std::string::npos || n.title_en.find(part) != std::string::npos);
    });
}

// an open offer put in front of him by hand, as make_offer would
int put_offer(ss::State &st, const std::string &team, const char *role = "equal", bool own = false, int goal = 8)
{
    ss::Offer o;
    o.id = st.me.next_offer++;
    o.team = team;
    o.role = role;
    o.goal = goal;
    o.own = own;
    o.made = st.round;
    o.until = st.round + 2;
    st.me.offers.push_back(o);
    return o.id;
}

// the game's grid with the player in `team` now (a swap with who was there)
void game_puts_him(ss::State &st, const std::string &team, size_t seat)
{
    if (st.player_team == team)
        return;
    const std::string me = st.player, out = st.team(team)->seats[seat];
    std::vector<ss::GridCar> cars;
    for (const ss::Team &t : st.teams)
        for (int k = 0; k < 2; ++k) {
            std::string who = t.seats[static_cast<size_t>(k)];
            who = who == me ? out : who == out ? me : who;
            if (!who.empty())
                cars.push_back({who, t.id, who == me, k});
        }
    ss::sync_grid(st, cars);
}

struct Turn {
    int twice = 0, holes = 0, writes = 0, lost = 0;
};
// the new season with the player in `team`; what went wrong with the cars
Turn turn(ss::State &st, const ss::Settings &s, const std::string &team, size_t seat = 0)
{
    Turn t;
    game_puts_him(st, team, seat);
    for (const ss::SeatChange &c : ss::start_new_season(st, s, nullptr))
        t.writes += c.driver == st.player;
    std::map<std::string, int> cars;
    for (const ss::Team &x : st.teams)
        if (x.active)
            for (const std::string &who : x.seats) {
                t.holes += who.empty();
                t.twice += !who.empty() && ++cars[who] == 2;
            }
    t.lost += st.driver(st.player)->team != team;
    if (std::getenv("SS_WHY") && t.twice + t.holes + t.writes + t.lost)
        for (const ss::Team &x : st.teams)
            std::printf("    seed %llu to %s: %s %s / %s\n", static_cast<unsigned long long>(st.seed), team.c_str(), x.id.c_str(), x.seats[0].c_str(), x.seats[1].c_str());
    return t;
}

void race_to(ss::State &st, const ss::Settings &s, int round)
{
    while (st.round < round)
        ss::complete_round(st, s, st.round + 1, 24);
}

// a career with `team`'s offer on the table at round 12, everything else as the market made it
int with_offer(ss::State &st, const ss::Settings &s, const std::string &team, const char *role = "equal")
{
    st.me.contract_read = -1; // nobody else calls
    race_to(st, s, 12);
    return put_offer(st, team, role);
}

const std::vector<std::string> kTeams = {"gm_cadillac_26", "haas_26", "williams_26", "mclaren_26"};

void rules()
{
    const ss::Settings s;
    std::printf("offers: when they come\n");
    {
        int unread = 0, running = 0, off = 0, follows = 0, off_diff = 0, observer = 0, before = 0, late = 0, more = 0, broken = 0, broken_own = 0, repeated = 0;
        for (uint64_t seed = 1; seed <= 16; ++seed) {
            const std::string team = kTeams[seed % 4];
            const float overall = seed % 3 ? 84.0f : 0.0f;
            {
                ss::State st = career(seed, team, overall);
                st.me.contract_read = -1;
                race_to(st, s, 24);
                unread += static_cast<int>(st.me.offers.size());
            }
            {
                ss::State st = career(seed, team, overall, 1);
                race_to(st, s, 24);
                running += static_cast<int>(st.me.offers.size());
            }
            {
                ss::Settings no;
                no.offers = false;
                ss::State a = career(seed, team, overall), b = career(seed, team, overall);
                b.me.contract_read = -1; // on, and nothing to offer: the same market to the last draw
                race_to(a, no, 24);
                race_to(b, s, 24);
                off += static_cast<int>(a.me.offers.size());
                a.me = b.me = {};
                off_diff += ss::dump_save(ss::to_json(a)) != ss::dump_save(ss::to_json(b));
            }
            {
                ss::Settings real;
                real.follows_real = true;
                ss::State st = career(seed, team, overall);
                race_to(st, real, 24);
                follows += static_cast<int>(st.me.offers.size());
            }
            {
                ss::State st = career(seed, team, overall);
                st.observer = true;
                race_to(st, s, 24);
                observer += static_cast<int>(st.me.offers.size());
            }
            {
                ss::State st = career(seed, team, overall);
                for (int r = 1; r <= 24; ++r) {
                    const size_t had = st.me.offers.size();
                    ss::complete_round(st, s, r, 24);
                    if (st.me.offers.size() > had) {
                        before += r < 9;
                        late += r > 23;
                    }
                    std::map<std::string, int> of;
                    for (const ss::Offer &o : st.me.offers)
                        repeated += ++of[o.team] > 1;
                    more += theirs(st) > 2;
                }
            }
            { // his contract runs on, and he breaks it in the game at round 10
                ss::State st = career(seed, team, overall, 2);
                race_to(st, s, 10);
                st.me.contract_broken = true;
                st.driver(st.player)->contract = st.year;
                race_to(st, s, 23);
                broken += theirs(st);
                broken_own += own_offer(st) != nullptr;
            }
        }
        check(unread == 0, "a contract the mod never read: no offers");
        check(running == 0, "a contract that runs on: no offers");
        check(off == 0 && off_diff == 0, "switched off there are none, and the market is the same to the last draw");
        check(follows == 0 && observer == 0, "none where the game or the real driver decides");
        check(before == 0 && late == 0, "only from 35% of the season to the last race but one");
        check(more == 0 && repeated == 0, "two of other teams a season at most, and one of each");
        check(broken > 4 && broken_own == 0, "a broken contract brings offers of others, not of the team he left (" + std::to_string(broken) + ")");
    }
    {
        int talk = 0, before = 0;
        for (uint64_t seed = 1; seed <= 24; ++seed) {
            ss::State st = career(seed, kTeams[seed % 4], 84);
            race_to(st, s, 24);
            int first = 99;
            for (const ss::Offer &o : st.me.offers)
                first = std::min(first, o.made);
            for (const ss::NewsItem &n : st.news)
                if (n.kind == "player" && n.driver.empty()) // the old stories: interest, his team wants to keep him
                    (n.round > first ? talk : before) += 1;
        }
        ss::State none = career(2, "haas_26", 84, 1);
        for (uint64_t seed = 1; seed <= 20; ++seed) {
            none = career(seed, "haas_26", 84, 1);
            race_to(none, s, 24);
            before += static_cast<int>(std::count_if(none.news.begin(), none.news.end(), [](const ss::NewsItem &n) { return n.kind == "player"; }));
        }
        check(talk == 0 && before > 10, "with real offers on the table nobody writes about \"interest\" any more");
    }
    std::printf("offers: who makes them\n");
    {
        int n = 0, cool = 0, full = 0, angry = 0, bad_goal = 0, bad_role = 0, mates = 0, lasts = 0, deadline = 0;
        for (uint64_t seed = 1; seed <= 36; ++seed) {
            ss::State st = career(seed, kTeams[seed % 4], 78.0f + static_cast<float>(seed % 12));
            st.me.grudges["williams_26"] = st.year; // to the end of this season
            st.me.grudges["ferrari_26"] = st.year - 1; // over
            for (int r = 1; r <= 23; ++r) {
                std::set<int> had;
                for (const ss::Offer &o : st.me.offers)
                    had.insert(o.id);
                ss::complete_round(st, s, r, 24);
                const auto list = ss::player_suitors(st, s);
                for (const ss::Offer &o : st.me.offers) {
                    if (had.count(o.id) || o.state != "open")
                        continue;
                    ++n;
                    deadline += o.until - r != (r <= 18 ? 2 : r == 23 ? 0 : 1);
                    const ss::Driver *mate = st.driver(o.mate), *me = st.driver(st.player);
                    mates += mate && o.mate != st.player;
                    const float gap = mate ? ss::driver_value(*me) - ss::driver_value(*mate) : 0;
                    bad_role += !o.own && ((o.role == "first" && gap < 3) || (o.role == "second" && gap > -3));
                    bad_goal += o.goal < 1 || o.goal > 19;
                    if (o.own)
                        continue;
                    angry += o.team == "williams_26";
                    for (const ss::Suitor &x : list)
                        if (x.team == o.team)
                            cool += x.status != "keen";
                    auto leaves = [&](const std::string &who, const std::string &team) {
                        return std::any_of(st.deals.begin(), st.deals.end(), [&](const ss::Deal &d) {
                            return d.driver == who && d.team != team && !d.fake && (d.stage == ss::Stage::official || d.stage == ss::Stage::agreed);
                        });
                    };
                    int settled = 0;
                    for (const std::string &who : st.team(o.team)->seats)
                        if (const ss::Driver *d = st.driver(who))
                            settled += d->contract > st.year && !d->retiring && !d->wants_out && !d->released && !leaves(who, o.team);
                    for (const ss::Deal &d : st.deals)
                        if (d.team == o.team && !d.fake && (d.stage == ss::Stage::official || d.stage == ss::Stage::agreed))
                            if (const ss::Driver *who = st.driver(d.driver); who && !who->released && !who->retiring && !(who->team == o.team && who->contract > st.year))
                                ++settled;
                    full += settled >= 2;
                }
            }
            for (const ss::NewsItem &x : st.news)
                lasts += x.body_en.find("The next race is the limit") != std::string::npos || x.body_en.find("need to know before the next race") != std::string::npos ||
                         x.body_en.find("ends with the next race") != std::string::npos;
        }
        std::printf("  (%d offers, %d with a team-mate, %d last calls)\n", n, mates, lasts);
        check(n > 45 && cool == 0, "a team only calls when the panel says it is keen");
        check(full == 0, "and with a seat nobody has been promised");
        check(angry == 0, "never one with a grudge");
        check(bad_role == 0 && bad_goal == 0 && mates > n * 9 / 10, "the role is the one his value gives him beside that team-mate, and the goal is a place that exists");
        check(deadline == 0 && lasts > 20, "three races to answer, two in the last six, and the last one is told");
    }
}

void answers()
{
    const ss::Settings s;
    std::printf("offers: his answers\n");
    {
        ss::State st = career(3, "haas_26", 84);
        const int a = with_offer(st, s, "williams_26"), b = put_offer(st, "haas_26", "equal", true), c = put_offer(st, "renault_26");
        check(!ss::answer_offer(st, s, 999, OfferAct::accept), "an offer that isn't there: no");
        check(ss::answer_offer(st, s, a, OfferAct::accept) && find(st, a)->state == "accepted", "he accepts one");
        check(find(st, b)->state == "declined" && find(st, c)->state == "declined", "the others close, his own team's included");
        check(st.me.promises.size() == 1 && st.me.promises[0].kind == "deal" && st.me.promises[0].team == "williams_26", "his word is written down");
        check(st.player_deal() && st.player_deal()->team == "williams_26", "and the plan has him there");
        check(told(st, "Any Team Transfers"), "told that the game may not list the team");
        check(!ss::answer_offer(st, s, c, OfferAct::accept) && !ss::answer_offer(st, s, a, OfferAct::decline), "what is closed stays closed");
    }
    {
        ss::State st = career(3, "haas_26", 84);
        ss::Settings any = s;
        any.any_team = true;
        const int a = with_offer(st, any, "williams_26");
        ss::answer_offer(st, any, a, OfferAct::accept);
        check(!told(st, "Any Team Transfers"), "with Any Team Transfers on there is nothing to warn of");
    }
    {
        ss::State st = career(4, "haas_26", 84);
        const int a = with_offer(st, s, "williams_26");
        const auto before = ss::player_suitors(st, s);
        race_to(st, s, 14);
        check(find(st, a)->state == "open" && find(st, a)->warned, "three visits to answer, with the last one told");
        race_to(st, s, 15);
        check(find(st, a)->state == "expired", "and then it is gone");
        ss::State fresh = st;
        fresh.me.offers.clear();
        auto of = [&](const ss::State &x) {
            for (const ss::Suitor &y : ss::player_suitors(x, s))
                if (y.team == "williams_26")
                    return y.interest;
            return -1;
        };
        check(of(st) < of(fresh) || of(fresh) <= 2, "their interest cools");
    }
    {
        int yes[2] = {}, no[2] = {}, out[2] = {}, n[2] = {}, wrong = 0, soon = 0, empty_word = 0;
        for (int hot = 0; hot < 2; ++hot)
            for (uint64_t seed = 1; seed <= 80; ++seed) {
                ss::State st = career(seed, "haas_26", 84);
                const bool role = seed % 2;
                const int id = with_offer(st, s, "williams_26", "second");
                // how much they want him: the two drivers there now, far below or far above
                for (const std::string &who : st.team("williams_26")->seats)
                    st.driver(who)->game_overall = hot ? 66.0f : 82.0f;
                if (!ss::answer_offer(st, s, id, role ? OfferAct::ask_role : OfferAct::ask_goal))
                    continue;
                soon += find(st, id)->state != "asked" || ss::answer_offer(st, s, id, OfferAct::ask_goal);
                ss::complete_round(st, s, 13, 24);
                const ss::Offer &o = *find(st, id);
                ++n[hot];
                const bool better = role ? o.role == "equal" : o.goal > 8;
                yes[hot] += o.state == "open" && better;
                no[hot] += o.state == "open" && !better;
                out[hot] += o.state == "withdrawn";
                wrong += o.state == "asked" || (o.state == "withdrawn" && better) || ss::can_answer(st, s, id, OfferAct::ask_goal);
            }
        std::printf("  (asked for more: a team mildly keen %d yes, %d no, %d gone of %d; a very keen one %d, %d, %d of %d)\n", yes[0], no[0], out[0], n[0],
                    yes[1], no[1], out[1], n[1]);
        check(wrong == 0 && soon == 0, "one improvement an offer, answered after the next race");
        check(yes[1] * n[0] > yes[0] * n[1] && out[1] * n[0] < out[0] * n[1], "the keener they are, the more they give");
        check(yes[0] > 0 && no[0] > 0 && out[0] > 0 && no[1] > 0, "and every answer happens");
        for (uint64_t seed = 1; seed <= 20; ++seed) { // a better driver stays there: number one would be an empty word
            ss::State st = career(seed, "haas_26", 80);
            const int id = with_offer(st, s, "williams_26");
            ss::Driver *stays = st.driver(st.team("williams_26")->seats[0]);
            stays->contract = st.year + 2;
            stays->wants_out = stays->retiring = false;
            stays->game_overall = 95;
            ss::answer_offer(st, s, id, OfferAct::ask_role);
            ss::complete_round(st, s, 13, 24);
            empty_word += find(st, id)->role == "first";
        }
        check(empty_word == 0, "nobody promises him the first place with a better driver staying");
    }
    std::printf("offers: his team hears of it\n");
    {
        ss::State st = career(5, "haas_26", 84);
        const int a = with_offer(st, s, "williams_26");
        ss::trust(st, 10, "test", "");
        check(ss::answer_offer(st, s, a, OfferAct::use) && own_offer(st) && own_offer(st)->state == "open", "a team that trusts him makes its offer");
        const ss::Offer was = *own_offer(st);
        check(!ss::answer_offer(st, s, a, OfferAct::use), "once an offer");
        const int c = put_offer(st, "renault_26");
        check(ss::answer_offer(st, s, c, OfferAct::use) && (own_offer(st)->role != was.role || own_offer(st)->goal > was.goal), "with one on the table, a better one");
        check(theirs(st) == 2 && std::count_if(st.me.offers.begin(), st.me.offers.end(), [](const ss::Offer &o) { return o.own; }) == 1, "and it is still one");
    }
    {
        ss::State st = career(5, "haas_26", 84);
        const int a = with_offer(st, s, "williams_26");
        ss::trust(st, -20, "test", "");
        const float was = st.me.boss.trust;
        check(ss::answer_offer(st, s, a, OfferAct::use) && !own_offer(st) && st.me.boss.trust < was && st.me.boss.log.back().why == "used_offer",
              "one that doesn't is annoyed");
        ss::Settings no_boss = s;
        no_boss.boss = false;
        ss::State other = career(5, "haas_26", 84);
        const int b = with_offer(other, no_boss, "williams_26");
        other.team_comfort = -1;
        check(ss::answer_offer(other, no_boss, b, OfferAct::use) && !own_offer(other) && other.me.boss.team.empty(), "with the boss off, only the story");
    }
}

void renewals()
{
    const ss::Settings s;
    std::printf("offers: his own team\n");
    int n = 0, came = 0, early = 0, cold = 0, quiet = 0, twice = 0;
    for (uint64_t seed = 1; seed <= 20; ++seed) {
        for (int low = 0; low < 2; ++low) {
            ss::State st = career(seed, kTeams[seed % 4], 80);
            for (int r = 1; r <= 23; ++r) {
                ss::trust(st, 0, "test", ""); // this boss is his
                st.me.boss.trust = low ? 30.0f : 50.0f;
                ss::complete_round(st, s, r, 24);
                if (const ss::Offer *o = own_offer(st); o && o->state == "open" && o->made == r)
                    early += r < 9 || r > 14;
            }
            int no_deal = 0;
            for (const ss::NewsItem &x : st.news)
                no_deal += x.title_en.rfind("NO NEW DEAL FROM", 0) == 0 || x.title_en.find("KEEP QUIET ABOUT YOUR FUTURE") != std::string::npos ||
                           x.title_en.find("WON'T RENEW YOU") != std::string::npos;
            const ss::Offer *o = own_offer(st);
            if (low) {
                cold += o && o->state != "withdrawn";
                quiet += no_deal != 1;
            } else {
                ++n;
                came += o && o->state != "withdrawn";
                twice += no_deal;
            }
        }
    }
    check(came == n && early == 0, "with their trust at 40 or more the renewal comes between 35% and 60%");
    check(cold == 0 && quiet == 0 && twice == 0, "below it, it doesn't, and that is told once");
}

// the whole table of the new season, and the cars after it
void endings()
{
    std::printf("offers: the new season\n");
    enum { agreed, stayed, stayed_signed, stayed_unlisted, third, third_unlisted, unread, follows };
    static const char *const name[] = {"at the team he agreed with", "still at his old team", "signed again with his old team, every team offered",
                                       "signed again, the team that waited maybe not on the list", "at a third team",
                                       "at a third team, the one that waited maybe not on the list",
                                       "a visit that couldn't read the grid", "a career that follows the real driver"};
    for (int how = agreed; how <= follows; ++how) {
        int n = 0, grudges = 0, stories = 0, open = 0, early = 0;
        Turn all;
        for (uint64_t seed = 1; seed <= 36; ++seed) {
            ss::Settings s;
            s.protect_teammate = seed % 4 == 0;
            s.any_team = how == stayed_signed || how == third;
            const std::string old = seed % 2 ? "haas_26" : "gm_cadillac_26", deal = seed % 3 ? "williams_26" : "mclaren_26";
            ss::State st = career(seed, old, seed % 5 ? 85.0f : 0.0f);
            const int id = with_offer(st, s, deal, seed % 2 ? "first" : "equal");
            if (!ss::answer_offer(st, s, id, OfferAct::accept))
                continue; // both seats went in the meantime: no deal there
            ++n;
            race_to(st, s, 20);
            if (how == stayed_signed || how == stayed_unlisted) {
                st.me.signed_team = old;
                st.me.signed_year = st.year;
                st.me.signed_round = st.round;
                ss::player_signed(st, old);
            }
            race_to(st, s, 24);
            const int since = st.next_news_id;
            s.follows_real = how == follows;
            s.grid_known = how != unread;
            const std::string now = how == agreed ? deal : how == third || how == third_unlisted || how == follows ? "renault_26" : old;
            const Turn t = turn(st, s, now, seed / 5 % 2);
            all.twice += t.twice, all.holes += t.holes, all.writes += t.writes, all.lost += t.lost;
            auto what = [&] {
                int k = 0;
                for (const ss::NewsItem &x : st.news)
                    k += x.id >= since && x.kind == "player" && x.body_en.find(st.team(deal)->name) != std::string::npos && x.title_en.rfind("YOU ARE A", 0) != 0 &&
                         x.title_en.rfind("YOUR NEW TEAM", 0) != 0;
                return k;
            };
            if (how == unread) {
                early += what() + static_cast<int>(st.me.grudges.size());
                s.grid_known = true; // the next visit reads it: he is at the team that waited
                ss::State back;
                ss::from_json(back, json::parse(ss::dump_save(ss::to_json(st)), nullptr));
                st = back;
                game_puts_him(st, deal, 0);
                ss::judge_deal(st, s);
                ss::judge_deal(st, s); // once
            }
            grudges += st.me.grudges.count(deal) && st.me.grudges[deal] == st.year + 2;
            stories += what();
            for (const ss::Promise &p : st.me.promises)
                open += p.kind == "deal" && p.state == "open";
        }
        std::printf("  %s: %d careers, %d grudges, %d stories; two cars %d, empty %d, his seat written %d\n", name[how], n, grudges, stories, all.twice,
                    all.holes, all.writes);
        check(n > 18 && all.twice + all.holes + all.writes + all.lost == 0, "one car each, none empty, his never written");
        check(open == 0 && early == 0, "the deal is judged, once, and never blind");
        check(grudges == (how == third || how == stayed_signed ? n : 0), "a grudge of three seasons only when it is his doing");
        check(stories == (how == follows ? 0 : n), "and it is told");
    }
}

// what they asked of him when he said yes: judged at the end of that season, once
void first_year()
{
    std::printf("offers: what they expect of him\n");
    struct End { int stories = 0, change = 0, goal = 0; std::string why; };
    // rank: where he ends the season in the standings (0: he never races); late: the grid is read a visit later
    auto end = [](int goal, int rank, bool own, bool boss, bool late, bool leaves) {
        ss::Settings s;
        s.boss = boss;
        ss::State st = career(3, "haas_26", 85.0f);
        const std::string deal = own ? "haas_26" : "williams_26";
        st.me.contract_read = -1;
        race_to(st, s, 12);
        const int id = put_offer(st, deal, "equal", own, goal);
        check(ss::answer_offer(st, s, id, OfferAct::accept), "he says yes");
        race_to(st, s, 24);
        s.grid_known = !late;
        turn(st, s, deal);
        if (late) { // the career saved in between
            ss::State back;
            ss::from_json(back, json::parse(ss::dump_save(ss::to_json(st)), nullptr));
            st = back;
            s.grid_known = true;
            ss::judge_deal(st, s);
        }
        race_to(st, s, 23);
        if (leaves)
            game_puts_him(st, "renault_26", 0);
        std::vector<ss::Driver *> all;
        for (auto &[name, d] : st.drivers)
            if (name != st.player)
                all.push_back(&d);
        for (size_t i = 0; i < all.size(); ++i)
            all[i]->points = static_cast<int>(i) + 1 < rank ? 2000 : 0;
        ss::Driver &me = *st.driver(st.player);
        me.points = 1000;
        if (rank == 0)
            std::fill(me.race_pos.begin(), me.race_pos.end(), 0);
        const int since = st.next_news_id;
        if (rank == 0)
            st.incoming[24] = {{all[0]->id, 1}};
        race_to(st, s, 24);
        End e;
        for (const ss::NewsItem &n : st.news)
            e.stories += n.id >= since && n.topic == "boss_first_year";
        for (size_t i = 0; i < st.me.boss.log.size(); ++i)
            if (const ss::TrustChange &c = st.me.boss.log[i]; c.year == st.year && c.why.rfind("asked_", 0) == 0) {
                e.change += c.change;
                e.why = c.why;
            }
        ss::start_new_season(st, s, nullptr);
        for (int r = 1; r <= 24; ++r)
            ss::complete_round(st, s, r, 24);
        for (const ss::NewsItem &n : st.news)
            e.goal += n.year == st.year && n.topic == "boss_first_year";
        return e;
    };
    const End met = end(8, 5, false, true, false, false), missed = end(8, 15, false, true, false, false), close = end(8, 9, false, true, false, false);
    check(met.stories == 1 && met.why == "asked_met" && met.change > 0, "he gives them what they expected: told once, and trusted more");
    check(missed.stories == 1 && missed.why == "asked_missed" && missed.change < 0, "far from it: told once, and trusted less");
    check(close.stories == 1 && close.change == 0, "a place or two short costs him nothing");
    check(met.goal + missed.goal + close.goal == 0, "only that season, not the ones after");
    const End late = end(8, 5, false, true, true, false), own = end(8, 5, true, true, false, false);
    check(late.stories == 1 && late.change > 0, "also when the game's grid was read a visit later");
    check(own.stories == 1 && own.change > 0, "his own team's new deal too");
    check(end(8, 5, false, false, false, false).stories == 1, "told without the boss as well");
    check(end(0, 5, false, true, false, false).stories == 0, "nothing expected, nothing judged");
    check(end(8, 5, false, true, false, true).stories == 0, "nor at another team");
    check(end(8, 0, false, true, false, false).stories == 0, "nor when he didn't race");
}

// what the last review found (25 Dec)
void reviewed()
{
    std::printf("offers: several rounds in one visit, a contract broken after a yes, and where he turns up\n");
    const ss::Settings s;
    int came = 0, dead = 0, two = 0, renewals = 0, none = 0;
    for (uint64_t seed = 1; seed <= 40; ++seed) {
        ss::State st = career(seed, kTeams[seed % 4], 84.0f);
        race_to(st, s, 8);
        const int since = st.next_news_id;
        ss::complete_round(st, s, 17, 24);
        std::map<std::string, int> told;
        for (const ss::NewsItem &n : st.news)
            if (n.id >= since && n.topic.rfind("offer", 0) == 0)
                ++told[n.to + n.topic];
        for (const ss::Offer &o : st.me.offers) {
            ++came;
            dead += !(o.state == "open" && o.until >= st.round);
            two += told[o.team + "offer_expired"] + told[o.team + "offer_last"];
            renewals += o.own && o.state == "open";
        }
        ss::complete_round(st, s, 18, 24);
        none += told_topic(st, "no_renewal") && own_offer(st) && own_offer(st)->state != "withdrawn";
    }
    std::printf("  (nine rounds at once, 40 careers: %d offers, %d of them over already, %d renewals)\n", came, dead, renewals);
    check(came > 20 && dead == 0 && two == 0, "several rounds at once: what he finds on the table he can still answer");
    check(renewals > 20 && none == 0, "his own team's new deal comes late, but it comes");
    { // one on the table before those rounds
        ss::State st = career(2, "haas_26", 84.0f);
        const int id = with_offer(st, s, "williams_26");
        ss::complete_round(st, s, 18, 24);
        check(find(st, id)->state == "open" && find(st, id)->until >= 18 && !told_topic(st, "offer_expired"), "one he had already waits for him too");
    }
    int others = 0, kept_own = 0, promised = 0;
    for (uint64_t seed = 1; seed <= 30; ++seed) { // he renews, then breaks it
        ss::State st = career(seed, kTeams[seed % 4], 85.0f);
        st.me.contract_read = -1;
        race_to(st, s, 9);
        ss::answer_offer(st, s, put_offer(st, st.player_team, "equal", true), OfferAct::accept);
        st.me.contract_read = st.season_index;
        st.me.contract_broken = true;
        race_to(st, s, 23);
        others += theirs(st);
        kept_own += own_offer(st)->state != "closed";
        promised += std::any_of(st.me.promises.begin(), st.me.promises.end(), [](const ss::Promise &p) { return p.kind == "deal" && p.state == "open"; });
    }
    check(others >= 20 && kept_own == 0 && promised == 0, "a renewal he breaks afterwards is gone, and the others call: " + std::to_string(others));
    { // his arrival, once: at a third team as the season turns, and at the agreed one before it ends
        ss::State st = career(4, "haas_26", 85.0f);
        ss::answer_offer(st, s, with_offer(st, s, "williams_26"), OfferAct::accept);
        race_to(st, s, 24);
        int since = st.next_news_id;
        turn(st, s, "renault_26");
        check(told(st, st.team("renault_26")->name, since) && !told(st, "YOUR NEW TEAM", since) && !told(st, "YOU JOIN", since) && !told(st, "YOU ARE A", since),
              "at a third team: only the story of the deal");
        st = career(4, "haas_26", 85.0f);
        ss::answer_offer(st, s, with_offer(st, s, "williams_26"), OfferAct::accept);
        race_to(st, s, 14);
        since = st.next_news_id;
        game_puts_him(st, "williams_26", 0);
        const int arrived = st.next_news_id - since;
        race_to(st, s, 24);
        since = st.next_news_id;
        turn(st, s, "williams_26");
        check(arrived == 1 && !told_topic(st, "deal_kept", since), "in their car before the season ends: told that day, and not in winter");
    }
    { // the seat of the one who leaves, though his contract runs on
        ss::State st = career(6, "haas_26", 85.0f);
        const int id = with_offer(st, s, "williams_26");
        ss::Team &w = *st.team("williams_26");
        ss::Driver &a = *st.driver(w.seats[0]), &b = *st.driver(w.seats[1]);
        a.contract = b.contract = st.year + 2;
        ss::Driver &leaver = ss::driver_value(a) > ss::driver_value(b) ? a : b, &stays = &leaver == &a ? b : a;
        ss::Deal d;
        d.id = 9001, d.driver = leaver.id, d.team = "renault_26", d.kind = "transfer", d.year = st.year, d.until = st.year + 2, d.stage = ss::Stage::official;
        st.deals.push_back(d);
        check(ss::answer_offer(st, s, id, OfferAct::accept), "one seat is left there");
        const auto grid = ss::projected_grid(st, s);
        const auto it = grid.find("williams_26");
        check(it != grid.end() && std::find(it->second.begin(), it->second.end(), stays.id) != it->second.end() &&
                  std::find(it->second.begin(), it->second.end(), st.player) != it->second.end(),
              "he takes the leaver's seat, and the one under contract stays");
    }
    { // words that have to be true
        ss::State st = career(7, "haas_26", 85.0f);
        st.me.contract_read = -1;
        race_to(st, s, 12);
        put_offer(st, "haas_26", "first", true, 18);
        const int other = put_offer(st, "williams_26");
        st.me.boss.trust = 70;
        const int since = st.next_news_id;
        check(ss::answer_offer(st, s, other, OfferAct::use) && !told(st, "improved", since) && !told(st, "more.", since) && !told(st, "better now", since),
              "his team had nothing better to offer, and doesn't say it is better");
        st.me.offers.erase(std::remove_if(st.me.offers.begin(), st.me.offers.end(), [&](const ss::Offer &o) { return !o.own; }), st.me.offers.end());
        race_to(st, s, 18);
        check(told_topic(st, "offer_expired") && !told(st, "less keen") && !told(st, "best mood"), "his own team's offer runs out without a grudge it doesn't hold");
    }
}

// the game's own secret meetings: that team wants him more until the season ends
void meetings()
{
    std::printf("offers: the game's secret meetings\n");
    ss::Settings s;
    ss::State st = career(5, "haas_26", 80.0f);
    auto interest = [&](const std::string &team, const ss::Settings &with) {
        for (const ss::Suitor &x : ss::player_suitors(st, with))
            if (x.team == team)
                return x.interest;
        return -1;
    };
    race_to(st, s, 5);
    std::string team; // one with room to grow
    for (const ss::Suitor &x : ss::player_suitors(st, s))
        if (x.status != "own" && x.interest >= 20 && x.interest <= 80)
            team = x.team;
    check(!team.empty(), "a team half interested");
    const int was = interest(team, s);
    ss::report_meeting(st, team);
    check(interest(team, s) == was + 10, "a secret meeting is worth ten points of interest");
    ss::report_meeting(st, team);
    check(interest(team, s) == was + 10, "a second one adds nothing");
    ss::Settings off = s;
    off.offers = false;
    check(interest(team, off) == was, "without the offers the interest is what it was");
    ss::State back;
    ss::from_json(back, json::parse(ss::dump_save(ss::to_json(st)), nullptr));
    check(back.me == st.me, "the save keeps it");
    race_to(st, s, 24);
    ss::start_new_season(st, s, nullptr);
    check(st.me.met.empty(), "and it goes with the season");
}

void risks()
{
    std::printf("offers: what can go wrong\n");
    const ss::Settings s;
    { // he signs in the game before any offer, or for a team that made none
        int offers = 0, there = 0, n = 0;
        Turn all;
        for (uint64_t seed = 1; seed <= 24; ++seed) {
            ss::State st = career(seed, "haas_26", 84);
            const std::string to = seed % 2 ? "haas_26" : "renault_26";
            race_to(st, s, 6);
            st.me.signed_team = to;
            st.me.signed_year = st.year;
            st.me.signed_round = 6;
            ss::player_signed(st, to);
            ss::player_signed(st, to); // the game can say it twice
            race_to(st, s, 24);
            ++n;
            offers += static_cast<int>(st.me.offers.size()) - 1;
            const auto g = st.next_grid.at(to);
            there += g[0] == st.player || g[1] == st.player;
            const Turn t = turn(st, s, to);
            all.twice += t.twice, all.holes += t.holes, all.writes += t.writes, all.lost += t.lost;
        }
        check(offers == 0, "signed before any offer came: none comes");
        check(there == n && all.twice + all.holes + all.writes + all.lost == 0, "and next season's grid has him where he signed");
    }
    { // an offer of theirs he never answered here, signed in the game; and one of another team while he had a deal
        ss::State st = career(6, "haas_26", 84);
        const int a = with_offer(st, s, "williams_26"), b = put_offer(st, "renault_26");
        ss::player_signed(st, "williams_26");
        check(find(st, a)->state == "signed" && find(st, b)->state == "declined" && st.player_deal() && st.player_deal()->team == "williams_26",
              "the offer he signed is signed, the others close, and the plan keeps him there");
        ss::State two = career(6, "haas_26", 84);
        const int c = with_offer(two, s, "williams_26"), d = put_offer(two, "renault_26");
        ss::answer_offer(two, s, c, OfferAct::accept);
        ss::player_signed(two, "renault_26");
        check(find(two, d)->state == "signed" && find(two, c)->state != "accepted" && two.player_deal() && two.player_deal()->team == "renault_26" && two.me.grudges.empty() &&
                  two.me.promises[0].state == "open",
              "signing for another team than the one agreed is told, and judged only at the new season");
    }
    { // the contract he starts the season with, signed before its first race: this season's, not the next one's
        ss::State st = career(9, "haas_26", 84);
        st.me.signed_team = "haas_26";
        st.me.signed_year = st.year;
        st.me.signed_round = 0;
        ss::player_signed(st, "haas_26");
        race_to(st, s, 23);
        check(own_offer(st) && own_offer(st)->state != "signed", "a contract signed before the first race doesn't close the season's offers");
    }
    { // switched off with a deal agreed: the plan stands, nobody judges it
        ss::State st = career(3, "haas_26", 84);
        const int a = with_offer(st, s, "williams_26");
        ss::answer_offer(st, s, a, OfferAct::accept);
        ss::Settings off = s;
        off.offers = false;
        off.any_team = true;
        race_to(st, off, 24);
        const int since = st.next_news_id;
        turn(st, off, "renault_26");
        check(st.me.grudges.empty() && st.me.promises.empty() && !told(st, "Williams won't", since), "switched off with a deal agreed: no judgement");
    }
    { // a team with his answer pending doesn't sign its last seat away
        int n = 0, gone = 0, signed_free = 0;
        for (uint64_t seed = 1; seed <= 40; ++seed) {
            ss::State st = career(seed, "haas_26", 84);
            const int a = with_offer(st, s, "williams_26");
            // one of its drivers stays, and it has agreed the other seat with somebody
            ss::Team &t = *st.team("williams_26");
            ss::Driver &stays = *st.driver(t.seats[0]), &goes = *st.driver(t.seats[1]);
            stays.contract = st.year + 2;
            stays.wants_out = stays.retiring = goes.wants_out = goes.retiring = false;
            goes.contract = st.year;
            std::erase_if(st.deals, [&](const ss::Deal &d) { return d.team == t.id || d.driver == stays.id || d.driver == goes.id || d.driver == "lance_stroll"; });
            ss::Deal d{"lance_stroll", t.id, "transfer", st.year + 1, st.year + 2, ss::Stage::agreed, false, 11};
            d.id = st.next_deal_id++;
            st.deals.push_back(d);
            auto official = [&](const ss::State &x) {
                return std::any_of(x.deals.begin(), x.deals.end(), [](const ss::Deal &y) { return y.driver == "lance_stroll" && y.team == "williams_26" && y.stage == ss::Stage::official; });
            };
            ss::State other = st; // the same without his offer
            other.me.offers.clear();
            race_to(st, s, 14);
            race_to(other, s, 14);
            ++n;
            const ss::Driver &him = *st.driver(st.team("williams_26")->seats[0]);
            const bool one_left = him.contract > st.year && !him.wants_out && !him.retiring && !him.released && // the other seat is still taken
                                  std::none_of(st.deals.begin(), st.deals.end(), [&](const ss::Deal &y) {
                                      return y.driver == him.id && y.team != "williams_26" && !y.fake && y.stage == ss::Stage::official;
                                  });
            gone += find(st, a)->state != "open" || (one_left && official(st));
            signed_free += official(other);
        }
        std::printf("  (%d offers waiting: %d lost; without the offer the seat went %d times)\n", n, gone, signed_free);
        check(gone == 0 && signed_free > 10, "an offer waiting for his answer keeps the seat");
    }
    { // the game never said he signed, but his contract runs on now
        ss::State st = career(7, "haas_26", 84);
        const int a = with_offer(st, s, "williams_26");
        ss::answer_offer(st, s, a, OfferAct::accept);
        st.me.contract_read = 0;
        st.driver(st.player)->contract = st.year + 2;
        race_to(st, s, 13);
        check(st.me.signed_team == "haas_26" && !st.player_deal(), "a contract that runs on now is a renewal he signed");
    }
    { // the seat stops being free
        ss::State st = career(8, "haas_26", 84);
        const int a = with_offer(st, s, "williams_26");
        ss::answer_offer(st, s, a, OfferAct::accept);
        for (ss::Deal &d : st.deals)
            if (d.team == "williams_26")
                d.stage = ss::Stage::collapsed;
        int k = 0;
        for (const char *who : {"lando_norris", "oscar_piastri"}) {
            ss::Deal d{who, "williams_26", "transfer", st.year + 1, st.year + 2, ss::Stage::official, false, 12};
            d.id = st.next_deal_id++;
            st.deals.push_back(d);
            ++k;
        }
        race_to(st, s, 13);
        check(find(st, a)->state == "withdrawn" && !st.player_deal() && st.me.promises.empty() && st.me.grudges.empty(), "both seats signed away: they break it, and nobody owes anything");
        ss::State gone = career(8, "haas_26", 84);
        const int b = with_offer(gone, s, "williams_26");
        ss::answer_offer(gone, s, b, OfferAct::accept);
        gone.team("williams_26")->active = false;
        race_to(gone, s, 13);
        check(find(gone, b)->state == "withdrawn", "so does a team that isn't there any more");
    }
    { // two drivers agreed there when he says yes
        int n = 0, over = 0, out = 0, there = 0;
        for (uint64_t seed = 1; seed <= 24; ++seed) {
            ss::State st = career(seed, "haas_26", 84);
            const int a = with_offer(st, s, "williams_26", seed % 2 ? "first" : "equal");
            for (const std::string &who : st.team("williams_26")->seats)
                st.driver(who)->contract = st.year;
            std::erase_if(st.deals, [](const ss::Deal &d) { return d.team == "williams_26" || d.driver == "lance_stroll" || d.driver == "pierre_gasly"; });
            for (const char *who : {"lance_stroll", "pierre_gasly"}) {
                ss::Deal d{who, "williams_26", "transfer", st.year + 1, st.year + 2, ss::Stage::agreed, false, 11};
                d.id = st.next_deal_id++;
                st.deals.push_back(d);
            }
            if (!ss::answer_offer(st, s, a, OfferAct::accept))
                continue;
            ++n;
            for (int r = 13; r <= 24; ++r) {
                ss::complete_round(st, s, r, 24);
                std::set<std::string> in;
                for (const ss::Deal &d : st.deals)
                    if (d.team == "williams_26" && !d.fake && d.stage == ss::Stage::official)
                        in.insert(d.driver);
                over += in.size() > 1;
                out += find(st, a)->state != "accepted";
            }
            const auto g = st.next_grid.at("williams_26");
            there += g[0] == st.player || g[1] == st.player;
        }
        check(n == 24 && over == 0 && out == 0 && there == n, "with him there, only one of them can still be signed");
    }
    { // his number one's place: nobody better is signed beside him
        int n = 0, better = 0, better_equal = 0;
        for (uint64_t seed = 1; seed <= 60; ++seed)
            for (int first = 0; first < 2; ++first) {
                ss::State st = career(seed, seed % 2 ? "haas_26" : "williams_26", 82);
                const bool own = seed % 3 == 0;
                const std::string to = own ? st.player_team : "forceindia_26";
                st.me.contract_read = -1;
                race_to(st, s, 10);
                for (const std::string &who : st.team(to)->seats)
                    if (who != st.player)
                        st.driver(who)->contract = st.year;
                std::erase_if(st.deals, [&](const ss::Deal &d) { return d.team == to; });
                const int id = put_offer(st, to, first ? "first" : "equal", own);
                if (!ss::answer_offer(st, s, id, OfferAct::accept))
                    continue;
                // at the moment each one is signed, not weeks later, when his form has moved
                std::set<std::string> seen;
                for (int r = 11; r <= 24; ++r) {
                    ss::complete_round(st, s, r, 24);
                    for (const ss::Deal &d : st.deals)
                        if (d.team == to && !d.fake && d.stage == ss::Stage::official && seen.insert(d.driver).second) {
                            n += first;
                            (first ? better : better_equal) += st.driver(d.driver)->overall() > st.driver(st.player)->overall() + 4.0f;
                        }
                }
            }
        std::printf("  (%d signed beside a number one: %d clearly better than him; beside an equal: %d)\n", n, better, better_equal);
        check(n > 35 && better == 0 && better_equal > 2, "the team keeps its word to its number one");
    }
    { // saved and loaded in the middle of everything
        int same = 0, n = 0;
        for (uint64_t seed = 1; seed <= 12; ++seed) {
            ss::State a = career(seed, kTeams[seed % 4], 85);
            race_to(a, s, 11);
            auto play = [&](ss::State &st) {
                for (int r = st.round + 1; r <= 24; ++r) {
                    ss::complete_round(st, s, r, 24);
                    if (const ss::Offer *o = open_offer(st, false)) {
                        const int id = o->id;
                        if (o->ask.empty())
                            ss::answer_offer(st, s, id, r % 2 ? OfferAct::ask_role : OfferAct::ask_goal);
                        else
                            ss::answer_offer(st, s, id, OfferAct::accept);
                    }
                }
                turn(st, s, st.player_team);
            };
            ss::State b, c;
            ss::from_json(b, json::parse(ss::dump_save(ss::to_json(a)), nullptr));
            c = b;
            // one goes on, the other is saved and loaded after every race
            play(b);
            for (int r = c.round + 1; r <= 24; ++r) {
                ss::complete_round(c, s, r, 24);
                if (const ss::Offer *o = open_offer(c, false)) {
                    const int id = o->id;
                    ss::answer_offer(c, s, id, !o->ask.empty() ? OfferAct::accept : r % 2 ? OfferAct::ask_role : OfferAct::ask_goal);
                }
                ss::State d;
                ss::from_json(d, json::parse(ss::dump_save(ss::to_json(c)), nullptr));
                c = d;
            }
            turn(c, s, c.player_team);
            ++n;
            same += b.me == c.me && b.news.size() == c.news.size() && b.news.back().body_en == c.news.back().body_en;
        }
        check(same == n, "a career saved and loaded in the middle goes on the same way");
    }
}

// several seasons in a row, answering anything, signing anywhere, saved and loaded, options switched on and off
void many_seasons()
{
    std::printf("offers: careers of five seasons, played at random\n");
    Turn all;
    int seasons = 0, changes = 0, accepted = 0, left_open = 0, twice_there = 0, over = 0, called_angry = 0, lost_deal = 0;
    std::map<std::string, int> ends;
    for (uint64_t seed = 1; seed <= 16; ++seed) {
        uint64_t x = seed * 7919;
        auto dice = [&](int n) { return static_cast<int>((x = x * 6364136223846793005ull + 1442695040888963407ull) >> 33) % n; };
        ss::State st = career(seed, kTeams[seed % 4], seed % 4 ? 74.0f + static_cast<float>(seed) : 0.0f);
        ss::Settings s;
        s.protect_teammate = seed % 3 == 0;
        for (int year = 0; year < 5; ++year) {
            s.any_team = dice(2);
            st.me.contract_read = st.season_index;
            st.me.contract_broken = false;
            st.driver(st.player)->contract = st.year + (dice(4) == 0);
            for (int r = 1; r <= 24; ++r) {
                s.offers = dice(12) != 0;
                ss::complete_round(st, s, r, 24);
                s.offers = true;
                for (int k = 0; k < 2 && !st.me.offers.empty(); ++k) {
                    const int id = st.me.offers[static_cast<size_t>(dice(static_cast<int>(st.me.offers.size())))].id;
                    const auto act = static_cast<OfferAct>(dice(5));
                    if (dice(3) == 0 && ss::answer_offer(st, s, id, act))
                        accepted += act == OfferAct::accept;
                }
                if (r > 5 && dice(60) == 0) {
                    st.me.signed_team = st.teams[static_cast<size_t>(dice(static_cast<int>(st.teams.size())))].id;
                    if (st.team(st.me.signed_team)->active) {
                        st.me.signed_year = st.year;
                        st.me.signed_round = r;
                        ss::player_signed(st, st.me.signed_team);
                    }
                }
                int live = 0;
                for (const ss::Offer &o : st.me.offers) {
                    live += o.state == "accepted" || o.state == "signed";
                    called_angry += !o.own && o.state == "open" && st.me.grudges.count(o.team) && st.me.grudges[o.team] >= st.year;
                }
                over += live > 1;
                if (const ss::Offer *deal = st.player_deal()) {
                    const auto g = ss::projected_grid(st, s);
                    lost_deal += g.at(deal->team)[0] != st.player && g.at(deal->team)[1] != st.player;
                    twice_there += g.at(st.player_team)[0] == st.player || g.at(st.player_team)[1] == st.player;
                }
                if (dice(10) == 0) {
                    ss::State back;
                    ss::from_json(back, json::parse(ss::dump_save(ss::to_json(st)), nullptr));
                    st = back;
                }
            }
            for (const ss::Offer &o : st.me.offers)
                left_open += o.state == "open" || o.state == "asked", ++ends[o.state];
            std::string now = st.player_team;
            if (st.player_deal() && dice(4))
                now = st.player_deal()->team;
            else if (dice(4) == 0)
                now = st.teams[static_cast<size_t>(dice(11))].id;
            if (!st.team(now)->active)
                now = st.player_team;
            changes += now != st.player_team;
            s.grid_known = dice(6) != 0;
            const Turn t = turn(st, s, now, static_cast<size_t>(dice(2)));
            s.grid_known = true;
            all.twice += t.twice, all.holes += t.holes, all.writes += t.writes, all.lost += t.lost;
            ++seasons;
        }
    }
    std::printf("  (%d seasons, %d times he said yes, %d changes of team;", seasons, accepted, changes);
    for (const auto &[state, n] : ends)
        std::printf(" %s %d", state.c_str(), n);
    std::printf(")\n");
    check(accepted > 10 && changes > 15, "he moves about");
    check(all.twice + all.holes + all.writes + all.lost == 0, "every season starts with one driver a car, and his never written");
    check(over == 0 && left_open == 0 && called_angry == 0, "one deal at most, none open after the season, none from a team with a grudge");
    check(lost_deal == 0 && twice_there == 0, "and the projection has him in one car, where he agreed");
}

// the numbers the plan asks for
void measure(int careers)
{
    std::printf("offers: how many, by driver and team (%d careers each, his contract ending)\n", careers);
    std::printf("  overall  team              others' offers  max  at least one  renewal  gone\n");
    const ss::Settings s;
    bool fine = true;
    int renewals = 0, all = 0;
    Turn cars;
    for (float overall : {70.0f, 76.0f, 82.0f, 88.0f})
        for (const char *team : {"gm_cadillac_26", "williams_26", "mclaren_26"}) {
            int sum = 0, most = 0, some = 0, own = 0, gone = 0;
            for (int i = 0; i < careers; ++i) {
                ss::State st = career(1000 + static_cast<uint64_t>(i) * 7, team, overall);
                int yes = 0;
                for (int r = 1; r <= 24; ++r) {
                    ss::complete_round(st, s, r, 24);
                    // a third of them say yes to the second they get, a third to the first, a third to nobody
                    if (const ss::Offer *o = open_offer(st, false); o && i % 3 && theirs(st) >= i % 3) {
                        const int id = o->id;
                        yes += ss::answer_offer(st, s, id, OfferAct::accept);
                    }
                }
                const int k = theirs(st);
                sum += k;
                most = std::max(most, k);
                some += k > 0;
                own += own_offer(st) && own_offer(st)->state != "withdrawn";
                for (const ss::Offer &o : st.me.offers)
                    gone += !o.own && o.state == "withdrawn";
                std::string now = st.player_team;
                if (const ss::Offer *deal = st.player_deal(); deal && i % 2)
                    now = deal->team;
                else if (i % 5 == 4)
                    now = "haas_26";
                const Turn t = turn(st, s, now, static_cast<size_t>(i % 2));
                cars.twice += t.twice, cars.holes += t.holes, cars.writes += t.writes, cars.lost += t.lost;
            }
            const double mean = static_cast<double>(sum) / careers;
            std::printf("  %5.0f    %-16s  %8.2f      %3d  %9d%%  %7d%%  %4d\n", overall, team, mean, most, some * 100 / careers, own * 100 / careers, gone);
            fine = fine && mean >= 0.5 && mean <= 2.0 && most <= 2;
            renewals += own;
            all += careers;
        }
    std::printf("  (at the new season: two cars %d, empty cars %d, his seat written %d)\n", cars.twice, cars.holes, cars.writes);
    check(fine, "between 0.5 and 2 offers of other teams in his last year, whoever he is and wherever he drives");
    check(renewals * 10 > all * 7, "his own team wants to renew him in most careers");
    check(cars.twice + cars.holes + cars.writes + cars.lost == 0, "and every car of the new season has its driver");
}

void samples()
{
    const ss::Settings s;
    std::set<std::string> seen;
    for (uint64_t seed = 1; seed <= 6; ++seed) {
        ss::State st = career(seed, kTeams[seed % 4], 85);
        for (int r = 1; r <= 24; ++r) {
            ss::complete_round(st, s, r, 24);
            if (const ss::Offer *o = open_offer(st, false)) {
                const int id = o->id;
                ss::answer_offer(st, s, id, o->ask.empty() ? (seed % 2 ? OfferAct::ask_role : OfferAct::use) : OfferAct::accept);
            }
        }
        const std::string now = st.player_deal() ? st.player_deal()->team : st.player_team;
        turn(st, s, seed % 3 ? now : "haas_26");
        for (const ss::NewsItem &n : st.news)
            if (n.kind == "player" && n.driver == st.player)
                std::printf("  R%d %s | %s\n", n.round, n.title_en.c_str(), n.body_en.c_str());
    }
}

// one story of each kind, as he would read them
void one_of_each()
{
    const ss::Settings s;
    auto show = [](const ss::State &st, int since) {
        for (const ss::NewsItem &n : st.news)
            if (n.id >= since && n.kind == "player" && n.driver == st.player)
                std::printf("  * %s | %s\n", n.title_en.c_str(), n.body_en.c_str());
    };
    for (int how = 0; how < 8; ++how) {
        const uint64_t seed = 21 + static_cast<uint64_t>(how);
        ss::State st = career(seed, "haas_26", 84);
        int since = st.next_news_id;
        if (how == 0) { // no new deal
            for (int r = 1; r <= 17; ++r) {
                ss::trust(st, 0, "test", "");
                st.me.boss.trust = 25;
                ss::complete_round(st, s, r, 24);
            }
        } else {
            const int id = with_offer(st, s, "williams_26", "second");
            since = st.next_news_id;
            if (how == 1) {
                ss::answer_offer(st, s, id, OfferAct::decline);
            } else if (how == 2 || how == 3) {
                ss::answer_offer(st, s, id, how == 2 ? OfferAct::ask_role : OfferAct::ask_goal);
                race_to(st, s, 13);
            } else if (how == 4) {
                ss::trust(st, -20, "test", "");
                ss::answer_offer(st, s, id, OfferAct::use);
            } else {
                ss::answer_offer(st, s, id, OfferAct::accept);
                if (how == 7) {
                    st.me.signed_team = "haas_26", st.me.signed_year = st.year, st.me.signed_round = 20;
                    ss::player_signed(st, "haas_26");
                }
                race_to(st, s, 24);
                ss::Settings any = s;
                any.any_team = how == 7;
                turn(st, any, how == 5 ? "williams_26" : "haas_26");
            }
        }
        show(st, since);
    }
}

} // namespace offers_test

static void offers_tests()
{
    if (std::getenv("SS_SAMPLES")) { // only the stories
        offers_test::samples();
        offers_test::one_of_each();
        return;
    }
    if (const char *careers = std::getenv("SS_CAREERS")) { // only the plan's table, with that many careers each
        offers_test::measure(std::atoi(careers));
        return;
    }
    offers_test::rules();
    offers_test::answers();
    offers_test::renewals();
    offers_test::endings();
    offers_test::first_year();
    offers_test::meetings();
    offers_test::reviewed();
    offers_test::risks();
    offers_test::many_seasons();
    offers_test::measure(12);
    if (std::getenv("SS_WHY"))
        for (float overall : {66.0f, 70.0f, 76.0f, 82.0f, 88.0f}) {
            std::map<std::string, int> from, roles;
            float keen = 0;
            int n = 0, goals = 0, rounds = 0;
            for (uint64_t seed = 1; seed <= 15; ++seed) {
                ss::State st = career(seed, "williams_26", overall);
                const ss::Settings s;
                for (int r = 1; r <= 23; ++r) {
                    ss::complete_round(st, s, r, 24);
                    if (r == 12)
                        for (const ss::Suitor &x : ss::player_suitors(st, s))
                            rounds += x.status == "keen";
                    for (const ss::Offer &o : st.me.offers)
                        if (!o.own && o.made == r && o.state == "open") {
                            ++from[o.team], ++roles[o.role], ++n, goals += o.goal;
                            for (const ss::Suitor &x : ss::player_suitors(st, s))
                                keen += x.team == o.team ? static_cast<float>(x.interest) : 0;
                        }
                }
            }
            std::printf("  %.0f: %d offers, interest %.0f, goal %.1f, keen teams at round 12: %.1f;", overall, n, keen / std::max(1, n), static_cast<float>(goals) / std::max(1, n), rounds / 15.0);
            for (const auto &[a, b] : from)
                std::printf(" %s %d", a.c_str(), b);
            for (const auto &[a, b] : roles)
                std::printf(" %s %d", a.c_str(), b);
            std::printf("\n");
        }
}
