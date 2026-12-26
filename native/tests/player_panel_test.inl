// 1.4.0: the panel's part of the player's offers, his boss and the drivers' stories: the pages, their keys, what reaches the
// market, and what comes on screen. Included by plugin_test.cpp.
namespace player_panel_test {
using fake_overlay::frame;
using new_look_test::on_screen;

void tap(uint32_t vk)
{
    g_ov.effects = false; // frames here take no time: a list would never arrive
    frame({vk});
    frame({});
}
void press(uint32_t button) // on the pad
{
    g_ov.effects = false;
    fake_overlay::pad_down = button;
    frame({});
    fake_overlay::pad_down = 0;
    frame({});
}
void trigger(bool right) // LT or RT, pulled and let go
{
    for (const float v : {0.0f, 1.0f}) { // the real frame() has no triggers
        SwoftyInput in{};
        in.x = in.y = -1;
        in.pad_connected = 1;
        (right ? in.pad_rt : in.pad_lt) = v;
        fake_overlay::keys = in;
        fake_overlay::drawn.clear();
        paint(reinterpret_cast<ov::Paint *>(1), nullptr);
    }
    frame({});
}

int offer(const std::string &team, const char *role = "equal", int goal = 8, const char *state = "open", bool own = false)
{
    ss::Offer o;
    o.id = g_state.me.next_offer++;
    o.team = team, o.role = role, o.goal = goal, o.state = state, o.own = own;
    o.made = g_state.round, o.until = g_state.round + 2;
    const ss::Team *t = g_state.team(team);
    o.mate = t->seats[0] == g_state.player ? t->seats[1] : t->seats[0];
    g_state.me.offers.push_back(o);
    return o.id;
}
const ss::Offer *find(int id)
{
    for (const ss::Offer &o : g_state.me.offers)
        if (o.id == id)
            return &o;
    return nullptr;
}
std::string state_of(int id) { return find(id) ? find(id)->state : "gone"; }

// a career at round 12 whose contract ends, with nobody calling by themselves
struct Mine {
    Career c;
    ::fake::Game &g;
    std::string other, third;
    Mine(::fake::Game &game, const json::Value &baseline, const char *id, int rounds = 12) : c(game, baseline, "f1_career_2026", std::string("f1_career_2026.driver_career:{") + id + "}", "pierre_gasly"), g(game)
    {
        c.load();
        visit(c, g);
        for (int r = 0; r < rounds; ++r)
            c.weekend(false);
        visit(c, g);
        std::lock_guard lock(g_lock);
        g_state.me.contract_read = g_state.season_index;
        g_state.me.offers.clear();
        g_state.driver(g_state.player)->contract = g_state.year;
        for (const ss::Team &t : g_state.teams) // two teams with a seat that can be his
            if (t.active && t.id != g_state.player_team && std::none_of(g_state.deals.begin(), g_state.deals.end(), [&](const ss::Deal &d) { return d.team == t.id && !d.fake; })) {
                for (const std::string &who : t.seats)
                    g_state.driver(who)->contract = who == t.seats[0] ? g_state.year : g_state.year + 2;
                (other.empty() ? other : third.empty() ? third : other) = t.id;
                if (!third.empty())
                    break;
            }
    }
    void show() // the panel's data as it is now, and nothing else on screen
    {
        audit::hand_over();
        g.api.overlay = &fake_overlay::table;
        frame({});
        audit::quiet();
        g_ov.press_pending = false;
        g_at_hq = true;
    }
    void open(board::Key key)
    {
        show();
        frame({static_cast<uint32_t>(panel_key_vk())});
        frame({});
        g.frames(0.1);
        g_ov.press_pending = false;
        board::go_page(key);
        frame({});
        frame({});
    }
    void shut()
    {
        if (g_board_open)
            tap(static_cast<uint32_t>(panel_key_vk()));
        g.frames(0.1);
    }
    void apply() // the flow thread takes what he asked for
    {
        g.frames(0.1);
        g_ov.press_pending = false;
        frame({});
        frame({});
    }
    void end()
    {
        c.unload();
        frame({});
        g.api.overlay = nullptr;
        audit::quiet();
        ui4::pad_mode = false;
        ::end();
    }
};

void offers_page(::fake::Game &g, const json::Value &baseline)
{
    begin("1.4.0: the Offers page with the keyboard: a second press to accept, and the market does it");
    {
        Mine m(g, baseline, "op-a");
        const int a = offer(m.other), b = offer(m.third, "second", 9), own = offer(g_state.player_team, "equal", 8, "open", true);
        m.show();
        tap(static_cast<uint32_t>(panel_key_vk()));
        check(board::section == 0 && g_ov.home.you.go == v13::UiYou::Go::offers && on_screen("See the offer"), "Home says there is an offer: " + g_ov.home.you.title);
        m.g.frames(0.1);
        g_ov.press_pending = false;
        frame({});
        tap(VK_RETURN);
        check(board::section == 2 && board::page_key() == board::kOffers && board::lists[board::kOffers].cur == 0, "and its button goes to it");
        check(g_ov.offers.waiting == 3 && on_screen("3") && on_screen("renewal") && on_screen("Also asking about you"), "three wait, his own team's among them");
        tap(VK_DOWN);
        check(g_ov.offers.list[1].id == board::answering.offer && on_screen("They can sign somebody better."), "down: the second one, with its role");
        tap(VK_UP);
        const int first = g_ov.offers.list[0].id;
        tap(VK_RETURN);
        check(board::focus == board::kAccept, "Enter goes to what can be done");
        tap(VK_RETURN);
        m.apply();
        check(on_screen("Press again to accept") && state_of(first) == "open", "one press accepts nothing");
        tap(VK_DOWN);
        check(!on_screen("Press again to accept"), "looking elsewhere forgets it");
        tap(VK_UP);
        tap(VK_RETURN);
        check(state_of(first) == "open", "so it starts again");
        tap(VK_LEFT);
        check(board::focus == board::kRows, "left: back to the offers");
        // an improvement
        tap(VK_RETURN);
        tap(VK_DOWN);
        check(board::focus == board::kAsk, "down: the improvement");
        tap(VK_RETURN);
        check(board::choosing_improvement() && on_screen("What do you ask for?") && board::focus == board::kAskRole, "which one");
        tap(VK_ESCAPE);
        check(g_board_open && !board::choosing_improvement() && board::focus == board::kAsk, "Esc leaves the choice, not the panel");
        tap(VK_RETURN);
        tap(VK_DOWN);
        check(board::focus == board::kAskGoal, "the easier goal");
        tap(VK_RETURN);
        m.apply();
        check(state_of(first) == "asked" && find(first)->ask == "goal" && on_screen("Thinking it over"), "they think it over: " + state_of(first));
        board::open_offer(first);
        frame({});
        frame({});
        check(on_screen("They are thinking about it"), "a second one isn't possible, and it says why");
        // with his team
        board::focus = board::kUse;
        tap(VK_RETURN);
        m.apply();
        check(find(first)->used, "his team hears of it");
        board::open_offer(first);
        frame({});
        frame({});
        check(on_screen("They know"), "and it says so");
        // no
        const int other = first == a ? b : a;
        board::open_offer(other);
        frame({});
        frame({});
        board::focus = board::kDecline;
        tap(VK_RETURN);
        check(on_screen("Press again to turn it down") && state_of(other) == "open", "turning it down asks again too");
        tap(VK_RETURN);
        m.apply();
        check(state_of(other) == "declined" && g_ov.offers.list.back().id == other && on_screen("Turned down"), "and then it is done, at the end of the list");
        // yes
        board::open_offer(first);
        frame({});
        frame({});
        board::focus = board::kAccept;
        tap(VK_RETURN);
        tap(VK_RETURN);
        m.apply();
        check(state_of(first) == "accepted" && state_of(own) == "declined", "accepted, and the others are off");
        check(on_screen("What happens now") && on_screen("Sign it in the game when your contract ends.") && g_ov.offers.waiting == 0, "the page says what comes next");
        check(std::none_of(g_state.news.begin(), g_state.news.end(), [](const ss::NewsItem &n) { return n.topic == "offer_accepted" && ss::notice_unread(g_state, n.id); }), "what he has just done isn't news to him");
        // nothing in the panel says otherwise
        const std::string to = find(first)->team, name = g_ov.offers.deal_team;
        int seats = 0, renew = 0;
        for (size_t i = 0; i < g_ov.grid.size(); ++i)
            for (size_t k = 0; k < 2; ++k)
                if (g_ov.grid[i].seat[k].player) {
                    ++seats;
                    renew += g_ov.grid[i].seat[k].renew;
                    check(g_ov.grid[i].id == to && g_ov.pages.next[i][k].status == v13::Status::pending, "next season's grid has him at " + g_ov.grid[i].id);
                }
        check(seats == 1 && renew == 0, "once, and with nothing to renew");
        check(g_ov.pages.deals[g_state.player].team_id == to && g_ov.pages.moves.front().you && g_ov.pages.moves.front().to_id == to, "Contracts, his card and Moves too");
        check(g_ov.home.you.title.find(name) != std::string::npos && g_ov.home.you.go == v13::UiYou::Go::offers, "Home: " + g_ov.home.you.title);
        check(g_ov.before.id == 0 || g_ov.before.lines.front().what.find(name) != std::string::npos, "the report before a race");
        check(std::none_of(g_ov.home.seats.begin(), g_ov.home.seats.end(), [](const v13::UiOpenSeat &x) { return x.you; }), "no open seat waits for him");
        check(!g_ov.offers.asking.size() && g_ov.scout_team == name, "nobody else is asking, and the scout looks for a team-mate there");
        // kept with the career, and shown the same
        m.shut();
        m.c.game_save();
        m.c.unload();
        frame({});
        m.c.load();
        visit(m.c, g);
        audit::hand_over();
        check(state_of(first) == "accepted" && g_ov.offers.deal == first && g_ov.offers.deal_team == name, "loaded again: agreed with " + g_ov.offers.deal_team);
        m.end();
    }

    begin("1.4.0: the Offers page with the mouse, his own team's deal, and offers the season closes");
    {
        Mine m(g, baseline, "op-m");
        offer(m.other), offer(m.third, "second", 9);
        const int own = offer(g_state.player_team, "equal", 8, "open", true);
        m.open(board::kOffers);

        auto over = [&](int id, bool click) { // on the middle of a row or a button
            for (const board::Item &i : std::vector<board::Item>(board::items))
                if (i.id == id) {
                    fake_overlay::mouse_x = (i.x + i.w / 2);
                    fake_overlay::mouse_y = (i.y + i.h / 2);
                }
            fake_overlay::click = click;
            frame({});
            fake_overlay::click = false;
            frame({});
        };
        const int first = g_ov.offers.list[0].id, second = g_ov.offers.list[1].id;
        over(board::kRows, false);
        over(board::kRows + 1, false);
        check(board::answering.offer == first, "going over another offer on the way to the buttons doesn't pick it");
        over(board::kRows + 1, true);
        check(board::answering.offer == second && state_of(second) == "open", "a click does");
        over(board::kRows, false);
        over(board::kAccept, false);
        check(board::answering.offer == second && board::focus == board::kAccept, "and its button is the one of the offer he sees");
        fake_overlay::mouse_x = fake_overlay::mouse_y = -1;
        frame({});
        const ss::State before = g_state;
        {
            std::lock_guard lock(g_lock);
            ss::answer_offer(g_state, settings(), own, ss::OfferAct::accept);
        }
        audit::hand_over();
        frame({});
        const std::string team = g_state.team(g_state.player_team)->name;
        check(std::any_of(g_ov.boss.promised.begin(), g_ov.boss.promised.end(), [&](const v13::UiBoss::Said &x) { return x.text.find("agreed to stay at") != std::string::npos; }) &&
                  std::none_of(g_ov.boss.promised.begin(), g_ov.boss.promised.end(), [&](const v13::UiBoss::Said &x) { return x.text.find("agreed to join") != std::string::npos; }),
              "his own team's deal is staying, not joining");
        {
            std::lock_guard lock(g_lock);
            g_state = before;
            for (ss::Offer &o : g_state.me.offers)
                o.until = 99;
            ss::complete_round(g_state, settings(), 24, 24);
        }
        audit::hand_over();
        frame({});
        check(g_state.finalised && std::any_of(g_ov.offers.list.begin(), g_ov.offers.list.end(), [](const v13::UiOffer &x) { return x.state == "No answer"; }) &&
                  std::none_of(g_ov.offers.list.begin(), g_ov.offers.list.end(), [](const v13::UiOffer &x) { return x.state == "Turned down"; }),
              "an offer the season closed isn't one he turned down");
        m.shut();
        m.end();
    }

    begin("1.4.0: the Offers page with a pad, and an offer that ends while he looks at it");
    {
        Mine m(g, baseline, "op-b");
        const int a = offer(m.other);
        m.open(board::kOverview);
        press(ov::pad::rb);
        press(ov::pad::lb);
        check(board::section == 2, "LB and RB: the sections");
        board::go_page(board::kOverview);
        frame({});
        trigger(true);
        check(board::page_key() == board::kOffers && ui4::pad_mode && on_screen("LT RT"), "RT: the Offers");
        press(ov::pad::a);
        press(ov::pad::down);
        press(ov::pad::a);
        check(board::choosing_improvement(), "A: an improvement");
        press(ov::pad::b);
        check(g_board_open && !board::choosing_improvement(), "B leaves the choice, not the panel");
        press(ov::pad::up);
        press(ov::pad::a);
        check(on_screen("Press again to accept") && state_of(a) == "open", "A asks for a second one");
        // the market ends it before the panel knows
        {
            std::lock_guard lock(g_lock);
            for (ss::Offer &o : g_state.me.offers)
                o.state = "withdrawn";
        }
        press(ov::pad::a);
        m.apply();
        check(state_of(a) == "withdrawn" && !g_state.player_deal() && !on_screen("Accept"), "too late: nothing is accepted, and the page shows it");
        check(on_screen("They have no seat for you any more") && board::focus == board::kRows, "with the reason, back on the list");
        press(ov::pad::a);
        check(ui4::modal == ui4::K_TEAM, "A on one that is over opens the team");
        press(ov::pad::b);
        press(ov::pad::b);
        frame({});
        check(!g_board_open, "B closes the panel");
        m.end();
    }

    begin("1.4.0: an answer of one career never reaches another");
    {
        Mine m(g, baseline, "op-c");
        const int a = offer(m.other);
        m.open(board::kOffers);
        board::focus = board::kAccept;
        tap(VK_RETURN);
        frame({VK_RETURN}); // sent, and the flow thread hasn't run
        m.c.unload();
        frame({});
        Mine n(g, baseline, "op-d");
        const int b = offer(n.other);
        g.frames(0.2);
        check(a == b && state_of(b) == "open", "the same number, another career: still open");
        n.end();
    }
}

void where_there_are_none(::fake::Game &g, const json::Value &baseline)
{
    begin("1.4.0: no offers: the page says why, and the options take their part away");
    {
        Mine m(g, baseline, "no-a");
        m.open(board::kOffers);
        check(on_screen("No offers yet") && on_screen("Your contract ends this season"), "he waits for one");
        m.shut();
        g_state.driver(g_state.player)->contract = g_state.year + 1;
        m.open(board::kOffers);
        check(on_screen("No offers this season") && on_screen(std::to_string(g_state.year + 1)), "a contract that goes on");
        m.shut();
        g_state.me.contract_read = -1;
        m.open(board::kOffers);
        check(on_screen("Your contract hasn't been read yet"), "one the game hasn't shown");
        m.shut();
        check(g_ov.boss.on, "his boss is there");
        // off: the page, the counts and the boss go
        g_state.me.contract_read = g_state.season_index;
        g_state.driver(g_state.player)->contract = g_state.year;
        offer(m.other);
        g.toggle("offers", false);
        g.toggle("boss", false);
        m.open(board::kOverview);
        check(board::tabs_in(2).count == 3 && !g_ov.offers.tab && g_ov.offers.waiting == 0 && !on_screen("Offers"), "off: no page");
        check(!g_ov.boss.on && on_screen("What they say about you") && !on_screen("Your boss"), "off: Overview as before");
        check(g_ov.home.you.go != v13::UiYou::Go::offers, "nor does Home speak of it");
        board::go(2, 3); // where Career was with the page
        frame({});
        frame({});
        check(board::page_key() == board::kCareer && on_screen("Career"), "a tab that isn't there any more");
        m.shut();
        g.toggle("offers", true);
        g.toggle("boss", true);
        m.open(board::kCareer);
        check(on_screen("What they say about you") && on_screen("What people remember"), "on: they are in Career");
        m.end();
    }
    begin("1.4.0: My Team: the page explains it");
    {
        Career c(g, baseline, "f1_career_2025", "f1_career_2025.my_team:{no-own}", "", SWOFTY_CAREER_MY_TEAM);
        c.load();
        for (int r = 0; r < 4; ++r)
            c.weekend(false);
        audit::hand_over();
        check(g_ov.offers.tab && g_ov.offers.list.empty() && g_ov.offers.why == "No offers in My Team" && !g_ov.boss.on, g_ov.offers.why);
        c.unload();
        audit::quiet();
    }
    end();
}

// what comes on screen: once, one a visit, the most urgent first
void calls(::fake::Game &g, const json::Value &baseline)
{
    begin("1.4.0: his offers and his boss on screen: one a visit, the most urgent first, never twice");
    Mine m(g, baseline, "calls");
    const int a = offer(m.other);
    offer(m.third);
    g.frames(0.1);
    m.show();
    auto tell = [&](const char *topic, const std::string &team) {
        ss::NewsItem n;
        n.id = g_state.next_news_id++;
        n.year = g_state.year, n.round = g_state.round;
        n.kind = "player", n.topic = topic;
        n.title_en = n.title = std::string("NEWS ") + topic;
        n.body_en = n.body = "The body.";
        n.driver = g_state.player, n.to = team, n.from = team == g_state.player_team ? std::string() : g_state.player_team;
        g_state.news.push_back(n);
        return n.id;
    };
    auto shown = [&] { // everything a visit shows of these, in order
        std::vector<std::string> out;
        for (int i = 0; i < 80; ++i) {
            const ovl::Show was = ovl::current;
            frame({});
            if (ovl::current == ovl::Show::yours && was == ovl::Show::none && ovl::told.on())
                out.push_back(ovl::story.topic);
            for (auto *t : {&band::at, &ovl::at})
                *t -= std::chrono::milliseconds(1500);
        }
        return out;
    };
    auto next_visit = [&] {
        g.frames(0.1);
        ++g_sessions;
        audit::hand_over();
        g_ov.press_popup = g_ov.race_report = g_ov.press_pending = g_ov.reveal_pending = false;
        g_ov.awards_pending = g_ov.cover_pending = 0;
    };
    tell("boss_no", g_state.player_team);
    tell("offer_no", m.third);
    tell("offer", m.third);
    const int last = tell("offer_last", m.other);
    tell("boss_goal", g_state.player_team);
    next_visit();
    std::vector<std::string> got = shown();
    check(got == std::vector<std::string>{"offer_last"}, "of five, the last race to answer: " + std::to_string(got.size()) + (got.empty() ? "" : " " + got[0]));
    check(g_ov.notices.unread >= 4, "the rest are on the bell");
    next_visit();
    check(shown().empty(), "and don't come at the next visit");
    m.c.game_save();
    m.c.unload();
    frame({});
    m.c.load();
    visit(m.c, g);
    m.show();
    next_visit();
    check(shown().empty(), "nor after loading");
    // the keys: 1 opens it, 2 sends it away
    const int fresh = tell("offer", m.other);
    next_visit();
    frame({});
    ovl::at -= std::chrono::milliseconds(800);
    frame({});
    check(ovl::current == ovl::Show::yours && on_screen("make you an offer") && on_screen("See the offer") && on_screen("Later") && !fake_overlay::held, "an offer, with its two buttons; the keys stay the game's");
    frame({'2'});
    frame({});
    check(ovl::current == ovl::Show::none && !g_board_open && ss::notice_unread(g_state, fresh), "2: later, and it waits on the bell");
    tell("offer_yes", m.other);
    next_visit();
    frame({});
    ovl::at -= std::chrono::milliseconds(800);
    frame({});
    check(on_screen("say yes"), "their answer");
    frame({'1'});
    frame({});
    frame({});
    check(g_board_open && board::section == 2 && board::page_key() == board::kOffers && board::answering.offer == a, "1 opens the page on that offer");
    g.frames(0.1);
    check(!ss::notice_unread(g_state, last) && !ss::notice_unread(g_state, fresh), "and all of that offer's story is read");
    m.shut();
    tell("boss_no", g_state.player_team);
    next_visit();
    frame({});
    ovl::at -= std::chrono::milliseconds(800);
    frame({});
    check(on_screen("Your boss says no") && on_screen("Your future") && on_screen("Close"), "his boss's answer");
    tap(static_cast<uint32_t>(panel_key_vk()));
    check(g_board_open && board::page_key() == board::kOverview, "the panel's key goes to his page");
    m.shut();
    // the option of what comes on screen
    g.pick("on_screen", "none");
    tell("offer", m.other);
    next_visit();
    check(shown().empty() && g_ov.notices.unread > 0, "nothing on screen: it is on the bell");
    g.pick("on_screen", "minimum");
    tell("offer_no", m.other);
    next_visit();
    check(shown().size() == 1, "only mine: it is his");
    g.pick("on_screen", "important");
    // the bell: one notification an offer; it leads to it; what the paddock remembers leads to the driver
    audit::hand_over();
    int of_offer = 0;
    for (const v13::UiNotice &n : g_ov.notices.list)
        of_offer += home13::about_offers(n.topic) && n.team_id == m.other;
    check(of_offer == 1, "one notification for the whole story of an offer: " + std::to_string(of_offer));
    {
        ss::NewsItem n;
        n.id = g_state.next_news_id++, n.year = g_state.year, n.round = g_state.round, n.kind = "memory", n.title = n.title_en = "IT IS REMEMBERED", n.body = n.body_en = "It is.";
        n.driver = g_state.team(m.other)->seats[0], n.to = m.other;
        g_state.news.push_back(n);
        n.id = g_state.next_news_id++, n.kind = "growth", n.topic = "first_title", n.title = n.title_en = "A FIRST TITLE";
        g_state.news.push_back(n);
        audit::hand_over();
        const v13::UiNotice *memory = g_ov.notices.with(n.id - 1), *title = g_ov.notices.with(n.id);
        check(memory && title && memory != title && memory->priority == 1 && title->priority == 0 && memory->groups && title->groups, "a memory and a first title: each alone, the title high");
        m.open(board::kOverview);
        board::open_bell(n.id - 1);
        frame({});
        frame({});
        tap(VK_RETURN);
        check(ui4::modal == ui4::K_DRIVER && ui4::modal_id == n.driver, "its driver's card opens from it");
        tap(VK_ESCAPE);
        board::open_bell(tell("offer_no", m.other));
        audit::hand_over();
        board::open_bell(g_state.news.back().id);
        frame({});
        frame({});
        tap(VK_RETURN);
        check(board::page_key() == board::kOffers && board::section == 2, "and an offer from its own");
        m.shut();
    }
    m.end();
}

void story(::fake::Game &g, const json::Value &baseline)
{
    begin("1.4.0: a driver's card has a second page, wherever it opens, and the way back stays");
    Mine m(g, baseline, "story", 4);
    const std::string one = "lando_norris", two = "max_verstappen";
    {
        std::lock_guard lock(g_lock);
        g_state.driver(one)->milestones = {{"debut", "mclaren_26", "", 2019, 1, 2}, {"sacked", "williams_26", "", 2024, 9, 4}, {"title", "mclaren_26", "", 2025, 24, 5}};
        g_state.rivalries = {{one, two, "incident", 3, g_state.year}};
    }
    m.open(board::kDrivers);
    board::open_driver(one);
    frame({});
    tap(VK_TAB);
    check(ui4::modal == ui4::K_STORY && on_screen("What people remember") && on_screen("2025") && on_screen("Rivalries"), "Tab: his story");
    const UiDriverCard *c = g_ov.card(one);
    check(c && c->story.size() == 3 && c->story[0].year == 2025 && c->story[1].bad && !c->story[1].line.empty() && c->rivals.size() == 1 && c->rivals[0].level == 3, "the newest first, and his rival");
    tap(VK_RETURN);
    check(ui4::modal == ui4::K_DRIVER && ui4::modal_id == two, "Enter on the rival: his card");
    tap(VK_ESCAPE);
    check(ui4::modal == ui4::K_STORY && ui4::modal_id == one, "Esc: the story again");
    trigger(false);
    check(ui4::modal == ui4::K_DRIVER && ui4::modal_id == one, "LT: his card");
    trigger(true);
    tap(VK_ESCAPE);
    check(ui4::modal == 0 && g_board_open && board::page_key() == board::kDrivers, "Esc: the page it came from");
    // through a list, the page stays
    board::focus = board::kRows;
    tap(VK_RETURN);
    tap(VK_TAB);
    const std::string was = ui4::modal_id;
    tap(VK_RIGHT);
    check(ui4::modal == ui4::K_STORY && ui4::modal_id != was, "right: the next driver's story");
    tap(VK_TAB);
    tap(VK_ESCAPE);
    // from the search
    tap(VK_OEM_2);
    ui4::gquery = "norris";
    frame({});
    tap(VK_RETURN);
    tap(VK_TAB);
    check(ui4::modal == ui4::K_STORY && ui4::modal_id == one, "from the search too");
    tap(VK_ESCAPE);
    check(ui4::modal == ui4::K_SEARCH, "and back to it");
    tap(VK_ESCAPE);
    // nobody remembers anything
    board::open_driver(two);
    g_state.driver(two)->milestones.clear();
    g_state.rivalries.clear();
    audit::hand_over();
    frame({});
    tap(VK_TAB);
    check(on_screen("Nothing yet.") && on_screen("No bad blood with anybody."), "an empty one says so");
    tap(VK_ESCAPE);
    m.shut();
    // everything, with offers in front of him and long names
    {
        std::lock_guard lock(g_lock);
        g_state.driver(one)->milestones = {{"debut", "mclaren_26", "", 2019, 1, 2}, {"rivalry", "", two, 2025, 9, 4}};
        g_state.rivalries = {{one, two, "seat", 2, g_state.year}};
        offer(m.other);
        offer(g_state.player_team, "first", 1, "asked", true);
        for (ss::Team &t : g_state.teams)
            if (t.active)
                t.name += "-AMG PETRONAS Formula One Team";
    }
    new_look_test::walk_here(g, "with offers, a boss and stories");
    m.end();
}
} // namespace player_panel_test
