// 1.4.2: signings by hand (manual.inl). Included by pieces_test.cpp.
namespace manual_test {

using offers_test::race_to;
using offers_test::told;
using offers_test::told_topic;
using offers_test::turn;
using offers_test::with_offer;

const ss::Deal *deal_of(const ss::State &st, const std::string &driver)
{
    for (const ss::Deal &d : st.deals)
        if (d.driver == driver && d.stage != ss::Stage::collapsed)
            return &d;
    return nullptr;
}
int seats_of(const std::map<std::string, std::array<std::string, 2>> &g, const std::string &who)
{
    int n = 0;
    for (const auto &[team, pair] : g)
        n += (pair[0] == who) + (pair[1] == who);
    return n;
}
std::string at(const ss::State &st, const ss::Settings &s, const std::string &team, int seat) { return ss::projected_grid(st, s)[team][static_cast<size_t>(seat)]; }

// a driver of another team whose contract runs on, and the seat he is in
std::string contracted(const ss::State &st, const std::string &not_team, size_t skip = 0)
{
    for (const ss::Team &t : st.teams)
        if (t.active && t.id != not_team && t.id != st.player_team)
            for (const std::string &who : t.seats)
                if (const ss::Driver *d = st.driver(who); d && d->contract > st.year && !skip--)
                    return who;
    return {};
}

void put_deal(ss::State &st, const std::string &driver, const std::string &team, ss::Stage stage)
{
    ss::Deal d;
    d.id = st.next_deal_id++;
    d.driver = driver;
    d.team = team;
    d.kind = "transfer";
    d.year = st.year + 1;
    d.until = st.year + 2;
    d.stage = stage;
    d.opened = st.round;
    st.deals.push_back(d);
}

std::string saved(const ss::State &st) { return ss::dump_save(ss::to_json(st)); }

void one_by_one()
{
    const ss::Settings s;
    std::printf("manual: one seat\n");
    {
        ss::State st = career(3, "haas_26", 84);
        race_to(st, s, 6);
        const std::string before = saved(st);
        const std::string who = contracted(st, "ferrari_26"), was = at(st, s, "ferrari_26", 1), home = st.driver(who)->team;
        const int seat = st.driver(who)->seat;
        check(!who.empty() && ss::pick_view(st, s, "ferrari_26", 1, who).state == "contract", "a driver under contract elsewhere can be chosen, and it says so");
        check(ss::pick_seat(st, s, "ferrari_26", 1, who), "the seat is given");
        check(at(st, s, "ferrari_26", 1) == who && seats_of(ss::projected_grid(st, s), who) == 1 && at(st, s, home, seat) != who, "next season's grid has him there, once");
        check(was.empty() || seats_of(ss::projected_grid(st, s), was) == 0, "whoever had it has no seat for now");
        check(ss::unpick_seat(st, s, "ferrari_26", 1) && saved(st) == before, "taken back in the same visit, nothing has happened");
        ss::pick_seat(st, s, "ferrari_26", 1, who);
        check(ss::pick_seat(st, s, "ferrari_26", 0, who) && st.picks.size() == 1 && at(st, s, "ferrari_26", 0) == who, "another seat for him: he has one pick");
        ss::State copy;
        check(ss::from_json(copy, ss::to_json(st)) && copy.picks == st.picks && saved(copy) == saved(st), "it comes back from the save as it was");
        race_to(st, s, 24);
        check(st.finalised && st.next_grid["ferrari_26"][0] == who, "at the season's end the seat is his");
        const ss::Deal *d = deal_of(st, who);
        check(d && d->stage == ss::Stage::official && d->team == "ferrari_26", "with an official deal");
        check(std::count_if(st.news.begin(), st.news.end(), [&](const ss::NewsItem &n) { return n.driver == who && n.to == "ferrari_26" && (n.kind == "rumour" || n.kind == "talks" || n.kind == "official"); }) >= 3,
              "told as any other: a rumour, the talks, the signing");
        const auto t = turn(st, s, "haas_26");
        check(t.twice + t.holes + t.writes + t.lost == 0 && st.driver(who)->team == "ferrari_26" && st.driver(who)->contract > st.year - 1, "and he drives there");
        check(st.picks.empty(), "the new season starts with nothing chosen");
    }
    std::printf("manual: who can't\n");
    {
        ss::State st = career(4, "haas_26", 84);
        race_to(st, s, 3);
        check(!ss::seat_pickable(st, s, "haas_26", 0) && ss::seat_pickable(st, s, "haas_26", 1), "his own seat can't be given; his team-mate's can");
        ss::Settings guard = s;
        guard.protect_teammate = true;
        check(!ss::seat_pickable(st, guard, "haas_26", 1), "not with the team-mate protected");
        check(!ss::pick_seat(st, guard, "ferrari_26", 1, st.team("haas_26")->seats[1]), "nor can he be sent elsewhere then");
        check(!ss::pick_seat(st, s, "ferrari_26", 1, "player") && !ss::pick_seat(st, s, "ferrari_26", 1, "nobody") && !ss::pick_seat(st, s, "no_team", 0, contracted(st, "")), "nor to himself, to nobody, or at no team");
        const std::string who = contracted(st, "ferrari_26");
        st.driver(who)->retiring = true;
        check(ss::pick_view(st, s, "ferrari_26", 1, who).state == "retiring" && !ss::pick_seat(st, s, "ferrari_26", 1, who), "nor to somebody who retires");
        st.game_rows_known = true;
        for (const ss::Team &t : st.teams)
            for (const std::string &x : t.seats)
                st.game_seatable.insert(x);
        std::string junior;
        for (const auto &[id, d] : st.drivers)
            if (d.team.empty() && !d.retired && d.kind != "legend" && ss::on_the_market(st, s, id))
                junior = id;
        check(ss::pick_view(st, s, "ferrari_26", 1, junior).state == "reserve", "nor to a driver the game won't seat");
        ss::State off = career(4, "haas_26", 84);
        ss::Settings no = s;
        no.manual = false;
        const std::string x = contracted(off, "ferrari_26");
        check(!ss::pick_seat(off, no, "ferrari_26", 1, x) && ss::pick_list(off, no, "ferrari_26", 1).empty(), "nor with the option off");
        ss::pick_seat(off, s, "ferrari_26", 1, x);
        ss::complete_round(off, no, 1, 24);
        check(off.picks.empty(), "turned off with a seat given: the market decides it again");
        for (int k = 0; k < 3; ++k) {
            ss::State o = career(4, "haas_26", 84);
            (k == 0 ? o.observer : k == 1 ? o.real : o.single) = true;
            check(!ss::seat_pickable(o, s, "ferrari_26", 1), "nor where the market doesn't make the grid");
        }
    }
    std::printf("manual: somebody who had signed\n");
    for (const ss::Stage stage : {ss::Stage::talks, ss::Stage::agreed, ss::Stage::official}) {
        ss::State st = career(5, "haas_26", 84);
        race_to(st, s, 13);
        std::string who;
        for (size_t i = 0; i < 20 && who.empty(); ++i)
            if (const std::string x = contracted(st, "ferrari_26", i); !deal_of(st, x) && st.driver(x)->team != "williams_26" && !x.empty())
                who = x;
        put_deal(st, who, "williams_26", stage);
        const std::string name = stage == ss::Stage::talks ? "talks" : stage == ss::Stage::agreed ? "agreed" : "official";
        const ss::PickView v = ss::pick_view(st, s, "ferrari_26", 1, who);
        check(v.ok && v.state == name && v.team == "williams_26", name + ": the list says it");
        const size_t news = st.news.size();
        check(ss::pick_seat(st, s, "ferrari_26", 1, who) && st.news.size() == news && deal_of(st, who)->team == "williams_26", name + ": nothing breaks until the next race");
        check(seats_of(ss::projected_grid(st, s), who) == 1, name + ": one seat for him all the same");
        const int since = st.next_news_id;
        race_to(st, s, 14);
        check(std::none_of(st.deals.begin(), st.deals.end(), [&](const ss::Deal &d) { return d.driver == who && d.team == "williams_26" && d.stage != ss::Stage::collapsed; }), name + ": then it does");
        check(std::any_of(st.news.begin(), st.news.end(), [&](const ss::NewsItem &n) { return n.id >= since && n.kind == "collapse" && n.driver == who && n.big == (stage == ss::Stage::official); }), name + ": and it is told, as a bombshell when it was official");
        race_to(st, s, 24);
        check(st.next_grid["ferrari_26"][1] == who && seats_of(st.next_grid, who) == 1, name + ": he ends where he was put");
    }
    {
        ss::State st = career(5, "haas_26", 84); // who had renewed with his own team
        race_to(st, s, 13);
        std::string who;
        for (size_t i = 0; i < 20 && who.empty(); ++i)
            if (const std::string x = contracted(st, "ferrari_26", i); !x.empty() && !deal_of(st, x))
                who = x;
        st.driver(who)->contract = st.year;
        put_deal(st, who, st.driver(who)->team, ss::Stage::official);
        st.deals.back().kind = "renewal";
        check(ss::pick_view(st, s, "ferrari_26", 1, who).state == "contract", "renewed: the list says his contract");
        ss::pick_seat(st, s, "ferrari_26", 1, who);
        race_to(st, s, 14);
        check(told(st, "would stay at"), "renewed: the story knows he was staying");
        race_to(st, s, 24);
        check(st.next_grid["ferrari_26"][1] == who && seats_of(st.next_grid, who) == 1, "renewed: he ends where he was put");
    }
    std::printf("manual: a seat somebody was coming to\n");
    {
        ss::State st = career(6, "haas_26", 84);
        race_to(st, s, 13);
        std::erase_if(st.deals, [](const ss::Deal &d) { return d.team == "ferrari_26"; });
        const std::string left = st.team("ferrari_26")->seats[1], stays = st.team("ferrari_26")->seats[0];
        st.driver(left)->contract = st.year;
        st.driver(stays)->contract = st.year + 2;
        std::string coming, chosen;
        for (size_t i = 0; i < 22; ++i)
            if (const std::string x = contracted(st, "ferrari_26", i); !x.empty() && !deal_of(st, x))
                (coming.empty() ? coming : chosen) = x;
        put_deal(st, coming, "ferrari_26", ss::Stage::official);
        check(at(st, s, "ferrari_26", 1) == coming, "the grid has the one who signed");
        ss::pick_seat(st, s, "ferrari_26", 1, chosen);
        check(at(st, s, "ferrari_26", 0) == stays && at(st, s, "ferrari_26", 1) == chosen, "the seat goes to the chosen one, and his team-mate keeps his");
        race_to(st, s, 24);
        check(st.next_grid["ferrari_26"][0] == stays && st.next_grid["ferrari_26"][1] == chosen && seats_of(st.next_grid, coming) <= 1, "and so it ends");
        check(std::any_of(st.deals.begin(), st.deals.end(), [&](const ss::Deal &d) { return d.driver == coming && d.team == "ferrari_26" && d.stage == ss::Stage::collapsed; }), "the other one's deal is off");
    }
    std::printf("manual: a change of mind\n");
    {
        ss::State st = career(7, "haas_26", 84);
        race_to(st, s, 14);
        const std::string who = contracted(st, "ferrari_26"), other = contracted(st, "ferrari_26", 5), had = at(st, s, "ferrari_26", 1);
        ss::pick_seat(st, s, "ferrari_26", 1, who);
        race_to(st, s, 22);
        const bool done = deal_of(st, who) && deal_of(st, who)->stage == ss::Stage::official;
        check(done, "eight races later it is official");
        const int since = st.next_news_id;
        check(ss::pick_seat(st, s, "ferrari_26", 1, other), "even so, the seat can go to another");
        check(at(st, s, "ferrari_26", 1) == other && at(st, s, "ferrari_26", 0) != who && seats_of(ss::projected_grid(st, s), who) <= 1, "the first one is out");
        race_to(st, s, 23);
        check(std::any_of(st.news.begin(), st.news.end(), [&](const ss::NewsItem &n) { return n.id >= since && n.driver == who && n.big && n.kind == "collapse"; }), "and that is a bombshell");
        ss::unpick_seat(st, s, "ferrari_26", 1);
        check(at(st, s, "ferrari_26", 1) != other || st.driver(other)->team == "ferrari_26", "taken back: nobody has it by hand");
        check(had.empty() || had == who || seats_of(ss::projected_grid(st, s), had) <= 1, "and whoever had it is in one car at most");
        race_to(st, s, 24);
        const auto t = turn(st, s, "haas_26");
        check(t.twice + t.holes + t.writes + t.lost == 0, "the season turns with every car filled");
    }
    std::printf("manual: with the player's own future\n");
    {
        ss::State st = career(8, "haas_26", 84);
        const int id = offers_test::with_offer(st, s, "williams_26");
        const std::string a = contracted(st, "williams_26"), b = contracted(st, "williams_26", 6);
        ss::pick_seat(st, s, "williams_26", 0, a);
        check(ss::offers_lost(st, s, "williams_26", 1, b) == std::vector<std::string>{"williams_26"}, "the second seat costs him the offer, and it says so");
        ss::State both = st;
        ss::pick_seat(both, s, "williams_26", 1, b);
        ss::complete_round(both, s, both.round + 1, 24);
        check(offers_test::find(both, id)->state == "withdrawn" && told_topic(both, "offer_gone"), "both seats given: the offer goes");
        check(ss::answer_offer(st, s, id, ss::OfferAct::accept), "with one given he can still say yes");
        check(!ss::seat_pickable(st, s, "williams_26", 1) && ss::seat_pickable(st, s, "haas_26", 0), "then the other one is his, and his old one can be given");
        std::string c;
        for (size_t i = 1; i < 20 && (c.empty() || c == a); ++i)
            if (const std::string x = contracted(st, "williams_26", i); !x.empty())
                c = x;
        ss::pick_seat(st, s, "haas_26", 0, c);
        race_to(st, s, 24);
        check(st.next_grid["williams_26"][0] == a && st.next_grid["williams_26"][1] == "player" && st.next_grid["haas_26"][0] == c, "all of them where they should be");
        const auto t = turn(st, s, "williams_26", 1);
        check(t.twice + t.holes + t.writes + t.lost == 0, "and the season turns well");
        // he signs in the game for a team whose two seats were given
        ss::State g = career(9, "haas_26", 84);
        race_to(g, s, 12);
        ss::pick_seat(g, s, "williams_26", 0, contracted(g, "williams_26"));
        ss::pick_seat(g, s, "williams_26", 1, contracted(g, "williams_26", 6));
        ss::player_signed(g, "williams_26");
        ss::complete_round(g, s, 13, 24);
        check(g.picks.size() == 1 && told_topic(g, "pick_off"), "he signs in the game where both were given: one of them goes, and it is told");
        race_to(g, s, 24);
        const auto u = turn(g, s, "williams_26", static_cast<size_t>(g.next_grid["williams_26"][1] == "player"));
        check(u.twice + u.holes + u.writes + u.lost == 0, "and the season turns well too");
    }
    {
        // the driver of that car is close to another team: his contract still counts for nothing once the seat is given
        ss::State st = career(11, "haas_26", 84);
        const int id = offers_test::with_offer(st, s, "williams_26");
        const std::string w0 = st.team("williams_26")->seats[0], w1 = st.team("williams_26")->seats[1];
        st.driver(w0)->contract = st.year;
        st.driver(w1)->contract = st.year + 2;
        std::erase_if(st.deals, [&](const ss::Deal &d) { return d.driver == w0 || d.driver == w1 || d.team == "williams_26"; });
        ss::answer_offer(st, s, id, ss::OfferAct::accept);
        put_deal(st, w1, "ferrari_26", ss::Stage::agreed);
        ss::pick_seat(st, s, "williams_26", 1, contracted(st, "williams_26", 4));
        race_to(st, s, 24);
        check(offers_test::find(st, id)->state == "accepted" && seats_of(st.next_grid, "player") == 1 && (st.next_grid["williams_26"][0] == "player"), "the team keeps the seat he said yes to, whatever he does with the other");
    }
    std::printf("manual: academies\n");
    {
        ss::State st = career(10, "haas_26", 84);
        race_to(st, s, 2);
        std::string kid;
        for (const auto &[id, d] : st.drivers)
            if (ss::can_join_academy(st, s, id) && d.academy.empty())
                kid = id;
        const auto where = ss::academies(st);
        check(!kid.empty() && where.size() >= 5, "there are young drivers and academies");
        check(ss::move_academy(st, s, kid, where[0]) && st.driver(kid)->academy == st.team(where[0])->family, "he joins one");
        const auto news = [&] { return std::count_if(st.news.begin(), st.news.end(), [&](const ss::NewsItem &n) { return n.topic == "academy_hand" && n.driver == kid; }); };
        check(news() == 1 && ss::move_academy(st, s, kid, where[1]) && news() == 1, "moved again: only the last one is told");
        check(ss::move_academy(st, s, kid, "") && st.driver(kid)->academy.empty() && news() == 0, "and he can leave it");
        check(!ss::can_join_academy(st, s, st.team("ferrari_26")->seats[0]) && !ss::can_join_academy(st, s, "player"), "not a driver with a seat, nor the player");
    }
}

int stories(const ss::State &st, const std::string &driver, const char *topic)
{
    return static_cast<int>(std::count_if(st.news.begin(), st.news.end(), [&](const ss::NewsItem &n) { return n.driver == driver && n.topic == topic; }));
}

// what the review of 27 Dec found: each over many careers
void reviewed()
{
    const ss::Settings s;
    std::printf("manual: what the review found\n");
    int late = 0, late_n = 0, off = 0, off_n = 0, own = 0, own_n = 0, back = 0, back_n = 0, again = 0, swap = 0, twice = 0, tidy = 0, tidy_n = 0, silent = 0;
    for (uint64_t seed = 1; seed <= 24; ++seed) {
        const std::string t = "mclaren_26", u = "ferrari_26";
        auto two = [&](ss::State &st, const std::string &team) { // both under contract for long
            for (const std::string &who : st.team(team)->seats)
                st.driver(who)->contract = st.year + 2, st.driver(who)->born = st.year - 26;
        };
        { // taken back late: his old team-mate, and the one who stayed at the seat's team, keep theirs
            ss::State st = career(seed, "haas_26", 84);
            two(st, t), two(st, u);
            race_to(st, s, 6);
            const std::string x = st.team(u)->seats[0], z = st.team(u)->seats[1], n = st.team(t)->seats[1];
            ss::pick_seat(st, s, t, 0, x);
            race_to(st, s, 19);
            const bool done = deal_of(st, x) && deal_of(st, x)->stage == ss::Stage::official;
            ss::unpick_seat(st, s, t, 0);
            race_to(st, s, 24);
            late_n += done;
            late += done && (st.driver(z)->retiring ? 0 : seats_of(st.next_grid, z) == 0 || (st.next_grid[u][0] != z && st.next_grid[u][1] != z && !deal_of(st, z)));
            late += done && st.next_grid[t][0] != n && st.next_grid[t][1] != n && !st.driver(n)->retiring && !deal_of(st, n);
        }
        { // the option off, with a signing official: the driver of the other car keeps his
            ss::State st = career(seed, "haas_26", 84);
            two(st, t), two(st, u);
            race_to(st, s, 6);
            const std::string p = st.team(t)->seats[0], x = st.team(u)->seats[0];
            ss::pick_seat(st, s, t, 1, x);
            race_to(st, s, 19);
            ss::Settings no = s;
            no.manual = false;
            race_to(st, no, 24);
            ++off_n;
            off += st.next_grid[t][0] != p && st.next_grid[t][1] != p && !st.driver(p)->retiring && !(deal_of(st, p) && deal_of(st, p)->team != t);
        }
        { // his own seat first, then somebody else for it; and a seat given twice over
            ss::State st = career(seed, "haas_26", 84);
            two(st, t), two(st, u);
            race_to(st, s, 6);
            const std::string a = st.team(t)->seats[0], c = st.team(u)->seats[0];
            ss::pick_seat(st, s, t, 0, a);
            ss::pick_seat(st, s, t, 0, c);
            race_to(st, s, 24);
            ++own_n;
            own += stories(st, a, "shown_out") != 1 && !(deal_of(st, a) && deal_of(st, a)->team != t);
        }
        { // the team doesn't sign back the one it has let go
            ss::State st = career(seed, "haas_26", 84);
            two(st, t), two(st, u);
            st.driver(st.team(t)->seats[1])->contract = st.year;
            race_to(st, s, 4);
            const std::string a = st.team(t)->seats[0];
            ss::pick_seat(st, s, t, 0, st.team(u)->seats[0]);
            race_to(st, s, 24);
            ++back_n;
            back += st.next_grid[t][0] == a || st.next_grid[t][1] == a;
            again += std::any_of(st.deals.begin(), st.deals.end(), [&](const ss::Deal &d) { return d.driver == a && d.team == t && !d.fake && d.stage >= ss::Stage::agreed && d.stage != ss::Stage::collapsed; });
        }
        { // two drivers swapped: nobody is left on the market
            ss::State st = career(seed, "haas_26", 84);
            two(st, t), two(st, u);
            race_to(st, s, 5);
            const std::string a = st.team(t)->seats[0], b = st.team(u)->seats[0];
            ss::pick_seat(st, s, t, 0, b);
            ss::pick_seat(st, s, u, 0, a);
            race_to(st, s, 24);
            swap += stories(st, a, "shown_out") + stories(st, b, "shown_out") + (st.next_grid[t][0] != b || st.next_grid[u][0] != a);
        }
        { // changed again and again: told once at most; decided at the end: told all the same
            ss::State st = career(seed, "haas_26", 84);
            two(st, t), two(st, u), two(st, "williams_26");
            race_to(st, s, 8);
            const std::string a = st.team(t)->seats[0];
            ss::pick_seat(st, s, t, 0, st.team(u)->seats[0]);
            race_to(st, s, 16);
            ss::pick_seat(st, s, t, 0, st.team("williams_26")->seats[0]);
            race_to(st, s, 24);
            twice += stories(st, a, "shown_out") > 1;
            ss::State end = career(seed, "haas_26", 84);
            two(end, t), two(end, u);
            race_to(end, s, 23);
            const std::string b = end.team(t)->seats[0];
            ss::pick_seat(end, s, t, 0, end.team(u)->seats[0]);
            race_to(end, s, 24);
            silent += stories(end, b, "shown_out") != 1;
        }
        { // the team-mate protected after his seat was given and signed: that deal ends too
            ss::State st = career(seed, "haas_26", 84);
            two(st, u);
            race_to(st, s, 6);
            const std::string x = st.team(u)->seats[0];
            ss::pick_seat(st, s, "haas_26", 1, x);
            race_to(st, s, 19);
            ss::Settings guard = s;
            guard.protect_teammate = true;
            race_to(st, guard, 20);
            ++tidy_n;
            tidy += deal_of(st, x) && deal_of(st, x)->team == "haas_26";
        }
    }
    std::printf("    late %d of %d, off %d of %d, own %d of %d, back %d of %d (%d signed), swap %d, twice %d, silent %d, protected %d of %d\n", late, late_n, off, off_n, own, own_n, back, back_n, again, swap, twice, silent, tidy, tidy_n);
    check(late_n >= 12 && late == 0, "taken back once official: nobody else loses his seat for it");
    check(off == 0, "nor when the option goes off");
    check(own == 0, "his own seat, then another's: he is let go, and it is told");
    check(back == 0 && again == 0, "a team doesn't sign back the one it lets go");
    check(swap == 0, "two drivers swapped: no story about a seat lost");
    check(twice == 0 && silent == 0, "told once, also when it is decided before the last race");
    check(tidy == 0, "a plan that falls through takes its deal with it");
}

// 1.4.3: the years of the contract he gives
void years()
{
    std::printf("manual: how long he signs for\n");
    const ss::Settings s;
    int wrong = 0, n = 0, back = 0, said = 0;
    for (uint64_t seed = 1; seed <= 12; ++seed) {
        ss::State st = career(seed, "haas_26", 84);
        race_to(st, s, static_cast<int>(seed));
        std::map<std::string, int> want;
        // from another team, from nowhere, and one whose own contract ends
        const std::string a = contracted(st, "ferrari_26"), b = contracted(st, "", 5);
        std::string freed;
        for (const ss::PickView &v : ss::pick_list(st, s, "williams_26", 0))
            if (v.state == "free" && freed.empty())
                freed = v.driver;
        const int y = 1 + static_cast<int>(seed % 3);
        if (ss::pick_seat(st, s, "ferrari_26", 1, a, y))
            want[a] = st.year + y;
        if (!freed.empty() && ss::pick_seat(st, s, "williams_26", 0, freed, 4 - y))
            want[freed] = st.year + 4 - y;
        for (const ss::Team &t : st.teams)
            for (int k = 0; k < 2; ++k)
                if (const ss::Driver *d = st.driver(t.seats[static_cast<size_t>(k)]); d && d->contract <= st.year && want.size() < 3 && !want.count(d->id) && ss::pick_seat(st, s, t.id, k, d->id, y))
                    want[d->id] = st.year + y;
        if (want.count(a)) {
            const std::string before = saved(st);
            back += ss::pick_seat(st, s, "ferrari_26", 1, a, y); // the same again: nothing
            back += !ss::pick_seat(st, s, "ferrari_26", 1, a, y % 3 + 1) || !ss::pick_seat(st, s, "ferrari_26", 1, a, y) || saved(st) != before;
        }
        ss::State copy;
        back += !ss::from_json(copy, ss::to_json(st)) || saved(copy) != saved(st) || copy.picks != st.picks;
        race_to(st, s, 24);
        for (const auto &[who, until] : want)
            for (const ss::NewsItem &x : st.news)
                said += x.kind == "official" && x.driver == who && x.until && x.until != until && x.year == st.year;
        turn(st, s, st.player_team);
        for (const auto &[who, until] : want) {
            ++n;
            if (st.driver(who)->contract != until && ++wrong < 6)
                std::printf("    seed %llu %s: %d, not %d\n", static_cast<unsigned long long>(seed), who.c_str(), st.driver(who)->contract, until);
        }
    }
    std::printf("    %d contracts\n", n);
    check(n >= 24 && wrong == 0, "each contract runs for the years he said");
    check(said == 0, "and the signing says so");
    check(back == 0, "changed and changed back, and read from a save, it is the same");
    ss::State st = career(3, "haas_26", 84);
    const std::string stays = contracted(st, "", 2), home = st.driver(stays)->team;
    ss::pick_seat(st, s, home, st.driver(stays)->seat, stays, 1);
    check(st.picks.size() == 1 && st.picks[0].until == 0, "one whose contract runs on signs nothing");
}

// 1.4.3: two drivers change places
void swaps()
{
    std::printf("manual: two change places\n");
    const ss::Settings s;
    int n = 0, wrong = 0, years_off = 0, told_twice = 0, untold = 0, alone = 0, saves = 0, let_go = 0;
    for (uint64_t seed = 1; seed <= 20; ++seed) {
        ss::State st = career(seed, "haas_26", 84);
        const int at_round = 1 + static_cast<int>(seed % 4) * 7; // also in the last races
        race_to(st, s, at_round);
        const auto g = ss::sitting_grid(st, s);
        std::string who, other;
        ss::SwapView v;
        for (const ss::Team &t : st.teams)
            for (int k = 0; k < 2 && !v.ok; ++k)
                if (t.id != "ferrari_26" && !(who = g.at(t.id)[static_cast<size_t>(k)]).empty())
                    v = ss::swap_view(st, s, "ferrari_26", 0, who);
        if (!v.ok)
            continue;
        other = v.other;
        const std::string before = saved(st);
        if (!ss::swap_seats(st, s, "ferrari_26", 0, who)) {
            ++wrong;
            continue;
        }
        ++n;
        wrong += at(st, s, "ferrari_26", 0) != who || at(st, s, v.team, v.seat) != other;
        ss::State copy;
        saves += !ss::from_json(copy, ss::to_json(st)) || saved(copy) != saved(st) || copy.picks != st.picks;
        copy = st;
        ss::unpick_seat(copy, s, v.team, v.seat);
        ss::unpick_seat(copy, s, "ferrari_26", 0);
        alone += saved(copy) != before;
        copy = st; // one goes back to the market: the other goes on by himself
        ss::unpick_seat(copy, s, v.team, v.seat);
        race_to(copy, s, 24);
        alone += copy.next_grid["ferrari_26"][0] != who && copy.next_grid["ferrari_26"][1] != who;
        race_to(st, s, 24);
        int both = 0, single = 0;
        for (const ss::NewsItem &x : st.news)
            if (x.year == st.year && x.kind == "official" && x.round >= at_round && (x.driver == who || x.driver == other) && x.to != x.from) {
                const bool pair = x.body_en.find(st.driver(who)->name) != std::string::npos && x.body_en.find(st.driver(other)->name) != std::string::npos;
                ++(pair ? both : single);
            }
        told_twice += both > 1 || (both && single);
        untold += both == 0;
        let_go += std::any_of(st.news.begin(), st.news.end(), [&](const ss::NewsItem &x) { return x.topic == "shown_out" && (x.driver == who || x.driver == other); });
        const auto t = turn(st, s, st.player_team);
        wrong += t.twice + t.holes + t.writes + t.lost != 0 || st.driver(who)->team != "ferrari_26" || st.driver(other)->team != v.team;
        years_off += st.driver(who)->contract != v.until || st.driver(other)->contract != v.other_until;
    }
    std::printf("    %d swaps: %d wrong, %d contracts, %d told twice, %d not told as one, %d alone, %d saves, %d let go\n", n, wrong, years_off, told_twice, untold, alone, saves, let_go);
    check(n >= 15 && wrong == 0, "each one ends in the other's seat");
    check(years_off == 0, "with the years he had");
    check(told_twice == 0 && untold == 0, "it is told once, as an exchange");
    check(alone == 0, "undone, nothing has happened; and one of them alone goes on");
    check(saves == 0, "the save keeps the two together");
    check(let_go == 0, "nobody is let go for it");
    ss::State st = career(5, "haas_26", 84);
    race_to(st, s, 4);
    const std::string mate = st.team("haas_26")->seats[1];
    check(!ss::swap_view(st, s, "haas_26", 0, contracted(st, "haas_26")).ok && !ss::swap_view(st, s, "ferrari_26", 0, st.player).ok, "never the player's seat");
    ss::Settings guard = s;
    guard.protect_teammate = true;
    check(!ss::swap_view(st, guard, "ferrari_26", 0, mate).ok, "nor a protected team-mate's");
    check(!ss::swap_view(st, s, "ferrari_26", 0, st.team("ferrari_26")->seats[1]).ok, "nor within a team");
}

// 1.4.3: contracts made longer
void renewed()
{
    std::printf("manual: contracts made longer\n");
    const ss::Settings s;
    int n = 0, wrong = 0, undone = 0, untold = 0, left = 0, seasons = 0, saves = 0, ended = 0;
    for (uint64_t seed = 1; seed <= 24; ++seed) {
        ss::State st = career(seed, "haas_26", 84);
        race_to(st, s, 2 + static_cast<int>(seed % 5) * 3);
        std::string who;
        for (const ss::Team &t : st.teams)
            for (const std::string &x : t.seats)
                if (const ss::RenewView v = ss::renew_view(st, s, x); v.state == "can" && who.empty() && (st.driver(x)->contract > st.year) == (seed % 4 != 0))
                    who = x;
        if (who.empty())
            continue;
        ss::Driver *d = st.driver(who);
        d->clause_rank = d->contract > st.year ? 1 : 0; // the first one lets him go
        if (d->contract > st.year)
            d->wants_out = seed % 3 == 0;
        const std::string before = saved(st), team = d->team;
        const ss::RenewView v = ss::renew_view(st, s, who);
        const bool runs = d->contract > st.year;
        if (!ss::renew(st, s, who, v.most)) {
            ++wrong;
            continue;
        }
        ++n;
        const int until = v.from + v.most;
        const ss::RenewView now = ss::renew_view(st, s, who);
        wrong += now.until != until || now.from != v.from || now.state != "can" || at(st, s, team, d->seat) != who;
        ss::State copy;
        saves += !ss::from_json(copy, ss::to_json(st)) || saved(copy) != saved(st) || copy.renewals != st.renewals;
        copy = st;
        undone += !ss::unrenew(copy, s, who) || saved(copy) != before;
        copy = st; // told, and taken back later: the contract he had
        race_to(copy, s, std::min(24, copy.round + 2));
        if (!copy.finalised && runs)
            undone += !ss::unrenew(copy, s, who) || copy.driver(who)->contract != v.from;
        // nobody takes him while it runs, whatever happens around him
        for (int year = st.year; st.year < until; ++seasons) {
            race_to(st, s, 24);
            if (st.year == year)
                untold += std::none_of(st.news.begin(), st.news.end(), [&](const ss::NewsItem &x) { return x.driver == who && x.kind == "official" && x.until == until; });
            turn(st, s, st.player_team);
            const ss::Driver *x = st.driver(who);
            if (x->retired || std::any_of(st.history.begin(), st.history.end(), [&](const ss::Move &m) { return m.driver == who && (m.kind == "sacking" || m.kind == "sacked"); }))
                break; // he stops, or his team lets him go
            if (st.year <= until && x->contract < until && (x->team == team || x->team.empty()))
                break; // his team ended it early
            if (st.year <= until && x->team != team && ++left < 6)
                std::printf("    seed %llu %s left %s for %s in %d (%d)\n", static_cast<unsigned long long>(seed), who.c_str(), team.c_str(), x->team.c_str(), st.year, until);
            d = st.driver(who);
            d->clause_rank = 1;
        }
        ended += std::any_of(st.renewals.begin(), st.renewals.end(), [&](const ss::Renewal &x) { return x.until < st.year; });
    }
    std::printf("    %d renewed, %d seasons: %d wrong, %d not undone, %d not told, %d left, %d saves, %d kept too long\n", n, seasons, wrong, undone, untold, left, saves, ended);
    check(n >= 18 && wrong == 0, "his contract is the longer one at once");
    check(undone == 0, "taken back, he has the one he had, his way out and his mood included");
    check(untold == 0, "it is told at the next race");
    check(left == 0, "nobody takes him while it runs");
    check(saves == 0 && ended == 0, "the save keeps it, and it is forgotten when it ends");
    { // given to another team afterwards, and his seat to somebody else
        ss::State st = career(6, "haas_26", 84);
        race_to(st, s, 5);
        const std::string who = contracted(st, "ferrari_26"), third = contracted(st, "ferrari_26", 3), home = st.driver(who)->team;
        const int had = st.driver(who)->contract;
        ss::renew(st, s, who, 1);
        ss::pick_seat(st, s, "ferrari_26", 0, who);
        check(st.renewals.empty() && st.driver(who)->contract == had && ss::renew_view(st, s, who).state == "given", "given another seat, the longer contract goes");
        ss::unpick_seat(st, s, "ferrari_26", 0);
        ss::renew(st, s, who, 1);
        ss::pick_seat(st, s, home, st.driver(who)->seat, third);
        check(st.renewals.empty() && ss::renew_view(st, s, who).state == "gone", "and with his seat given to somebody else");
        ss::drop_picks(st, s);
        ss::renew(st, s, who, 1);
        ss::drop_picks(st, s);
        check(st.renewals.empty() && st.driver(who)->contract == had, "with the option off, too");
        check(!ss::renew(st, s, st.player, 1) && !ss::renew(st, s, "nobody", 1), "never the player");
    }
}

// 1.4.3: what its review found (28 Dec)
void renewed_reviewed()
{
    std::printf("manual: longer contracts, reviewed\n");
    const ss::Settings s;
    int n = 0, lost = 0, other = 0, refused = 0;
    for (uint64_t seed = 1; seed <= 120; ++seed) { // whoever comes to the other car, he keeps his and his years
        ss::State st = career(seed, seed % 2 ? "haas_26" : "williams_26", 84);
        race_to(st, s, 3 + static_cast<int>(seed % 7) * 3);
        std::vector<std::string> can;
        for (const ss::Team &t : st.teams)
            for (const std::string &x : t.seats)
                if (const ss::RenewView v = ss::renew_view(st, s, x); v.state == "can" && v.from > st.year)
                    can.push_back(x);
                else
                    refused += v.state == "taken" || v.state == "renewed";
        if (can.empty())
            continue;
        const std::string who = can[seed * 7 % can.size()], team = st.driver(who)->team;
        if (seed % 3 == 0)
            st.driver(who)->wants_out = true;
        const ss::RenewView v = ss::renew_view(st, s, who);
        if (!ss::renew(st, s, who, v.most))
            continue;
        ++n;
        race_to(st, s, 24);
        const auto t = turn(st, s, st.player_team);
        const bool here = st.driver(who)->team == team;
        if (!here && ++lost < 5)
            std::printf("    seed %llu %s left %s for %s\n", static_cast<unsigned long long>(seed), who.c_str(), team.c_str(), st.driver(who)->team.c_str());
        other += here && st.driver(who)->contract != v.from + v.most;
        lost += t.twice + t.holes + t.writes + t.lost;
    }
    std::printf("    %d renewed: %d lost, %d with other years, %d not to be renewed\n", n, lost, other, refused);
    check(n > 90 && lost == 0, "he keeps his seat, whoever comes to the other car");
    check(other == 0, "and the years he was given");
    auto at_five = [&](uint64_t seed = 6) {
        ss::State st = career(seed, "haas_26", 84);
        race_to(st, s, 5);
        return st;
    };
    { // the market's own renewal, and two newcomers announced
        ss::State st = at_five();
        const std::string who = contracted(st, "ferrari_26"), team = st.driver(who)->team;
        ss::State own = st;
        put_deal(own, who, team, ss::Stage::official);
        own.deals.back().kind = "renewal";
        check(ss::renew_view(own, s, who).state == "renewed" && !ss::renew(own, s, who, 1), "renewed by the market already: not again");
        st.driver(who)->wants_out = true;
        put_deal(st, contracted(st, team, 4), team, ss::Stage::official);
        put_deal(st, contracted(st, team, 6), team, ss::Stage::official);
        check(ss::renew_view(st, s, who).state == "taken", "nor with two others announced for his team");
    }
    { // the seat that waits for the player, and an offer of theirs that would fall
        int ok = 0, seats = 0, costs = 0, offers = 0;
        for (uint64_t seed = 1; seed <= 12; ++seed) {
            ss::State st = career(seed, "haas_26", 85);
            const int id = with_offer(st, s, "ferrari_26");
            for (const std::string &x : st.team("ferrari_26")->seats)
                if (ss::renew_view(st, s, x).state == "can") {
                    ++offers;
                    ss::State then = st;
                    ss::renew(then, s, x, 1);
                    race_to(then, s, then.round + 1);
                    const bool open = std::any_of(then.me.offers.begin(), then.me.offers.end(), [&](const ss::Offer &o) { return o.id == id && o.state == "open"; });
                    costs += ss::renew_costs(st, s, x) && open;
                }
            if (!ss::answer_offer(st, s, id, ss::OfferAct::accept))
                continue;
            for (const std::string &x : st.team("ferrari_26")->seats)
                if (const ss::RenewView v = ss::renew_view(st, s, x); v.state == "yours") {
                    ++seats;
                    ok += !ss::renew(st, s, x, 1);
                }
        }
        check(seats > 0 && ok == seats, "the seat that waits for the player isn't given away");
        check(offers > 0 && costs == 0, "it says when their offer to him goes with it");
    }
    { // both cars of a team given, each the other's
        ss::State st = at_five();
        const std::string a = st.team("ferrari_26")->seats[0], c = st.team("ferrari_26")->seats[1];
        st.driver(a)->contract = st.driver(c)->contract = st.year;
        std::erase_if(st.deals, [&](const ss::Deal &d) { return d.driver == a || d.driver == c || d.team == "ferrari_26"; });
        ss::pick_seat(st, s, "ferrari_26", 0, c, 1);
        ss::pick_seat(st, s, "ferrari_26", 1, a, 1);
        check(ss::renew(st, s, a, 3) && st.picks.size() == 2 && at(st, s, "ferrari_26", 0) == c && at(st, s, "ferrari_26", 1) == a, "renewed in the car he has been given, not in the other one's");
    }
    { // a swap that takes one of them home: the other doesn't wait for him
        int waits = 0, k = 0;
        for (uint64_t seed = 1; seed <= 12; ++seed) {
            ss::State st = at_five(seed);
            const std::string x = contracted(st, "ferrari_26"), home = st.driver(x)->team, y = contracted(st, home, 5);
            const int seat = st.driver(x)->seat;
            if (!ss::pick_seat(st, s, st.driver(y)->team == "williams_26" ? "ferrari_26" : "williams_26", 0, x) || !ss::pick_seat(st, s, home, seat, y) || !ss::swap_seats(st, s, home, seat, x))
                continue;
            ++k;
            race_to(st, s, 23);
            const ss::Deal *d = deal_of(st, y);
            waits += !d || d->stage != ss::Stage::official;
        }
        check(k > 6 && waits == 0, "a swap that takes one home doesn't hold the other back");
    }
    { // two teams of a family
        int moved = 0;
        for (uint64_t seed = 1; seed <= 60; ++seed) {
            ss::Settings wild = s;
            wild.intensity = ss::Intensity::chaos;
            ss::State st = career(seed, "haas_26", 84);
            race_to(st, wild, 4);
            const std::string who = st.team("redbull_26")->seats[1];
            st.driver(who)->contract = st.year + 1;
            const ss::RenewView v = ss::renew_view(st, wild, who);
            if (v.state != "can" || !ss::renew(st, wild, who, 2))
                continue;
            for (int r = 5; r < 20; ++r) {
                st.driver(who)->form = -0.4f;
                race_to(st, wild, r);
                moved += st.driver(who)->team != "redbull_26";
            }
        }
        check(moved == 0, "its sister team doesn't take him either");
    }
    { // renewed again a season later, and taken back
        ss::State st = at_five();
        const std::string who = contracted(st, "ferrari_26");
        ss::renew(st, s, who, 1);
        const int until = st.driver(who)->contract;
        race_to(st, s, 24);
        turn(st, s, st.player_team);
        const std::string before = saved(st);
        const bool again = ss::renew(st, s, who, 1);
        check(again && ss::unrenew(st, s, who) && st.driver(who)->contract == until && saved(st) == before, "one on top of an older one, taken back: the older one holds him still");
    }
    { // a seat given and taken back in between
        ss::State st = at_five();
        const std::string who = contracted(st, "ferrari_26"), third = contracted(st, "ferrari_26", 3), home = st.driver(who)->team;
        ss::renew(st, s, who, 1);
        race_to(st, s, 6);
        const std::string before = saved(st);
        ss::pick_seat(st, s, "ferrari_26", 0, who);
        ss::State copy;
        const bool kept = ss::from_json(copy, ss::to_json(st)) && copy.picks == st.picks && saved(copy) == saved(st);
        ss::unpick_seat(st, s, "ferrari_26", 0);
        check(kept && saved(st) == before, "given another seat and taken back: his longer contract is there again");
        ss::pick_seat(st, s, home, st.driver(who)->seat, third);
        ss::pick_seat(st, s, home, st.driver(who)->seat, contracted(st, home, 5));
        ss::unpick_seat(st, s, home, st.driver(who)->seat);
        check(saved(st) == before, "the same when his seat was given to two others in turn");
        ss::SwapView v = ss::swap_view(st, s, "ferrari_26", 0, who);
        if (v.ok && ss::swap_seats(st, s, "ferrari_26", 0, who)) {
            ss::unpick_seat(st, s, v.team, v.seat);
            ss::unpick_seat(st, s, "ferrari_26", 0);
        }
        check(v.ok && saved(st) == before, "and after a swap");
        const int next = st.next_news_id;
        ss::drop_picks(st, s);
        check(st.renewals.empty() && std::any_of(st.news.begin(), st.news.end(), [&](const ss::NewsItem &x) { return x.id >= next && x.driver == who; }), "with the option off, what was announced isn't undone in silence");
    }
    { // his own seat with new years, announced: it can still be taken back
        int done = 0, back = 0;
        for (uint64_t seed = 1; seed <= 24; ++seed) {
            ss::State st = career(seed, "haas_26", 84);
            race_to(st, s, 8);
            std::string who;
            for (const ss::Team &t : st.teams)
                for (const std::string &x : t.seats)
                    if (const ss::RenewView v = ss::renew_view(st, s, x); who.empty() && v.state == "can" && v.from <= st.year)
                        who = x;
            if (who.empty() || !ss::renew(st, s, who, 2))
                continue;
            race_to(st, s, 22);
            const ss::RenewView v = ss::renew_view(st, s, who);
            if (v.state != "done")
                continue;
            ++done;
            back += v.until == st.year + 2 && ss::unrenew(st, s, who) && !deal_of(st, who);
        }
        check(done > 8 && back == done, "announced with the years he said, it can be taken back until the last race");
    }
    { // the years he had said, in a swap
        ss::State st = at_five();
        const std::string who = contracted(st, "ferrari_26");
        const int until = st.year + (ss::market_years(st, s, who) % 3 + 1);
        ss::pick_seat(st, s, "williams_26", 0, who, until - st.year);
        const ss::SwapView v = ss::swap_view(st, s, "ferrari_26", 0, who);
        check(v.ok && v.until == until, "a swap keeps the years he had said");
    }
}

// many careers with seats given and taken back at random, every kind of driver, three seasons each
void many()
{
    std::printf("manual: hands everywhere\n");
    int twice = 0, holes = 0, writes = 0, lost = 0, missed = 0, given = 0, saves = 0, doubled = 0, seasons = 0, empty = 0;
    for (uint64_t seed = 1; seed <= 40; ++seed) {
        ss::Settings s;
        s.intensity = static_cast<ss::Intensity>(seed % 3);
        s.protect_teammate = seed % 7 == 0;
        const std::string team = offers_test::kTeams[seed % 4];
        ss::State st = career(seed, team, seed % 2 ? 84.0f : 0.0f);
        uint64_t x = seed * 7919;
        auto roll = [&](size_t n) { x = x * 6364136223846793005ull + 1442695040888963407ull; return static_cast<size_t>((x >> 33) % n); };
        for (int season = 0; season < 3; ++season, ++seasons) {
            while (!st.finalised) {
                for (size_t i = roll(season == 2 ? 6 : 3); i > 0; --i) {
                    const ss::Team &t = st.teams[roll(st.teams.size())];
                    const int seat = static_cast<int>(roll(2));
                    if (roll(4) == 0) {
                        ss::unpick_seat(st, s, t.id, seat);
                        continue;
                    }
                    const auto list = ss::pick_list(st, s, t.id, seat);
                    if (list.empty())
                        continue;
                    const std::string who = list[roll(list.size())].driver;
                    if (roll(5) == 0) { // 1.4.3
                        ss::swap_seats(st, s, t.id, seat, who);
                        continue;
                    }
                    if (roll(5) == 0) {
                        const std::string &x = t.seats[roll(2)];
                        roll(3) ? ss::renew(st, s, x, 1 + static_cast<int>(roll(3))) : ss::unrenew(st, s, x);
                        continue;
                    }
                    if (ss::pick_seat(st, s, t.id, seat, who, static_cast<int>(roll(4)))) {
                        ++given;
                        missed += at(st, s, t.id, seat) != who;
                    }
                }
                std::map<std::string, int> cars;
                for (const auto &[id, pair] : ss::projected_grid(st, s))
                    for (const std::string &who : pair)
                        doubled += !who.empty() && ++cars[who] == 2;
                if (roll(5) == 0) {
                    ss::State copy;
                    saves += !ss::from_json(copy, ss::to_json(st)) || saved(copy) != saved(st);
                }
                for (const ss::Offer &o : std::vector<ss::Offer>(st.me.offers))
                    if (o.state == "open" && roll(3) == 0)
                        ss::answer_offer(st, s, o.id, ss::OfferAct::accept);
                ss::complete_round(st, s, st.round + 1 + static_cast<int>(roll(6) == 0), 24);
            }
            for (const ss::Pick &p : st.picks)
                if (st.next_grid[p.team][0] != p.driver && st.next_grid[p.team][1] != p.driver) {
                    ++missed;
                    std::printf("    seed %llu %s: %s wanted, %s %s, player to %s\n", static_cast<unsigned long long>(seed), p.team.c_str(), p.driver.c_str(), st.next_grid[p.team][0].c_str(), st.next_grid[p.team][1].c_str(), st.player_deal() ? st.player_deal()->team.c_str() : "-");
                }
            for (const ss::Team &t : st.teams)
                if (t.active)
                    empty += st.next_grid[t.id][0].empty() + st.next_grid[t.id][1].empty();
            const auto t = turn(st, s, st.player_team, static_cast<size_t>(st.driver(st.player)->seat));
            twice += t.twice, holes += t.holes, writes += t.writes, lost += t.lost;
            st.me.contract_read = st.season_index;
        }
    }
    std::printf("    %d seasons, %d seats given: %d not kept, %d empty, %d twice, %d holes, %d writes, %d lost, %d doubled, %d saves\n", seasons, given, missed, empty, twice, holes, writes, lost, doubled, saves);
    check(given > 1000 && missed == 0, "every seat given is kept");
    check(twice == 0 && holes == 0 && doubled == 0 && empty == 0, "nobody in two cars, no car empty");
    check(writes == 0 && lost == 0, "the player's own seat is never written");
    check(saves == 0, "every save reads back the same");
}

// after 1.4.2: a deal whose driver is gone from the career (old saves had some), and seats taken back around it
void orphans()
{
    std::printf("manual: deals of drivers who are gone\n");
    const ss::Settings s;
    int wrong = 0, kept = 0, back = 0, n = 0;
    for (uint64_t seed = 1; seed <= 6; ++seed) {
        ss::State st = career(seed, "haas_26", 84);
        race_to(st, s, 8);
        for (const char *team : {"williams_26", "ferrari_26"}) {
            const std::string x = contracted(st, team), y = contracted(st, team, 1);
            // their two seats are open, and three drivers have agreed to come: two of them don't exist
            for (const std::string &who : st.team(team)->seats)
                if (ss::Driver *d = st.driver(who))
                    d->contract = st.year;
            std::erase_if(st.deals, [&](const ss::Deal &d) { return d.team == team || d.driver == x || d.driver == y; });
            put_deal(st, "gone_driver", team, ss::Stage::agreed);
            put_deal(st, x, team, ss::Stage::agreed);
            put_deal(st, "gone_too", team, ss::Stage::agreed);
            ss::State copy; // read back, those two are out and the third is as he was
            const bool read = ss::from_json(copy, ss::to_json(st));
            kept += !read || deal_of(copy, "gone_driver") || deal_of(copy, "gone_too") || !deal_of(copy, x);
            ss::pick_seat(st, s, team, 0, y);
            ss::unpick_seat(st, s, team, 0); // here it crashed
            ++n;
            back += ss::projected_grid(st, s)[team][0] == y;
            wrong += !deal_of(st, x); // the real one doesn't give way to them
        }
        race_to(st, s, 12);
    }
    check(n == 12 && back == 0, "a seat is taken back with a deal of a driver who is gone");
    check(wrong == 0, "and the deals of the others stand");
    check(kept == 0, "a save drops the deals of drivers who are gone, and only those");
}

// on and with nothing given, the market is the one it was
void quiet()
{
    std::printf("manual: untouched\n");
    int differ = 0;
    for (uint64_t seed = 1; seed <= 8; ++seed) {
        ss::Settings on, off;
        off.manual = false;
        ss::State a = career(seed, "haas_26", 84), b = career(seed, "haas_26", 84);
        race_to(a, on, 24);
        race_to(b, off, 24);
        ss::start_new_season(a, on, nullptr);
        ss::start_new_season(b, off, nullptr);
        differ += saved(a) != saved(b);
    }
    check(differ == 0, "with nothing given, the same market to the last draw");
}

} // namespace manual_test

void manual_tests()
{
    manual_test::one_by_one();
    manual_test::reviewed();
    manual_test::orphans();
    manual_test::years();
    manual_test::swaps();
    manual_test::renewed();
    manual_test::renewed_reviewed();
    manual_test::many();
    manual_test::quiet();
}
