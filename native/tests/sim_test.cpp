// Runs whole careers through the market engine on the host and checks the grid stays valid.
//
//   sim_test.exe <data/baseline.json> [seasons] [intensity] [--quiet]
#include <algorithm>
#include <cmath>
#include <cstdio>
#include <cstdlib>
#include <cstring>
#include <fstream>
#include <functional>
#include <iterator>
#include <set>
#include <sstream>

#include "../src/market.hpp"
#include "../src/text.hpp"

using namespace ss;

static int failures = 0;
// --plain: 1.4.0's three blocks off: the market must then play exactly as 1.3.2's
static bool g_plain = false;
static Settings shipped()
{
    Settings s;
    if (g_plain)
        s.offers = s.boss = s.talent_growth = s.manual = s.agent = s.yearbook = false;
    return s;
}
#define CHECK(cond, ...)                                                                                               \
    do {                                                                                                               \
        if (!(cond)) {                                                                                                 \
            std::printf("FAIL %s:%d: ", __FILE__, __LINE__);                                                           \
            std::printf(__VA_ARGS__);                                                                                  \
            std::printf("\n");                                                                                         \
            ++failures;                                                                                                \
        }                                                                                                              \
    } while (0)

struct Lcg {
    uint64_t s;
    double next()
    {
        s = s * 6364136223846793005ull + 1442695040888963407ull;
        return static_cast<double>(s >> 11) / 9007199254740992.0;
    }
};

static void check_grid(const State &st, const std::string &where)
{
    std::set<std::string> seen;
    for (const Team &t : st.teams)
        for (int k = 0; k < 2; ++k) {
            if (!t.active) {
                CHECK(t.seats[static_cast<size_t>(k)].empty(), "%s: %s isn't in the career but has a driver", where.c_str(), t.id.c_str());
                continue;
            }
            const std::string &who = t.seats[static_cast<size_t>(k)];
            CHECK(!who.empty(), "%s: %s seat %d is empty", where.c_str(), t.id.c_str(), k);
            if (who.empty())
                continue;
            CHECK(seen.insert(who).second, "%s: %s is on two seats", where.c_str(), who.c_str());
            const Driver *d = st.driver(who);
            CHECK(d != nullptr, "%s: unknown driver %s", where.c_str(), who.c_str());
            if (!d)
                continue;
            CHECK(!d->retired, "%s: retired %s races for %s", where.c_str(), who.c_str(), t.id.c_str());
            CHECK(d->team == t.id && d->seat == k, "%s: %s thinks he is at %s/%d, grid says %s/%d", where.c_str(),
                  who.c_str(), d->team.c_str(), d->seat, t.id.c_str(), k);
            CHECK(d->contract >= st.year, "%s: %s races with a contract ending %d in %d", where.c_str(), who.c_str(),
                  d->contract, st.year);
            if (d->contract < st.year && where.find("round") != std::string::npos) {
                static int told = 0; // the first few: what moved him this season
                if (told++ < 2)
                    for (const Move &m : st.history)
                        if (m.year == st.year && m.driver == who)
                            std::printf("      move r%d %s %s -> %s\n", m.round, m.kind.c_str(), m.from.c_str(), m.to.c_str());
            }
        }
    for (const auto &[id, d] : st.drivers)
        if (!d.team.empty())
            CHECK(seen.count(id), "%s: %s says %s but is not on the grid", where.c_str(), id.c_str(), d.team.c_str());
}

// 1.1.0 phase 3, gathered over every run
static int g_loyal_renewed = 0, g_loyal_expiring = 0, g_ambitious_renewed = 0, g_ambitious_expiring = 0;
static double g_title_value = 0, g_young_value = 0;
static int g_title_signings = 0, g_young_signings = 0;
static int g_dominoes = 0, g_deadline_items = 0, g_awards = 0, g_media = 0, g_refusals = 0, g_swoops = 0;
// 1.1.0 phase 5
static int g_letters = 0, g_season_mails = 0;
static int g_swaps = 0, g_sponsors = 0, g_principals = 0, g_farewells = 0, g_undone = 0, g_new_topics = 0, g_duels = 0;
// 1.1.0 phase 6
static int g_academy_news = 0, g_reserve_news = 0, g_rookies_feeder = 0, g_rookies_senior = 0, g_standins_family = 0,
           g_standins_all = 0;

// a deal made official mid-season had a seat to go to: a free one, his own, or one whose driver is leaving
static bool seat_ready(const State &st, const Deal &d)
{
    const Team *t = st.team(d.team);
    if (!t)
        return true;
    for (const std::string &who : t->seats) {
        const Driver *o = st.driver(who);
        if (!o || who == d.driver || o->retiring || o->released || o->contract <= st.year)
            return true;
        for (const Deal &x : st.deals)
            if (x.driver == who && x.stage == Stage::official && !x.fake && x.team != t->id)
                return true;
    }
    return false;
}

// a race: order by car + driver with noise, report the top finishers
static void race(State &st, Lcg &rng)
{
    std::vector<std::pair<double, std::string>> order;
    for (const Team &t : st.teams)
        for (const std::string &who : t.seats)
            if (const Driver *d = st.driver(who))
                order.push_back({t.performance * 0.7 + d->overall() * 0.5 + rng.next() * 18.0 - (rng.next() < 0.06 ? 100 : 0),
                                 who});
    std::sort(order.begin(), order.end(), [](auto &a, auto &b) { return a.first > b.first; });
    for (size_t i = 0; i < order.size(); ++i)
        record_result(st, order[i].second, order[i].first < 0 ? 0 : static_cast<int>(i + 1));
}

// refuse: the game takes only some drivers for a seat (race drivers and the pool's free agents, as the plugin reads the
// career's rows), and turns down half the mid-season changes anyway: the market must undo them
static int run(const Value &baseline, int seasons, Intensity in, bool legends, bool results, bool quiet, uint64_t seed,
               const char *group = "f1_career_2026", bool konnersport = false, bool blocks_off = false, bool refuse = false,
               bool apxgp = false)
{
    Settings s = shipped();
    if (blocks_off) { // the options that turn phase 3's and phase 5's blocks off
        s.personality = false;
        s.strategies = false;
        s.deadline = false;
        s.living = false;
        s.academies = false;
    }
    s.intensity = in;
    s.legends = legends;
    s.rumours = Rumours::many;
    s.progression = true;
    State st;
    std::string err;
    if (!init(st, baseline, group, seed, &err)) {
        std::printf("FAIL init: %s\n", err.c_str());
        return 1;
    }
    // the player takes Fernando Alonso's seat at Aston Martin
    std::string aston = st.driver("fernando_alonso") ? st.driver("fernando_alonso")->team : std::string();
    std::vector<GridCar> cars;
    for (const Team &t : st.teams)
        for (const std::string &who : t.seats)
            cars.push_back({who == "fernando_alonso" ? std::string("player_custom") : who, t.id, who == "fernando_alonso"});
    if (konnersport) // the game shows the eleventh team
        for (const char *who : {"aiden_jackson", "callie_mayer"})
            cars.push_back({who, "konnersport", false});
    if (apxgp) // or the other one that can have its place
        meet_slot(st, baseline, {170, 171});
    if (apxgp)
        for (const char *who : {"zenith_driverfirst", "zenith_driversecond"})
            cars.push_back({who, "zenith_25", false});
    sync_grid(st, cars);
    // another addon's drivers in the career's lists (More Driver Models): free agents of the market
    std::vector<GameDriver> extra;
    if (seed % 5 == 0)
        for (int i = 0; i < 40; ++i) {
            GameDriver g;
            g.id = "extra_driver_" + std::to_string(i);
            g.name = "Extra Driver " + std::to_string(i);
            g.stat = 300 + i;
            g.born = i % 3 ? 1900 : 1998;
            g.kind = i % 4 ? "pool" : "f2";
            g.rated = i % 2 == 0;
            float lvl = 70.0f + static_cast<float>(i % 20);
            g.pace = g.racecraft = g.awareness = lvl;
            g.experience = 60;
            g.pace_peak = g.racecraft_peak = g.awareness_peak = lvl + 3;
            g.experience_peak = 85;
            g.legend = i == 7;
            extra.push_back(g);
        }
    if (!extra.empty())
        CHECK(adopt_game_drivers(st, extra) == 40, "the extra drivers didn't all join the market");
    st.player_name = "Tú";
    CHECK(st.player == "player_custom" && st.player_team == aston, "player not seen");
    if (const Team *kon = st.team("konnersport"))
        CHECK(kon->active == konnersport, "Konnersport is %s but the game %s it", kon->active ? "in" : "out", konnersport ? "shows" : "doesn't show");
    const Team *apx = st.team("zenith_25");
    CHECK((apx && apx->active) == apxgp, "APXGP is %s but the game %s it", apx ? "in" : "out", apxgp ? "shows" : "doesn't show");
    CHECK(apxgp || !st.driver("zenith_driverfirst"), "APXGP's drivers are in a market without the team");
    check_grid(st, "start");

    Lcg rng{seed * 7 + 3};
    int moves_total = 0;
    season_preview(st, s);
    CHECK(!st.news.empty() && st.news.back().kind == "preseason", "no season preview");
    size_t breaking = 0, player_items = 0, pressure_items = 0, standins_seen = 0, returns_seen = 0, press_answered = 0;
    for (int season = 0; season < seasons; ++season) {
        int rounds = 24;
        for (int r = 1; r <= rounds; ++r) {
            if (results)
                race(st, rng);
            std::set<int> official_before;
            for (const Deal &d : st.deals)
                if (d.stage == Stage::official)
                    official_before.insert(d.id);
            // the career's rows, as the plugin reads them at Team HQ: race drivers, and the pool's free agents
            if (refuse) {
                st.game_rows_known = true;
                st.game_seatable.clear();
                for (const auto &[id, d] : st.drivers)
                    if (!d.team.empty() || d.kind == "pool" || d.kind == "f1")
                        st.game_seatable.insert(id);
            }
            std::set<std::string> seatable = st.game_seatable;
            complete_round(st, s, r, rounds);
            // only a driver the game takes came in mid-season (a sacking's replacement, a stand-in)
            if (refuse) {
                for (const Move &m : st.history)
                    if (m.year == st.year && m.round == r && m.kind == "replaced")
                        CHECK(seatable.count(m.driver), "%d round %d: %s replaced a driver but the game wouldn't seat him", st.year, r,
                              m.driver.c_str());
                for (const State::Standin &sb : st.standins)
                    CHECK(seatable.count(sb.in), "%d round %d: stand-in %s is a reserve in the game", st.year, r, sb.in.c_str());
            }
            // the dominoes fall in order: a signing made official mid-season had a seat to take
            if (r < rounds)
                for (const Deal &d : st.deals)
                    if (d.stage == Stage::official && !d.fake && d.kind != "renewal" && !official_before.count(d.id))
                        CHECK(seat_ready(st, d), "%d round %d: %s signed for %s before a seat there was free", st.year, r,
                              d.driver.c_str(), d.team.c_str());
            // every chain points at a deal of this season, and deal ids are unique
            std::set<int> ids;
            for (const Deal &d : st.deals) {
                CHECK(d.id > 0 && ids.insert(d.id).second, "deal id %d missing or used twice", d.id);
                if (d.chain > 0)
                    CHECK(std::any_of(st.deals.begin(), st.deals.end(), [&](const Deal &x) { return x.id == d.chain; }),
                          "deal %d chains to unknown deal %d", d.id, d.chain);
            }
            CHECK(st.outlets.size() == 5, "the outlets' record is missing");
            // the value chart: every driver on the grid has a point for this round
            // (a driver brought in this round, a mid-season replacement, starts his chart at the next one)
            for (const Team &t : st.teams)
                for (const std::string &who : t.seats)
                    if (const Driver *d = st.driver(who)) {
                        bool joined = std::any_of(st.history.begin(), st.history.end(), [&](const Move &m) {
                            return m.year == st.year && m.round == r && m.driver == who && m.kind == "replaced";
                        });
                        CHECK(joined || (d->values.size() >= static_cast<size_t>(r) && d->values[static_cast<size_t>(r - 1)] > 0),
                              "%d round %d: %s has no value point", st.year, r, who.c_str());
                    }
            // the chains: each link opened by the one before, no deal twice
            {
                std::set<int> used;
                for (const std::vector<int> &chain : transfer_chains(st)) {
                    CHECK(chain.size() >= 2, "a chain of one deal");
                    for (size_t i = 0; i < chain.size(); ++i) {
                        CHECK(used.insert(chain[i]).second, "deal %d in two chains", chain[i]);
                        const Deal *d = deal_with_id(st, chain[i]);
                        CHECK(d != nullptr, "a chain names an unknown deal");
                        if (d && i > 0)
                            CHECK(d->chain == chain[i - 1], "deal %d doesn't follow %d", chain[i], chain[i - 1]);
                    }
                }
            }
            CHECK(deadline_races_left(st) == ((r == rounds - 2) ? 2 : (r == rounds - 1) ? 1 : 0), "deadline day at round %d is %d", r,
                  deadline_races_left(st));
            if (const State::Press *p = press_pending(st)) {
                CHECK(p->answers.size() == 3, "a press question without three answers");
                g_new_topics += p->asked == r && (p->topic == "deadline" || p->topic == "rival" || p->topic == "renewal" || p->topic == "awards");
                if (rng.next() < 0.7) {
                    CHECK(answer_press(st, s, static_cast<int>(rng.next() * 3) % 3), "answer refused");
                    ++press_answered;
                }
            }
            refresh_mails(st, s);
            CHECK(!st.mail_preview.subject.empty() && !st.mail_preview.body.empty() && !st.mail_radar.body.empty() &&
                      !st.mail_grid.body.empty(),
                  "empty mail text in %d round %d", st.year, r);
            if (st.mail_preview.body.find("Team Principal, ") != std::string::npos)
                ++g_letters;
            if (st.mail_grid.subject.find("your season") != std::string::npos)
                ++g_season_mails;
            for (const auto &[team, at] : st.letters)
                CHECK(at / 100 <= st.year && (at / 100 < st.year || at % 100 <= r + 1), "a letter dated ahead of the market (%s %d)",
                      team.c_str(), at);
            breaking += take_breaking(st, 3).size();
            if (r % 5 == 0) {
                mark_seen(st);
                CHECK(unread(st) == 0, "unread after mark_seen");
            }
            // the changes apply in order; the last one on each seat must leave the seat as the model has it
            std::map<std::pair<std::string, int>, SeatChange> last;
            std::vector<SeatChange> batch = take_pending(st);
            for (size_t ai = 0; ai < batch.size(); ++ai) {
                const SeatChange &a = batch[ai];
                if (a.reason != "swap")
                    continue;
                std::string other;
                for (const State::Change &x : st.changes)
                    if (x.kind == "swap" && x.team == a.team && x.in == a.driver)
                        other = x.other;
                for (size_t bi = 0; bi < ai; ++bi) {
                    const SeatChange &b = batch[bi];
                    CHECK(!((b.reason == "return" || b.reason == "standin") && (b.team == a.team || b.team == other)),
                          "a swap at %s follows a %s at %s in one batch", a.team.c_str(), b.reason.c_str(), b.team.c_str());
                }
            }
            for (const SeatChange &c : batch) {
                const Team *t = st.team(c.team);
                CHECK(c.driver != st.player, "the player was moved mid-season");
                // the game turns the change down: the market takes it back, and its news and moves go
                if (refuse && (c.reason == "midseason" || c.reason == "swap") && rng.next() < 0.5) {
                    const State::Change *ch = nullptr;
                    for (const State::Change &x : st.changes)
                        if (x.team == c.team && x.seat == c.seat && x.in == c.driver)
                            ch = &x;
                    CHECK(ch != nullptr, "a %s change without its record", c.reason.c_str());
                    if (!ch)
                        continue;
                    std::string out = ch->out, in_id = ch->in, reserve_of = ch->kind == "sacking" ? ch->other : std::string();
                    int news = ch->news, moves_before = st.midseason_moves;
                    CHECK(cancel_change(st, c.team, c.seat, c.driver), "cancel_change refused a change it made");
                    if (const Team *rt = st.team(reserve_of))
                        CHECK(rt->reserve == in_id, "an undone sacking didn't give %s back his reserve role", in_id.c_str());
                    ++g_undone;
                    const Team *tt = st.team(c.team);
                    CHECK(tt && tt->seats[static_cast<size_t>(c.seat)] == out, "an undone change didn't give %s his seat back", out.c_str());
                    CHECK(!st.driver(out)->released, "an undone sacking left %s released", out.c_str());
                    CHECK(std::none_of(st.news.begin(), st.news.end(), [&](const NewsItem &n) { return n.id == news; }),
                          "an undone change's news is still there");
                    CHECK(std::none_of(st.history.begin(), st.history.end(), [&](const Move &m) {
                              return m.year == st.year && m.round == r && ((m.driver == out && (m.kind == "sacked" || m.kind == "demoted")) ||
                                                                           (m.driver == in_id && (m.kind == "replaced" || m.kind == "promoted")));
                          }),
                          "an undone change's moves are still in the history");
                    CHECK(st.midseason_moves == moves_before - 1, "an undone change still counts");
                    last.erase({c.team, c.seat});
                    continue;
                }
                if (c.reason == "standin") {
                    ++standins_seen;
                    // phase 6: the reserve or an academy driver, when the team has one the game would seat
                    if (t && !blocks_off) {
                        const Driver *in = st.driver(c.driver);
                        ++g_standins_all;
                        g_standins_family += in && (reserve_for(st, *t) == c.driver || in_academy(*t, *in) || in->reserve_of == t->id);
                    }
                    CHECK(!st.standins.empty() && st.standins.back().in == c.driver, "a stand-in change without a record");
                    CHECK(t && t->seats[static_cast<size_t>(c.seat)] != c.driver, "the model seated the stand-in");
                    last.erase({c.team, c.seat});
                    continue;
                }
                if (c.reason == "return")
                    ++returns_seen;
                last[{c.team, c.seat}] = c;
            }
            for (auto &[seat, c] : last) {
                const Team *t = st.team(c.team);
                CHECK(t && t->seats[static_cast<size_t>(c.seat)] == c.driver, "pending change not in the model (%s)",
                      c.reason.c_str());
            }
            CHECK(st.standins.size() <= 1, "more than one stand-in at once");
            check_grid(st, "season " + std::to_string(st.year) + " round " + std::to_string(r));
            // 1.1.0 phase 5: the duel is the same race count seen from either side, the odds are percentages,
            // the player's suitors are every other team with his own first
            for (const Team &t : st.teams) {
                const Driver *a = st.driver(t.seats[0]), *b = st.driver(t.seats[1]);
                if (!a || !b)
                    continue;
                HeadToHead ha = head_to_head(st, *a), hb = head_to_head(st, *b);
                CHECK(ha.mate == b->id && hb.mate == a->id && ha.ahead == hb.behind && ha.behind == hb.ahead,
                      "%d round %d: %s's duel doesn't match (%d-%d vs %d-%d)", st.year, r, t.id.c_str(), ha.ahead, ha.behind, hb.ahead,
                      hb.behind);
                CHECK(ha.ahead + ha.behind <= r, "%d round %d: %s's duel counts more races than were run", st.year, r, t.id.c_str());
                g_duels += ha.ahead + ha.behind > 0;
            }
            for (const Deal &d : st.deals) {
                int o = deal_odds(st, s, d);
                CHECK(o >= 0 && o <= 100 && (d.stage != Stage::official || o == 100) && (d.stage != Stage::collapsed || o == 0),
                      "odds %d for a %s deal", o, stage_name(d.stage));
            }
            {
                std::vector<Suitor> suitors = player_suitors(st, s);
                CHECK(!suitors.empty() && suitors.front().status == "own" && suitors.front().team == st.player_team,
                      "the player's suitors don't start with his own team");
                for (const Suitor &x : suitors)
                    CHECK(x.interest >= 2 && x.interest <= 98, "a suitor's interest is %d", x.interest);
            }
        }
        // the team principals and the budgets stay sane
        for (const Team &t : st.teams) {
            CHECK(!t.tp_name.empty() && t.tp_since <= st.year, "%s has no team principal", t.id.c_str());
            CHECK(t.budget >= 50 && t.budget <= 160, "%s's budget is %.1f", t.id.c_str(), t.budget);
        }
        CHECK(st.finalised, "season %d not finalised after the last round", st.year);
        // personality: who renewed among the drivers whose contracts ran out
        for (const Team &t : blocks_off ? std::vector<Team>{} : st.teams)
            for (const std::string &who : t.seats) {
                const Driver *d = st.driver(who);
                if (!d || d->id == st.player || d->contract > st.year || d->retiring || d->kind == "player")
                    continue;
                auto &g = st.next_grid[t.id];
                bool stayed = g[0] == who || g[1] == who;
                if (d->loyalty >= 0.65f && d->ambition < 0.6f) {
                    ++g_loyal_expiring;
                    g_loyal_renewed += stayed;
                } else if (d->ambition >= 0.65f && d->loyalty < 0.45f) {
                    ++g_ambitious_expiring;
                    g_ambitious_renewed += stayed;
                }
            }
        // strategy: the level of the drivers each kind of team signed
        for (const Move &m : blocks_off ? std::vector<Move>{} : st.history)
            if (m.year == st.year && (m.kind == "transfer" || m.kind == "promotion" || m.kind == "comeback"))
                if (const Team *t = st.team(m.to))
                    if (const Driver *d = st.driver(m.driver)) {
                        if (t->strategy == "title") {
                            g_title_value += d->overall();
                            ++g_title_signings;
                        } else if (t->strategy == "rebuild" || t->strategy == "youth") {
                            g_young_value += d->overall();
                            ++g_young_signings;
                        }
                    }
        CHECK(std::any_of(st.awards.begin(), st.awards.end(), [&](const State::Award &a) { return a.year == st.year && a.key == "champion"; }),
              "no champion named for %d", st.year);
        for (const NewsItem &n : st.news)
            if (n.year == st.year && blocks_off)
                CHECK(n.kind != "refusal" && n.kind != "wants_out" && n.kind != "deadline" && n.kind != "strategy" &&
                          n.kind != "swap" && n.kind != "sponsor" && n.kind != "principal" && n.kind != "academy" && n.kind != "reserve" &&
                          n.title.rfind("LATE SWOOP", 0) != 0,
                      "a story of a block that is off: %s", n.title.c_str());
        for (const NewsItem &n : st.news)
            if (n.year == st.year) {
                g_swaps += n.kind == "swap";
                g_sponsors += n.kind == "sponsor";
                g_principals += n.kind == "principal";
                g_farewells += n.kind == "farewell";
                g_academy_news += n.kind == "academy";
                g_reserve_news += n.kind == "reserve";
            }
        // phase 6: an academy's rookies come in through the second or partner team rather than the senior one
        if (!blocks_off)
            for (const Move &m : st.history)
                if (m.year == st.year && m.kind == "promotion")
                    if (const Driver *d = st.driver(m.driver); d && !d->academy.empty())
                        if (const Team *to = st.team(m.to); to && in_academy(*to, *d)) {
                            bool feeder = to->junior || !partner_family(to->family).empty();
                            bool has_feeder = std::any_of(st.teams.begin(), st.teams.end(), [&](const Team &x) {
                                return x.active && ((x.junior && x.family == to->family) || partner_family(x.family) == to->family);
                            });
                            if (feeder)
                                ++g_rookies_feeder;
                            else if (has_feeder)
                                ++g_rookies_senior;
                        }
        // next season's reserves: one team each, none racing next season, shared by the second and partner teams
        if (!blocks_off && st.reserves_year == st.year) {
            std::set<std::string> reserves, racing;
            for (const auto &[team, pair] : st.next_grid)
                for (const std::string &who : pair)
                    racing.insert(who);
            for (const Team &t : st.teams) {
                if (t.reserve.empty())
                    continue;
                CHECK(reserves.insert(t.reserve).second, "%s is the reserve of two teams", t.reserve.c_str());
                CHECK(!racing.count(t.reserve), "reserve %s also races in %d", t.reserve.c_str(), st.year + 1);
                CHECK(lead_team(st, t) == &t, "%s has a reserve of its own but shares its senior team's", t.id.c_str());
            }
        }
        // every driver retiring this winter who raced got his farewell
        for (const auto &[id, d] : st.drivers)
            if (d.retiring && d.starts > 0 && d.kind != "legend" && id != st.player)
                CHECK(std::any_of(st.news.begin(), st.news.end(), [&](const NewsItem &n) { return n.kind == "farewell" && n.driver == id; }),
                      "%s retires without a farewell", id.c_str());
        for (const NewsItem &n : st.news)
            if (n.year == st.year && !blocks_off) {
                g_dominoes += n.kind == "domino";
                g_deadline_items += n.kind == "deadline";
                g_awards += n.kind == "awards";
                g_media += n.kind == "media";
                g_refusals += n.kind == "refusal";
                g_swoops += n.title.rfind("LATE SWOOP", 0) == 0;
            }
        // next grid is complete and has no duplicates
        std::set<std::string> next;
        for (auto &[team, pair] : st.next_grid)
            for (auto &who : pair) {
                if (const Team *t = st.team(team); t && !t->active)
                    continue; // a team this career doesn't have
                CHECK(!who.empty(), "next grid %d: %s has an open seat", st.year + 1, team.c_str());
                CHECK(next.insert(who).second, "next grid %d: %s twice", st.year + 1, who.c_str());
                // the game seats race drivers and free agents only: a reserve on the next grid would be refused
                CHECK(st.seatable(who), "next grid %d: %s is a reserve the game won't seat", st.year + 1, who.c_str());
            }
        // persistence round trip
        Value saved = to_json(st);
        State back;
        CHECK(from_json(back, saved), "from_json failed");
        // a save from before 1.1.0's market loads: characters, plans, deal ids and the outlets come back
        {
            Value old = saved;
            for (const char *k : {"outlets", "awards", "refusals_told", "next_deal_id", "strategy_reviewed"})
                old.erase(k);
            if (swofty::json::Object *ds = old["drivers"].if_object())
                for (auto &[id, o] : *ds)
                    for (const char *k : {"ambition", "loyalty", "money", "wins", "podiums", "number", "home"})
                        o.erase(k);
            if (swofty::json::Array *ts = old["teams"].if_array())
                for (Value &o : *ts)
                    for (const char *k : {"strategy", "optional", "active"})
                        o.erase(k);
            if (swofty::json::Array *ds = old["deals"].if_array())
                for (Value &o : *ds)
                    for (const char *k : {"id", "chain", "waits", "scored"})
                        o.erase(k);
            // ... and from before phase 5: no principals, budgets' start, career totals, race records or changes
            for (const char *k : {"changes", "team_comfort", "push_signing", "sponsor_news", "principals_out", "farewells_year"})
                old.erase(k);
            if (swofty::json::Object *ds = old["drivers"].if_object())
                for (auto &[id, o] : *ds)
                    for (const char *k : {"c_starts", "c_wins", "c_podiums", "c_points", "titles", "race_pos", "race_team"})
                        o.erase(k);
            if (swofty::json::Array *ts = old["teams"].if_array())
                for (Value &o : *ts)
                    for (const char *k : {"tp_name", "tp_since", "budget_start"})
                        o.erase(k);
            State legacy;
            CHECK(from_json(legacy, old), "an old save doesn't load");
            bool traits = true, plans = true;
            for (const auto &[id, d] : legacy.drivers)
                traits = traits && d.ambition >= 0 && d.loyalty >= 0 && d.money >= 0;
            for (const Team &t : legacy.teams)
                plans = plans && !t.strategy.empty() && t.active && !t.tp_name.empty() && t.budget_start > 0;
            std::set<int> ids;
            for (const Deal &d : legacy.deals)
                ids.insert(d.id);
            CHECK(traits && plans && legacy.outlets.size() == 5 && ids.size() == legacy.deals.size() && !ids.count(0),
                  "an old save lacks characters, plans, the outlets or deal ids");
        }
        {
            std::string a = swofty::json::dump(to_json(back), 0), b = swofty::json::dump(saved, 0);
            size_t at = 0;
            while (at < a.size() && at < b.size() && a[at] == b[at])
                ++at;
            auto near = [&](const std::string &x) {
                std::string out = x.substr(at > 90 ? at - 90 : 0, 140);
                std::replace(out.begin(), out.end(), '\n', ' ');
                return out;
            };
            CHECK(a == b, "JSON round trip differs at %zu: saved ...%s... / reloaded ...%s...", at, near(b).c_str(), near(a).c_str());
        }

        std::string player_team = st.player_team;
        int player_seat = st.driver(st.player) ? st.driver(st.player)->seat : -1;
        // the season's starts go into the careers; the champions' titles add up to the champions named
        long long starts_all = 0;
        static int titles_gone = 0; // HOOK growth: a talent's place can go to a new one, and his record goes with him
        if (season == 0)
            titles_gone = 0;
        int titles = titles_gone;
        std::map<std::string, Driver> who_was;
        for (const auto &[id, d] : st.drivers) {
            starts_all += d.c_starts + d.starts;
            titles += d.titles;
            if (d.name_keys.size() == 2) // HOOK growth
                who_was[id] = d;
        }
        int champions = static_cast<int>(std::count_if(st.awards.begin(), st.awards.end(), [](const State::Award &a) { return a.key == "champion"; }));
        CHECK(titles == champions, "%d titles but %d champions", titles, champions);
        std::vector<RatingChange> ratings;
        auto changes = start_new_season(st, s, &ratings);
        {
            long long banked = 0;
            for (const auto &[id, d] : who_was) // HOOK growth
                if (const Driver *now = st.driver(id); now->born != d.born || now->name != d.name) {
                    banked += d.c_starts + d.starts - now->c_starts;
                    titles_gone += d.titles - now->titles;
                }
            for (const auto &[id, d] : st.drivers)
                banked += d.c_starts;
            CHECK(banked == starts_all, "the season's starts weren't banked (%lld of %lld)", banked, starts_all);
        }
        moves_total += static_cast<int>(changes.size());
        // progression writes only our talents' ratings: the game develops its own drivers
        for (const RatingChange &rc : ratings)
            CHECK(st.driver(rc.driver) && st.driver(rc.driver)->regen, "progression wrote %s's ratings over the game's", rc.driver.c_str());
        for (const SeatChange &c : changes)
            CHECK(c.driver != st.player && !(c.team == player_team && c.seat == player_seat),
                  "season change touches the player's car: %s %s", c.team.c_str(), c.driver.c_str());
        // the player stays where he is
        const Team *pt = st.team(player_team);
        CHECK(pt && (pt->seats[0] == st.player || pt->seats[1] == st.player), "the player lost his seat");
        {
            size_t charted = 0;
            for (const auto &[id, d] : st.drivers)
                charted += !d.values_last.empty() && d.values.empty();
            for (const auto &[id, d] : who_was) // HOOK growth: a chart that went with its driver
                charted += !d.values.empty() && st.driver(id)->values_last.empty();
            CHECK(charted >= 20, "last season's value chart wasn't kept (%zu drivers)", charted);
        }
        check_grid(st, "start of " + std::to_string(st.year));
        if (!quiet) {
            std::printf("\n=== %d (%zu seat changes, %zu rating updates) ===\n", st.year, changes.size(), ratings.size());
            std::printf("%s", report_contracts(st, s).c_str());
            std::printf("%s", report_history(st, s).c_str());
        }
    }
    for (size_t i = 1; i < st.news.size(); ++i)
        CHECK(st.news[i].id > st.news[i - 1].id, "news ids are not increasing");
    if (!extra.empty()) {
        // the extra drivers took part in the market: some raced in F1 over the seasons
        int raced = 0;
        for (const Move &m : st.history)
            if (m.driver.rfind("extra_driver_", 0) == 0 && !m.to.empty())
                ++raced;
        CHECK(raced > 0, "no extra driver ever got a seat (seed %llu)", static_cast<unsigned long long>(seed));
        const Driver *legend = st.driver("extra_driver_7");
        bool legend_signed = std::any_of(st.history.begin(), st.history.end(),
                                         [](const Move &m) { return m.driver == "extra_driver_7" && !m.to.empty(); });
        CHECK(legend && legend->kind == "legend" && (legends || !legend_signed), "the extra legend raced without the Legends option");
    }
    // new talents: each renamed driver keeps unique game name keys and a fresh name
    std::set<std::string> talent_names;
    for (const auto &[id, d] : st.drivers)
        if (d.regen) {
            CHECK(d.name_keys.size() == 2 && !d.alias_first.empty() && !d.alias_last.empty(), "talent %s lacks a name", id.c_str());
            CHECK(talent_names.insert(d.name).second, "two talents named %s", d.name.c_str());
        }
    CHECK(name_overrides(st).size() == talent_names.size() * 2, "name overrides don't match the talents");
    if (!quiet) {
        Settings es = s;
        std::printf("\n%s\n%s\n", report_f2(st, es).c_str(), report_staff(st, es).c_str());
        std::printf("talents: ");
        for (const auto &[id, d] : st.drivers)
            if (d.regen)
                std::printf("%s [%s, %s, %d] team=%s; ", d.name.c_str(), d.initials.c_str(), d.nat.c_str(), d.age(st.year),
                            d.team.c_str());
        std::printf("\npress answered: %zu\n", press_answered);
    }
    for (const NewsItem &n : st.news) {
        player_items += n.kind == "player";
        pressure_items += n.kind == "pressure";
    }
    if (!quiet) {
        Settings es = s;
        std::printf("\n--- mails at the end ---\n[%s]\n%s\n\n[%s]\n%s\n\n[%s]\n%s\n", st.mail_preview.subject.c_str(),
                    st.mail_preview.body.c_str(), st.mail_radar.subject.c_str(), st.mail_radar.body.c_str(),
                    st.mail_grid.subject.c_str(), st.mail_grid.body.c_str());
        std::printf("\nbreaking banners: %zu, player items (last 200 news): %zu, pressure items: %zu, stand-ins %zu, "
                    "returns %zu\n",
                    breaking, player_items, pressure_items, standins_seen, returns_seen);
        std::printf("\n--- last news ---\n");
        int shown = 0;
        for (auto it = st.news.rbegin(); it != st.news.rend() && shown < 12; ++it, ++shown)
            std::printf("[%d R%d] %s: %s\n", it->year, it->round, it->title.c_str(), it->body.c_str());
        std::printf("\n%s\n%s\n", report_driver_market(st, es).c_str(), report_grid(st, es).c_str());
    }
    std::printf("run seed %llu intensity %d legends %d results %d: %d seat changes over %d seasons, %zu news, %zu moves\n",
                static_cast<unsigned long long>(seed), static_cast<int>(in), legends, results, moves_total, seasons,
                st.news.size(), st.history.size());
    return 0;
}

// 1.1.0 phase 5: Red Bull's second driver out of form, Racing Bulls' driver flying: they swap seats, and the swap can
// be undone when the game turns it down
static void swap_test(const Value &baseline)
{
    Settings s = shipped();
    s.intensity = Intensity::chaos;
    State st;
    CHECK(init(st, baseline, "f1_career_2026", 77, nullptr), "init failed");
    Team *rb = st.team("redbull_26"), *vc = st.team("tororosso_26");
    CHECK(rb && vc && rb->family == vc->family && vc->junior, "no sister teams in the 2026 baseline");
    if (!rb || !vc)
        return;
    s.midseason = true;
    auto swapped = [&] {
        return std::any_of(st.changes.begin(), st.changes.end(), [](const State::Change &x) { return x.kind == "swap"; });
    };
    int r = 1;
    std::string down, up;
    for (; r <= 24; ++r) {
        // force the case before every round: Red Bull's second driver struggling, Racing Bulls' first in form
        Driver *a = st.driver(rb->seats[0]), *b = st.driver(rb->seats[1]), *c = st.driver(vc->seats[0]);
        if (a && b && c && !swapped()) {
            Driver *weak = a->overall() < b->overall() ? a : b;
            weak->form = -0.5f;
            c->form = 0.5f;
            c->pace = weak->pace;
            c->racecraft = weak->racecraft;
            c->awareness = weak->awareness;
            c->experience = weak->experience;
            down = weak->id;
            up = c->id;
        }
        complete_round(st, s, r, 24);
        if (swapped())
            break;
    }
    CHECK(swapped(), "no sister-team swap in a season that called for one");
    if (!swapped())
        return;
    State::Change ch;
    for (const State::Change &x : st.changes)
        if (x.kind == "swap")
            ch = x;
    CHECK(ch.out == down && ch.other == vc->id, "the swap moved %s out, not %s", ch.out.c_str(), down.c_str());
    up = ch.in; // the junior team's driver who fits best (either of its two)
    CHECK(st.driver(up)->team == rb->id && st.driver(down)->team == vc->id, "the model didn't swap the seats");
    std::vector<SeatChange> pending = take_pending(st);
    bool asked = std::any_of(pending.begin(), pending.end(), [&](const SeatChange &c) { return c.reason == "swap" && c.driver == up && c.team == rb->id; });
    CHECK(asked, "the swap wasn't sent to the game");
    CHECK(std::any_of(st.news.begin(), st.news.end(), [](const NewsItem &n) { return n.kind == "swap"; }), "the swap made no news");
    CHECK(cancel_change(st, rb->id, ch.seat, up), "the swap can't be undone");
    CHECK(st.driver(down)->team == rb->id && st.driver(up)->team == vc->id, "the undone swap didn't put them back");
    CHECK(std::none_of(st.news.begin(), st.news.end(), [](const NewsItem &n) { return n.kind == "swap"; }), "the undone swap's news stayed");
    check_grid(st, "after an undone swap");
    std::printf("sister swap at round %d: %s up, %s down, undone\n", r, up.c_str(), down.c_str());
}

// F2 Revamp's promotions: a signing another addon made reaches the market once the grid shows the driver, once
static void outside_test(const Value &baseline)
{
    State st;
    CHECK(init(st, baseline, "f1_career_2026", 91, nullptr), "init failed");
    // a free agent of the pool takes Alpine's second seat in the game
    std::string kid, alpine = "renault_26", out;
    for (const auto &[id, d] : st.drivers)
        if (d.team.empty() && !d.retired && d.kind != "legend") {
            kid = id;
            break;
        }
    const Team *t = st.team(alpine);
    CHECK(!kid.empty() && t, "no free agent or no Alpine");
    if (kid.empty() || !t)
        return;
    out = t->seats[1];
    int until = st.year + 1;
    CHECK(!outside_signing(st, "nobody", alpine, until, "F2 Revamp"), "an unknown driver was taken");
    CHECK(outside_signing(st, kid, alpine, until, "F2 Revamp"), "the signing was refused");
    CHECK(apply_outside(st) == 0, "told before the grid shows him");
    std::vector<GridCar> cars;
    for (const Team &x : st.teams)
        for (int k = 0; k < 2; ++k)
            cars.push_back({x.id == alpine && k == 1 ? kid : x.seats[static_cast<size_t>(k)], x.id, false});
    sync_grid(st, cars);
    size_t news = st.news.size();
    CHECK(apply_outside(st) == 1, "not told once the grid shows him");
    const Driver *d = st.driver(kid);
    CHECK(d && d->team == alpine && d->contract == until, "the promoted driver has no contract to %d", until);
    CHECK(st.news.size() == news + 1 && st.news.back().driver == kid && st.news.back().kind == "official", "no news of the promotion");
    CHECK(std::any_of(st.history.begin(), st.history.end(), [&](const Move &m) { return m.driver == kid && m.to == alpine && m.kind == "promoted"; }),
          "no move for the promotion");
    // told again (every Team HQ): the same contract, no new news
    CHECK(outside_signing(st, kid, alpine, until, "F2 Revamp") && apply_outside(st) == 0 && st.news.size() == news + 1,
          "a repeat changed something");
    CHECK(st.outside.size() == 1, "a repeat added a second signing");
    State back;
    CHECK(from_json(back, to_json(st)) && back.outside.size() == 1 && back.outside[0].told && back.outside[0].until == until,
          "the signing isn't saved");
    check_grid(st, "after an outside signing");
    std::printf("outside signing: %s to %s until %d (in for %s)\n", kid.c_str(), alpine.c_str(), until, out.c_str());
}

// a season of the market alone (results raced, the plugin's grid read before each round)
static void play_season(State &st, const Settings &s, Lcg &rng)
{
    for (int r = 1; r <= 24; ++r) {
        race(st, rng);
        complete_round(st, s, r, 24);
    }
}

// the cars of a grid, as the game would show it
static std::vector<GridCar> cars_of(const std::map<std::string, std::array<std::string, 2>> &grid, const State &st)
{
    std::vector<GridCar> cars;
    for (const Team &t : st.teams) {
        auto it = grid.find(t.id);
        if (t.active && it != grid.end())
            for (const std::string &who : it->second)
                cars.push_back({who, t.id, who == st.player});
    }
    return cars;
}

// 1.1.5 (the poll's "more realistic transfers and retirements"): over many careers, drivers leave in every way real F1
// drivers do (retired, with a reason; to another series; off the grid and back), the mid-season changes happen, the
// market forgets nobody (no old driver lingers out of a seat for ever) and the new fields survive a save. The rates
// themselves are checked against the real 2012-2025 seasons by tools/balance_lab.py --real.
static void realism_test(const Value &baseline)
{
    int retired = 0, with_reason = 0, away = 0, comebacks = 0, sackings = 0, lingering = 0, careers = 8;
    std::map<std::string, int> reasons;
    for (int c = 0; c < careers; ++c) {
        Settings s = shipped();
        State st;
        CHECK(init(st, baseline, c % 2 ? "f1_career_2025" : "f1_career_2026", 9100 + static_cast<uint64_t>(c), nullptr),
              "init failed");
        std::vector<GridCar> cars;
        for (const Team &t : st.teams)
            for (const std::string &who : t.seats)
                cars.push_back({who, t.id, false});
        sync_grid(st, cars);
        season_preview(st, s);
        Lcg rng{static_cast<uint64_t>(c) * 31 + 5};
        std::set<std::string> raced, away_once;
        for (int season = 0; season < 6; ++season) {
            for (const Team &t : st.teams)
                for (const std::string &who : t.seats)
                    if (!who.empty()) {
                        if (season > 0 && !raced.count(who) && st.driver(who) && st.driver(who)->seasons > 0)
                            ++comebacks; // a driver back on the grid after time out of it
                        raced.insert(who);
                    }
            play_season(st, s, rng);
            for (const NewsItem &n : st.news)
                sackings += n.kind == "sacking" && n.year == st.year;
            start_new_season(st, s);
            for (const auto &[id, d] : st.drivers)
                if (!d.away.empty())
                    away_once.insert(id);
            // seated last season and gone: next season's market may bring him back, but not for ever
            std::set<std::string> now;
            for (const Team &t : st.teams)
                for (const std::string &who : t.seats)
                    now.insert(who);
            for (const std::string &who : std::set<std::string>(raced))
                if (!now.count(who))
                    raced.erase(who);
        }
        away += static_cast<int>(away_once.size());
        for (const auto &[id, d] : st.drivers) {
            if (d.retired && d.last_raced > 0) {
                ++retired;
                if (!d.exit_reason.empty()) {
                    ++with_reason;
                    ++reasons[d.exit_reason];
                }
            }
            // a driver of 40 or more who raced and has been out of a seat for three seasons is retired by now
            if (!d.retired && d.team.empty() && d.last_raced > 0 && st.year - d.last_raced >= 3 && d.age(st.year) >= 40 &&
                d.kind != "legend" && d.kind != "player")
                ++lingering;
        }
        if (c == 0) {
            // the 1.1.5 fields come back from a save; a save without them (before 1.1.5) fills the last season raced
            Value v = to_json(st);
            State back;
            CHECK(from_json(back, v), "the save doesn't load");
            bool same = true;
            for (const auto &[id, d] : st.drivers)
                if (const Driver *b = back.driver(id))
                    same = same && b->last_raced == d.last_raced && b->away == d.away && b->exit_reason == d.exit_reason;
            CHECK(same, "last_raced, away or exit_reason don't come back from the save");
            if (swofty::json::Object *drivers = v["drivers"].if_object())
                for (auto &[id, o] : *drivers)
                    if (swofty::json::Object *obj = o.if_object()) {
                        obj->erase("last_raced");
                        obj->erase("away");
                        obj->erase("exit_reason");
                    }
            State legacy;
            CHECK(from_json(legacy, v), "a save from before 1.1.5 doesn't load");
            CHECK(dump_save(to_json(legacy)) == dump_save(v), "a save from before 1.1.5 doesn't read back as it was");
            // and its career goes on: a season and its turn, with a full grid
            Lcg more{77};
            play_season(legacy, s, more);
            start_new_season(legacy, s);
            check_grid(legacy, "a save from before 1.1.5, a season on");
        }
    }
    CHECK(retired > 0 && with_reason == retired, "retirements without a reason: %d of %d", retired - with_reason, retired);
    CHECK(reasons["no_seat"] > 0 && reasons["age"] + reasons["no_car"] > 0, "every way to retire happens: no_seat %d, age %d, "
          "no_car %d, top %d, quiet %d", reasons["no_seat"], reasons["age"], reasons["no_car"], reasons["top"], reasons["quiet"]);
    CHECK(away > 0, "nobody left F1 for another series in %d careers", careers);
    CHECK(comebacks > 0, "nobody came back to the grid in %d careers", careers);
    CHECK(sackings > 0, "no mid-season sacking in %d careers", careers);
    CHECK(lingering == 0, "%d old drivers still wait for a seat after three seasons out", lingering);
    std::printf("realism: %d careers x 6 seasons: %d retirements (no_seat %d, age %d, no_car %d, top %d, quiet %d), %d to "
                "another series, %d comebacks, %d mid-season sackings\n", careers, retired, reasons["no_seat"], reasons["age"],
                reasons["no_car"], reasons["top"], reasons["quiet"], away, comebacks, sackings);
}

// 1.1.0 (a 1.0.1 report): the game refuses every seat of the new grid. The market takes the game's grid back; the
// signings it told go (never seen) or turn into "deal off" stories (seen), and no move of them stays in the history.
static void season_refusal_test(const Value &baseline, bool seen)
{
    Settings s = shipped();
    s.intensity = Intensity::chaos;
    State st;
    CHECK(init(st, baseline, "f1_career_2026", seen ? 515 : 414, nullptr), "init failed");
    Lcg rng{seen ? 515u : 414u};
    play_season(st, s, rng);
    CHECK(st.finalised, "the season didn't end");
    std::map<std::string, std::array<std::string, 2>> old;
    for (const Team &t : st.teams)
        old[t.id] = t.seats;
    if (seen)
        for (NewsItem &n : st.news)
            n.shown = true; // the winter's signings were in a popup already
    size_t deal_off_before = std::count_if(st.news.begin(), st.news.end(), [](const NewsItem &n) { return n.title_en.rfind("DEAL OFF", 0) == 0; });
    auto changes = start_new_season(st, s);
    CHECK(!changes.empty(), "a chaotic winter without seat changes");
    sync_grid(st, cars_of(old, st)); // the game kept last season's grid
    int told = 0;
    for (const SeatChange &c : changes)
        told += season_change_refused(st, c.team, c.driver, st.driver(c.driver) && st.driver(c.driver)->team == c.team) ? 1 : 0;
    size_t deal_off = std::count_if(st.news.begin(), st.news.end(), [](const NewsItem &n) { return n.title_en.rfind("DEAL OFF", 0) == 0; });
    for (const SeatChange &c : changes) {
        const Driver *d = st.driver(c.driver);
        if (d && d->team == c.team)
            continue; // he was in that car already (another seat of the same team)
        CHECK(std::none_of(st.history.begin(), st.history.end(), [&](const Move &m) {
                  return m.driver == c.driver && m.to == c.team && m.year >= st.year - 1 &&
                         (m.kind == "transfer" || m.kind == "promotion" || m.kind == "comeback");
              }),
              "the refused move of %s to %s stayed in the history", c.driver.c_str(), c.team.c_str());
        if (!seen)
            CHECK(std::none_of(st.news.begin(), st.news.end(), [&](const NewsItem &n) {
                      return n.kind == "official" && n.driver == c.driver && n.to == c.team && n.year >= st.year - 1;
                  }),
                  "the unseen signing of %s to %s is still in the news", c.driver.c_str(), c.team.c_str());
    }
    CHECK(told > 0, "no refused seat had a signing to take back");
    CHECK(seen ? deal_off == deal_off_before + static_cast<size_t>(told) : deal_off == deal_off_before,
          "%zu deal-off stories for %d signings taken back (%s)", deal_off - deal_off_before, told, seen ? "seen" : "unseen");
    auto same_pair = [](const std::array<std::string, 2> &p, const std::array<std::string, 2> &q) {
        return p == q || (p[0] == q[1] && p[1] == q[0]);
    };
    for (const Team &t : st.teams)
        CHECK(!t.active || same_pair(t.seats, old[t.id]), "%s's seats aren't the game's", t.id.c_str());
    // the opening item names no newcomer who didn't come (unseen: told again)
    if (!seen)
        for (const NewsItem &n : st.news)
            if (n.kind == "summary" && n.year == st.year && n.round == 0)
                for (const SeatChange &c : changes)
                    if (const Driver *d = st.driver(c.driver); d && d->team != c.team)
                        CHECK(n.body_en.find(d->name + " (" + st.team(c.team)->name + ")") == std::string::npos,
                              "the season's opening item still names %s at %s", d->name.c_str(), c.team.c_str());
    check_grid(st, "after a refused winter");
    std::printf("refused winter (%s): %zu seat changes, %d signings taken back\n", seen ? "seen" : "unseen", changes.size(), told);
}

// 1.1.0 (a 1.0.1 report): My Team, where only the game changes seats. The market signs, sacks and retires nobody,
// sends the game nothing, and tells the game's moves as official once the grid shows them.
static void observer_test(const Value &baseline)
{
    Settings s = shipped();
    s.intensity = Intensity::chaos;
    s.midseason = true;
    State st;
    CHECK(init(st, baseline, "f1_career_2026", 616, nullptr), "init failed");
    become_observer(st);
    CHECK(st.observer && st.news.back().title_en == "MY TEAM: THE TEAMS MAKE THE MOVES", "no word that the market observes");
    size_t intro = st.news.size();
    become_observer(st);
    CHECK(st.news.size() == intro, "the observer item told twice");
    Lcg rng{616};
    play_season(st, s, rng);
    CHECK(st.finalised, "the season didn't end");
    CHECK(take_pending(st).empty() && st.standins.empty() && st.changes.empty(), "an observer market sent the game a seat change");
    for (const Move &m : st.history)
        CHECK(m.kind != "sacked" && m.kind != "retirement" && m.kind != "transfer" && m.kind != "promotion" && m.kind != "comeback",
              "an observer market made a %s move (%s)", m.kind.c_str(), m.driver.c_str());
    for (const Deal &d : st.deals)
        CHECK(d.stage != Stage::official, "an observer market made %s's deal official", d.driver.c_str());
    for (const NewsItem &n : st.news)
        CHECK(n.kind != "official" && n.kind != "sacking" && n.kind != "swap", "an observer market told \"%s\"", n.title_en.c_str());
    // the game's winter: two drivers swap teams, a free agent takes a third team's seat
    std::map<std::string, std::array<std::string, 2>> grid, before_grid;
    std::map<std::string, std::string> before;
    for (const Team &t : st.teams) {
        grid[t.id] = t.seats;
        for (const std::string &who : t.seats)
            if (!who.empty())
                before[who] = t.id;
    }
    before_grid = grid;
    const Team &a = st.teams[0], &b = st.teams[3], &c = st.teams[6];
    std::string x = a.seats[1], y = b.seats[1], out = c.seats[0], kid;
    for (const auto &[id, d] : st.drivers)
        if (d.team.empty() && !d.retired && d.kind != "legend" && d.kind != "player") {
            kid = id;
            break;
        }
    grid[a.id][1] = y;
    grid[b.id][1] = x;
    grid[c.id][0] = kid;
    // the paddock had one of them right: an agreed deal of x's with b's team, from an outlet
    Deal tip{x, b.id, "transfer", st.year + 1, st.year + 2, Stage::agreed, false, 20};
    tip.source = 0;
    tip.id = st.next_deal_id++;
    st.deals.push_back(tip);
    int hits = st.outlets[0].hits;
    // a read that misses most cars says nothing
    std::vector<GridCar> partial = cars_of(grid, st);
    partial.resize(6);
    {
        State probe = st;
        sync_grid(probe, partial);
        CHECK(observe_grid(probe, s, before, true) == 0, "a partial read was told as moves");
    }
    size_t news = st.news.size();
    sync_grid(st, cars_of(grid, st));
    int told = observe_grid(st, s, before, true);
    CHECK(told == 3, "%d of the game's 3 moves told", told);
    size_t official = std::count_if(st.news.begin() + static_cast<long>(news), st.news.end(), [](const NewsItem &n) { return n.kind == "official"; });
    CHECK(official == 3, "%zu official stories for the game's 3 moves", official);
    CHECK(st.outlets[0].hits == hits + 1, "the outlet that had it right got no credit");
    CHECK(std::any_of(st.history.begin(), st.history.end(), [&](const Move &m) { return m.driver == kid && m.to == c.id && m.kind != "transfer"; }),
          "the free agent's move isn't a promotion or a comeback");
    CHECK(observe_grid(st, s, [&] {
              std::map<std::string, std::string> now;
              for (const Team &t : st.teams)
                  for (const std::string &who : t.seats)
                      if (!who.empty())
                          now[who] = t.id;
              return now;
          }(), true) == 0,
          "the same grid read again was told again");
    auto changes = start_new_season(st, s);
    CHECK(changes.empty(), "an observer market sent %zu seat change(s) at the new season", changes.size());
    for (const Team &t : st.teams)
        CHECK(!t.active || t.seats == grid[t.id] || (t.seats[0] == grid[t.id][1] && t.seats[1] == grid[t.id][0]),
              "%s's seats aren't the game's after the winter", t.id.c_str());
    for (const Deal &d : st.deals)
        CHECK(false, "a deal (%s) outlived the winter", d.driver.c_str());
    bool named = false;
    for (const NewsItem &n : st.news)
        if (n.kind == "summary" && n.year == st.year && n.round == 0)
            named = n.body_en.find(st.driver(kid)->name) != std::string::npos;
    CHECK(named, "the season's opening item doesn't name the newcomer");
    State back;
    CHECK(from_json(back, to_json(st)) && back.observer, "the observer flag isn't saved");
    check_grid(st, "an observer's new season");
    std::printf("observer: %d of the game's moves told, outlet credited, no seat sent\n", told);
}

// 1.2.6: My Team with Progressive (a real season) is an observer's too: become_observer on a real-season state keeps
// the market from drawing retirements, signing or sending seats.
static void real_observer_test(const Value &baseline)
{
    Settings s = shipped();
    s.intensity = Intensity::chaos;
    s.midseason = true;
    State st;
    CHECK(init(st, baseline, "f1_career_2026", 617, nullptr), "init failed");
    st.real = true;
    become_observer(st);
    CHECK(st.observer && st.real, "a real-season observer");
    Lcg rng{617};
    play_season(st, s, rng);
    CHECK(st.finalised, "the season didn't end");
    CHECK(st.pending.empty() && take_pending(st).empty(), "a real observer market sent the game a seat change");
    CHECK(!st.retirements_drawn, "a real observer market drew retirements");
    for (const Deal &d : st.deals)
        CHECK(d.stage != Stage::official, "a real observer market moved %s's deal past agreed", d.driver.c_str());
    std::printf("real observer: no seat sent, no retirements drawn\n");
}

// 1.1.0 (a 2026-11-10 report: the hub said 88 where the game said 91): the market takes the game's ratings screen
static void game_ratings_test(const Value &baseline)
{
    State st;
    CHECK(init(st, baseline, "f1_career_2025", 808, nullptr), "init failed");
    Driver *n = st.driver("lando_norris");
    CHECK(n != nullptr, "no Norris in the 2025 baseline");
    if (!n)
        return;
    float pot_before = n->potential() - n->overall();
    CHECK(observe_game_ratings(st, "lando_norris", 91, 81, 89, 73, 81, 94), "the game's ratings were refused");
    CHECK(n->overall() == 91 && n->pace == 94 && n->racecraft == 89 && n->awareness == 81 && n->experience == 81 && n->focus == 73,
          "the market doesn't show the game's ratings (overall %.1f)", n->overall());
    CHECK(n->potential() >= 91 && n->potential() - 91 <= pot_before + 0.01f, "potential %.1f doesn't grow from the game's 91",
          n->potential());
    CHECK(!observe_game_ratings(st, "lando_norris", 140, 81, 89, 73, 81, 94) && n->overall() == 91, "an impossible reading was taken");
    CHECK(!observe_game_ratings(st, "nobody", 80, 80, 80, 80, 80, 80), "an unknown driver was taken");
    // a new talent keeps the market's numbers: his game row holds the old reserve's until the plugin writes his
    for (auto &[id, d] : st.drivers)
        if (d.regen) {
            float pace = d.pace;
            CHECK(!observe_game_ratings(st, id, 60, 50, 50, 50, 50, 50) && d.pace == pace && d.game_overall == 0,
                  "talent %s took his row's old ratings", id.c_str());
            break;
        }
    State back;
    CHECK(from_json(back, to_json(st)) && back.driver("lando_norris")->game_overall == 91 && back.driver("lando_norris")->focus == 73,
          "the game's ratings aren't saved");
    // 1.1.3: the drivers the game doesn't rate move onto its scale (the average gap of the ones it does)
    int rated = 0;
    for (auto &[id, d] : st.drivers)
        if (!d.regen && !d.team.empty() && rated < 12 && id != "lando_norris") {
            observe_game_ratings(st, id, d.overall() + 3.0f, d.experience, d.racecraft, 70, d.awareness, d.pace);
            ++rated;
        }
    const Driver *f2 = nullptr;
    for (const auto &[id, d] : st.drivers)
        if (d.game_overall <= 0 && !d.regen && d.team.empty())
            f2 = &d;
    float before = f2 ? f2->overall() : 0;
    float shift = calibrate_ratings(st);
    CHECK(shift > 2.0f && shift < 4.0f, "the scale gap is %.2f, expected about 3", shift);
    CHECK(f2 && std::abs(f2->overall() - (before + shift)) < 0.01f, "a driver the game doesn't rate wasn't moved onto its scale");
    CHECK(n->rating_shift == 0 && n->overall() == 91, "a rated driver was shifted");
    std::printf("game ratings: Norris 91 (pace 94, focus 73), potential %.0f, scale gap %+.1f\n", n->potential(), shift);
}

// 1.1.2 (a 1.1.1 report: "You" in both seats of a team): a read naming one driver twice seats him once, in the
// human's car when one of the two is the player's
static void duplicate_driver_test(const Value &baseline)
{
    State st;
    CHECK(init(st, baseline, "f1_career_2025", 303, nullptr), "init failed");
    std::vector<GridCar> cars;
    std::string twice;
    std::string team;
    for (const Team &t : st.teams)
        for (int k = 0; k < 2; ++k) {
            std::string who = t.seats[static_cast<size_t>(k)];
            if (twice.empty() && k == 1) {
                twice = t.seats[0];
                team = t.id;
                who = twice; // the second seat's row names the first seat's driver, and that one is the human
            }
            cars.push_back({who, t.id, k == 1 && t.id == team});
        }
    sync_grid(st, cars);
    const Team *t = st.team(team);
    CHECK(t && (t->seats[0] == twice) != (t->seats[1] == twice), "%s sits in both seats of %s", twice.c_str(), team.c_str());
    CHECK(st.player == twice, "the human's car wasn't kept");
    std::printf("duplicate driver: %s seated once in %s\n", twice.c_str(), team.c_str());
}

// 1.2.5 (tools/absurdos_ss.py, 16 Dec): a team that sacks a driver mid-season doesn't sign him back for the next one
// (it happened in about 32 of every 100 simulated seasons: Alpine sacked Colapinto at round 7 and re-signed him)
static void sacked_return_test(const Value &baseline)
{
    int sackings = 0, returns = 0;
    std::string example;
    for (uint64_t seed = 1; seed <= 20; ++seed) {
        State st;
        CHECK(init(st, baseline, seed % 2 ? "f1_career_2025" : "f1_career_2026", seed * 1009, nullptr), "init failed");
        std::vector<GridCar> cars;
        for (const Team &t : st.teams)
            if (t.active)
                for (const std::string &who : t.seats)
                    cars.push_back({who, t.id, false});
        sync_grid(st, cars);
        Settings s = shipped();
        Lcg rng{seed * 7 + 1};
        for (int season = 0; season < 4; ++season) {
            size_t h0 = st.history.size();
            play_season(st, s, rng);
            start_new_season(st, s);
            for (size_t i = h0; i < st.history.size(); ++i) {
                const Move &m = st.history[i];
                if (m.kind != "sacked" || m.from.empty())
                    continue;
                ++sackings;
                if (const Team *t = st.team(m.from); t && (t->seats[0] == m.driver || t->seats[1] == m.driver)) {
                    ++returns;
                    if (example.empty())
                        example = m.driver + " back at " + m.from + " in " + std::to_string(st.year);
                }
            }
        }
    }
    std::printf("sacked drivers: %d sacked in 80 seasons, %d back at the team that sacked them%s%s\n", sackings, returns,
                example.empty() ? "" : " (", example.empty() ? "" : (example + ")").c_str());
    CHECK(sackings > 0, "no sacking in 80 seasons");
    CHECK(returns == 0, "%d of %d sacked drivers race for the team that sacked them the next season", returns, sackings);
}

// 1.2.5 (tools/absurdos_ss.py, 17 Dec): a driver doesn't race for four different teams in four seasons more than now
// and then (after the 1.2.5 tuning it happened 10 times per 100 seasons: Norris at McLaren, Aston Martin, Red Bull and
// Mercedes)
static void hopper_test(const Value &baseline)
{
    int hoppers = 0, seasons_played = 0;
    std::string example;
    for (uint64_t seed = 1; seed <= 20; ++seed) {
        State st;
        CHECK(init(st, baseline, seed % 2 ? "f1_career_2025" : "f1_career_2026", seed * 2003, nullptr), "init failed");
        std::vector<GridCar> cars;
        for (const Team &t : st.teams)
            if (t.active)
                for (const std::string &who : t.seats)
                    cars.push_back({who, t.id, false});
        sync_grid(st, cars);
        Settings s = shipped();
        Lcg rng{seed * 11 + 5};
        std::vector<std::map<std::string, std::string>> grids; // driver -> team, each season's start
        for (int season = 0; season < 8; ++season) {
            std::map<std::string, std::string> g;
            for (const Team &t : st.teams)
                if (t.active)
                    for (const std::string &who : t.seats)
                        if (!who.empty())
                            g[who] = t.id;
            grids.push_back(g);
            play_season(st, s, rng);
            start_new_season(st, s);
            ++seasons_played;
        }
        for (size_t i = 0; i + 3 < grids.size(); ++i)
            for (const auto &[who, team] : grids[i]) {
                std::set<std::string> teams;
                for (size_t k = i; k < i + 4; ++k)
                    if (auto it = grids[k].find(who); it != grids[k].end())
                        teams.insert(it->second);
                if (teams.size() == 4) {
                    ++hoppers;
                    if (example.empty())
                        example = who + " from " + std::to_string(st.year - 8 + static_cast<int>(i));
                }
            }
    }
    double rate = 100.0 * hoppers / seasons_played;
    std::printf("four teams in four seasons: %d in %d seasons (%.1f per 100)%s%s\n", hoppers, seasons_played, rate,
                example.empty() ? "" : ", e.g. ", example.c_str());
    // 1.4.0: 8, not 4: these 160 seasons were a lucky sample in 1.3.x (3.8). Over 3,200 it was 5.8, and it is 3.4 with the
    // rivalries; over 640, 4.7 with talent_growth
    const double most = 8.0;
    CHECK(rate <= most, "%.1f drivers per 100 seasons race for four different teams in four seasons (at most %.0f)", rate, most);
}

// 1.1.3: overtakes, collisions and breakdowns from the game's telemetry move the market and make news
static void track_events_test(const Value &baseline)
{
    Settings s = shipped();
    State st;
    CHECK(init(st, baseline, "f1_career_2026", 919, nullptr), "init failed");
    st.round = 12; // past half distance of 24
    st.rounds = 24;
    const Team &t = st.teams[4];
    std::string a = t.seats[0], b = t.seats[1], c = st.teams[1].seats[0];
    Driver *da = st.driver(a), *db = st.driver(b), *dc = st.driver(c);
    if (!da || !db || !dc)
        return;
    float form_before = db->form;
    std::vector<TrackEvent> race;
    for (int i = 0; i < 9; ++i)
        race.push_back({"overtake", c, a, 0});
    race.push_back({"collision", a, b, 0});
    race.push_back({"retirement", b, "", 8});
    size_t news = st.news.size();
    apply_track_events(st, s, race, 13);
    CHECK(dc->s_overtakes == 9 && da->s_overtaken == 9 && da->s_incidents == 1 && db->s_incidents == 1 && db->s_failures == 1,
          "the race's events weren't counted");
    CHECK(std::any_of(st.news.begin() + static_cast<long>(news), st.news.end(), [](const NewsItem &n) { return n.kind == "overtakes"; }),
          "no overtake king past half distance");
    // 1.2.6: with the player on top there is nothing to tell; when another driver passes him, the story comes
    {
        State mine;
        CHECK(init(mine, baseline, "f1_career_2026", 919, nullptr), "init failed");
        mine.round = 12;
        mine.rounds = 24;
        mine.player = a;
        auto kings = [&] { return std::count_if(mine.news.begin(), mine.news.end(), [](const NewsItem &n) { return n.kind == "overtakes"; }); };
        std::vector<TrackEvent> passes(12, TrackEvent{"overtake", a, b, 0});
        passes.insert(passes.end(), 9, TrackEvent{"overtake", c, b, 0});
        apply_track_events(mine, s, passes, 13);
        CHECK(mine.driver(a)->s_overtakes == 12 && kings() == 0 && mine.overtakes_told != mine.year, "an overtake story with the player on top");
        apply_track_events(mine, s, std::vector<TrackEvent>(5, TrackEvent{"overtake", c, b, 0}), 14);
        CHECK(kings() == 1 && mine.overtakes_told == mine.year && mine.news.back().driver == c, "no overtake story once another driver leads");
    }
    // the breakdown: his retirement leaves his form alone (the collision's small nudge only)
    float after_events = db->form;
    record_result(st, b, 0, 13);
    CHECK(db->form == after_events && after_events >= form_before - 0.08f, "a mechanical DNF still cost him form");
    // two more races with incidents: the third makes a story, once
    apply_track_events(st, s, {{"collision", a, c, 0}}, 14);
    apply_track_events(st, s, {{"collision", a, c, 0}}, 15);
    size_t stories = std::count_if(st.news.begin(), st.news.end(), [&](const NewsItem &n) { return n.kind == "incidents" && n.driver == a; });
    CHECK(stories == 1 && da->s_incidents == 3, "%zu incident stories for 3 incidents", stories);
    // a team's third breakdown
    db->s_failures = 2;
    apply_track_events(st, s, {{"retirement", a, "", 8}}, 16);
    CHECK(std::any_of(st.news.begin(), st.news.end(), [](const NewsItem &n) { return n.kind == "reliability"; }), "no reliability story");
    // the option off: nothing moves
    Settings off = s;
    off.on_track = false;
    float o = dc->s_overtakes;
    apply_track_events(st, off, {{"overtake", c, a, 0}}, 17);
    CHECK(dc->s_overtakes == o, "the events counted with the option off");
    State back;
    CHECK(from_json(back, to_json(st)) && back.driver(c)->s_overtakes == 9 && back.overtakes_told == st.year && back.track_told.size() == st.track_told.size(),
          "the on-track numbers aren't saved");
    start_new_season(st, s);
    CHECK(st.driver(c)->s_overtakes == 0 && st.driver(a)->s_incidents == 0 && st.track_told.empty(), "the on-track numbers outlived the season");
    std::printf("on track: overtakes, incidents and breakdowns counted, %zu stories\n", stories);
}

// 1.2.6: the wordings rotate. Within a season a kind of story with N ways to be told uses every one before it repeats any,
// a save keeps which were used, and a save from before the rotation loads with all of them fresh.
static void rotation_test(const Value &baseline)
{
    using namespace ss::text;
    const Lang en;
    // the text layer: the same pick again and again
    const int kTitles = 40;
    std::set<std::string> all;
    for (int i = 0; i < kTitles; ++i)
        all.insert(h_rumour(en, i, "Lando Norris", "Ferrari"));
    const size_t n = all.size();
    Rotation rot;
    std::vector<std::string> told;
    for (size_t i = 0; i < 2 * n; ++i) {
        Telling telling(rot, 2026);
        told.push_back(h_rumour(en, 3, "Lando Norris", "Ferrari"));
        CHECK(h_rumour(en, 5, "Lando Norris", "Ferrari") == told.back(), "a story's other language took another variant");
    }
    CHECK(told[0] == h_rumour(en, 3, "Lando Norris", "Ferrari"), "the first story didn't take its own pick");
    CHECK(std::set<std::string>(told.begin(), told.begin() + static_cast<long>(n)).size() == n,
          "a variant came back before the %zu were used", n);
    CHECK(std::equal(told.begin(), told.begin() + static_cast<long>(n), told.begin() + static_cast<long>(n)),
          "with all used, the one told the longest ago didn't come back");
    {
        Telling next_year(rot, 2027);
        CHECK(h_rumour(en, 3, "Lando Norris", "Ferrari") == told[0], "a new season doesn't start with every variant fresh");
    }

    // the market's own stories: 20 drivers with a third incident each, whichever team they are at
    Settings s = shipped();
    State st;
    CHECK(init(st, baseline, "f1_career_2026", 1206, nullptr), "init failed");
    st.rounds = 24;
    std::vector<std::string> ids;
    for (const Team &t : st.teams)
        for (const std::string &who : t.seats)
            if (st.driver(who))
                ids.push_back(who);
    auto body_variant = [&](const NewsItem &x) {
        const Driver *d = st.driver(x.driver);
        for (int v = 0; v < 36; ++v)
            if (d && incidents(en, v, d->name, st.team(x.to)->name, 3) == x.body_en)
                return v;
        return -1;
    };
    std::set<std::string> bodies;
    for (int v = 0; v < 36; ++v)
        bodies.insert(incidents(en, v, "A", "B", 3));
    auto stories = [&](State &m, size_t from, size_t to, int round) {
        for (size_t i = from; i < to; ++i) {
            m.next_news_id += static_cast<int>(bodies.size()) - 1; // every story picks the same variant: only the rotation
                                                                   // tells them apart
            apply_track_events(m, s, {{"collision", ids[i], "", 0}, {"collision", ids[i], "", 0}, {"collision", ids[i], "", 0}}, round);
        }
    };
    const uint64_t rng = st.rng;
    stories(st, 0, 7, 3);
    // half way: saved and loaded, the rotation goes on where it was
    Value saved = to_json(st);
    State back;
    CHECK(from_json(back, saved) && back.variants.year == st.variants.year && back.variants.used == st.variants.used &&
              !st.variants.used.empty(),
          "the rotation isn't saved");
    CHECK(dump_save(to_json(back)) == dump_save(saved), "a reloaded rotation saves differently");
    stories(st, 7, ids.size(), 5);
    stories(back, 7, ids.size(), 5);
    CHECK(st.rng == rng, "a wording drew from the market's rng");
    std::vector<int> seen;
    std::vector<std::string> a, b;
    for (const NewsItem &x : st.news)
        if (x.kind == "incidents") {
            seen.push_back(body_variant(x));
            a.push_back(x.title_en + x.body_en);
        }
    for (const NewsItem &x : back.news)
        if (x.kind == "incidents")
            b.push_back(x.title_en + x.body_en);
    CHECK(a == b, "after a load the stories come out in other words");
    CHECK(seen.size() == ids.size() && std::count(seen.begin(), seen.end(), -1) == 0, "an incident story in unknown words");
    bool rotates = true;
    for (size_t i = 0; i < seen.size(); ++i)
        for (size_t j = i + 1; j < seen.size() && j < i + bodies.size(); ++j)
            rotates = rotates && seen[i] != seen[j];
    CHECK(bodies.size() >= 6 && rotates, "one of the %zu ways to tell an incident came back before the others were used", bodies.size());

    // a headline and a body with as many variants don't always come together
    std::set<std::string> headlines, tales, pairs;
    for (int v = 0; v < 36; ++v) {
        headlines.insert(h_reliability(en, v, "A"));
        tales.insert(reliability(en, v, "A", 3));
    }
    Rotation both;
    for (int season = 0; season < 6; ++season)
        for (int i = 0; i < 6; ++i) {
            Telling telling(both, 2026 + season);
            std::string h = h_reliability(en, i, "A");
            pairs.insert(h + reliability(en, i, "A", 3));
        }
    CHECK(headlines.size() == tales.size() && pairs.size() > 2 * headlines.size(),
          "%zu headlines and %zu bodies make only %zu pairs in 36 stories", headlines.size(), tales.size(), pairs.size());

    // the press: questions, answers and replies in turn, in whole careers
    int asked = 0, repeated = 0, unknown = 0;
    std::map<std::string, std::vector<int>> turns; // career, year and list -> the variants, in order
    std::map<std::string, size_t> sizes;
    auto take = [&](const std::string &key, const std::string &list, const std::string &text, auto &&write) {
        std::vector<std::string> ways; // the list's texts, in its order: it starts again after the last one
        for (int v = 0; v < 36 && (v == 0 || write(v) != ways[0]); ++v)
            ways.push_back(write(v));
        auto it = std::find(ways.begin(), ways.end(), text);
        unknown += it == ways.end();
        turns[key + "|" + list].push_back(static_cast<int>(it - ways.begin()));
        sizes[key + "|" + list] = ways.size();
    };
    for (uint64_t seed = 1; seed <= 6; ++seed) {
        State p;
        CHECK(init(p, baseline, "f1_career_2026", seed * 7, nullptr), "init failed");
        std::vector<GridCar> cars;
        for (const Team &t : p.teams)
            for (const std::string &who : t.seats)
                if (!who.empty())
                    cars.push_back({who, t.id, who == "george_russell"});
        sync_grid(p, cars);
        season_preview(p, s);
        for (int season = 0; season < 2; ++season) {
            for (int r = 1; r <= 24; ++r) {
                complete_round(p, s, r, 24);
                const State::Press *q = press_pending(p);
                if (!q || q->asked != r || (q->topic != "future" && q->topic != "renewal"))
                    continue;
                ++asked;
                const std::string team = p.team(p.player_team)->name, key = std::to_string(seed) + "/" + std::to_string(p.year) + "/" + q->topic;
                const bool future = q->topic == "future";
                take(key, "question", q->question_en, [&](int v) { return future ? q_future(en, v, team) : q_renewal(en, v, team); });
                for (int i : {0, 2})
                    take(key, "answer " + std::to_string(i), q->answers_en[static_cast<size_t>(i)],
                         [&](int v) { return future ? a_future(en, i, v, team) : a_renewal(en, i, v, team); });
                answer_press(p, s, 0);
                take(key, "reply", p.news.back().body_en, [&](int v) { return future ? r_future(en, 0, v, team) : r_renewal(en, 0, v, team); });
                take(key, "reply headline", p.news.back().title_en, [&](int v) { return h_press(en, v, future ? "future" : "renewal", "", true); });
            }
            start_new_season(p, s);
        }
    }
    int compared = 0;
    for (const auto &[key, told_v] : turns)
        for (size_t i = 0; i < told_v.size(); ++i)
            for (size_t j = i + 1; j < told_v.size() && j < i + sizes[key]; ++j) {
                ++compared;
                repeated += told_v[i] == told_v[j];
            }
    CHECK(asked >= 20 && compared >= 40 && unknown == 0 && repeated == 0,
          "press: %d questions, %d pairs compared, %d texts unknown, %d back before their turn", asked, compared, unknown, repeated);

    // a save from before, and a damaged one
    Value old = saved;
    CHECK(old.erase("variants"), "no rotation in the save");
    State before;
    CHECK(from_json(before, old) && before.variants.used.empty() && before.news.size() == back.news.size() - (ids.size() - 7),
          "a save without the rotation doesn't load");
    for (Value bad : {Value("x"), Value(7), Value::object({{"year", "x"}, {"used", Value::array({1})}}),
                      Value::object({{"year", st.year}, {"used", Value::object({{"1234", 5}, {"5678", "?!zz0"}, {"", ""}})}})}) {
        Value damaged = saved;
        damaged["variants"] = bad;
        State again;
        CHECK(from_json(again, damaged), "a save with a damaged rotation doesn't load");
        stories(again, 7, ids.size(), 5);
    }
    {
        // a list shorter than a later version's: its wordings this version doesn't know are passed over
        Rotation later = rot;
        for (auto &[list, used] : later.used)
            used = {35, 20};
        Telling telling(later, 2027);
        CHECK(all.count(h_rumour(en, 35, "Lando Norris", "Ferrari")) == 1, "an unknown variant broke the headline");
    }
    std::printf("rotation: %zu rumour headlines and %zu incident stories used in turn, also through a save; %d press questions, answers "
                "and replies too\n", n, bodies.size(), asked);
}

// 1.1.3: the save's numbers in their shortest text read back to the very same floats, and the saves written before
// (line breaks, floats with 17 digits) still load the same
static void save_format_test(const Value &baseline)
{
    // any float: its shortest text, read as a double, narrows back to it
    Lcg rng{2026};
    int bad = 0, tried = 0;
    for (int i = 0; i < 1000000; ++i) {
        uint32_t bits = static_cast<uint32_t>(rng.next() * 4294967296.0);
        float f;
        std::memcpy(&f, &bits, sizeof f);
        if (!std::isfinite(f))
            continue;
        ++tried;
        Value v = Value::array({f});
        swofty::json::Error e;
        Value back = swofty::json::parse(dump_save(v), &e);
        float g = static_cast<float>(back[0].as_double());
        bad += std::memcmp(&f, &g, sizeof f) != 0;
    }
    CHECK(bad == 0, "%d of %d floats don't read back the same from their shortest text", bad, tried);

    // a career two seasons in: every float of the market comes back bit for bit
    Settings s = shipped();
    State st;
    CHECK(init(st, baseline, "f1_career_2026", 4242, nullptr), "init failed");
    std::vector<GridCar> cars;
    for (const Team &t : st.teams)
        for (const std::string &who : t.seats)
            cars.push_back({who, t.id, false});
    sync_grid(st, cars);
    season_preview(st, s);
    Lcg race{7};
    for (int season = 0; season < 2; ++season) {
        for (int r = 1; r <= 24; ++r) {
            std::vector<std::pair<double, std::string>> order;
            for (const Team &t : st.teams)
                for (const std::string &who : t.seats)
                    if (const Driver *d = st.driver(who))
                        order.push_back({t.performance * 0.7 + d->overall() * 0.5 + race.next() * 18.0, who});
            std::sort(order.begin(), order.end(), [](auto &a, auto &b) { return a.first > b.first; });
            for (size_t i = 0; i < order.size(); ++i)
                record_result(st, order[i].second, static_cast<int>(i + 1));
            complete_round(st, s, r, 24);
        }
        start_new_season(st, s);
    }
    Value saved = to_json(st);
    std::string compact = dump_save(saved);
    swofty::json::Error err;
    State back;
    CHECK(from_json(back, swofty::json::parse(compact, &err)), "the compact save doesn't load");
    auto same = [](float a, float b) { return std::memcmp(&a, &b, sizeof a) == 0; };
    int differ = 0, floats = 0;
    for (const auto &[id, d] : st.drivers) {
        const Driver *e = back.driver(id);
        if (!e) {
            ++differ;
            continue;
        }
        const float a[] = {d.pace, d.racecraft, d.awareness, d.experience, d.pace_peak, d.racecraft_peak, d.awareness_peak,
                           d.experience_peak, d.salary, d.backing, d.game_overall, d.focus, d.rating_shift, d.s_overtakes,
                           d.s_overtaken, d.s_incidents, d.s_failures, d.form, d.last_value, d.trend, d.ambition, d.loyalty,
                           d.money, d.value_start};
        const float b[] = {e->pace, e->racecraft, e->awareness, e->experience, e->pace_peak, e->racecraft_peak, e->awareness_peak,
                           e->experience_peak, e->salary, e->backing, e->game_overall, e->focus, e->rating_shift, e->s_overtakes,
                           e->s_overtaken, e->s_incidents, e->s_failures, e->form, e->last_value, e->trend, e->ambition, e->loyalty,
                           e->money, e->value_start};
        for (size_t k = 0; k < std::size(a); ++k, ++floats)
            differ += !same(a[k], b[k]);
        differ += d.values.size() != e->values.size() || d.values_last.size() != e->values_last.size();
        for (size_t k = 0; k < d.values.size() && k < e->values.size(); ++k, ++floats)
            differ += !same(d.values[k], e->values[k]);
        for (size_t k = 0; k < d.values_last.size() && k < e->values_last.size(); ++k, ++floats)
            differ += !same(d.values_last[k], e->values_last[k]);
    }
    for (size_t i = 0; i < st.teams.size() && i < back.teams.size(); ++i) {
        const Team &t = st.teams[i], &u = back.teams[i];
        const float a[] = {t.prestige, t.performance, t.patience, t.budget, t.td_rating, t.budget_start};
        const float b[] = {u.prestige, u.performance, u.patience, u.budget, u.td_rating, u.budget_start};
        for (size_t k = 0; k < std::size(a); ++k, ++floats)
            differ += !same(a[k], b[k]);
    }
    CHECK(differ == 0, "%d of %d floats changed through a save and a load", differ, floats);
    CHECK(dump_save(to_json(back)) == compact, "a reloaded market saves differently");
    // the save's own writer and the SDK's tell the same tree: the SDK's text (17-digit floats), read back and written
    // by dump_save, is the save itself (same keys, same order, same strings, same floats)
    CHECK(dump_save(swofty::json::parse(swofty::json::dump(saved), &err)) == compact && compact.size() > 1000,
          "the save's text isn't the tree the SDK would write");
    // a double that is no float (none is saved today) keeps every digit
    CHECK(dump_save(Value::array({0.1, 1e300, 3.0, static_cast<int64_t>(7), true, Value(), std::string("a\"b\n")})) ==
              "[0.1,1e+300,3.0,7,true,null,\"a\\\"b\\n\"]",
          "dump_save writes other values differently: %s",
          dump_save(Value::array({0.1, 1e300, 3.0, static_cast<int64_t>(7), true, Value(), std::string("a\"b\n")})).c_str());
    CHECK(compact.find('\n') == std::string::npos, "the save isn't compact");

    // a save as 1.1.2 wrote it (a line per value, floats widened to 17 digits) loads into the same market
    std::function<void(Value &)> widen = [&](Value &v) {
        if (v.is_double())
            v = static_cast<double>(static_cast<float>(v.as_double()));
        else if (swofty::json::Array *a = v.if_array())
            for (Value &x : *a)
                widen(x);
        else if (swofty::json::Object *o = v.if_object())
            for (auto &[k, x] : *o)
                widen(x);
    };
    Value old = saved;
    widen(old);
    std::string old_text = swofty::json::dump(old, 0);
    State legacy;
    CHECK(from_json(legacy, swofty::json::parse(old_text, &err)), "a 1.1.2 save doesn't load");
    CHECK(dump_save(to_json(legacy)) == compact, "a 1.1.2 save loads into another market");

    // 16 Nov (tools/fuzz.py): a damaged or hand-edited save whose seed or rng isn't a number used to throw out of
    // from_json (std::stoull), which in the game ends the game. Now it loads, with the market as it was saved.
    for (Value bad_seed : {Value("abc"), Value(""), Value("99999999999999999999999"), Value("12x"), Value(-5), Value()}) {
        Value damaged = saved;
        damaged["seed"] = bad_seed;
        damaged["rng"] = bad_seed;
        State again;
        bool loaded = false, threw = false;
        try {
            loaded = from_json(again, damaged);
        } catch (...) {
            threw = true;
        }
        CHECK(!threw && loaded && again.seed != 0 && again.drivers.size() == st.drivers.size() && again.year == st.year,
              "a save with a damaged seed (%s) %s\n", swofty::json::dump(bad_seed, 0).c_str(),
              threw ? "throws" : "doesn't load");
    }
    std::printf("save format: %d floats back bit for bit; with 1.1.2's line breaks and 17-digit floats %.1f KB, as saved %.1f KB "
                "(%.0f%% smaller; 1.1.2 also wrote every empty field: tools/bench_ab.py has the whole difference)\n", floats,
                old_text.size() / 1024.0, compact.size() / 1024.0, 100.0 - 100.0 * compact.size() / old_text.size());
}

int main(int argc, char **argv)
{
    for (int i = 1; i < argc; ++i)
        g_plain |= !std::strcmp(argv[i], "--plain");
    if (argc < 2) {
        std::printf("usage: sim_test <baseline.json> [seasons] [--quiet]\n");
        return 2;
    }
    std::ifstream f(argv[1], std::ios::binary);
    std::stringstream ss;
    ss << f.rdbuf();
    swofty::json::Error err;
    Value baseline = swofty::json::parse(ss.str(), &err);
    if (!baseline.is_object()) {
        std::printf("FAIL: cannot read %s\n", argv[1]);
        return 2;
    }
    int seasons = argc > 2 ? std::atoi(argv[2]) : 10;
    bool quiet = argc > 3 && std::string(argv[3]) == "--quiet";

    run(baseline, seasons, Intensity::realistic, false, true, quiet, 2026);
    swap_test(baseline);
    outside_test(baseline);
    duplicate_driver_test(baseline);
    season_refusal_test(baseline, false);
    season_refusal_test(baseline, true);
    observer_test(baseline);
    real_observer_test(baseline);
    game_ratings_test(baseline);
    track_events_test(baseline);
    rotation_test(baseline);
    save_format_test(baseline);
    sacked_return_test(baseline);
    hopper_test(baseline);
    realism_test(baseline);
    // the phase 3 blocks turned off
    for (uint64_t seed = 1; seed <= 4; ++seed)
        run(baseline, seasons, seed % 2 ? Intensity::chaos : Intensity::lively, false, true, true, seed * 71, "f1_career_2026", false, true);
    // 2025 careers: with the eleventh team (Konnersport) and without
    for (uint64_t seed = 1; seed <= 6; ++seed)
        run(baseline, seasons, seed % 3 == 0 ? Intensity::chaos : Intensity::lively, false, true, true, seed * 13, "f1_career_2025", seed % 2 == 1);
    for (uint64_t seed = 1; seed <= 25; ++seed) {
        run(baseline, seasons, Intensity::realistic, false, seed % 2 == 0, true, seed);
        run(baseline, seasons, Intensity::lively, false, true, true, seed * 31);
        run(baseline, seasons, Intensity::chaos, seed % 3 == 0, seed % 2 == 1, true, seed * 97);
    }
    // 1.1.0 phase 5: a game that seats only some drivers and turns half the mid-season changes down
    for (uint64_t seed = 1; seed <= 8; ++seed)
        run(baseline, seasons, seed % 2 ? Intensity::chaos : Intensity::lively, false, true, true, seed * 53,
            seed % 3 ? "f1_career_2026" : "f1_career_2025", seed % 3 == 0, false, true);
    // personality and strategy show over many careers
    double loyal = g_loyal_expiring ? 1.0 * g_loyal_renewed / g_loyal_expiring : 0;
    double ambitious = g_ambitious_expiring ? 1.0 * g_ambitious_renewed / g_ambitious_expiring : 0;
    double title = g_title_signings ? g_title_value / g_title_signings : 0, young = g_young_signings ? g_young_value / g_young_signings : 0;
    std::printf("\nloyal drivers renewed %d/%d (%.0f%%), ambitious %d/%d (%.0f%%)\n", g_loyal_renewed, g_loyal_expiring, loyal * 100,
                g_ambitious_renewed, g_ambitious_expiring, ambitious * 100);
    std::printf("signings' level: title teams %.1f (%d), rebuild/youth teams %.1f (%d)\n", title, g_title_signings, young, g_young_signings);
    std::printf("dominoes %d, deadline items %d, swoops %d, refusals %d, awards %d, media scorecards %d\n", g_dominoes, g_deadline_items,
                g_swoops, g_refusals, g_awards, g_media);
    CHECK(g_loyal_expiring > 20 && g_ambitious_expiring > 20 && loyal > ambitious + 0.05, "loyal drivers don't renew more than ambitious ones");
    CHECK(g_title_signings > 20 && g_young_signings > 20 && title > young + 2.0, "title teams don't sign better drivers than rebuilding ones");
    CHECK(g_dominoes > 0 && g_deadline_items > 0 && g_swoops > 0 && g_refusals > 0 && g_awards > 0 && g_media > 0,
          "a phase 3 story never happens");
    std::printf("phase 5: sister swaps %d, sponsors %d, principals sacked %d, farewells %d, changes undone %d, new press topics %d, "
                "duels %d\n",
                g_swaps, g_sponsors, g_principals, g_farewells, g_undone, g_new_topics, g_duels);
    // (sister swaps need a junior team's driver near the senior's level: rare with the baseline's rookies; swap_test forces one)
    CHECK(g_sponsors > 0 && g_principals > 0 && g_farewells > 0 && g_undone > 0 && g_new_topics > 0 && g_duels > 0,
          "a phase 5 story never happens");
    std::printf("phase 6: academy signings %d, reserve lists %d, academy rookies via the second/partner team %d vs the senior team %d, "
                "stand-ins from the reserve or academy %d of %d\n",
                g_academy_news, g_reserve_news, g_rookies_feeder, g_rookies_senior, g_standins_family, g_standins_all);
    CHECK(g_academy_news > 0 && g_reserve_news > 0, "academies or reserves never sign anyone");
    CHECK(g_rookies_feeder > g_rookies_senior, "academy rookies don't come in through the second or partner team");
    CHECK(g_standins_all == 0 || g_standins_family * 2 >= g_standins_all, "stand-ins rarely come from the reserve or the academy");
    std::printf("1.2.0: mail rounds with a principal's letter %d, grid mails with the player's season %d\n", g_letters, g_season_mails);
    CHECK(g_letters > 0, "no team principal ever writes to the player");
    CHECK(g_season_mails > 0, "the grid mail never sums up the player's season");
    // 2025 careers with APXGP as the eleventh team (last: the counts above are the same with and without it)
    for (uint64_t seed = 1; seed <= 6; ++seed)
        run(baseline, seasons, seed % 3 == 0 ? Intensity::chaos : Intensity::lively, false, true, true, seed * 13, "f1_career_2025", false, false,
            seed == 4, true);
    std::printf(failures ? "\n%d check(s) FAILED\n" : "\nall checks passed\n", failures);
    return failures ? 1 : 0;
}
