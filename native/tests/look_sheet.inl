// 1.3.0: every piece of the new look on three sheets, at five screens and with names and labels that are too long: what
// tools\\clip_check.py --estricto reads. Included by overlay_preview.cpp:
//   overlay_preview.exe <baseline.json> v13 <out dir>
namespace {
namespace sheet {
// one of the overlays, as it stands in the globals
void draw_sample(ov::Paint *p, v13::ShowKind kind, const ov::Input &in)
{
    switch (kind) {
    case v13::ShowKind::band: band::draw(p); break;
    case v13::ShowKind::interest: onscreen::interest(p); break;
    case v13::ShowKind::press: onscreen::press(p, in); break;
    case v13::ShowKind::yours: onscreen::yours(p, in); break;
    case v13::ShowKind::story: onscreen::story(p); break;
    case v13::ShowKind::strip: onscreen::deadline(p); break;
    case v13::ShowKind::report: onscreen::report(p); break;
    case v13::ShowKind::before: onscreen::before(p); break;
    case v13::ShowKind::awards: onscreen::awards(p, in); break;
    case v13::ShowKind::cover: onscreen::cover(p, in); break;
    case v13::ShowKind::reveal: onscreen::reveal(p, in); break;
    case v13::ShowKind::summary: onscreen::summary(p, in); break;
    }
}

using namespace look;
constexpr const char *kLong = "Wilhelmina van der Garde-H\xC3\xBClkenberg";
constexpr uint32_t kBlue = 0x1668E3, kGreen = 0x1F8F6D, kTeal = 0x27D8C0, kGrey = 0xB9BEC2;

void ground(const Stage &s) { ov::rect(s.p, s.left(), s.top(), s.right() - s.left(), s.bottom() - s.top(), kBlack); }

void pieces(const Stage &s)
{
    ground(s);
    ov::rect(s.p, 960, s.top(), s.right() - 960, 420 - s.top(), kWhite);
    put(s, kMargin, 70, head(62), "The nine states");
    put(s, 1000, 70, head(62, kBlack), "On white");
    for (int i = 0; i < kStatusCount; ++i) {
        const Status st = static_cast<Status>(i);
        const float y = 150 + 58 * static_cast<float>(i % 5), x = i < 5 ? 0.0f : 420.0f;
        status_label(s, kMargin + x, y, st, status_name(st), 26, 380);
        status_label(s, 1000 + x, y, st, status_name(st), 26, 380, true);
    }
    status_label(s, kMargin + 420, 382, Status::negotiating, "Verhandlungen \xC3\xBC" "ber einen neuen Vertrag", 26, 380);
    status_label(s, 1420, 382, Status::negotiating, "\xD0\x9F\xD0\xB5\xD1\x80\xD0\xB5\xD0\xB3\xD0\xBE\xD0\xB2\xD0\xBE\xD1\x80\xD1\x8B \xD0\xBE \xD0\xBD\xD0\xBE\xD0\xB2\xD0\xBE\xD0\xBC \xD0\xBA\xD0\xBE\xD0\xBD\xD1\x82\xD1\x80\xD0\xB0\xD0\xBA\xD1\x82\xD0\xB5", 26, 380, true);
    // teams, tabs, unread
    float x = kMargin + 8;
    for (auto [code, col] : {std::pair{"MCL", 0xFF8000u}, {"FER", 0xE8002Du}, {"RBR", 0x2F5FC4u}, {"MER", kTeal}, {"AMR", kGreen}, {"HAA", kGrey}, {"WIL", kBlue}, {"MMWM", 0x45D24Au}})
        x += tag(s, x, 480, code, col) + 14;
    x += tag_none(s, x, 480, "None") + 30;
    x += badge(s, x, 480, 7) + 12;
    x += badge(s, x, 480, 412) + 40;
    for (const char *t : {"Moves", "Timeline", "News"})
        x += tab(s, x, 480, t, t[0] == 'T') + 32;
    // controls
    x = kMargin + 8;
    x += button(s, x, 540, "See the details") + 12;
    x += button(s, x, 540, "Follow", Button::white) + 12;
    x += button(s, x, 540, "Compare teams", Button::quiet) + 12;
    x += button(s, x, 540, "Hover", Button::main, false, true) + 40;
    for (auto [k, w] : {std::pair{"A", "Open"}, {"LT RT", "Tab"}, {"F7", "Close"}})
        x += key(s, x, 572, k, w) + 32;
    // figures
    bar(s, kMargin + 8, 650, 560, 44, 0.72f, ui::rgb(kBlue));
    bar(s, kMargin + 8, 710, 560, 16, 0.31f, kWhite);
    bar(s, kMargin + 8, 742, 560, 16, 0, kWhite);
    change(s, 760, 672, 0.8f, 50);
    change(s, 900, 672, -11.4f, 50);
    change(s, 1000, 672, 0.02f, 50);
    spark(s, 1080, 650, 740, 110, {84.2f, 84.6f, 84.3f, 85.1f, 85.8f, 85.4f, 86.3f, 86.9f, 87.2f, 87.1f, 88.2f, 89.0f});
    notice(s, kMargin, 810, 860, Status::rejected, "The game\xE2\x80\x99s grid can\xE2\x80\x99t be read", "Nothing has been changed in your career. Go to Team HQ and open the panel again.");
    notice(s, 1012, 810, 860, Status::unavailable, "In dieser Karriere gibt es keinen Transfermarkt", "Silly Season doesn\xE2\x80\x99t work with Old_Progressive seasons. It works with Progressive Career.");
}

void front(const Stage &s)
{
    ground(s);
    const float h = 650, at = h, seam_x = 1168;
    ov::gradient(s.p, s.left(), s.top(), s.right() - s.left(), h - s.top(), ui::rgb(kBlue), ui::shade(ui::rgb(kBlue), 0.45f), false);
    {
        const float top = lean_x(seam_x, at, s.top()), foot = seam_x;
        const float pts[8] = {top, s.top(), s.right(), s.top(), s.right(), h, foot, h};
        ov::polygon(s.p, pts, 4, ui::shade(ui::rgb(kGreen), 0.7f));
    }
    stripes(s, 60, s.top(), h - s.top(), 5, 200, 70);
    split_letters(s, 1230, 385, 560, "S\xC3\x89\xC3\x9C", 0x9CC4FF57, kWhite, seam_x, at);
    seam(s, seam_x, at, s.top(), h);
    seam(s, seam_x - 30, at, s.top(), h, 10, 0xFFFFFF80);
    status_mark(s, kMargin + 14, 350, 14, Status::confirmed, kWhite, 0x0A3F98FF);
    put(s, kMargin + 40, 350, body(27, kWhite, kLeft, true), "Confirmed after Round 12");
    put(s, kMargin, 440, head(138), "Sainz signs for", 900);
    put(s, kMargin, 562, head(138), "Aston Martin", 900);
    put(s, kW - kMargin, 560, body(27, kWhite, kRight, true), "2026 to 2028");
    put(s, kW - kMargin, 594, body(27, kWhite, kRight), "He takes the seat Alonso leaves");
    letters(s, 330, 860, 380, "HAD", status_colour(Status::rumour), status_solid(Status::rumour));
    letters(s, 960, 860, 380, "RUS", kWhite, status_solid(Status::pending));
    letters(s, 1600, 860, 380, "\xC5\x81\xC3\x96\xD0\x96", status_colour(Status::negotiating), false);
}

void page(const Stage &s)
{
    ground(s);
    slab(s, 1200, 92, s.bottom(), kBlue, "WIL");
    put(s, kMargin, 160, head(96), "Market");
    struct Row { const char *who, *from, *to; uint32_t a, b; Status st; const char *say; const char *pct; };
    const Row rows[] = {{"You", "HAA", "WIL", kGrey, kBlue, Status::negotiating, "Negotiating", "72%"}, {"Carlos Sainz", "WIL", "AMR", kBlue, kGreen, Status::confirmed, "Confirmed", "100%"},
                        {kLong, "MER", "MER", kTeal, kTeal, Status::pending, "\xC3\x9C" "bereinkunft erzielt", "94%"}, {"Andrea Kimi Antonelli", nullptr, "MER", 0, kTeal, Status::cancelled, "Cancelled", "Closed"}};
    float y = 232;
    for (int i = 0; i < 4; ++i) {
        const Row &r = rows[i];
        const bool on = i == 0;
        const float h = on ? 112.0f : 72.0f, cy = y + h / 2;
        const uint32_t ink = on ? kBlack : kWhite;
        if (on)
            ov::rect(s.p, s.left(), y, 1178 - s.left(), h, kWhite);
        else
            rule(s, s.left(), y, 1178 - s.left());
        put(s, kMargin, cy, head(on ? 84.0f : 44.0f, ink), r.who, 320, 30);
        if (r.from)
            tag(s, 402, cy, r.from, r.a);
        else
            tag_none(s, 402, cy, "None");
        tag(s, 502, cy, r.to, r.b);
        status_label(s, 600, cy, r.st, r.say, 26, 215, on);
        put(s, 840, cy, body(25, ink), "2026\xE2\x80\x93" "2027", 150);
        put(s, 1168, cy, head(on ? 70.0f : 42.0f, ink, kRight), r.pct, 170);
        y += h;
    }
    const float right = kW - kMargin;
    put(s, right, 160, body(26, status_colour(Status::negotiating), kRight, true), "Negotiating");
    put(s, right, 240, head(104, kWhite, kRight), "You to", 400, 50);
    put(s, right, 332, head(104, kWhite, kRight), "Aston Martin Aramco", 440, 50);
    button(s, 1340, 922, "See the details");
}

void all(const std::filesystem::path &dir)
{
    std::filesystem::create_directories(dir);
    struct Size { float w, h; const char *name; };
    for (Size z : {Size{1920, 1080, "1080"}, Size{1280, 720, "720"}, Size{2560, 1440, "1440"}, Size{3840, 2160, "2160"}, Size{3440, 1440, "219"}, Size{1280, 1024, "54"}}) {
        preview::W = z.w;
        preview::H = z.h;
        const std::pair<const char *, void (*)(const Stage &)> sheets[] = {{"pieces", pieces}, {"front", front}, {"page", page}};
        for (auto [name, draw] : sheets) {
            preview::begin();
            {
                Stage s(reinterpret_cast<ov::Paint *>(1));
                draw(s);
            }
            preview::save(dir / (std::string(name) + "_" + z.name + ".svg"));
        }
    }
    std::printf("the new look: %d sheets\n", 18);
}

// 1.4.2: the seats given by hand, the agent and the yearbook
void next_pages(const std::filesystem::path &dir, const std::string &lang)
{
    using namespace player_samples;
    std::filesystem::create_directories(dir);
    const auto past = std::chrono::steady_clock::now() - std::chrono::seconds(2);
    ov::Paint *const p = reinterpret_cast<ov::Paint *>(1);
    const ss::State was = g_state;
    ss::Settings s = settings_in(lang);
    std::string end;
    auto shot = [&](const std::string &name) {
        for (int i = 0; i < 2; ++i) {
            preview::begin();
            board::draw(p, ov::Input{}, 1.0f);
        }
        preview::save(dir / (lang + "_" + name + end + ".svg"));
    };
    auto fresh = [&] {
        g_ov = OverlayData{};
        update_overlay(s);
        g_ov.press_pending = false;
        board::reset();
        board::opened();
        board::front_at = past;
        ui4::modal = 0;
        ui4::modal_back.clear();
    };
    auto look = [&](board::Key key, int focus = board::kNothing) {
        board::go_page(key);
        preview::begin();
        board::draw(p, ov::Input{}, 1.0f);
        if (focus != board::kNothing)
            board::focus = focus;
    };
    auto career = [&](Offers which) {
        g_state = was;
        g_state.press.reset();
        g_state.game_rows_known = false;
        put(g_state, which);
        put_story(g_state, g_state.player, false);
    };
    auto seat_of = [&](const char *team) {
        for (size_t i = 0; i < g_ov.grid.size(); ++i)
            if (g_ov.grid[i].id == team)
                return static_cast<int>(i);
        return 0;
    };
    // on this row of the list: the first with that state
    auto row = [&](const char *state) {
        int at = 0;
        for (const v13::UiHandDriver &u : g_ov.hand.drivers) {
            if (u.id == "charles_leclerc") // he has the other car: not on Ferrari's list
                continue;
            if (u.state == state)
                break;
            ++at;
        }
        board::focus = board::kRows + std::min(at, static_cast<int>(g_ov.hand.drivers.size()) - 1);
        board::by_keys = true;
    };
    auto open_list = [&](board::Choosing::What what, const char *team, int seat, const std::string &driver = {}) {
        board::open_list(what);
        board::choosing.team_id = team;
        board::choosing.seat = seat;
        board::choosing.driver_id = driver;
        preview::begin();
        board::draw(p, ov::Input{}, 1.0f);
    };
    auto all = [&] {
        career(Offers::three);
        fresh();
        look(board::kNext);
        shot("hand_empty");
        ss::pick_seat(g_state, s, "ferrari", 1, "oliver_bearman");
        ss::pick_seat(g_state, s, "haas", 1, "oscar_piastri");
        fresh();
        look(board::kNext, board::kRows + 2 * seat_of("ferrari") + 1);
        shot("hand_grid");
        open_list(board::Choosing::driver, "ferrari", 1);
        shot("hand_list");
        row("contract");
        shot("hand_contract");
        board::focus = board::kButton + 2;
        shot("hand_swap");
        row("official");
        shot("hand_official");
        row("retiring");
        shot("hand_retiring");
        board::leave_list();
        open_list(board::Choosing::driver, "forceindia", 1);
        row("free");
        board::choosing.filter = 2;
        shot("hand_free");
        // 1.4.3: the grid after a swap, and the contracts
        std::string kid;
        board::leave_list();
        ss::swap_seats(g_state, s, "ferrari", 1, "max_verstappen");
        fresh();
        look(board::kNext, board::kRows + 2 * seat_of("ferrari") + 1);
        shot("swap_grid");
        ss::renew(g_state, s, "lando_norris", 1);
        fresh();
        look(board::kContracts);
        auto on = [&](const char *who) {
            for (size_t i = 0; i < board::contract_rows.size(); ++i)
                if (board::contract_rows[i] == who)
                    board::focus = board::kRows + static_cast<int>(i);
            board::by_keys = true;
        };
        on("lance_stroll");
        shot("contracts_hand");
        open_list(board::Choosing::renew, "", 0, "lance_stroll");
        board::focus = board::kRows + 1;
        shot("renew");
        board::leave_list();
        open_list(board::Choosing::renew, "", 0, "lando_norris");
        shot("renew_again");
        board::leave_list();
        open_list(board::Choosing::renew, "", 0, "max_verstappen");
        shot("renew_no");
        // 1.4.5: who stops, and who is talked out of it
        board::leave_list();
        std::string stops;
        for (const auto &[id, d] : g_state.drivers)
            if (d.retiring && !d.team.empty() && stops.empty())
                stops = id;
        open_list(board::Choosing::renew, "", 0, stops);
        shot("convince");
        board::leave_list();
        open_list(board::Choosing::renew, "", 0, "lance_stroll");
        board::focus = board::kRows + g_ov.hand.renew["lance_stroll"].most + 1;
        shot("stop");
        board::leave_list();
        ss::keep_driver(g_state, s, stops);
        ss::stop_driver(g_state, s, "lewis_hamilton");
        fresh();
        look(board::kContracts);
        on("lewis_hamilton");
        shot("contracts_stop");
        open_list(board::Choosing::renew, "", 0, stops);
        shot("convinced");
        board::leave_list();
        open_list(board::Choosing::renew, "", 0, "lewis_hamilton");
        shot("stop_again");
        board::leave_list();
        board::go(0, 0);
        open_list(board::Choosing::guide, "", 0);
        board::choosing.first = true;
        shot("guide");
        board::choosing.first = false;
        board::focus = board::kRows + 3;
        shot("guide_young");
        board::leave_list();
        for (const auto &[id, r] : g_ov.hand.renew) // one whose contract ends, renewed and announced
            if (r.state == "can" && r.from == g_state.year && id != "yuki_tsunoda") {
                kid = id;
                break;
            }
        board::leave_list();
        if (!kid.empty() && ss::renew(g_state, s, kid, 2)) {
            ss::Deal d;
            d.id = 9100, d.driver = kid, d.team = g_state.driver(kid)->team, d.kind = "renewal", d.year = g_state.year + 1, d.until = g_state.year + 2, d.stage = ss::Stage::official;
            g_state.deals.push_back(d);
            g_state.picks.back().told = true;
            fresh();
            look(board::kContracts);
            on(kid.c_str());
            shot("contracts_done");
            open_list(board::Choosing::renew, "", 0, kid);
            shot("renew_done");
            board::leave_list();
        }
        kid.clear();
        board::leave_list();
        for (const auto &[id, team] : g_ov.hand.young)
            if (kid.empty() || id < kid)
                kid = id;
        look(board::kFormula2);
        shot("academy_page");
        open_list(board::Choosing::academy, "", 0, kid);
        shot("academy_list");
        // his agent
        career(Offers::none);
        fresh();
        look(board::kAgent);
        shot("agent_new");
        ss::ask_agent(g_state, s, "team", "forceindia");
        g_state.me.agent.since = 4;
        g_state.me.agent.work = {{"forceindia", 7}};
        g_state.me.agent.log = {{"lunch", "forceindia", 6, 2}, {"times", "forceindia", 9, 3}, {"praise", "forceindia", 11, 2}};
        g_state.deals.clear();
        for (const char *team : {"williams", "forceindia"}) {
            ss::Deal d;
            d.id = 9001 + static_cast<int>(g_state.deals.size()), d.driver = "charles_leclerc", d.team = team, d.kind = "transfer", d.year = g_state.year + 1, d.stage = ss::Stage::rumour;
            d.fake = team[0] == 'f';
            g_state.deals.push_back(d);
        }
        fresh();
        look(board::kAgent);
        shot("agent_team");
        board::focus = board::kButton;
        board::choosing.leak_sure = true;
        shot("agent_leak");
        open_list(board::Choosing::team, "", 0);
        shot("agent_teams");
        ss::ask_agent(g_state, s, "stay");
        g_state.me.agent.log.push_back({"boss", "williams", 12, 1});
        fresh();
        look(board::kAgent);
        shot("agent_stay");
        g_state.me.offers.clear();
        put(g_state, Offers::agreed);
        fresh();
        look(board::kAgent);
        shot("agent_settled");
        // the yearbook
        g_state = was;
        ss::Settings quick = s;
        uint64_t seed = 11;
        while (!g_state.finalised) {
            race(g_state, seed);
            ss::complete_round(g_state, quick, g_state.round + 1, 24);
        }
        fresh();
        look(board::kSeason);
        shot("season");
        board::reading = {true, false, 0, 2};
        shot("book");
        if (!g_ov.books.empty()) {
            v13::UiBook &b = g_ov.books.front();
            b.champion = "Andrea Kimi Antonelli";
            b.letters = "ANT";
            shot("book_long");
            b.mine.clear();
            b.market.resize(std::min<size_t>(1, b.market.size()));
            b.moments.resize(std::min<size_t>(1, b.moments.size()));
            board::reading.clean = true;
            shot("book_bare");
            ovl::book_local = g_ov.books.front().year;
            ovl::at = past;
            preview::begin();
            onscreen::book(p, ov::Input{});
            preview::save(dir / (lang + "_on_book" + end + ".svg"));
        }
        board::reading = {};
    };
    all();
    career(Offers::none);
    g_state.observer = true;
    fresh();
    look(board::kAgent);
    shot("agent_not_here");
    for (auto [w, h, name] : {std::tuple{1280.0f, 720.0f, "_720"}, {3440.0f, 1440.0f, "_219"}, {1280.0f, 1024.0f, "_54"}}) {
        preview::W = w;
        preview::H = h;
        end = name;
        all();
    }
    preview::W = 1920, preview::H = 1080;
    g_state = was;
    std::printf("next season, agent and yearbook: done\n");
}

// 1.4.0: his offers, his boss and the stories, on the pages and on screen
void player_pages(const std::filesystem::path &dir, const std::string &lang)
{
    using namespace player_samples;
    std::filesystem::create_directories(dir);
    const auto past = std::chrono::steady_clock::now() - std::chrono::seconds(2);
    ov::Paint *const p = reinterpret_cast<ov::Paint *>(1);
    const ss::State was = g_state;
    ss::Settings s = settings_in(lang);
    auto save = [&](const std::string &name) { preview::save(dir / (lang + "_" + name + ".svg")); };
    auto shot = [&](const std::string &name) {
        for (int i = 0; i < 2; ++i) {
            preview::begin();
            board::draw(p, ov::Input{}, 1.0f);
        }
        save(name);
    };
    auto fresh = [&] {
        g_ov = OverlayData{};
        update_overlay(s);
        g_ov.press_pending = false;
        board::reset();
        board::opened();
        board::front_at = past;
        ui4::modal = 0;
        ui4::modal_back.clear();
    };
    auto career = [&](Offers which, bool stories = true) {
        g_state = was;
        g_state.press.reset();
        put(g_state, which);
        if (stories)
            put_story(g_state, g_state.player, false);
        fresh();
    };
    auto page = [&](const std::string &name, board::Key key, int focus = board::kNothing) {
        board::go_page(key);
        if (focus != board::kNothing) {
            preview::begin();
            board::draw(p, ov::Input{}, 1.0f);
            board::focus = focus;
        }
        shot(name);
    };
    auto all = [&](const std::string &end) {
        career(Offers::three);
        page("offers" + end, board::kOffers);
        page("offers_second" + end, board::kOffers, board::kRows + 1);
        page("overview" + end, board::kOverview);
        page("career" + end, board::kCareer);
        put_story(g_state, "charles_leclerc", false);
        fresh();
        board::open_driver("charles_leclerc");
        board::other_card_page();
        shot("story" + end);
        ui4::modal = 0;
    };
    all("");
    board::go_page(board::kOffers);
    preview::begin();
    board::draw(p, ov::Input{}, 1.0f);
    board::focus = board::kAccept;
    board::answering.sure = board::kAccept;
    shot("offers_sure");
    board::answering.asking = true;
    board::focus = board::kAskRole;
    shot("offers_improve");
    board::answering = {};
    page("offers_own", board::kOffers, board::kRows + 2);
    board::reset();
    board::opened();
    board::front_at = past;
    shot("home_offer");
    career(Offers::asked_once);
    page("offers_no_more", board::kOffers);
    career(Offers::used);
    page("offers_used", board::kOffers);
    for (auto [name, which] : {std::pair{"agreed", Offers::agreed}, {"signed", Offers::signed_up}, {"staying", Offers::staying}}) {
        career(which);
        s.any_team = which != Offers::agreed;
        fresh();
        page(std::string("offers_") + name, board::kOffers);
        page(std::string("overview_") + name, board::kOverview);
        page(std::string("next_") + name, board::kNext);
        page(std::string("contracts_") + name, board::kContracts);
        page(std::string("moves_") + name, board::kMoves);
        page(std::string("career_") + name, board::kCareer);
        page(std::string("press_") + name, board::kPress);
        page(std::string("shortlist_") + name, board::kShortlist);
        board::reset();
        board::opened();
        board::front_at = past;
        shot(std::string("home_") + name);
    }
    career(Offers::closed);
    page("offers_closed", board::kOffers);
    page("offers_closed_own", board::kOffers, board::kRows + 2);
    // nothing on the page, and why
    career(Offers::none);
    page("offers_soon", board::kOffers);
    g_state.driver(g_state.player)->contract = g_state.year + 2;
    fresh();
    page("offers_none", board::kOffers);
    page("overview_no_offers", board::kOverview);
    g_state.me.contract_read = -1;
    fresh();
    page("offers_unread", board::kOffers);
    g_state.observer = true;
    fresh();
    page("offers_not_here", board::kOffers);
    // the options off: as in 1.3.2
    career(Offers::none);
    s.offers = s.boss = false;
    fresh();
    page("off_overview", board::kOverview);
    page("off_career", board::kCareer);
    s.offers = s.boss = true;
    // a card without a story, and one with all it can hold
    career(Offers::three, false);
    board::open_driver("oscar_piastri");
    shot("card_tabs");
    board::other_card_page();
    shot("story_empty");
    ui4::modal = 0;
    page("career_empty", board::kCareer);
    // the longest names: the team, the team-mate, everybody
    for (ss::Team &t : g_state.teams)
        if (t.id == "forceindia" || t.id == "williams")
            t.name = t.id == "williams" ? "Visa Cash App Racing Bulls" : "BWT Alpine Endurance Aston Martin";
    put_story(g_state, "charles_leclerc", true);
    put_story(g_state, g_state.player, true);
    for (const char *id : {"charles_leclerc", "oliver_bearman"})
        g_state.driver(id)->name = kLongName;
    for (const std::string &who : g_state.team("forceindia")->seats)
        g_state.driver(who)->name = kLongName;
    fresh();
    page("long_offers", board::kOffers);
    page("long_overview", board::kOverview);
    page("long_career", board::kCareer);
    board::reset();
    board::opened();
    board::front_at = past;
    shot("long_home");
    board::open_driver("charles_leclerc");
    shot("long_card");
    board::other_card_page();
    shot("long_story");
    ui4::modal = 0;
    // on screen
    auto call = [&](const std::string &name, const char *topic, const char *team, const std::string &body, const char *state = "open") {
        for (ss::Offer &o : g_state.me.offers)
            if (o.team == team)
                o.state = state;
        const ss::text::Lang l = g_ov.lang;
        const home13::HomeBuilder b{g_state, s, g_ov, l, home13::tidy_of(g_state)};
        ovl::told = home13::PlayerBuilder{b, g_state, s, g_ov}.call(story(g_state, topic, team, body));
        ovl::at = past;
        preview::begin();
        onscreen::yours(p, ov::Input{});
        save(name);
    };
    const ss::text::Lang l = g_ov.lang;
    auto calls = [&](const std::string &end) {
        call("on_offer" + end, "offer", "forceindia", "");
        call("on_yes" + end, "offer_yes", "renault", ss::text::offer_answer(l, 0, "Alpine", "yes", "role", "first", 0, 2));
        call("on_last" + end, "offer_last", "forceindia", ss::text::offer_last(l, 0, g_state.team("forceindia")->name));
        call("on_boss_no" + end, "boss_no", "williams", ss::text::request_answer(l, 1, false, "no_contract", "Marcus Hale", "Williams", "Carlos Sainz"));
    };
    calls("_long");
    career(Offers::three);
    calls("");
    call("on_no", "offer_no", "renault", ss::text::offer_answer(l, 0, "Alpine", "no", "goal", "first", 0, 2));
    call("on_out", "offer_out", "renault", ss::text::offer_answer(l, 0, "Alpine", "withdrawn", "goal", "first", 0, 2), "withdrawn");
    call("on_gone", "offer_gone", "renault", ss::text::offer_gone(l, 0, "Alpine", true), "withdrawn");
    call("on_no_renewal", "no_renewal", "williams", ss::text::no_renewal(l, 0, "Williams"), "withdrawn");
    call("on_kept", "deal_kept", "forceindia", ss::text::deal_kept(l, 0, "Aston Martin", false, 8));
    call("on_off", "deal_broken", "forceindia", ss::text::deal_not_closed(l, 0, "Aston Martin", "Williams", true));
    call("on_boss_yes", "boss_trying", "williams", ss::text::request_answer(l, 0, false, "trying", "Marcus Hale", "Williams", "Carlos Sainz"));
    g_ov.corner = 2, g_ov.overlay_size = 2;
    call("on_offer_large", "offer", "forceindia", "");
    g_ov.corner = 1, g_ov.overlay_size = 0;
    ui4::pad_mode = true;
    call("on_offer_small", "offer", "forceindia", "");
    ui4::pad_mode = false;
    g_ov.corner = 0, g_ov.overlay_size = 1;
    // every screen
    for (auto [w, h, name] : {std::tuple{1280.0f, 720.0f, "_720"}, {3440.0f, 1440.0f, "_219"}, {1280.0f, 1024.0f, "_54"}}) {
        preview::W = w;
        preview::H = h;
        all(name);
        call(std::string("on_offer") + name, "offer", "forceindia", "");
    }
    preview::W = 1920;
    preview::H = 1080;
    g_state = was;
}

// the pages and the bands as the game draws them, over a market the engine played: overlay_preview.exe <baseline> home
// <lang> <rounds> <dir>
void pages(const std::filesystem::path &dir, const std::string &lang)
{
    std::filesystem::create_directories(dir);
    const auto past = std::chrono::steady_clock::now() - std::chrono::seconds(2);
    ov::Paint *const p = reinterpret_cast<ov::Paint *>(1);
    const OverlayData plain = g_ov;
    auto size = [](float w, float h) {
        preview::W = w;
        preview::H = h;
    };
    auto shot = [&](const std::string &name) { // twice: the first frame decides what is picked
        ov::Input in;
        for (int i = 0; i < 2; ++i) {
            preview::begin();
            board::draw(p, in, 1.0f);
        }
        preview::save(dir / (lang + "_" + name + ".svg"));
    };
    auto page = [&](const std::string &name, int front, int picked = board::kNothing) {
        board::reset();
        board::opened();
        g_ov.home.front = front ? board::sample_front(g_ov.lang, front) : plain.home.front;
        board::front_at = past;
        if (picked != board::kNothing) {
            preview::begin();
            board::draw(p, ov::Input{}, 1.0f);
            board::focus = picked;
        }
        shot(name);
    };
    auto tab = [&](const std::string &name, int section, int at, int cur = 0, int filter = 0) {
        board::reset();
        board::opened();
        board::go(section, at);
        board::lists[board::page_key()].filter = filter;
        if (cur) {
            preview::begin();
            board::draw(p, ov::Input{}, 1.0f);
            board::focus = board::kRows + cur;
            board::by_keys = true;
        }
        shot(name);
    };
    const char *names[7][5] = {{}, {"moves", "timeline", "news"}, {"overview", "offers", "agent", "press", "career"}, {"drivers", "teams", "next", "contracts", "standings"}, {"shortlist", "f2", "free"}, {"season", "records", "awards"}};
    auto every = [&](const std::string &before) {
        for (int s = 1; s < 6; ++s)
            for (int i = 0; i < board::tabs_in(s).count; ++i)
                tab(before + names[s][i + (s == 2 && i && board::tabs_in(s).count == 3 ? 2 : 0)], s, i, // without the option there are no Offers
                     (s == 3 && i < 2) || (s == 1 && i != 1) || s == 4 ? 3 : 0);
    };
    // the bell: all of it, one picked further down, by a group, nothing left to read, a filter with nothing
    auto bell = [&](const std::string &name, int row = 0, int group = 0, bool all = false, const std::string &driver = {}) {
        board::reset();
        board::opened();
        board::open_bell(0);
        board::looking.group = group;
        board::looking.all = board::looking.all || all;
        board::looking.driver = board::looking.driver_name = driver;
        if (row) {
            preview::begin();
            board::draw(p, ov::Input{}, 1.0f);
            board::focus = board::kRows + row;
            board::by_keys = true;
        }
        shot(name);
    };
    bell("bell");
    bell("bell_all", 9, 0, true);
    bell("bell_rumours", 1, 4, true);
    bell("bell_you", 0, 1, true);
    bell("bell_nothing", 0, 0, true, "nobody");
    {
        const v13::UiNotices was = g_ov.notices;
        for (v13::UiNotice &n : g_ov.notices.list)
            n.unread = false;
        g_ov.notices.count();
        board::reset();
        board::opened();
        board::open_bell(0);
        board::looking.all = false;
        shot("bell_read");
        g_ov.notices = was;
    }
    page("home", 0);
    page("home_signing", 1, board::kNews + 1);
    page("home_rumour", 2, board::kSide);
    page("home_retirement", 3, board::kFront);
    page("home_you", 4);
    page("home_quiet", 5);
    every("");
    tab("audit", 3, 2);
    board::against_game = true;
    g_at_hq = true;
    shot("audit");
    g_at_hq = false;
    // the cards, on a driver with everything to say
    auto card = [&](const std::string &name, int kind, const std::string &id) {
        board::reset();
        board::opened();
        ui4::modal = 0;
        ui4::modal_back.clear();
        ui4::open_card(kind, id);
        ui4::modal_at = past;
        shot(name);
        ui4::modal = 0;
        ui4::modal_back.clear();
    };
    if (g_ov.drivers.size() > 4 && !g_ov.team_cards.empty()) {
        std::string busy = g_ov.drivers[2].id;
        for (const v13::UiMoveRow &m : g_ov.pages.moves)
            if (m.status == Status::confirmed && !m.you)
                busy = m.driver_id;
        card("card", ui4::K_DRIVER, busy);
        card("card_you", ui4::K_DRIVER, board::player_id());
        if (UiDriverCard *c = const_cast<UiDriverCard *>(g_ov.card(busy))) {
            const UiDriverCard was = *c;
            c->wants_out = c->pressure = c->feud = true;
            c->clause = 5;
            c->backing = 25;
            c->t_on = true;
            c->t_rounds = 12, c->t_overtakes = 104, c->t_incidents = 12, c->t_failures = 3;
            for (int i = 0; i < 5; ++i)
                c->path.push_back({g_ov.year - 5 + i, "Racing Bulls", "RB", 0x6C8CFF});
            c->awards = {"Champion 2024", "Rookie of the year 2020", "Champion 2025"};
            card("card_full", ui4::K_DRIVER, busy);
            *c = was;
        }
        if (!g_ov.f2.empty())
            card("card_f2", ui4::K_DRIVER, g_ov.f2.front().id);
        card("team", ui4::K_TEAM, g_ov.team_cards[4].id);
        card("team_first", ui4::K_TEAM, g_ov.team_cards[0].id);
        card("compare", board::kCompareDrivers, board::player_id() + "|" + busy);
        card("compare_teams", board::kCompareTeams, g_ov.team_cards[0].id + "|" + g_ov.team_cards[2].id);
        ui4::open_search();
        ui4::gquery = "le";
        ui4::modal_at = past;
        shot("search");
        ui4::gquery = "zzz";
        shot("search_none");
        ui4::modal = 0;
    }
    // what the white panel can say
    using Go = v13::UiYou::Go;
    auto T = [&](const char *en) { return std::string(tr(g_ov.lang, en)); };
    g_ov.home.you = {Go::press, Status::pending, T("Press conference"), T("The press is waiting"),
                     plain.press_question.empty() ? ss::text::q_future(g_ov.lang, 0, "Red Bull Racing") : plain.press_question, T("Answer")};
    g_ov.home.seats_moving = false;
    page("home_press", 1);
    g_ov.home.you = {Go::future, Status::negotiating, T("Interest in you"), home13::words(tr(g_ov.lang, "%1 want you"), "Red Bull Racing"),
                     strf(tr(g_ov.lang, "Interest: %d%%."), 88) + " " + T("They have a seat open for next season."), T("See the details")};
    g_ov.home.endings.clear();
    page("home_keen", 4);
    g_ov.home.you = {Go::future, Status::pending, T("Your future"), T("Your contract ends this year"), T("No team is asking about you now."), T("See the details")};
    page("home_ends", 5);
    // nothing at all, and Progressive before its year is read
    g_ov = OverlayData{};
    g_ov.lang = plain.lang;
    g_ov.year = plain.year;
    g_ov.home = home13::build_home(ss::State{}, ss::Settings{}, g_ov);
    page("home_empty", 0);
    bell("bell_empty");
    every("empty_");
    g_ov.no_market = true;
    page("no_market", 0);
    g_ov.no_market = false;
    g_ov = plain;
    g_ov.waiting_year = true;
    page("home_waiting", 0);
    g_ov.waiting_year = false;
    g_ov.pages.hide_contracts = g_ov.real = true;
    tab("real_contracts", 3, 3);
    tab("real_drivers", 3, 0);
    g_ov = plain;
    g_ov.press_pending = false;
    tab("press_none", 2, 2);
    g_ov = plain;
    g_ov.notices.unread = 134;
    for (int i = 0; i < 6; ++i) { // the header's status
        g_ov.open_seats = i == 0 ? 3 : 0;
        g_ov.finalised = i == 1 || i == 2;
        g_ov.real = i == 2 || i == 3;
        g_ov.deadline = i == 4 ? 1 : i == 5 ? 2 : 0;
        page("status_" + std::to_string(i), 1);
    }
    g_ov = plain;
    // the bands
    auto show = [&](const std::string &name, const v13::UiBand &b) {
        band::now = b;
        band::at = past;
        preview::begin();
        band::draw(p);
        preview::save(dir / (lang + "_" + name + ".svg"));
    };
    v13::UiBand b = board::sample_band(g_ov.lang);
    show("band", b);
    b.title = home13::words(tr(g_ov.lang, "%1 stays at %2"), "van der Garde-H\xC3\xBClkenberg", "Red Bull Racing");
    b.letters = "MMW";
    b.from = b.to = 0xB9BEC2;
    show("band_long", b);
    b.compact = true;
    show("band_small", b);
    // every other one, half a second in; and the long moments, further on
    auto still = [&](const std::string &name, auto &&draw) {
        ov::Input in;
        ovl::at = ui4::reveal_at = ui4::widget_at = past;
        for (int i = 0; i < 2; ++i) { // the awards start over on the first
            preview::begin();
            draw(in);
        }
        preview::save(dir / (lang + "_" + name + ".svg"));
    };
    const OverlayData before_samples = g_ov;
    using ovl::Show;
    auto one = [&](const std::string &name) { // the sample B shows on Home
        const UiShow w = board::sample_show();
        ovl::alert = w.alert, ovl::strip = w.strip, ovl::story = w.story, shows::review = w.story;
        shows::stakes = g_ov.before;
        ovl::press_answered = -1;
        band::now = w.band, band::at = past;
        still(name, [&](const ov::Input &in) {
            draw_sample(p, w.kind, in);
        });
    };
    for (int corner = 0; corner < 3; ++corner) {
        g_ov.corner = corner;
        g_ov.overlay_size = corner;
        for (const char *name : {"signing", "retirement", "standin", "keen", "cooled", "press", "yours", "story", "deadline", "report", "before", "awards", "cover", "summary"})
            one(std::string("on") + std::to_string(corner) + "_" + name);
        still("on" + std::to_string(corner) + "_widget", [&](const ov::Input &) { onscreen::widget(p); });
    }
    g_ov = before_samples;
    still("on_widget_real", [&](const ov::Input &) { onscreen::widget(p); });
    still("on_reveal", [&](const ov::Input &in) { onscreen::reveal(p, in); });
    g_ov.before = home13::build_before(g_state, ss::Settings{}, g_ov);
    shows::stakes = g_ov.before;
    if (g_ov.before.id)
        still("on_before_real", [&](const ov::Input &) { onscreen::before(p); });
    g_ov.report = {5, 12, 24, 6, 4, 2, 3, 86.2f, -1.4f, {"A SECOND HEADLINE OF THE ROUND, WHICH IS QUITE LONG", "AND A THIRD"}, 7, "talks", "THE STORY OF THE ROUND, WITH A LONG HEADLINE AND TWO NAMES", ""};
    still("on_report_real", [&](const ov::Input &) { onscreen::report(p); });
    still("on_report_market", [&](const ov::Input &) { ovl::at = past - std::chrono::seconds(8); onscreen::report(p); });
    g_ov = before_samples;
    // every screen
    struct Size { float w, h; const char *name; };
    for (Size z : {Size{1280, 720, "720"}, Size{2560, 1440, "1440"}, Size{3840, 2160, "2160"}, Size{3440, 1440, "219"}, Size{1280, 1024, "54"}}) {
        size(z.w, z.h);
        page(std::string("size_") + z.name, 1);
        if (lang == "en" || lang == "de") {
            tab(std::string("size_drivers_") + z.name, 3, 0, 14);
            tab(std::string("size_teams_") + z.name, 3, 1, 3);
            tab(std::string("size_next_") + z.name, 3, 2);
        }
        show(std::string("bandsize_") + z.name, board::sample_band(g_ov.lang));
    }
    size(1920, 1080);
    if (!preview::no_glyph.empty()) {
        std::printf("letters missing:");
        for (uint32_t c : preview::no_glyph)
            std::printf(" U+%04X", c);
        std::printf("\n");
    }
}
} // namespace sheet
} // namespace
