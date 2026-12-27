// 1.4.2: the lists that open over a page: who takes a seat next season (Grid > Next season), the academy a young driver joins
// (Scouting) and the team he sends his agent to (Your future > Agent). Included by board.inl. Nothing is decided here: what
// he picks goes to the flow thread (take_hand_request), which hands the page over again.

namespace board {

std::string value_text(float v); // grid.inl

void send_hand(HandRequest::What what, const std::string &team = {}, int seat = 0, const std::string &driver = {})
{
    std::lock_guard lock(g_hand_lock);
    g_hand_requests.push_back({generation, what, team, driver, seat});
}

// one of those lists has the page
bool choosing_from_list()
{
    if (ui4::modal || choosing.what == Choosing::nothing)
        return false;
    const Key key = tabbed() ? page_key() : kKeys;
    return choosing.what == Choosing::driver ? key == kNext : choosing.what == Choosing::team ? key == kAgent : key == kFormula2 || key == kFree;
}
void leave_list()
{
    const int back = choosing.from;
    choosing = {};
    focus = back;
    items_last.clear();
    enter = false; // the rest of this frame: the same press picks nothing more
    jumped = true;
}
void open_list(Choosing::What what)
{
    choosing.what = what;
    choosing.from = focus;
    choosing.sure = false;
    lists[kPicker].cur = 0;
    lists[kPicker].scroll = lists[kPicker].target = 0;
    focus = prefer = kNothing;
    items_last.clear();
    enter = false; // the rest of this frame: the same press picks nothing more
    jumped = true;
}

// a pin: he has decided this one
void pin(const Stage &s, float cx, float cy, uint32_t col, float z = 11)
{
    const float cap[8] = {cx - z * 0.5f, cy - z, cx + z * 0.5f, cy - z, cx + z * 0.34f, cy - z * 0.12f, cx - z * 0.34f, cy - z * 0.12f};
    ov::polygon(s.p, cap, 4, col);
    const float foot[8] = {cx - z * 0.34f, cy - z * 0.12f, cx + z * 0.34f, cy - z * 0.12f, cx + z * 0.76f, cy + z * 0.3f, cx - z * 0.76f, cy + z * 0.3f};
    ov::polygon(s.p, foot, 4, col);
    ov::line(s.p, cx, cy + z * 0.3f, cx, cy + z * 1.05f, 2.6f, col);
}

void send_pick(const v13::UiHandDriver &u)
{
    send_hand(HandRequest::What::pick, choosing.team_id, choosing.seat, u.id);
    // until the flow thread hands the grid over again
    for (size_t i = 0; i < g_ov.grid.size() && i < g_ov.pages.next.size(); ++i)
        for (size_t k = 0; k < 2; ++k) {
            v13::UiNextSeat &q = g_ov.pages.next[i][k];
            const bool here = g_ov.grid[i].id == choosing.team_id && static_cast<int>(k) == choosing.seat;
            if (!here && q.id == u.id)
                q = {};
            if (here)
                q.id = u.id, q.who = u.name, g_ov.hand.seats[choosing.team_id][k].yours = true;
        }
    leave_list();
}

// who takes a seat: everybody he can choose at the left, and at the right what it would do
void driver_list(const Frame &f)
{
    const Stage &s = f.s;
    const v13::UiHand &h = f.d.hand;
    const UiTeam *team = nullptr;
    const v13::UiNextSeat *has = nullptr, *beside = nullptr;
    for (size_t i = 0; i < f.d.grid.size(); ++i)
        if (f.d.grid[i].id == choosing.team_id) {
            team = &f.d.grid[i];
            if (i < f.d.pages.next.size()) {
                has = &f.d.pages.next[i][static_cast<size_t>(choosing.seat)];
                beside = &f.d.pages.next[i][static_cast<size_t>(1 - choosing.seat)];
            }
        }
    const v13::UiHandSeat q = h.seat(choosing.team_id, static_cast<size_t>(choosing.seat));
    if (!h.on || !team || !q.can) { // it ended meanwhile
        leave_list();
        return;
    }
    // he is his call somewhere else, or the team it speaks of is this very one: what it says changes
    auto elsewhere = [&](const v13::UiHandDriver &u) { return !u.given_id.empty() && (u.given_id != choosing.team_id || u.given_seat != choosing.seat); };
    auto ours = [&](const v13::UiHandDriver &u) { return u.where_id == choosing.team_id; };
    static std::vector<const v13::UiHandDriver *> rows;
    rows.clear();
    choosing.filter = std::clamp(choosing.filter, 0, 3);
    for (const v13::UiHandDriver &u : h.drivers)
        if ((!choosing.filter || u.group == choosing.filter - 1) && !(beside && u.id == beside->id && (beside->under_contract || status_solid(beside->status)))) // his team-mate has the other car
            rows.push_back(&u);
    const int n = static_cast<int>(rows.size());
    Listed &l = lists[kPicker];
    l.cur = std::clamp(l.cur, 0, std::max(0, n - 1));
    if (focus >= kRows && focus < kRows + n)
        l.cur = focus - kRows;
    const std::string holder = has ? has->id : std::string();
    const bool sure_seat = has && (has->under_contract || status_solid(has->status) || q.yours);
    if (n) {
        const v13::UiHandDriver &u = *rows[static_cast<size_t>(l.cur)];
        const bool here = u.id == holder && sure_seat;
        side_ground(f, team->col, capitals(u.id, u.name));
        const float r = kW - kMargin;
        const std::string last = home13::surname(u.name);
        put_block(s, r, 140, fit_block(s, head(92, kWhite, kRight), last, 420, 1, 54));
        put(s, r, 262, body(26, kWhite, kRight), u.line + ", " + age_line(f, u.age), 440);
        float y = 340;
        if (u.ok) {
            const float x = 1410, wide = r - x;
            put(s, x, y + 20, head(44), here ? home13::words(f.T("%1 keeps the seat"), last) : home13::words(f.T("If you choose %1"), last), wide, 28);
            y += 56;
            auto line = [&](const std::string &text) {
                const Block b = fit_block(s, body(25), text, wide, 2);
                const float hh = std::max(64.0f, b.h + 30);
                ov::rect(s.p, x, y, wide, 2, 0xFFFFFF40);
                put_block(s, x, y + (hh - b.h) / 2, b);
                y += hh;
            };
            if (here) {
                line(f.T("Whatever the market does, the seat stays as it is."));
            } else {
                if (!holder.empty() && sure_seat && holder != u.id)
                    line(home13::words(f.T("%1 has to look for a seat"), home13::surname(has->who)));
                if (elsewhere(u))
                    line(home13::words(f.T("The seat you gave him at %1 goes back to the market"), u.given));
                else if (ours(u))
                    ; // he stays with them
                else if (u.state == "contract")
                    line(home13::words(f.T("%1 look for a driver"), u.where));
                else if (u.state == "talks" || u.state == "agreed" || u.state == "official")
                    line(home13::words(u.state == "official" ? f.T("The deal with %1 breaks, and everybody talks about it") : f.T("It ends with %1"), u.where));
                if (q.costs)
                    line(home13::words(f.T("%1 take back their offer to you"), team->name));
                line(f.T("It is told like any other signing"));
            }
            ov::rect(s.p, x, y, wide, 2, 0xFFFFFF40);
        } else {
            put_block(s, 1410, y, fit_block(s, body(26), u.state == "retiring" ? f.T("He stops at the end of the season, so he can't take a seat.") : f.T("He is a reserve in the game, and the game doesn't give reserves a race seat."), r - 1410, 4));
        }
        float x = 1310;
        if (u.ok) {
            const bool breaks = !here && ((u.state == "official" && !ours(u)) || q.official); // an announced signing falls, his or the seat's
            if (choosing.sure && focus != kButton)
                choosing.sure = false;
            const std::string label = choosing.sure ? std::string(f.T("Press again")) : home13::words(f.T("%1 to %2"), last, team->name);
            if (act(f, kButton, x, 752, label, choosing.sure ? Button::white : Button::main)) {
                if (breaks && !choosing.sure)
                    choosing.sure = true;
                else {
                    send_pick(u);
                    return;
                }
            }
        }
        x = 1290;
        const bool again = choosing.sure_back && focus == kButton + 1;
        choosing.sure_back = again;
        if (q.yours && act(f, kButton + 1, x, 840, again ? f.T("Press again") : f.T("Let the market decide"), again ? Button::white : Button::quiet)) {
            if (q.official && !again) {
                choosing.sure_back = true;
            } else {
                unpick(choosing.team_id, choosing.seat);
                leave_list();
                return;
            }
        }
        put(s, 1262, 948, body(22, 0xFFFFFFD8), choosing.sure || choosing.sure_back ? f.T("It is official: breaking it will be big news.") : f.T("You can change your mind until the last race."), r - 1262);
    }
    // the title and the four groups
    const float w = put(s, kMargin, kTitleY, head(96), team->name + " " + std::to_string(f.d.year + 1), 700, 54);
    if (beside && !beside->who.empty())
        put(s, kMargin + w + 26, kTitleY + 14, body(26, kSoft), home13::words(f.T("Beside %1"), beside->who), 1330 - w - kMargin);
    const char *groups[] = {f.T("Everyone"), f.T("Racing now"), f.T("Free agents"), f.T("Formula 2")};
    float x = kMargin;
    for (int i = 0; i < 4; ++i) {
        const bool lit = i == choosing.filter;
        const float tw = ui::text_w(s.p, body(25, kWhite, kLeft, true), groups[i]);
        const bool over = f.over(x - 10, 216, tw + 20, 48);
        put(s, x, 240, body(25, lit || over ? kWhite : kSoft, kLeft, lit), groups[i]);
        if (lit)
            ov::rect(s.p, x, 260, tw, 6, kRed);
        if (over && f.in.clicked() && !lit)
            next_group(i - choosing.filter);
        x += tw + 34;
    }
    const float hy = 292;
    put(s, kMargin, hy, body(22, kSoft), f.T("Driver"), 300);
    put(s, 574, hy, body(22, kSoft, kRight), f.T("Age"), 80);
    put(s, 668, hy, body(22, kSoft, kRight), f.T("Value"), 90);
    put(s, 700, hy, body(22, kSoft), f.T("Now, and if you choose him"), 440);
    if (!n)
        put(s, kMargin, 360, body(26, kSoft), f.T("Nobody here."), 900);
    list(f, kPicker, kRows, kMargin, 312, 1100, 78, n, true, [&](int i, const RowAt &r) {
        const v13::UiHandDriver &u = *rows[static_cast<size_t>(i)];
        const uint32_t ink = u.ok ? r.ink : r.lit ? kSoftOnWhite : 0x8C8F94FF, soft = u.ok ? r.soft : ink;
        put(s, kMargin, r.cy, head(42, ink), u.name, 360, 26);
        team_or(s, 426, r.cy, u.code, u.col, u.group == 2 ? std::string_view("F2") : std::string_view(f.T("tag|None")));
        put(s, 574, r.cy, body(26, ink, kRight), std::to_string(u.age));
        put(s, 668, r.cy, head(42, ink, kRight), value_text(u.value));
        const bool here = u.id == holder && sure_seat;
        const bool given = !here && elsewhere(u);
        const std::string first = here ? std::string(f.T("In this seat now")) : given ? home13::words(f.T("Your call at %1"), u.given) : u.line;
        const std::string second = here ? std::string(f.T("Nothing changes")) : given ? std::string(f.T("That seat goes back to the market")) : ours(u) ? std::string() : u.note;
        put(s, 700, r.cy - (second.empty() ? 0 : 14), body(24, ink, kLeft, true), first, 440);
        put(s, 700, r.cy + 16, body(22, soft), second, 440);
        if (r.open && u.ok)
            lists[kPicker].cur = i, focus = kButton, items_last.clear(), jumped = false;
    });
    extra.push_back({"LT RT", "Tab", f.T("Show")});
}

// the academy a young driver joins
void academy_list(const Frame &f)
{
    const Stage &s = f.s;
    const v13::UiHand &h = f.d.hand;
    const auto it = h.young.find(choosing.driver_id);
    const UiDriverCard *c = f.d.card(choosing.driver_id);
    if (it == h.young.end() || !c) {
        leave_list();
        return;
    }
    side_ground(f, c->col, capitals(choosing.driver_id, c->name));
    const float r = kW - kMargin;
    put_block(s, r, 140, fit_block(s, head(92, kWhite, kRight), home13::surname(c->name), 420, 1, 54));
    put(s, r, 262, body(26, kWhite, kRight), age_line(f, c->age), 420);
    float y = 330;
    figure(s, kTextX + 24, y, kTextW - 24, f.T("Value"), c->value, 166);
    figure(s, kTextX + 24, y + 50, kTextW - 24, f.T("Potential"), c->potential, 166);
    put_block(s, 1410, 460, fit_block(s, body(25), f.T("His academy's team calls him up first when it needs a young driver. The game's own menus don't show it."), r - 1410, 5));
    put(s, kMargin, kTitleY, head(96), f.T("Move to an academy"), 1250, 50);
    const int n = static_cast<int>(h.academies.size()) + 1;
    list(f, kPicker, kRows, kMargin, 236, 1100, 70, n, true, [&](int i, const RowAt &q) {
        const v13::UiAcademy *a = i < n - 1 ? &h.academies[static_cast<size_t>(i)] : nullptr;
        const std::string id = a ? a->team_id : std::string();
        const bool now = it->second == id;
        if (a)
            tag(s, kMargin + 6, q.cy, a->code, a->col);
        else
            tag_none(s, kMargin + 6, q.cy, "\xE2\x80\x93");
        put(s, 146, q.cy, head(44, q.ink), a ? a->name : std::string(f.T("No academy")), 620, 28);
        if (now)
            put(s, 1130, q.cy, body(25, q.ink, kRight, true), f.T("Now"), 200);
        if (q.open && !now) {
            send_hand(HandRequest::What::academy, id, 0, choosing.driver_id);
            leave_list();
        }
    });
}

// the team he sends his agent to
void team_list(const Frame &f)
{
    const Stage &s = f.s;
    const v13::UiAgent &a = f.d.agent;
    if (!a.on || a.settled || a.teams.empty()) {
        leave_list();
        return;
    }
    const int n = static_cast<int>(a.teams.size());
    Listed &l = lists[kPicker];
    const v13::UiAgentTeam &t = a.teams[static_cast<size_t>(std::clamp(focus >= kRows && focus < kRows + n ? focus - kRows : l.cur, 0, n - 1))];
    side_ground(f, t.col, t.code);
    const float r = kW - kMargin;
    put_block(s, r, 140, fit_block(s, head(92, kWhite, kRight), t.name, 420, 1, 48));
    put(s, r, 262, body(26, kWhite, kRight), strf(f.T("Interest: %d%%."), t.interest), 420);
    put_block(s, 1410, 360, fit_block(s, body(26), t.ok ? home13::words(f.T("%1 will talk to them race after race. Your results still count for much more."), a.name) : std::string(f.T("Their two seats are taken for next season, or they won't talk to you.")), r - 1410, 5));
    put(s, kMargin, kTitleY, head(96), f.T("Which team?"), 1250, 50);
    list(f, kPicker, kRows, kMargin, 236, 1100, 70, n, true, [&](int i, const RowAt &q) {
        const v13::UiAgentTeam &x = a.teams[static_cast<size_t>(i)];
        const uint32_t ink = x.ok ? q.ink : q.lit ? kSoftOnWhite : 0x8C8F94FF;
        tag(s, kMargin + 6, q.cy, x.code, x.col);
        put(s, 146, q.cy, head(44, ink), x.name, 430, 28);
        put(s, 600, q.cy, body(25, x.ok ? q.soft : ink), x.line, 380);
        put(s, 1140, q.cy, head(50, ink, kRight), std::to_string(x.interest) + "%");
        if (q.open && x.ok) {
            send_agent("team", x.id);
            leave_list();
        }
    });
}

void list_page(const Frame &f)
{
    switch (choosing.what) {
    case Choosing::driver: driver_list(f); break;
    case Choosing::academy: academy_list(f); break;
    case Choosing::team: team_list(f); break;
    default: break;
    }
    if (!jumped)
        extra.push_back({"B", "Esc", f.T("Back")});
}

} // namespace board
