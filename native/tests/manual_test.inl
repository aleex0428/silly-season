// 1.4.2: signings by hand (manual.inl). Included by pieces_test.cpp.
namespace manual_test {

using offers_test::race_to;
using offers_test::told;
using offers_test::told_topic;
using offers_test::turn;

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
                    if (ss::pick_seat(st, s, t.id, seat, who)) {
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
    manual_test::many();
    manual_test::quiet();
}
