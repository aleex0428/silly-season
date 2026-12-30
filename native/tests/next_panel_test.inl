// 1.4.2: the panel's part of the seats given by hand, the agent and the yearbook: the pages, their keys, and what reaches the
// market. Included by plugin_test.cpp after player_panel_test.inl.
namespace next_panel_test {
using fake_overlay::frame;
using player_panel_test::Mine;
using player_panel_test::press;
using player_panel_test::tap;
using player_panel_test::trigger;
using new_look_test::on_screen;

const ss::Pick *pick_at(const std::string &team, int seat)
{
    for (const ss::Pick &p : g_state.picks)
        if (p.team == team && p.seat == seat)
            return &p;
    return nullptr;
}
int spot_of(const std::string &team, int seat)
{
    for (size_t i = 0; i < g_ov.grid.size(); ++i)
        if (g_ov.grid[i].id == team)
            return board::kRows + 2 * static_cast<int>(i) + seat;
    return board::kNothing;
}
// a driver as a row of the open list, by his state or himself; the driver of the other car isn't on it
int row_of(const std::string &state, const std::string &id = {}, std::string *who = nullptr)
{
    const size_t team = static_cast<size_t>((spot_of(board::choosing.team_id, 0) - board::kRows) / 2);
    const v13::UiNextSeat &beside = g_ov.pages.next[team][static_cast<size_t>(1 - board::choosing.seat)];
    int at = 0;
    for (const v13::UiHandDriver &u : g_ov.hand.drivers) {
        if (u.id == beside.id && (beside.under_contract || v13::status_solid(beside.status)))
            continue;
        if (board::choosing.filter && u.group != board::choosing.filter - 1)
            continue;
        if (u.ok && (id.empty() ? u.state == state : u.id == id)) {
            if (who)
                *who = u.id;
            return board::kRows + at;
        }
        ++at;
    }
    return board::kNothing;
}

// the panel's data as the market is now, with the panel open
void again()
{
    audit::hand_over();
    frame({});
    g_ov.press_pending = false;
    frame({});
}

void run(::fake::Game &game, const json::Value &baseline)
{
    std::printf("the panel: a seat by hand\n");
    {
        Mine m(game, baseline, "a5000001");
        m.open(board::kNext);
        check(g_ov.hand.on && g_ov.hand.drivers.size() > 40, "next season's grid can be decided by hand");
        const std::string team = m.other;
        board::focus = spot_of(team, 1);
        frame({});
        tap(VK_RETURN);
        check(board::choosing_from_list() && board::choosing.team_id == team && board::choosing.seat == 1 && g_board_open, "Enter on a seat opens the list of drivers");
        tap(VK_ESCAPE);
        check(!board::choosing_from_list() && g_board_open && board::page_key() == board::kNext && board::focus == spot_of(team, 1), "Esc leaves the list, and not the panel");
        tap(VK_RETURN);
        std::string who;
        board::focus = row_of("contract", {}, &who);
        frame({});
        tap(VK_RETURN);
        check(board::focus == board::kButton && g_state.picks.empty(), "Enter on a driver goes to the button");
        tap(VK_RETURN);
        check(!board::choosing_from_list() && g_ov.hand.seat(team, 1).yours, "and the button gives him the seat: the page shows it at once");
        m.apply();
        check(pick_at(team, 1) && pick_at(team, 1)->driver == who, "the market has it");
        check(g_ov.hand.seat(team, 1).yours && g_ov.hand.picks == 1 && g_ov.pages.next[static_cast<size_t>((spot_of(team, 1) - board::kRows) / 2)][1].id == who, "and the page too");
        board::focus = spot_of(team, 1);
        frame({});
        tap('X');
        m.apply();
        check(g_state.picks.empty() && !g_ov.hand.seat(team, 1).yours, "X gives it back to the market");
        // the pad: A, A, A; X on the pad doesn't open the search there
        board::focus = spot_of(team, 1);
        frame({});
        press(ov::pad::a);
        check(board::choosing_from_list(), "on the pad: A opens the list");
        trigger(true);
        check(board::choosing.filter == 1 && board::choosing_from_list(), "RT shows another group, and stays there");
        trigger(false);
        board::focus = row_of("contract");
        frame({});
        press(ov::pad::a);
        press(ov::pad::a);
        m.apply();
        check(pick_at(team, 1) != nullptr, "A and A give the seat");
        board::focus = spot_of(team, 1);
        frame({});
        press(ov::pad::x);
        m.apply();
        check(g_state.picks.empty() && !ui4::modal, "X on the pad gives it back, and searches nothing");
        // several, and all of them back
        {
            std::lock_guard lock(g_lock);
            ss::pick_seat(g_state, settings(), team, 1, who);
            for (const ss::PickView &v : ss::pick_list(g_state, settings(), m.third, 1))
                if (v.ok && v.driver != who && v.state == "contract") {
                    ss::pick_seat(g_state, settings(), m.third, 1, v.driver);
                    break;
                }
        }
        again();
        check(g_ov.hand.picks == 2, "two seats given");
        tap('Z');
        m.apply();
        check(g_state.picks.size() == 2, "Z once asks");
        tap('Z');
        m.apply();
        check(g_state.picks.empty(), "Z again gives them all back");
        // his own seat: the team's card, never a list
        const int own = spot_of(g_state.player_team, g_state.driver(g_state.player)->seat);
        board::focus = own;
        frame({});
        tap(VK_RETURN);
        check(!board::choosing_from_list() && ui4::modal == ui4::K_TEAM, "on his own seat, Enter opens his team");
        tap(VK_ESCAPE);
        // somebody whose signing was official: a second press
        std::string signed_up;
        {
            std::lock_guard lock(g_lock);
            for (const v13::UiHandDriver &u : g_ov.hand.drivers) // one of the best: on the first rows
                if (const ss::Driver *d = g_state.driver(u.id); signed_up.empty() && u.state == "contract" && d->team != team && d->team != m.third)
                    signed_up = u.id;
            ss::Deal d;
            d.id = g_state.next_deal_id++, d.driver = signed_up, d.team = m.third, d.kind = "transfer", d.year = g_state.year + 1, d.until = d.year, d.stage = ss::Stage::official;
            g_state.deals.push_back(d);
        }
        again();
        board::go_page(board::kNext);
        frame({});
        board::focus = spot_of(team, 1);
        frame({});
        tap(VK_RETURN);
        board::focus = row_of("", signed_up);
        frame({});
        tap(VK_RETURN);
        tap(VK_RETURN);
        check(board::choosing_from_list() && board::choosing.sure, "a signing already official asks for a second press");
        tap(VK_RETURN);
        m.apply();
        check(pick_at(team, 1) && pick_at(team, 1)->driver == signed_up, "and then it is done");
        // what the review of 27 Dec found: his seat somewhere else says so, and an announced one asks twice from the list too
        {
            std::lock_guard lock(g_lock);
            ss::Deal d;
            d.id = g_state.next_deal_id++, d.driver = signed_up, d.team = team, d.kind = "transfer", d.year = g_state.year + 1, d.until = d.year, d.stage = ss::Stage::official;
            std::erase_if(g_state.deals, [&](const ss::Deal &x) { return x.driver == signed_up; });
            g_state.deals.push_back(d);
        }
        again();
        board::focus = spot_of(m.third, 1);
        frame({});
        tap(VK_RETURN);
        board::focus = row_of("", signed_up);
        frame({});
        frame({});
        check(on_screen("That seat goes back to the market"), "a driver he had given to another team: the list says that seat goes back");
        tap(VK_ESCAPE);
        board::focus = spot_of(team, 1);
        frame({});
        tap(VK_RETURN);
        board::focus = board::kButton + 1;
        frame({});
        tap(VK_RETURN);
        m.apply();
        check(pick_at(team, 1) && board::choosing_from_list() && board::choosing.sure_back, "giving back an announced signing asks once");
        tap(VK_RETURN);
        m.apply();
        check(!pick_at(team, 1), "and is done at the second press");
        // two things asked before the market looks: both are done
        for (const std::string &x : {team, m.third}) {
            const auto list = ss::pick_list(g_state, settings(), x, 1);
            for (const ss::PickView &v : list)
                if (v.ok && v.state == "contract" && std::none_of(g_hand_requests.begin(), g_hand_requests.end(), [&](const HandRequest &r) { return r.who == v.driver; })) {
                    board::send_hand(HandRequest::What::pick, x, 1, v.driver);
                    break;
                }
        }
        m.apply();
        check(g_state.picks.size() == 2, "two seats asked for at once: both given");
        // F7 with the list open: the panel comes back on its page, without it
        board::focus = spot_of(team, 1);
        frame({});
        tap(VK_RETURN);
        check(board::choosing_from_list(), "the list open");
        m.shut();
        m.open(board::kNext);
        check(!board::choosing_from_list() && !board::reading.on, "closed with F7 and opened again: no list left behind");
        m.shut();
        // the option off
        g_state.picks.clear();
        m.end();
    }
    std::printf("the panel: the years, two who change places, and a longer contract\n");
    {
        Mine m(game, baseline, "a5000004");
        m.open(board::kNext);
        const std::string team = m.other;
        auto pick_row = [&](int row) {
            board::focus = row;
            frame({});
            tap(VK_RETURN);
        };
        pick_row(spot_of(team, 1));
        std::string who;
        pick_row(row_of("contract", {}, &who));
        check(board::focus == board::kButton && board::choosing.years >= 1 && on_screen("Length of the contract"), "the years are there, with the market's marked");
        const int was = board::choosing.years;
        tap('C');
        check(board::choosing.years == was % 3 + 1 && board::focus == board::kButton, "C changes them");
        press(ov::pad::x);
        check(board::choosing.years == (was + 1) % 3 + 1 && !ui4::modal, "X on the pad too, and searches nothing");
        const int years = board::choosing.years;
        tap(VK_RETURN);
        check(g_ov.hand.seat(team, 1).until == g_state.year + years, "the page shows until when at once");
        m.apply();
        check(pick_at(team, 1) && pick_at(team, 1)->driver == who && pick_at(team, 1)->until == g_state.year + years, "and he signs for those");
        frame({});
        frame({});
        check(on_screen("Your call, until " + std::to_string(g_state.year + years)), "the grid says so");
        pick_row(spot_of(team, 1)); // the same driver again: other years
        pick_row(row_of("", who));
        check(board::choosing.years == years, "opened again, on his years");
        tap('C');
        const int other_years = board::choosing.years;
        tap(VK_RETURN);
        m.apply();
        check(g_state.picks.size() == 1 && g_state.picks[0].until == g_state.year + other_years, "only the years change");
        tap('Z');
        tap('Z');
        m.apply();
        // two change places
        pick_row(spot_of(team, 1));
        std::string star, gone;
        int row = board::kNothing;
        for (const v13::UiHandDriver &u : g_ov.hand.drivers)
            if (star.empty() && u.group == 0 && ss::swap_view(g_state, settings(), team, 1, u.id).ok && u.state != "official")
                star = u.id;
        row = row_of("", star);
        const ss::SwapView v = ss::swap_view(g_state, settings(), team, 1, star);
        pick_row(row);
        frame({VK_DOWN});
        frame({});
        check(board::focus == board::kButton + 2 && on_screen("If they change places"), "down from the button: the swap, and what it does");
        tap(VK_RETURN);
        if (board::choosing_from_list())
            tap(VK_RETURN); // an announced signing falls: twice
        check(!board::choosing_from_list() && g_ov.hand.seat(team, 1).yours && g_ov.hand.seat(v.team, static_cast<size_t>(v.seat)).yours, "both seats at once on the page");
        m.apply();
        check(g_state.picks.size() == 2 && pick_at(team, 1)->swap == v.other && pick_at(v.team, v.seat)->swap == star, "and in the market");
        tap('Z');
        tap('Z');
        m.apply();
        check(g_state.picks.empty(), "both back");
        // a longer contract, from Contracts
        board::go_page(board::kContracts);
        frame({});
        frame({});
        std::string longer;
        for (size_t i = 0; i < board::contract_rows.size() && longer.empty(); ++i)
            if (const auto it = g_ov.hand.renew.find(board::contract_rows[i]); it != g_ov.hand.renew.end() && it->second.state == "can" && it->second.from > g_state.year) {
                longer = it->first;
                board::focus = board::kRows + static_cast<int>(i);
            }
        frame({});
        const int had = g_state.driver(longer)->contract;
        press(ov::pad::x);
        check(board::choosing_from_list() && board::choosing.driver_id == longer && !ui4::modal, "X on a driver of Contracts: his renewal, not the search");
        frame({});
        board::focus = board::kRows;
        frame({});
        tap(VK_RETURN);
        check(!board::choosing_from_list(), "Enter chooses the years");
        m.apply();
        check(g_state.driver(longer)->contract == had + 1 && g_state.renewals.size() == 1, "and his contract is longer");
        frame({});
        tap('X');
        frame({});
        check(board::choosing_from_list() && board::focus == board::kRows, "X again: on what he has now");
        board::focus = board::kRows + g_ov.hand.renew[board::choosing.driver_id].most;
        frame({});
        tap(VK_RETURN);
        m.apply();
        check(g_state.driver(longer)->contract == had && g_state.renewals.empty(), "and the last one leaves it as it was");
        // one whose contract ends, renewed and announced: a second press takes it back
        std::string ends;
        for (const auto &[id, r] : g_ov.hand.renew)
            if (ends.empty() && r.state == "can" && r.from == g_state.year && !r.breaks)
                ends = id;
        if (!ends.empty()) {
            std::lock_guard lock(g_lock);
            check(ss::renew(g_state, settings(), ends, 2), "one whose contract ends is renewed");
            ss::Deal d;
            d.id = g_state.next_deal_id++, d.driver = ends, d.team = g_state.driver(ends)->team, d.kind = "renewal", d.year = g_state.year + 1, d.until = g_state.year + 2, d.stage = ss::Stage::official;
            std::erase_if(g_state.deals, [&](const ss::Deal &x) { return x.driver == ends; });
            g_state.deals.push_back(d);
            g_state.picks.back().told = true;
        }
        again();
        check(!ends.empty() && g_ov.hand.renew[ends].state == "done", "and once announced the page knows it");
        for (size_t i = 0; i < board::contract_rows.size(); ++i)
            if (board::contract_rows[i] == ends)
                board::focus = board::kRows + static_cast<int>(i);
        frame({});
        tap('X');
        frame({});
        board::focus = board::kRows + 1;
        frame({});
        tap(VK_RETURN);
        m.apply();
        check(board::choosing_from_list() && g_state.picks.size() == 1, "taking it back asks once");
        tap(VK_RETURN);
        m.apply();
        check(!board::choosing_from_list() && g_state.picks.empty(), "and is done at the second press");
        m.shut();
        m.end();
    }
    std::printf("the panel: who stops and who goes on\n");
    {
        Mine m(game, baseline, "a5000009");
        m.open(board::kContracts);
        frame({});
        auto pick = [&](const std::string &who) { // his row, and X
            for (size_t i = 0; i < board::contract_rows.size(); ++i)
                if (board::contract_rows[i] == who)
                    board::focus = board::kRows + static_cast<int>(i);
            frame({});
            tap('X');
            frame({});
            return board::choosing_from_list() && board::choosing.driver_id == who;
        };
        auto choose = [&](int row) {
            board::focus = board::kRows + row;
            frame({});
            tap(VK_RETURN);
        };
        std::string who;
        for (const std::string &id : board::contract_rows)
            if (const auto it = g_ov.hand.renew.find(id); who.empty() && it != g_ov.hand.renew.end() && it->second.state == "can" && it->second.from > g_state.year && it->second.can_stop)
                who = id;
        const int most = g_ov.hand.renew[who].most, had = g_state.driver(who)->contract;
        check(pick(who) && on_screen("Have him retire"), "a driver's page has his retirement");
        choose(most + 1);
        m.apply();
        check(board::choosing_from_list() && !g_state.driver(who)->retiring && on_screen("Press again"), "it asks once");
        tap(VK_RETURN);
        check(!board::choosing_from_list() && g_ov.hand.renew[who].leaves(), "the second press does it, and the page shows it at once");
        m.apply();
        check(g_state.driver(who)->retiring && g_state.exits.size() == 1 && g_ov.hand.renew[who].stops, "and the market has it");
        frame({});
        frame({});
        check(on_screen("Retires"), "Contracts says so");
        pick(who);
        check(board::focus == board::kRows + most + 1, "opened again, on what he has now");
        choose(0); // one more year: he goes on, and with it
        m.apply();
        check(!g_state.driver(who)->retiring && g_state.exits.empty() && g_state.driver(who)->contract == had + 1, "one more year instead: he goes on, with it");
        pick(who);
        choose(most + 1);
        tap(VK_RETURN);
        m.apply();
        check(g_state.driver(who)->retiring && g_state.driver(who)->contract == had, "to stop again");
        pick(who);
        choose(most);
        m.apply();
        check(!g_state.driver(who)->retiring && g_state.driver(who)->contract == had && g_state.renewals.empty() && g_state.exits.empty(), "and as it was: neither one thing nor the other");
        { // he announces it himself
            std::lock_guard lock(g_lock);
            g_state.driver(who)->retiring = true;
            g_state.driver(who)->exit_reason = "age";
        }
        again();
        check(g_ov.hand.renew[who].state == "stop" && pick(who) && on_screen("Let him retire"), "who has announced it can be convinced");
        check(board::focus == board::kRows, "on the one more year");
        tap(VK_RETURN);
        if (board::choosing_from_list())
            tap(VK_RETURN);
        m.apply();
        check(!g_state.driver(who)->retiring && g_state.driver(who)->contract == g_state.year + 1 && g_ov.hand.renew[who].state == "stays", "and he goes on for a year");
        pick(who);
        choose(1);
        m.apply();
        check(g_state.driver(who)->retiring && g_state.driver(who)->contract == had && g_state.exits.empty() && g_state.picks.empty(), "let go again, as he was");
        m.shut();
        m.end();
    }
    std::printf("the panel: the guide\n");
    {
        auto first_time = [&] { // as in an installation that has never run this version
            game.files.erase(kGuideFile);
            g_guide_known = g_guide_waits = g_guide_shown = false;
        };
        first_time();
        {
            Mine m(game, baseline, "a6000001");
            check(g_guide_waits && game.files.count(kGuideFile), "nobody has played before: the guide waits");
            m.show();
            tap(static_cast<uint32_t>(panel_key_vk()));
            frame({});
            check(g_board_open && board::choosing_from_list() && board::choosing.what == board::Choosing::guide && on_screen("Silly Season in a minute"), "the first F7 opens it");
            tap('E');
            check(board::section == 0 && board::choosing_from_list(), "the section keys do nothing there");
            tap(VK_ESCAPE);
            frame({});
            check(g_board_open && !board::choosing_from_list() && board::section == 0, "Esc goes to Home");
            m.apply();
            check(!g_guide_waits && game.files[kGuideFile].find("true") != std::string::npos, "and it is noted");
            m.shut();
            tap(static_cast<uint32_t>(panel_key_vk()));
            frame({});
            check(g_board_open && !board::choosing_from_list(), "the second F7 doesn't");
            board::go(0, 0);
            frame({});
            tap('H');
            check(board::choosing.what == board::Choosing::guide && on_screen("Guide"), "H opens it from Home");
            tap(VK_ESCAPE);
            frame({});
            trigger(true);
            check(board::choosing.what == board::Choosing::guide, "and RT on a pad");
            const board::Key to[] = {board::kNext, board::kContracts, board::kOffers, board::kFormula2, board::kStories, board::kSeason};
            int wrong = 0;
            for (int i = 0; i < 6; ++i) {
                board::go(0, 0);
                frame({});
                tap('H');
                board::focus = board::kRows + i;
                frame({});
                tap(VK_RETURN);
                frame({});
                wrong += board::choosing_from_list() || board::section == 0 || board::page_key() != to[i];
            }
            check(wrong == 0, "every row leads to its page");
            m.shut();
            m.end();
        }
        first_time();
        {
            look_for_guide("a6000002", true);
            check(!g_guide_waits && game.files[kGuideFile].find("true") != std::string::npos, "a career from before: no guide");
        }
        first_time();
        game.listing = "other_career.json\nprovisional.json";
        g_guide_known = false;
        look_for_guide("a6000003", false);
        check(!g_guide_waits, "nor with another career's market stored");
        first_time();
        game.listing = "a6000003.json\nprovisional.json";
        look_for_guide("a6000003", false);
        check(g_guide_waits, "his own and the list of provisional ones don't count");
        g_guide_known = false;
        g_guide_waits = false;
        look_for_guide("a6000003", true);
        check(g_guide_waits, "and it still waits the next day, if he hasn't opened F7");
        game.listing.clear();
        game.files[kGuideFile] = "{\"seen\":true}";
        g_guide_waits = false;
    }
    std::printf("the panel: an academy, and the agent\n");
    {
        Mine m(game, baseline, "a5000002");
        m.open(board::kFormula2);
        std::string kid;
        for (size_t i = 0; i < g_ov.f2.size() && kid.empty(); ++i)
            if (g_ov.hand.young.count(g_ov.f2[i].id)) {
                kid = g_ov.f2[i].id;
                board::focus = board::kRows + static_cast<int>(i);
            }
        frame({});
        tap('M');
        check(!kid.empty() && board::choosing_from_list() && board::choosing.driver_id == kid, "M opens the academies for a young driver");
        const std::string was = g_state.driver(kid)->academy;
        size_t to = 0;
        while (g_state.team(g_ov.hand.academies[to].team_id)->family == was)
            ++to;
        board::focus = board::kRows + static_cast<int>(to);
        frame({});
        tap(VK_RETURN);
        m.apply();
        check(g_state.driver(kid)->academy == g_state.team(g_ov.hand.academies[to].team_id)->family, "and Enter moves him");
        board::go_page(board::kAgent);
        frame({});
        check(board::page_key() == board::kAgent && g_ov.agent.on && g_state.me.agent.aim == "listen", "he has an agent, who listens");
        board::focus = board::kRows;
        frame({});
        tap(VK_RETURN);
        check(board::choosing_from_list(), "a team: he says which");
        int at = 0;
        while (!g_ov.agent.teams[static_cast<size_t>(at)].ok)
            ++at;
        const std::string team = g_ov.agent.teams[static_cast<size_t>(at)].id;
        board::focus = board::kRows + at;
        frame({});
        tap(VK_RETURN);
        m.apply();
        check(g_state.me.agent.aim == "team" && g_state.me.agent.team == team && g_ov.agent.team_id == team && g_ov.agent.facts.size() >= 2, "and the agent goes to work");
        board::focus = board::kButton;
        frame({});
        tap(VK_RETURN);
        m.apply();
        check(g_state.me.agent.leak_year == 0, "the leak asks once");
        tap(VK_RETURN);
        m.apply();
        check(g_state.me.agent.leak_year == g_state.year && !g_ov.agent.leak, "and is done at the second press, once a season");
        board::focus = board::kRows + 2;
        frame({});
        tap(VK_RETURN);
        m.apply();
        check(g_state.me.agent.aim == "stay" && g_state.me.agent.team.empty(), "another thing: staying");
        m.shut();
        m.end();
    }
    std::printf("the panel: the yearbook\n");
    {
        Mine m(game, baseline, "a5000003");
        while (g_state.round < g_state.rounds)
            m.c.weekend(false);
        visit(m.c, m.g);
        m.show();
        check(g_state.finalised && g_state.books.size() == 1 && g_ov.books.size() == 1, "the season has its yearbook");
        check(g_ov.book_pending == g_state.year, "which waits to be shown");
        // on screen, after the ceremony
        g_ov.shows.clear();
        g_ov.press_pending = false, g_ov.reveal_pending = false, g_ov.awards_pending = 0, g_ov.cover_pending = 0;
        g_ov.report = {}, g_ov.before = {};
        ovl::current = ovl::Show::none;
        shows::next();
        check(ovl::current == ovl::Show::book && ovl::full(), "it comes on screen by itself");
        ovl::at = ovl::Clock::now() - std::chrono::seconds(3);
        frame({'H'});
        frame({});
        check(ovl::current == ovl::Show::book, "H hides the keys, and closes nothing");
        frame({VK_RETURN});
        frame({});
        check(ovl::current != ovl::Show::book, "Enter closes it");
        m.apply();
        check(g_state.book_shown == g_state.year && g_ov.book_pending == 0, "and it won't come again");
        m.open(board::kSeason);
        tap('J');
        check(board::reading.on && g_board_open, "the archive opens it");
        tap('H');
        check(board::reading.clean, "without the keys, for the picture");
        m.shut();
        m.open(board::kAgent);
        check(!board::reading.on, "closed with F7 and opened somewhere else: the yearbook is away");
        board::go_page(board::kSeason);
        frame({});
        tap('J');
        tap(VK_ESCAPE);
        check(!board::reading.on && g_board_open && board::page_key() == board::kSeason, "Esc goes back to the archive");
        press(ov::pad::b);
        check(!g_board_open, "and B then closes the panel");
        m.end();
    }
}

} // namespace next_panel_test
