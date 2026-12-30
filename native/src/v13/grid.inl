// 1.3.0: Grid: Drivers, Teams, Next season (and what the game holds), Contracts and Standings.

namespace board {

std::string value_text(float v) { return std::to_string(static_cast<int>(std::lround(v))); }

const char *trait_text(const Frame &f, const std::string &t) { return t == "ambition" ? f.T("Ambitious") : t == "loyalty" ? f.T("Loyal") : t == "money" ? f.T("Money first") : ""; }

// what is going on with him, one short line
std::string driver_notes(const Frame &f, const UiDriver &u)
{
    std::string out;
    auto add = [&](const char *t) { out += (out.empty() ? "" : ", ") + std::string(t); };
    if (u.pressure) add(f.T("under pressure"));
    if (u.clause) add(f.T("exit clause"));
    if (u.feud) add(f.T("feud with a driver"));
    return out;
}

void drivers(const Frame &f)
{
    const Stage &s = f.s;
    const OverlayData &d = f.d;
    if (d.drivers.empty()) {
        title(f, f.T("Drivers"));
        nothing(f, f.T("No drivers yet"), f.T("They show here once the game's grid is read at Team HQ."));
        return;
    }
    // everyone, the contracts that end, the three characters, then each team
    static std::vector<std::string> teams;
    teams.clear();
    for (const UiDriver &u : d.drivers)
        if (!u.team.empty() && std::find(teams.begin(), teams.end(), u.team) == teams.end())
            teams.push_back(u.team);
    std::sort(teams.begin(), teams.end());
    const bool years = !d.pages.hide_contracts;
    std::vector<std::string> shows = {f.T("filter|All"), f.T("Contract ending"), f.T("Ambitious"), f.T("Loyal"), f.T("Money first")};
    shows.insert(shows.end(), teams.begin(), teams.end());
    Listed &l = lists[kDrivers];
    l.filter = std::clamp(l.filter, 0, static_cast<int>(shows.size()) - 1);
    if (l.filter == 1 && !years)
        l.filter = 2;
    static std::vector<const UiDriver *> rows;
    rows.clear();
    for (const UiDriver &u : d.drivers)
        if (l.filter == 0 || (l.filter == 1 && u.contract <= d.year) || (l.filter == 2 && u.trait == "ambition") || (l.filter == 3 && u.trait == "loyalty") || (l.filter == 4 && u.trait == "money") ||
            (l.filter > 4 && u.team == shows[static_cast<size_t>(l.filter)]))
            rows.push_back(&u);
    const int by = l.sort;
    std::stable_sort(rows.begin(), rows.end(), [&](const UiDriver *a, const UiDriver *b) {
        return by == 1 ? a->trend > b->trend : by == 2 ? a->age < b->age : by == 3 ? a->name < b->name : by == 4 ? a->contract < b->contract : a->value > b->value;
    });
    std::vector<std::string> all;
    for (const UiDriver *u : rows)
        all.push_back(u->id);
    const int n = static_cast<int>(rows.size());
    l.cur = std::clamp(l.cur, 0, std::max(0, n - 1));
    if (n) {
        const UiDriver &u = *rows[static_cast<size_t>(focus >= kRows && focus < kRows + n ? focus - kRows : l.cur)];
        std::vector<std::pair<std::string, std::string>> facts;
        if (u.salary != "-")
            facts.push_back({f.T("Salary a year"), u.salary});
        if (!u.trait.empty())
            facts.push_back({f.T("Character"), trait_text(f, u.trait)});
        if (const std::string notes = driver_notes(f, u); !notes.empty())
            facts.push_back({f.T("Now"), notes});
        driver_side(f, u.id, all, {}, facts);
    }
    title(f, f.T("Drivers"));
    std::vector<std::string> sorts = {f.T("Value"), f.T("Last race"), f.T("Age"), f.T("Name")};
    if (years)
        sorts.push_back(f.T("Contract"));
    toolbar(f, kDrivers, 234, sorts, shows, n, 1168);
    if (!n) {
        nothing(f, f.T("Nothing here"), f.T("Try another filter."));
        return;
    }
    const float hy = 276;
    put(s, 116, hy, body(22, kSoft), f.T("Driver"), 380);
    put(s, 520, hy, body(22, kSoft), f.T("Team"), 110);
    put(s, 740, hy, body(22, kSoft, kRight), f.T("Value"), 120);
    put(s, 920, hy, body(22, kSoft, kRight), f.T("Last race"), 170);
    if (years)
        put(s, 1160, hy, body(22, kSoft, kRight), f.T("Contract"), 200);
    list(f, kDrivers, kRows, kMargin, 298, 1120, 71, n, true, [&](int i, const RowAt &r) {
        const UiDriver &u = *rows[static_cast<size_t>(i)];
        put(s, kMargin, r.cy, body(27, r.soft, kLeft, true), std::to_string(i + 1));
        put(s, 116, r.cy, head(44, r.ink), u.name, 390, 28);
        tag(s, 526, r.cy, u.code, u.col);
        put(s, 740, r.cy, head(46, r.ink, kRight), value_text(u.value));
        if (d.round > 0)
            change(s, 920, r.cy, u.trend, 34, kRight, r.lit);
        if (years && u.contract > 0) {
            const bool ends = u.contract <= d.year;
            put(s, 1160, r.cy, body(27, ends ? (r.lit ? kAmberOnWhite : status_colour(Status::negotiating)) : r.ink, kRight, ends), std::to_string(u.contract));
        }
        if (r.open)
            open_from(ui4::K_DRIVER, u.id, all);
    });
}

// ----- the teams, as the slanted stripes of the grid ----------------------------------------------

const char *plan_text(const Frame &f, const std::string &p)
{
    return p == "title" ? f.T("Fight for the title") : p == "rebuild" ? f.T("Build for later") : p == "youth" ? f.T("Young drivers") : p == "survival" ? f.T("Survive") : p.empty() ? "" : f.T("Move forward");
}

// 1.3.1: in the real seasons, a team that only comes next year isn't one of this year's
bool races(const OverlayData &d, const UiTeam &t) { return !d.real || !t.seat[0].name.empty() || !t.seat[1].name.empty(); }

void teams(const Frame &f)
{
    const Stage &s = f.s;
    const OverlayData &d = f.d;
    static std::vector<const UiTeam *> rows;
    rows.clear();
    for (const UiTeam &t : d.teams)
        if (races(d, t))
            rows.push_back(&t);
    if (rows.empty()) {
        title(f, f.T("Teams"), kW - kMargin);
        nothing(f, f.T("No teams yet"), f.T("They show here once the game's grid is read at Team HQ."));
        return;
    }
    std::stable_sort(rows.begin(), rows.end(), [](const UiTeam *a, const UiTeam *b) { return a->rank < b->rank; });
    std::vector<std::string> all;
    for (const UiTeam *t : rows)
        all.push_back(t->id);
    const int n = static_cast<int>(rows.size());
    Listed &l = lists[kTeams];
    if (focus >= kRows && focus < kRows + n)
        l.cur = focus - kRows;
    l.cur = std::clamp(l.cur, 0, n - 1);
    const float y0 = s.top() + kNavH, y1 = 1012, mid = 560, wide = 470, w = (1985.0f - 130 - wide) / static_cast<float>(std::max(1, n - 1));
    ov::ClipScope clip(s.p, s.left(), y0, s.right() - s.left(), y1 - y0);
    // from the right: each one covers the left edge of the next
    float x = 130 + (n > 1 ? w * static_cast<float>(n - 1) : 0) + wide;
    for (int i = n - 1; i >= 0; --i) {
        const UiTeam &t = *rows[static_cast<size_t>(i)];
        const bool on = i == l.cur;
        const float ww = on ? wide : w, a = i == 0 ? s.left() - 60 : x - ww, b = i == n - 1 ? s.right() + 700 : x;
        x -= ww;
        const uint32_t team = on ? under_white(t.col, 0.30f) : t.col, col = ui::rgb(team);
        {
            Lean lean(s.p, 92);
            ov::gradient(s.p, a, y0, b - a, 0.45f * (y1 - y0), col, col);
            ov::gradient(s.p, a, y0 + 0.45f * (y1 - y0) - 0.5f, b - a, 0.55f * (y1 - y0) + 1, col, ui::shade(col, 0.22f));
            if (i > 0)
                ov::rect(s.p, a, y0, 4, y1 - y0, kBlack);
        }
        const uint32_t ink = on ? kWhite : ink_on(t.col);
        auto at = [&](float y) { return x + ww / 2 - (y - 92) * kLean; }; // the stripe's middle at a height
        const Spot sp = spot(f, kRows + i, at(mid) - ww / 2, 2 * mid - 944, ww, 2 * (944 - mid), y0, 944, true);
        if (on) {
            const float tx = at(560) - wide / 2 + 70;
            put(s, at(210) - wide / 2 + 60, 210, head(150, kWhite), t.rank > 0 ? std::to_string(t.rank) : std::string("-"));
            put(s, tx + 34, 430, head(96), t.name, 330, 46);
            float y = 508;
            auto line = [&](const std::string &v, bool bold = false) {
                if (v.empty())
                    return;
                put(s, tx + 34 - (y - 508) * kLean, y, body(25, kWhite, kLeft, bold), v, 380);
                y += 36;
            };
            if (d.round > 0)
                line(strf(f.T("Points: %d"), t.points), true);
            line(t.seat[0].name + (t.seat[1].name.empty() ? "" : ", " + t.seat[1].name));
            if (*plan_text(f, t.strategy))
                line(std::string(f.T("Plan:")) + " " + plan_text(f, t.strategy));
            if (!t.td.empty())
                line(std::string(f.T("Technical director:")) + " " + t.td);
            if (t.td_rating > 0)
                line(strf(f.T("Level: %.0f"), t.td_rating));
            const float bx = tx + 34 - (y + 14 - 508) * kLean, bw = button_w(s, f.T("Open the team"));
            button(s, bx, y + 14, f.T("Open the team"), Button::white);
            if (sp.on)
                para(s, bx - 10, y + 14 + kButtonH + 8, bw, 7, kWhite);
        } else {
            put(s, at(170), 170, head(64, ink, kCenter), t.rank > 0 ? std::to_string(t.rank) : std::string("-"), w - 20);
            const float cx = at(mid);
            ov::push_rotate(s.p, -1.3265f, cx, mid);
            const float full = ui::text_w(s.p, giant(130), t.code);
            letters(s, cx, mid, std::min(130.0f, 130 * 330 / std::max(1.0f, full)), t.code, ink, true);
            ov::pop_transform(s.p);
        }
        if (sp.open)
            open_from(ui4::K_TEAM, t.id, all);
    }
    // the tabs stand on the stripes
    ov::rect(s.p, s.left(), 944, 1050 - s.left(), y1 - 944, kBlack);
    tabs(f, kMargin, 974, 960);
    prefer = kRows + l.cur;
}

// ----- next season --------------------------------------------------------------------------------

// 1.4.2: a seat is picked on its own when he can give it
bool against_game_on();
v13::UiHandSeat hand_seat_picked()
{
    const int i = focus - kRows;
    if (against_game_on() || !g_ov.hand.on || i < 0 || i >= 2 * static_cast<int>(g_ov.grid.size()))
        return {};
    return g_ov.hand.seat(g_ov.grid[static_cast<size_t>(i / 2)].id, static_cast<size_t>(i % 2));
}

bool against_game = false; // the seats against what the game holds (it was the Seat Audit page)

bool against_game_on() { return against_game; }
std::pair<int, Clock::time_point> give_back{kNothing, {}}; // the official seat whose X waits for its second press, and since when
bool give_back_waits() { return give_back.first == focus && std::chrono::duration<float>(Clock::now() - give_back.second).count() < 6; }

void next_season(const Frame &f)
{
    const Stage &s = f.s;
    const OverlayData &d = f.d;
    title(f, strf(f.T("Grid %d"), against_game ? d.year : d.year + 1), 1250); // the game holds this season's
    if (d.grid.empty()) {
        nothing(f, f.T("No grid yet"), f.T("It shows here once the game's grid is read at Team HQ."));
        return;
    }
    // compare with the game, build the market again from its grid, play the reveal
    float x = 1290;
    bool audit = f.live && f.in.key_pressed('V'), rebuild = f.live && against_game && f.in.key_pressed('R'), reveal = f.live && f.in.key_pressed('G');
    x += chip(f, kChipA, x, kTitleY + 14, "V", against_game ? f.T("Back to the seats") : f.T("Compare with the game"), audit);
    if (d.finalised && d.grid_reveal && !against_game)
        chip(f, kChipB, x, kTitleY + 14, "G", f.T("Play the reveal"), reveal);
    if (audit)
        against_game = !against_game;
    if (reveal && d.finalised && d.grid_reveal) {
        ui4::reveal_on = ui4::reveal_manual = true;
        ui4::reveal_at = Clock::now();
    }
    const bool hq = g_at_hq.load();
    float y0 = 226;
    const bool hand = d.hand.on && !against_game;
    int yours = 0;
    for (const auto &[id, pair] : d.hand.seats)
        yours += pair[0].yours + pair[1].yours;
    if (!d.hand.why.empty() && !against_game)
        put(s, 1290, 124, body(22, kSoft), d.hand.why, 580);
    if (hand && yours) { // what he has decided, and the way back for all of it
        pin(s, 1302, 124, kRed, 12);
        const float w = put(s, 1322, 124, body(24, kWhite, kLeft, true), strf(f.T("Your call: %d"), yours), 200);
        static Clock::time_point armed_at;
        const bool armed = std::chrono::duration<float>(Clock::now() - armed_at).count() < 6;
        bool all = f.live && f.in.key_pressed('Z');
        chip(f, kChipC, 1322 + w + 26, 124, "Z", armed ? f.T("Press again") : f.T("Let the market decide all"), all);
        if (all && armed) {
            unpick({}, 0);
            armed_at = {};
        } else if (all) {
            armed_at = Clock::now();
        }
    }
    const UiAudit &a = d.audit;
    if (against_game) {
        std::string line = strf(f.T("Same: %d. To confirm: %d. Different: %d. Not read: %d."), a.same, a.waiting, a.differ, a.unread);
        line += " " + (a.at.empty() ? std::string(f.T("The game's grid hasn't been read yet.")) : std::string(f.T("Last read:")) + " " + a.at + ".");
        put(s, kMargin, 222, body(24, a.differ ? status_colour(Status::rejected) : kWhite, kLeft, true), line, 1100);
        std::string free;
        for (const std::string &n : a.free_best)
            free += (free.empty() ? "" : ", ") + n;
        if (!free.empty())
            put(s, kMargin, 256, body(22, kSoft), std::string(f.T("Free drivers the game lets race:")) + " " + std::to_string(a.free_seatable) + ". " + free, 1100);
        const bool armed = g_rebuild_armed.load() && ms_now() - g_rebuild_armed_ms.load() <= 15000;
        if (hq) {
            chip(f, kChipB, 1290, 222, "R", armed ? f.T("Press R again to do it") : f.T("Build the market again from this grid"), rebuild);
            put(s, 1290, 256, body(21, armed ? status_colour(Status::negotiating) : kSoft), f.T("A copy of the market is kept first."), 580);
            if (rebuild)
                request_rebuild();
        } else {
            put(s, 1290, 222, body(22, kSoft), f.T("To build the market again, go to Team HQ."), 580);
        }
        y0 = 288;
    }
    const int n = static_cast<int>(d.grid.size()), lines = (n + 1) / 2;
    const float gap = 12, w = 892, h = std::min(142.0f, (kListEnd - y0 - gap * static_cast<float>(lines - 1)) / static_cast<float>(std::max(1, lines)));
    std::vector<std::string> all;
    for (const UiTeam &t : d.grid)
        all.push_back(t.id);
    for (int i = 0; i < n; ++i) {
        const UiTeam &t = d.grid[static_cast<size_t>(i)];
        const float tx = kMargin + static_cast<float>(i % 2) * (w + 40), y = y0 + static_cast<float>(i / 2) * (h + gap);
        const Spot sp = hand ? Spot{} : spot(f, kRows + i, tx, y, w, h);
        const uint32_t ground = sp.on ? kWhite : kBar;
        ov::rect(s.p, tx, y, w, h, ground);
        Spot on[2];
        for (int k = 0; hand && k < 2; ++k)
            if (on[k] = spot(f, kRows + 2 * i + k, tx + 180 - h * kLean, y + (k ? h / 2 : 0), w - 180 + h * kLean, h / 2); on[k].on)
                ov::rect(s.p, tx + 180 - h * kLean, y + (k ? h / 2 : 0), w - 180 + h * kLean, h / 2, kWhite);
        const float pts[8] = {tx, y, tx + 180, y, tx + 180 - h * kLean, y + h, tx, y + h};
        ov::polygon(s.p, pts, 4, ui::rgb(t.col));
        put(s, tx + 18, y + h / 2, head(std::min(84.0f, h * 0.64f), ink_on(t.col)), t.code, 126, 30);
        const UiAuditTeam *at = nullptr;
        for (const UiAuditTeam &q : a.teams)
            if (q.id == t.id)
                at = &q;
        for (size_t k = 0; k < 2; ++k) {
            const UiSeat &seat = t.seat[k];
            const float cy = y + h * (k ? 0.74f : 0.26f);
            const v13::UiNextSeat q = static_cast<size_t>(i) < d.pages.next.size() ? d.pages.next[static_cast<size_t>(i)][k] : v13::UiNextSeat{};
            const bool lit = sp.on || on[k].on;
            const uint32_t ink = lit ? kBlack : kWhite, soft = lit ? kSoftOnWhite : kSoft, under = lit ? kWhite : kBar;
            if (k && !on[0].on && !on[1].on)
                rule(s, tx + 192, y + h / 2, w - 212, sp.on ? 0xD5D6D8FF : kLine);
            std::string name = q.who, say;
            Status st = q.status;
            bool plain = q.under_contract;
            if (against_game && at) {
                const UiAuditSeat &g = at->seat[k];
                name = g.driver;
                plain = g.state == 0 || g.state == 5;
                st = g.state == 1 ? Status::pending : g.state == 2 ? Status::rejected : g.state == 3 ? Status::confirmed : Status::unavailable;
                say = g.state == 0 ? f.T("Same in the game") : g.state == 1 ? f.T("To confirm") : g.state == 2 ? std::string(f.T("In the game:")) + " " + g.game : g.state == 3 ? std::string(f.T("Stand-in:")) + " " + g.game : g.state == 5 ? f.T("You") : f.T("Not read");
            } else if (against_game) {
                say = f.T("Not read");
                st = Status::unavailable, plain = false;
            } else if (plain) {
                say = f.T("Under contract");
            } else if (!q.who.empty()) {
                say = q.status == Status::completed ? f.T("In the game") : q.status == Status::confirmed && !seat.fresh ? f.T("Stays") : f.T(status_name(q.status));
            }
            const v13::UiHandSeat his = hand ? d.hand.seat(t.id, k) : v13::UiHandSeat{};
            if (seat.renew && !against_game)
                say = f.T("Contract to renew"), st = Status::projected, plain = false;
            float sw = 0;
            if (his.yours) { // 1.4.2: he has decided it
                sw = put(s, tx + w - 22, cy, body(23, ink, kRight, true), his.official ? std::string(f.T("Your call, official")) : his.until ? strf(f.T("Your call, until %d"), his.until) : std::string(f.T("Your call")), 330);
                pin(s, tx + w - 22 - sw - 20, cy, kRed);
                sw += 34;
            } else if (!say.empty()) {
                sw = put(s, tx + w - 22, cy, body(23, plain ? soft : lit ? kBlack : status_colour(st), kRight, !plain), say, 330);
                if (!plain) {
                    status_mark(s, tx + w - 22 - sw - 20, cy, 11, st, lit ? status_on_white(st) : status_colour(st), under);
                    sw += 34;
                }
            }
            const bool unsure = !against_game && !plain && !his.yours && !status_solid(q.status);
            put(s, tx + 192, cy, head(42, name.empty() || unsure ? soft : ink), name.empty() ? std::string(f.T("to be decided")) : name, w - 192 - 22 - sw - 24, 26);
        }
        for (int k = 0; hand && k < 2; ++k) {
            const v13::UiHandSeat his = d.hand.seat(t.id, static_cast<size_t>(k));
            const bool back = on[k].on && his.yours && f.live && (f.in.key_pressed('X') || f.in.pad_hit(ov::pad::x));
            if (back) {
                if (!his.official || give_back_waits())
                    unpick(t.id, k), give_back = {};
                else
                    give_back = {focus, Clock::now()};
            }
            if (!on[k].open)
                continue;
            if (his.can) {
                open_list(Choosing::driver);
                choosing.team_id = t.id;
                choosing.seat = k;
                return;
            }
            open_from(ui4::K_TEAM, t.id, all);
        }
        if (sp.open || (hand && f.in.clicked() && f.over(tx, y, 180 - h * kLean, h))) // its letters: the team, as ever
            open_from(ui4::K_TEAM, t.id, all);
    }
    if (hand && hand_seat_picked().yours)
        extra.push_back({"X", "X", give_back_waits() ? f.T("Press again: it is official") : f.T("Let the market decide")});
    prefer = kRows;
    if (against_game && !hq)
        return;
    if (against_game)
        extra.push_back({"", "R", f.T("Build again")});
}

// ----- the contracts, by the year they end --------------------------------------------------------

std::vector<std::string> contract_rows; // 1.4.3: the drivers of the page, as they are picked
// the driver picked there, when his contract is his to touch or it can say why not
std::string contract_picked()
{
    const int i = focus - kRows;
    if (!g_ov.hand.on || i < 0 || i >= static_cast<int>(contract_rows.size()) || !g_ov.hand.renew.count(contract_rows[static_cast<size_t>(i)]))
        return {};
    return contract_rows[static_cast<size_t>(i)];
}

void contracts(const Frame &f)
{
    contract_rows.clear();
    const Stage &s = f.s;
    const OverlayData &d = f.d;
    if (d.pages.hide_contracts) {
        title(f, f.T("Contracts"), kW - kMargin);
        nothing(f, f.T("Contracts stay secret in history mode"), f.T("They end when the real ones did, so they would tell you who leaves. The moves show in Market as the season tells them."));
        return;
    }
    // this year and the two after it, and the rest together
    std::array<std::vector<const UiDriver *>, 4> col;
    std::vector<std::string> all;
    // 1.4.5: who stops is one of this season's, whatever his contract says
    auto leaves = [&](const std::string &id) {
        const auto by_hand = d.hand.renew.find(id);
        if (by_hand != d.hand.renew.end())
            return by_hand->second.leaves();
        const auto told = d.pages.deals.find(id);
        return told != d.pages.deals.end() && told->second.status == Status::completed;
    };
    for (const UiDriver &u : d.drivers)
        if (u.contract > 0)
            col[leaves(u.id) ? 0 : static_cast<size_t>(std::clamp(u.contract - d.year, 0, 3))].push_back(&u);
    size_t most = 0;
    for (size_t c = 0; c < 4; ++c) {
        std::stable_sort(col[c].begin(), col[c].end(), [](const UiDriver *a, const UiDriver *b) { return a->value > b->value; });
        for (const UiDriver *u : col[c])
            all.push_back(u->id);
        if (c)
            most = std::max(most, col[c].size());
    }
    ov::rect(s.p, s.left(), 222, 704 - s.left(), kListEnd - 222, kWhite);
    title(f, f.T("Contracts"), kW - kMargin);
    const float h0 = std::clamp((kListEnd - 346) / static_cast<float>(std::max<size_t>(1, col[0].size())), 38.0f, 82.0f), h1 = std::clamp((kListEnd - 346) / static_cast<float>(std::max<size_t>(1, most)), 38.0f, 68.0f);
    put(s, kMargin, 284, head(112, kBlack), std::to_string(d.year));
    put(s, 262, 302, body(26, kBlack, kLeft, true), f.T("End this season"), 420);
    int id = 0;
    for (size_t c = 0; c < 4; ++c) {
        const float x = c ? 748 + static_cast<float>(c - 1) * 386 : kMargin, w = c ? 352.0f : 632.0f, h = c ? h1 : h0;
        if (c)
            put(s, x, 290, head(84), std::to_string(d.year + static_cast<int>(c)) + (c == 3 ? "+" : ""));
        float y = 346;
        if (col[c].empty())
            put(s, x, y + 30, body(25, c ? kSoft : kSoftOnWhite), f.T("Nobody"));
        for (const UiDriver *u : col[c]) {
            if (y + h > kListEnd + 1)
                break;
            const Spot sp = spot(f, kRows + id++, x - 14, y, w + 28, h);
            contract_rows.push_back(u->id);
            const float cy = y + h / 2;
            const bool dark = c == 0;
            if (sp.on)
                ov::rect(s.p, x - 14, y, w + 28, h, dark ? kBlack : kWhite);
            else
                rule(s, x, y, w, dark ? 0xD5D6D8FF : kLine);
            const uint32_t ink = dark != sp.on ? kBlack : kWhite, ground = dark != sp.on ? kWhite : kBlack;
            tag(s, x + 6, cy, u->code, u->col);
            float room = w - 96;
            const auto longer = d.hand.renew.find(u->id); // 1.4.3: made longer by hand
            const bool his = longer != d.hand.renew.end() && longer->second.until && !longer->second.leaves() && (longer->second.state == "can" || longer->second.state == "done" || longer->second.state == "stays");
            const bool stops = !c && leaves(u->id);
            if (stops) { // 1.4.5
                const float tw = put(s, x + w - 6, cy, body(23, ink, kRight, true), f.T("Retires"), 190);
                if (longer != d.hand.renew.end() && longer->second.hand)
                    pin(s, x + w - 6 - tw - 20, cy, kRed);
                else
                    status_mark(s, x + w - 6 - tw - 20, cy, 11, Status::completed, ground == kWhite ? status_on_white(Status::completed) : status_colour(Status::completed), ground);
                room -= tw + 44;
            } else if (his) {
                float tw = 0;
                if (!c) // it ends this season, and he has given him more
                    tw = put(s, x + w - 6, cy, body(23, ink, kRight, true), strf(f.T("until %d"), longer->second.until), 190) + 14;
                pin(s, x + w - 16 - tw, cy, kRed);
                room -= tw + 40;
            }
            const auto deal = d.pages.deals.find(u->id);
            if (his || stops) {
                ; // he has decided it, whatever is said
            } else if (deal != d.pages.deals.end()) {
                const Status st = deal->second.status;
                const uint32_t sc = ground == kWhite ? status_on_white(st) : status_colour(st);
                if (!c) {
                    const float tw = put(s, x + w - 6, cy, body(23, ink, kRight, true), f.T(status_name(st)), 190);
                    status_mark(s, x + w - 6 - tw - 20, cy, 11, st, sc, ground);
                    room -= tw + 44;
                } else {
                    status_mark(s, x + w - 16, cy, 11, st, sc, ground);
                    room -= 40;
                }
            }
            put(s, x + 92, cy, head(std::min(c ? 38.0f : 48.0f, h * 0.74f), ink), u->name, room, 23);
            if (sp.open)
                open_from(ui4::K_DRIVER, u->id, all);
            y += h;
        }
    }
    { // a contract that changes moves its driver to another column: he is still the one picked
        static std::string held;
        static int held_at = kNothing;
        const int i = focus - kRows, n = static_cast<int>(contract_rows.size());
        if (focus == held_at && i >= 0 && i < n && contract_rows[static_cast<size_t>(i)] != held)
            for (int k = 0; k < n; ++k)
                if (contract_rows[static_cast<size_t>(k)] == held)
                    focus = kRows + k;
        held_at = focus;
        held = focus >= kRows && focus < kRows + n ? contract_rows[static_cast<size_t>(focus - kRows)] : std::string();
    }
    if (const std::string who = contract_picked(); !who.empty() && !jumped) {
        const auto it = d.hand.renew.find(who);
        extra.push_back({"X", "X", it != d.hand.renew.end() && it->second.state == "stop" ? f.T("Convince") : f.T("Renew")});
        if (f.live && (f.in.key_pressed('X') || f.in.pad_hit(ov::pad::x))) {
            open_list(Choosing::renew);
            choosing.driver_id = who;
        }
    }
    prefer = kRows;
}

// ----- the standings ------------------------------------------------------------------------------

void standings(const Frame &f)
{
    const Stage &s = f.s;
    const OverlayData &d = f.d;
    title(f, f.T("Standings"), kW - kMargin);
    if (d.standings.empty()) {
        nothing(f, f.T("No races yet"), f.T("The standings appear after the first race."));
        return;
    }
    std::vector<std::string> all, cars;
    for (const UiStanding &u : d.standings)
        all.push_back(u.id);
    static std::vector<const UiTeam *> rows;
    rows.clear();
    for (const UiTeam &t : d.teams)
        if (races(d, t))
            rows.push_back(&t);
    std::stable_sort(rows.begin(), rows.end(), [](const UiTeam *a, const UiTeam *b) { return a->points != b->points ? a->points > b->points : a->rank < b->rank; });
    for (const UiTeam *t : rows)
        cars.push_back(t->id);
    put(s, 590, 226, body(22, kSoft), f.T("Last races"), 230);
    put(s, 942, 226, body(22, kSoft, kRight), f.T("Wins"), 108);
    put(s, 1046, 226, body(22, kSoft, kRight), f.T("Podiums"), 98);
    put(s, 1138, 226, body(22, kSoft, kRight), f.T("Points"), 84);
    put(s, 1216, 226, body(22, kSoft), f.T("Constructors"), 400);
    list(f, kStandings, kRows, kMargin, 246, 1096, 69, static_cast<int>(all.size()), false, [&](int i, const RowAt &r) {
        const UiStanding &u = d.standings[static_cast<size_t>(i)];
        put(s, kMargin, r.cy, head(48, r.ink), std::to_string(i + 1));
        if (u.player && !r.lit)
            ov::rect(s.p, s.left(), r.y + 2, kMargin - 14 - s.left(), 65, kWhite);
        put(s, 122, r.cy, head(42, r.ink), u.name, 350, 26);
        if (!u.code.empty())
            tag(s, 488, r.cy, u.code, u.col);
        for (size_t k = 0; k < u.last.size(); ++k) {
            const int p = u.last[k];
            const float x = 590 + 47 * static_cast<float>(k);
            const bool top3 = p >= 1 && p <= 3;
            ov::rect(s.p, x, r.cy - 18, 42, 36, top3 ? r.ink : r.lit ? 0xDCDDE0FF : 0x222326FF);
            put(s, x + 21, r.cy, body(22, top3 ? r.ground : r.ink, kCenter, true), p < 0 ? std::string("\xE2\x80\x93") : std::to_string(p));
        }
        put(s, 930, r.cy, body(27, r.soft, kRight, true), std::to_string(u.wins));
        put(s, 1030, r.cy, body(27, r.soft, kRight, true), std::to_string(u.podiums));
        put(s, 1138, r.cy, head(50, r.ink, kRight), std::to_string(u.points));
        if (r.open)
            open_from(ui4::K_DRIVER, u.id, all);
    });
    const int lead = rows.empty() ? 1 : std::max(1, rows.front()->points);
    list(f, kConstructors, kRows2, 1216, 246, 656, 63, static_cast<int>(rows.size()), false, [&](int i, const RowAt &r) {
        const UiTeam &t = *rows[static_cast<size_t>(i)];
        put(s, 1216, r.cy, head(46, r.ink), std::to_string(i + 1));
        tag(s, 1288, r.cy, t.code, t.col);
        const float share = static_cast<float>(t.points) / static_cast<float>(lead);
        if (share > 0)
            para(s, 1380, r.cy - 17, std::max(6.0f, 372 * share), 34, ui::rgb(t.col));
        put(s, kW - kMargin, r.cy, head(50, r.ink, kRight), std::to_string(t.points));
        if (r.open)
            open_from(ui4::K_TEAM, t.id, cars);
    }, 16);
}

} // namespace board
