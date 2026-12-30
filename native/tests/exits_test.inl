// 1.4.5: who stops and who goes on, by hand (exits.inl). Included by pieces_test.cpp.
namespace exits_test {

using manual_test::at;
using manual_test::contracted;
using manual_test::deal_of;
using manual_test::put_deal;
using manual_test::saved;
using manual_test::seats_of;
using offers_test::race_to;
using offers_test::turn;

int stories(const ss::State &st, const std::string &driver, const char *kind, const char *topic = "")
{
    return static_cast<int>(std::count_if(st.news.begin(), st.news.end(), [&](const ss::NewsItem &n) { return n.year == st.year && n.driver == driver && n.kind == kind && n.topic == topic; }));
}
// somebody who has announced that he stops
std::string stopping(const ss::State &st, const ss::Settings &s, const char *state = "stop")
{
    for (const ss::Team &t : st.teams)
        for (const std::string &who : t.seats)
            if (const ss::Driver *d = st.driver(who); d && d->retiring && ss::renew_view(st, s, who).state == state)
                return who;
    return {};
}
bool reads_back(const ss::State &st)
{
    ss::State copy;
    return ss::from_json(copy, ss::to_json(st)) && saved(copy) == saved(st) && copy.exits == st.exits;
}

void stops()
{
    std::printf("exits: told to stop\n");
    const ss::Settings s;
    int n = 0, undone = 0, saves = 0, early = 0, untold = 0, stays = 0, empty = 0, moves = 0, back = 0, goodbye = 0;
    for (uint64_t seed = 1; seed <= 24; ++seed) {
        ss::State st = career(seed, "haas_26", 84);
        race_to(st, s, 1 + static_cast<int>(seed % 8) * 3);
        if (st.finalised)
            continue;
        const std::string who = contracted(st, "none", seed % 9), team = who.empty() ? std::string() : st.driver(who)->team;
        if (who.empty())
            continue;
        if (seed % 4 == 0) { // he had signed for another
            std::erase_if(st.deals, [&](const ss::Deal &d) { return d.driver == who; });
            put_deal(st, who, team == "ferrari_26" ? "mclaren_26" : "ferrari_26", ss::Stage::official);
        } else if (seed % 4 == 1) {
            ss::renew(st, s, who, 1);
        } else if (seed % 4 == 2) {
            ss::pick_seat(st, s, team == "ferrari_26" ? "mclaren_26" : "ferrari_26", 1, who, 2);
        }
        const std::string before = saved(st);
        if (!ss::renew_view(st, s, who).can_stop || !ss::stop_driver(st, s, who))
            continue;
        ++n;
        early += stories(st, who, "retirement") || seats_of(ss::projected_grid(st, s), who) || !ss::renew_view(st, s, who).stops || deal_of(st, who);
        saves += !reads_back(st);
        ss::State copy = st;
        undone += !ss::keep_driver(copy, s, who) || saved(copy) != before;
        race_to(st, s, st.round + 1);
        untold += stories(st, who, "retirement") != 1 || !reads_back(st);
        race_to(st, s, 24);
        untold += stories(st, who, "retirement") != 1;
        goodbye += stories(st, who, "farewell") != 1;
        stays += seats_of(st.next_grid, who);
        for (const ss::Team &t : st.teams)
            if (t.active)
                empty += st.next_grid[t.id][0].empty() + st.next_grid[t.id][1].empty();
        const int since = std::find_if(st.news.begin(), st.news.end(), [&](const ss::NewsItem &x) { return x.driver == who && x.kind == "retirement"; })->id;
        untold += std::any_of(st.news.begin(), st.news.end(), [&](const ss::NewsItem &x) { return x.id > since && x.driver == who && (x.kind == "rumour" || x.kind == "talks" || x.kind == "official"); });
        moves += std::none_of(st.history.begin(), st.history.end(), [&](const ss::Move &m) { return m.driver == who && m.kind == "retirement" && m.from == team; });
        turn(st, s, st.player_team);
        back += !st.driver(who)->retired || !st.exits.empty() || !st.driver(who)->team.empty();
        race_to(st, s, 24);
        back += seats_of(st.next_grid, who) + (st.driver(who)->retired ? 0 : 1);
    }
    std::printf("    %d stop: %d too early, %d not undone, %d saves, %d not told, %d without a farewell, %d still there, %d empty, %d moves, %d back\n", n, early, undone, saves, untold, goodbye, stays, empty, moves, back);
    check(n >= 18 && early == 0, "from that moment he has no seat, and nobody has heard");
    check(undone == 0, "let alone in the same visit, nothing has happened: his deal, his seat and his contract are there");
    check(untold == 0 && goodbye == 0, "it is told once at the next race, nobody links him with a team any more, and he says goodbye at the last one");
    check(stays == 0 && empty == 0 && moves == 0, "his seat goes to somebody else");
    check(back == 0, "the season after he is gone for good");
    check(saves == 0, "the save keeps it");
}

void goes_on_again()
{
    std::printf("exits: told to stop, and to go on\n");
    const ss::Settings s;
    int n = 0, wrong = 0, story = 0, gone = 0;
    for (uint64_t seed = 1; seed <= 24; ++seed) {
        ss::State st = career(seed, "haas_26", 84);
        race_to(st, s, 2 + static_cast<int>(seed % 6) * 3);
        std::string who = contracted(st, "none", seed % 9);
        if (seed % 3 == 0) // out of contract
            for (const ss::Team &t : st.teams)
                for (const std::string &x : t.seats)
                    if (const ss::Driver *d = st.driver(x); d && t.active && d->contract == st.year && t.id != st.player_team && !d->retiring)
                        who = x;
        if (who.empty())
            continue;
        const std::string team = st.driver(who)->team;
        const int had = st.driver(who)->contract;
        if (!ss::stop_driver(st, s, who))
            continue;
        race_to(st, s, std::min(23, st.round + 1 + static_cast<int>(seed % 4)));
        const ss::RenewView v = ss::renew_view(st, s, who);
        if (v.state != "stop") {
            ++wrong; // the market doesn't sack him either
            continue;
        }
        ++n;
        wrong += v.until != std::max(had, st.year + 1) || !ss::keep_driver(st, s, who) || st.driver(who)->retiring || seats_of(ss::projected_grid(st, s), who) != 1;
        ss::State again = st; // and he stops after all: nobody has heard that he went on
        wrong += !ss::stop_driver(again, s, who) || !again.driver(who)->retiring;
        race_to(again, s, 24);
        story += stories(again, who, "retirement") != 1 || stories(again, who, "official", "goes_on") != 0;
        gone += seats_of(again.next_grid, who);
        race_to(st, s, st.round + 1);
        story += stories(st, who, "official", "goes_on") != 1;
        race_to(st, s, 24);
        gone += st.driver(who)->retiring && st.driver(who)->exit_reason != "no_seat"; // from here on he is one more for the market
        again = st;
        turn(st, s, st.player_team);
        gone += !st.exits.empty();
    }
    std::printf("    %d go on: %d wrong, %d stories, %d gone\n", n, wrong, story, gone);
    check(n >= 18 && wrong == 0, "he has his seat and his contract again");
    check(story == 0, "it is told once, and only what the paddock had heard");
    check(gone == 0, "and he doesn't think of it again that season");
}

void talked()
{
    std::printf("exits: one more year\n");
    const ss::Settings s;
    int n = 0, wrong = 0, undone = 0, saves = 0, story = 0, out = 0, years = 0, elsewhere = 0, again = 0, stopped = 0, late = 0, quiet = 0;
    for (uint64_t seed = 1; seed <= 80; ++seed) {
        ss::State st = career(seed, "haas_26", 84);
        race_to(st, s, 12 + static_cast<int>(seed % 11));
        const std::string who = stopping(st, s);
        if (who.empty())
            continue;
        ++n;
        const std::string team = st.driver(who)->team, before = saved(st);
        const int seat = st.driver(who)->seat, had = st.driver(who)->contract;
        const ss::RenewView v = ss::renew_view(st, s, who);
        wrong += v.until != st.year + 1 || !ss::keep_driver(st, s, who) || ss::renew_view(st, s, who).state != "stays" || st.driver(who)->contract != st.year + 1 || seats_of(ss::projected_grid(st, s), who) != 1;
        saves += !reads_back(st);
        ss::State copy = st;
        undone += !ss::stop_driver(copy, s, who) || saved(copy) != before;
        // no other seat, and no more years
        const std::string other = team == "ferrari_26" ? "mclaren_26" : "ferrari_26";
        elsewhere += ss::pick_seat(copy = st, s, other, 0, who) || ss::renew(copy, s, who, 2) || ss::unrenew(copy, s, who) || ss::pick_view(st, s, other, 0, who).state != "last";
        copy = st; // his seat to somebody else: he stops
        const std::string third = contracted(st, team, 4);
        const ss::Pick *p = ss::pick_for(st, who);
        ss::pick_seat(copy, s, team, p->seat, third);
        stopped += !copy.driver(who)->retiring || !copy.exits.empty() || copy.driver(who)->contract != had || stories(copy, who, "retirement") > stories(st, who, "retirement");
        copy = st; // the option off
        ss::drop_picks(copy, s);
        stopped += !copy.driver(who)->retiring || !copy.exits.empty() || !copy.renewals.empty();
        copy = st; // told, and taken back
        race_to(copy, s, std::min(23, copy.round + 1));
        if (copy.round > st.round) {
            story += stories(copy, who, "official", "goes_on") != 1 || stories(copy, who, "official") != 0;
            const int told = stories(copy, who, "retirement");
            late += !ss::stop_driver(copy, s, who) || !copy.driver(who)->retiring || stories(copy, who, "retirement") != told + 1;
            race_to(copy, s, 24);
            late += seats_of(copy.next_grid, who);
        }
        race_to(st, s, 24);
        out += st.next_grid[team][0] != who && st.next_grid[team][1] != who;
        story += stories(st, who, "rumour") > 0 && std::find_if(st.news.rbegin(), st.news.rend(), [&](const ss::NewsItem &x) { return x.driver == who && x.kind == "rumour"; })->id >
                 std::find_if(st.news.begin(), st.news.end(), [&](const ss::NewsItem &x) { return x.driver == who && x.topic == "goes_on"; })->id;
        story += stories(st, who, "farewell");
        turn(st, s, st.player_team);
        const ss::Driver *d = st.driver(who);
        years += d->team != team || d->contract != st.year || d->retired || d->retiring || !st.exits.empty();
        quiet += !reads_back(st);
        race_to(st, s, 20); // and the season after he can say it again
        again += st.driver(who)->retiring && ss::renew_view(st, s, who).state == "stop";
        (void)seat;
    }
    std::printf("    %d talked round: %d wrong, %d not undone, %d saves, %d other seats, %d not stopped, %d stories, %d late, %d out, %d years, %d after\n", n, wrong, undone, saves + quiet, elsewhere, stopped, story, late, out, years, again);
    check(n >= 15 && wrong == 0, "who had announced it goes on for one more year in his team");
    check(undone == 0, "taken back in the same visit, nothing has happened");
    check(elsewhere == 0, "that year is in his team, and only one");
    check(stopped == 0, "without his seat, or with the option off, he stops as he had said");
    check(story == 0, "it is told as a change of mind, once, and there is no farewell");
    check(late == 0, "told and taken back, he stops and it is told");
    check(out == 0 && years == 0, "the season after he races there, with his contract until its end");
    check(saves + quiet == 0, "the save keeps it");
    check(again > 0 && again < n, "some announce it again the year after, and can be talked round again");
}

// what its review found (30 Dec)
void reviewed()
{
    std::printf("exits: reviewed\n");
    const ss::Settings s;
    int n = 0, lost = 0, early = 0, back = 0, lies = 0, silent = 0, hidden = 0, moved = 0, unsaid = 0, off = 0, talked = 0;
    for (uint64_t seed = 1; seed <= 30; ++seed) {
        { // renewed two seasons in a row
            ss::State st = career(seed, "haas_26", 84);
            race_to(st, s, 4);
            const std::string who = contracted(st, "none", seed % 7);
            if (who.empty() || !ss::renew(st, s, who, 1))
                continue;
            race_to(st, s, 24);
            turn(st, s, st.player_team);
            race_to(st, s, 3);
            if (ss::renew(st, s, who, 1)) {
                ++n;
                const std::string before = saved(st);
                ss::stop_driver(st, s, who);
                ss::keep_driver(st, s, who);
                lost += saved(st) != before;
            }
        }
        ss::State st = career(seed, "haas_26", 84);
        race_to(st, s, 3 + static_cast<int>(seed % 15));
        const std::string who = contracted(st, "ferrari_26", seed % 5), third = contracted(st, "ferrari_26", 6);
        if (who.empty() || third.empty() || who == third)
            continue;
        const std::string team = st.driver(who)->team;
        { // with a seat elsewhere, and people coming to his
            ss::State a = st;
            ss::pick_seat(a, s, "ferrari_26", 0, who);
            const int seat = 1 - a.driver(who)->seat;
            for (const std::string &x : a.team(team)->seats)
                if (x != who && a.driver(x))
                    a.driver(x)->contract = a.year;
            put_deal(a, third, team, ss::Stage::agreed);
            put_deal(a, contracted(a, team, 9), team, ss::Stage::agreed);
            const size_t told = a.news.size(), deals = a.deals.size();
            ss::stop_driver(a, s, who);
            early += a.news.size() != told;
            ss::keep_driver(a, s, who);
            back += a.news.size() != told || a.deals.size() != deals || std::count_if(a.deals.begin(), a.deals.end(), [](const ss::Deal &d) { return d.stage == ss::Stage::collapsed; }) != std::count_if(st.deals.begin(), st.deals.end(), [](const ss::Deal &d) { return d.stage == ss::Stage::collapsed; });
            (void)seat;
        }
        ss::stop_driver(st, s, who);
        race_to(st, s, st.round + 1);
        if (st.finalised || !ss::keep_driver(st, s, who))
            continue;
        ++moved;
        { // he goes on, and to another team
            ss::State a = st;
            ss::pick_seat(a, s, "ferrari_26", 1, who);
            race_to(a, s, a.round + 1);
            lies += stories(a, who, "official", "goes_on");
            unsaid += std::none_of(a.news.begin(), a.news.end(), [&](const ss::NewsItem &x) { return x.driver == who && x.round == a.round && x.kind == "collapse"; });
        }
        { // his seat is somebody else's, seen from his page: nothing changes
            ss::State a = st;
            const int k = a.driver(who)->seat;
            ss::pick_seat(a, s, team, k, third);
            race_to(a, s, a.round + 1);
            lies += stories(a, who, "official", "goes_on") && at(a, s, team, 0) != who && at(a, s, team, 1) != who; // his team-mate in his car: he has the other
            const std::string was = ss::renew_view(a, s, who).state;
            if (ss::stop_driver(a, s, who) && !a.finalised) {
                hidden += ss::renew_view(a, s, who).state != was;
                ss::keep_driver(a, s, who);
                hidden += ss::renew_view(a, s, who).state != was;
            }
        }
    }
    for (uint64_t seed = 1; seed <= 20; ++seed) {
        ss::State st = career(seed, "haas_26", 84);
        race_to(st, s, 13);
        { // the season ends with the last race not taken: it is told before the farewells
            ss::State a = st;
            const std::string who = contracted(a, "none", seed % 5);
            if (!who.empty() && ss::stop_driver(a, s, who)) {
                a.round = a.rounds;
                ss::finalise_season(a, s);
                silent += stories(a, who, "retirement") != 1 || stories(a, who, "farewell") != 1;
            }
        }
        const std::string who = stopping(st, s);
        if (who.empty() || !ss::keep_driver(st, s, who))
            continue;
        ++talked;
        {
            json::Value v = ss::to_json(st); // a save without his seat
            v["picks"] = json::Value::array();
            ss::State a;
            if (ss::from_json(a, v))
                ss::stop_driver(a, s, who), off += !a.driver(who)->retiring;
        }
        race_to(st, s, 15);
        ss::Settings no = s;
        no.manual = false;
        const int told = stories(st, who, "retirement");
        race_to(st, no, 16);
        off += !st.driver(who)->retiring || stories(st, who, "retirement") != told + 1 || manual_test::told(st, "The longer contract of");
    }
    { // an announced signing for his seat: known also while nobody has heard that he stops
        ss::State st = career(4, "haas_26", 84);
        race_to(st, s, 6);
        int seen = 0;
        for (const ss::Team &t : std::vector<ss::Team>(st.teams))
            for (const std::string &who : t.seats)
                if (const ss::Driver *d = st.driver(who); d && t.active && t.id != st.player_team && d->contract == st.year && !seen) {
                    std::erase_if(st.deals, [&](const ss::Deal &x) { return x.driver == who || x.team == t.id; });
                    const std::string mate = t.seats[0] == who ? t.seats[1] : t.seats[0];
                    st.driver(mate)->contract = st.year + 1;
                    put_deal(st, contracted(st, t.id, 8), t.id, ss::Stage::official);
                    if (!ss::renew_view(st, s, who).breaks || !ss::stop_driver(st, s, who))
                        continue;
                    ++seen;
                    hidden += !ss::renew_view(st, s, who).breaks;
                }
        check(seen == 1, "(set up: a seat somebody has signed for)");
    }
    std::printf("    %d renewed twice, %d go on, %d talked round: %d lost, %d too early, %d not back, %d lies, %d unsaid, %d hidden, %d silent, %d off\n", n, moved, talked, lost, early, back, lies, unsaid, hidden, silent, off);
    check(n > 10 && lost == 0, "a contract made longer two seasons in a row comes back whole");
    check(early == 0 && back == 0, "nobody else's deal breaks before the race");
    check(moved > 15 && lies == 0 && unsaid == 0, "he goes on somewhere else: the story doesn't say that he stays");
    check(hidden == 0, "his page says the same before and after, and what would break");
    check(silent == 0, "a season that ends in one go tells it before he says goodbye");
    check(talked > 5 && off == 0, "with the option off, or a save that isn't right, he stops, and it is told as that");
}

void limits()
{
    std::printf("exits: who can't\n");
    const ss::Settings s;
    ss::State st = career(5, "haas_26", 84);
    race_to(st, s, 4);
    check(!ss::stop_driver(st, s, st.player) && !ss::stop_driver(st, s, "nobody") && !ss::keep_driver(st, s, contracted(st, "none")), "never the player, nor who doesn't stop");
    for (const ss::Team &t : st.teams)
        if (t.id == st.player_team)
            for (const std::string &who : t.seats)
                if (who != st.player) {
                    ss::Settings held = s;
                    held.protect_teammate = true;
                    check(!ss::renew_view(st, held, who).can_stop && !ss::stop_driver(st, held, who), "nor a protected team-mate");
                }
    int told = 0; // every one of them: there is a limit
    for (const ss::Team &t : std::vector<ss::Team>(st.teams))
        for (const std::string &who : t.seats)
            told += ss::stop_driver(st, s, who);
    check(told > 0 && told < 21 && ss::too_few_free(st), "when hardly anybody is left for the seats, nobody else can stop");
    race_to(st, s, 24);
    int empty = 0;
    for (const ss::Team &t : st.teams)
        if (t.active)
            empty += st.next_grid[t.id][0].empty() + st.next_grid[t.id][1].empty();
    std::printf("    %d stop at once, %d cars empty\n", told, empty);
    check(empty == 0, "and every car has a driver");
    ss::Settings off;
    off.manual = false;
    ss::State b = career(5, "haas_26", 84);
    race_to(b, s, 4);
    const std::string who = contracted(b, "none");
    ss::stop_driver(b, s, who);
    race_to(b, s, 6);
    race_to(b, off, 7);
    check(!b.driver(who)->retiring && b.exits.empty(), "with the option off he isn't told to stop any more");
}

// everything at once, season after season
void any_way()
{
    std::printf("exits: hands everywhere\n");
    int twice = 0, holes = 0, writes = 0, lost = 0, doubled = 0, saves = 0, empty = 0, seasons = 0, done = 0, stays = 0, raced = 0, loose = 0;
    for (uint64_t seed = 1; seed <= 40; ++seed) {
        ss::Settings s;
        s.intensity = static_cast<ss::Intensity>(seed % 3);
        s.protect_teammate = seed % 7 == 0;
        ss::State st = career(seed, offers_test::kTeams[seed % 4], seed % 2 ? 84.0f : 0.0f);
        uint64_t x = seed * 104729;
        auto roll = [&](size_t n) { x = x * 6364136223846793005ull + 1442695040888963407ull; return static_cast<size_t>((x >> 33) % n); };
        for (int season = 0; season < 3; ++season, ++seasons) {
            while (!st.finalised) {
                for (size_t i = roll(4); i > 0; --i) {
                    const ss::Team &t = st.teams[roll(st.teams.size())];
                    const std::string who = t.seats[roll(2)], stop = stopping(st, s);
                    const int seat = static_cast<int>(roll(2));
                    switch (roll(8)) {
                    case 0: case 1: done += ss::stop_driver(st, s, who); break;
                    case 2: case 3: done += ss::keep_driver(st, s, stop.empty() ? who : stop); break;
                    case 4: ss::renew(st, s, who, 1 + static_cast<int>(roll(3))); break;
                    case 5: ss::unpick_seat(st, s, t.id, seat); break;
                    default:
                        if (const auto list = ss::pick_list(st, s, t.id, seat); !list.empty()) {
                            const std::string in = list[roll(list.size())].driver;
                            roll(3) ? ss::pick_seat(st, s, t.id, seat, in, static_cast<int>(roll(4))) : ss::swap_seats(st, s, t.id, seat, in);
                        }
                    }
                }
                std::map<std::string, int> cars;
                for (const auto &[id, pair] : ss::projected_grid(st, s))
                    for (const std::string &who : pair) {
                        doubled += !who.empty() && ++cars[who] == 2;
                        stays += !who.empty() && st.driver(who)->retiring && !(s.protect_teammate && id == st.player_team); // who is protected stays, whatever he says
                    }
                for (const ss::Exit &e : st.exits)
                    loose += !e.hand && (st.driver(e.driver)->retiring || !ss::pick_for(st, e.driver)) || (e.hand && !e.back && !st.driver(e.driver)->retiring);
                saves += !reads_back(st);
                for (const ss::Offer &o : std::vector<ss::Offer>(st.me.offers))
                    if (o.state == "open" && roll(3) == 0)
                        ss::answer_offer(st, s, o.id, ss::OfferAct::accept);
                ss::complete_round(st, s, st.round + 1 + static_cast<int>(roll(6) == 0), 24);
            }
            std::vector<std::string> gone;
            for (const auto &[id, d] : st.drivers)
                if (d.retiring)
                    gone.push_back(id);
            for (const ss::Team &t : st.teams)
                if (t.active)
                    empty += st.next_grid[t.id][0].empty() + st.next_grid[t.id][1].empty();
            for (const std::string &who : gone)
                stays += !(s.protect_teammate && st.driver(who)->team == st.player_team) && seats_of(st.next_grid, who);
            const auto t = turn(st, s, st.player_team, static_cast<size_t>(st.driver(st.player)->seat));
            twice += t.twice, holes += t.holes, writes += t.writes, lost += t.lost;
            for (const std::string &who : gone)
                if (const ss::Driver &d = *st.driver(who); !d.regen && !(s.protect_teammate && d.team == st.player_team)) // a new talent can have taken his place; who is protected stays
                    raced += !d.team.empty() || !d.retired;
            st.me.contract_read = st.season_index;
        }
    }
    std::printf("    %d seasons, %d stops and changes of mind: %d still there, %d raced, %d loose, %d empty, %d twice, %d holes, %d writes, %d lost, %d doubled, %d saves\n", seasons, done, stays, raced, loose, empty, twice, holes, writes, lost, doubled, saves);
    check(done > 300 && stays == 0 && raced == 0, "who stops has no seat");
    check(loose == 0, "and who goes on has his");
    check(twice == 0 && holes == 0 && doubled == 0 && empty == 0, "nobody in two cars, no car empty");
    check(writes == 0 && lost == 0, "the player's own seat is never written");
    check(saves == 0, "every save reads back the same");
}

} // namespace exits_test

void exits_tests()
{
    exits_test::stops();
    exits_test::goes_on_again();
    exits_test::talked();
    exits_test::reviewed();
    exits_test::limits();
    exits_test::any_way();
}
