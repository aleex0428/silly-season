// 1.4.2: the lists that open over a page: who takes a seat next season (Grid > Next season), the academy a young driver joins
// (Scouting) and the team he sends his agent to (Your future > Agent). Included by board.inl. Nothing is decided here: what
// he picks goes to the flow thread (take_hand_request), which hands the page over again.

namespace board {

std::string value_text(float v); // grid.inl

void send_hand(HandRequest::What what, const std::string &team = {}, int seat = 0, const std::string &driver = {}, int years = 0)
{
    std::lock_guard lock(g_hand_lock);
    g_hand_requests.push_back({generation, what, team, driver, seat, years});
}

// one of those lists has the page
bool choosing_from_list()
{
    if (ui4::modal || choosing.what == Choosing::nothing)
        return false;
    const Key key = tabbed() ? page_key() : kKeys;
    if (choosing.what == Choosing::guide) // 1.4.5
        return section == 0;
    return choosing.what == Choosing::driver ? key == kNext : choosing.what == Choosing::team ? key == kAgent : choosing.what == Choosing::renew ? key == kContracts : key == kFormula2 || key == kFree;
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
    choosing.years_for.clear();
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

void send_pick(const v13::UiHandDriver &u, int years)
{
    send_hand(HandRequest::What::pick, choosing.team_id, choosing.seat, u.id, years);
    // until the flow thread hands the grid over again
    for (size_t i = 0; i < g_ov.grid.size() && i < g_ov.pages.next.size(); ++i)
        for (size_t k = 0; k < 2; ++k) {
            v13::UiNextSeat &q = g_ov.pages.next[i][k];
            const bool here = g_ov.grid[i].id == choosing.team_id && static_cast<int>(k) == choosing.seat;
            if (!here && q.id == u.id)
                q = {};
            if (here)
                q.id = u.id, q.who = u.name, g_ov.hand.seats[choosing.team_id][k].yours = true, g_ov.hand.seats[choosing.team_id][k].until = years ? g_ov.year + years : 0;
        }
    leave_list();
}

// 1.4.3: the two of them change places
void send_swap(const v13::UiHandDriver &u, const v13::UiHandDriver &other)
{
    send_hand(HandRequest::What::swap, choosing.team_id, choosing.seat, u.id);
    for (size_t i = 0; i < g_ov.grid.size() && i < g_ov.pages.next.size(); ++i)
        for (size_t k = 0; k < 2; ++k) {
            const std::string &team = g_ov.grid[i].id;
            const bool here = team == choosing.team_id && static_cast<int>(k) == choosing.seat, there = team == u.seat_team && static_cast<int>(k) == u.seat_k;
            if (!here && !there)
                continue;
            v13::UiNextSeat &q = g_ov.pages.next[i][k];
            v13::UiHandSeat &h = g_ov.hand.seats[team][k];
            q.id = here ? u.id : other.id, q.who = here ? u.name : other.name;
            h.yours = true, h.until = here ? u.until : other.until;
        }
    leave_list();
}

// one, two or three years, and until when. True: he has pressed another
bool years_row(const Frame &f, float y, int &years)
{
    const Stage &s = f.s;
    float x = 1334;
    const int was = years;
    for (int i = 1; i <= ss::kHandYears; ++i) {
        const std::string label = i == 1 ? std::string(f.T("1 year")) : strf(f.T("%d years"), i);
        const float w = ui::text_w(s.p, head(30, kWhite, kCenter), label) + 40;
        const bool lit = i == was, over = f.over(x, y, w, 50);
        para(s, x, y, w, 50, lit ? kWhite : over ? 0x3A3C40FF : 0x2A2B2EFF);
        put(s, x + w / 2, y + 25, head(30, lit ? kBlack : kWhite, kCenter), label);
        if (over && f.in.clicked())
            years = i;
        x += w + 10;
    }
    put(s, x + 20, y + 25, body(25, kWhite, kLeft, true), strf(f.T("until %d"), g_ov.year + was), kW - kMargin - x - 20);
    if (f.live && (f.in.key_pressed('C') || f.in.pad_hit(ov::pad::x)))
        years = was % ss::kHandYears + 1;
    return years != was;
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
        // 1.4.3: who leaves the seat goes to his, when both race now
        const v13::UiHandDriver *other = nullptr;
        if (!here && u.ok && u.group == 0 && !u.seat_team.empty() && u.seat_team != choosing.team_id && h.seat(u.seat_team, static_cast<size_t>(u.seat_k)).can && q.sits != u.id)
            for (const v13::UiHandDriver &v : h.drivers)
                if (v.id == q.sits && v.ok && v.group == 0)
                    other = &v;
        const bool swapping = other && focus == kButton + 2;
        auto name_of = [&](const std::string &id) {
            for (const UiTeam &t : f.d.grid)
                if (t.id == id)
                    return t.name;
            return std::string();
        };
        // the years: for whoever signs, until it is announced
        const bool signs = u.ok && !swapping && u.runs_at != choosing.team_id && u.signed_at != choosing.team_id;
        if (choosing.years_for != u.id) {
            choosing.years_for = u.id;
            choosing.years = std::clamp(here && q.yours && q.until > f.d.year ? q.until - f.d.year : u.years, 1, ss::kHandYears);
        }
        if (u.ok) {
            const float x = 1410, wide = r - x;
            put(s, x, y + 20, head(44), swapping ? std::string(f.T("If they change places")) : here ? home13::words(f.T("%1 keeps the seat"), last) : home13::words(f.T("If you choose %1"), last), wide, 28);
            y += 56;
            std::vector<Block> said;
            auto line = [&](const std::string &text) { said.push_back(fit_block(s, body(25), text, wide, 2)); };
            if (swapping) {
                line(home13::words(f.T("%1 to %2"), last, team->name) + ", " + strf(f.T("until %d"), u.until));
                line(home13::words(f.T("%1 to %2"), home13::surname(other->name), name_of(u.seat_team)) + ", " + strf(f.T("until %d"), other->until));
                if (u.state == "official" && u.where_id != u.seat_team)
                    line(home13::words(f.T("The deal with %1 breaks, and everybody talks about it"), u.where));
                if (q.costs || h.seat(u.seat_team, static_cast<size_t>(u.seat_k)).costs)
                    line(home13::words(f.T("%1 take back their offer to you"), q.costs ? team->name : name_of(u.seat_team)));
                line(f.T("Nobody loses his seat"));
                if (u.home != choosing.team_id && other->home != u.seat_team) // otherwise one of them just stays where he is
                    line(f.T("It is told as an exchange"));
            } else if (here) {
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
            if (signs && said.size() > 3) // room for the years
                said.pop_back();
            const float room = (signs ? 616.0f : 700.0f) - y;
            float all = 0;
            for (const Block &b : said)
                all += std::max(64.0f, b.h + 30);
            for (const Block &b : said) {
                const float hh = all > room ? std::max(48.0f, b.h + 10) : std::max(64.0f, b.h + 30);
                ov::rect(s.p, x, y, wide, 2, 0xFFFFFF40);
                put_block(s, x, y + (hh - b.h) / 2, b);
                y += hh;
            }
            ov::rect(s.p, x, y, wide, 2, 0xFFFFFF40);
            if (signs) {
                put(s, 1410, 636, body(22, 0xFFFFFFD8), f.T("Length of the contract"), wide);
                if (years_row(f, 656, choosing.years))
                    choosing.sure = false;
                extra.push_back({"X", "C", f.T("Length")});
            }
        } else {
            put_block(s, 1410, y, fit_block(s, body(26), u.state == "retiring" ? std::string(f.T("He stops at the end of the season, so he can't take a seat.")) : u.state == "last" ? home13::words(f.T("He goes on for one more year, and only at %1."), u.where) : std::string(f.T("He is a reserve in the game, and the game doesn't give reserves a race seat.")), r - 1410, 4));
        }
        float x = 1314;
        if (u.ok) {
            const bool breaks = !here && ((u.state == "official" && !ours(u)) || q.official); // an announced signing falls, his or the seat's
            if (choosing.sure && focus != choosing.sure_of)
                choosing.sure = false;
            const bool sure = choosing.sure && choosing.sure_of == kButton;
            const std::string label = sure ? std::string(f.T("Press again")) : here && signs ? strf(f.T("Sign until %d"), f.d.year + choosing.years) : home13::words(f.T("%1 to %2"), last, team->name);
            if (act(f, kButton, x, 734, label, sure ? Button::white : swapping ? Button::quiet : Button::main)) {
                if (breaks && !choosing.sure)
                    choosing.sure = true, choosing.sure_of = kButton;
                else {
                    send_pick(u, signs ? choosing.years : 0);
                    return;
                }
            }
            if (other) {
                const bool sure_too = choosing.sure && choosing.sure_of == kButton + 2;
                const bool falls = q.official || (u.state == "official" && u.where_id != u.seat_team) || h.seat(u.seat_team, static_cast<size_t>(u.seat_k)).official ||
                                   (!other->signed_at.empty() && other->signed_at != u.seat_team);
                x = 1294;
                if (act(f, kButton + 2, x, 816, sure_too ? std::string(f.T("Press again")) : home13::words(f.T("Swap with %1"), home13::surname(other->name)), sure_too ? Button::white : swapping ? Button::main : Button::quiet)) {
                    if (falls && !sure_too)
                        choosing.sure = true, choosing.sure_of = kButton + 2;
                    else {
                        send_swap(u, *other);
                        return;
                    }
                }
            }
        }
        x = other ? 1274.0f : 1294.0f;
        const bool again = choosing.sure_back && focus == kButton + 1;
        choosing.sure_back = again;
        if (q.yours && act(f, kButton + 1, x, other ? 898.0f : 816.0f, again ? f.T("Press again") : f.T("Let the market decide"), again ? Button::white : Button::quiet)) {
            if (q.official && !again) {
                choosing.sure_back = true;
            } else {
                unpick(choosing.team_id, choosing.seat);
                leave_list();
                return;
            }
        }
        put(s, 1250, 992, body(22, 0xFFFFFFD8), choosing.sure || choosing.sure_back ? f.T("It is official: breaking it will be big news.") : f.T("You can change your mind until the last race."), r - 1250);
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

// 1.4.3: a contract made longer, from Contracts. 1.4.5: and who stops at the end of the season, or is talked out of it
void renew_page(const Frame &f)
{
    const Stage &s = f.s;
    const auto it = f.d.hand.renew.find(choosing.driver_id);
    if (!f.d.hand.on || it == f.d.hand.renew.end()) { // it ended meanwhile
        leave_list();
        return;
    }
    const v13::UiRenew u = it->second;
    const std::string last = home13::surname(u.name), &k = u.state;
    const bool done = k == "done", can = k == "can" || done; // done: announced, he can only take it back
    const bool convince = k == "stop" || k == "stays";       // he had announced that he stops
    const int next = f.d.year + 1;
    // what he can choose, and which of them is how it stands
    enum class Do { years, as_is, stop, keep, let_go };
    struct Choice {
        Do what;
        int years = 0;
        std::string text, when;
    };
    static std::vector<Choice> rows;
    rows.clear();
    int now = 0;
    const std::string at_the_end = strf(f.T("at the end of %d"), f.d.year);
    if (convince) {
        const int until = u.until ? u.until : next;
        rows.push_back({Do::keep, 0, until > next ? f.T("He goes on") : f.T("One more year"), strf(f.T("until %d"), until)});
        rows.push_back({Do::let_go, 0, f.T("Let him retire"), at_the_end});
        now = k == "stop";
    } else if (k != "no_way") {
        if (done)
            rows.push_back({Do::years, 0, strf(f.T("Until %d"), u.until), strf(f.T("until %d"), u.until)});
        else if (can)
            for (int i = 1; i <= u.most; ++i)
                rows.push_back({Do::years, i, i == 1 ? std::string(f.T("One more year")) : strf(f.T("%d more years"), i), strf(f.T("until %d"), u.from + i)});
        if (can || u.can_stop)
            rows.push_back({Do::as_is, 0, done ? f.T("Let the market decide") : f.T("renew|Leave it as it is"), strf(f.T("until %d"), k == "renewed" ? u.until : u.from)});
        if (u.can_stop)
            rows.push_back({Do::stop, 0, f.T("Have him retire"), at_the_end});
        now = u.stops ? static_cast<int>(rows.size()) - 1 : done ? 0 : can ? (u.until ? u.until - u.from - 1 : u.most) : 0;
    }
    const int n = static_cast<int>(rows.size());
    Listed &l = lists[kPicker];
    if (choosing.years_for != choosing.driver_id) { // on what he has now
        choosing.years_for = choosing.driver_id;
        l.cur = u.until || u.stops || convince ? std::clamp(k == "stop" ? 0 : now, 0, std::max(0, n - 1)) : 0;
        prefer = kRows + l.cur;
    }
    if (focus >= kRows && focus < kRows + n)
        l.cur = focus - kRows;
    side_ground(f, u.col, capitals(choosing.driver_id, u.name));
    const float r = kW - kMargin;
    put_block(s, r, 140, fit_block(s, head(92, kWhite, kRight), last, 420, 1, 54));
    put(s, r, 262, body(26, kWhite, kRight), age_line(f, u.age) + ", " + strf(f.T("value %d"), static_cast<int>(std::lround(u.value))), 440);
    put(s, kMargin, kTitleY, head(96), home13::words(convince || k == "no_way" ? f.T("Convince %1") : f.T("Renew %1"), last), 1250, 50);
    put(s, kMargin, 238, body(26, kSoft), u.team + ", " + (u.leaves() ? strf(f.T("retires at the end of %d"), f.d.year) : strf(f.T("contract until %d"), k == "stays" ? u.until : u.from)), 1100);
    const std::string why = can || convince  ? std::string()
                            : k == "signed"  ? home13::words(f.T("He has signed for %1. To keep him, give him his own seat in Next season."), u.where)
                            : k == "given"   ? home13::words(f.T("You have given him a seat at %1 for next season."), u.where)
                            : k == "gone"    ? std::string(f.T("You have given his seat to somebody else for next season."))
                            : k == "no_way"  ? std::string(f.T("His seat is taken for next season, by your hand or for you: there is nothing to offer him."))
                            : k == "held"    ? std::string(f.T("Your team-mate is protected, and so is his contract."))
                            : k == "yours"   ? std::string(f.T("That seat waits for you next season."))
                            : k == "taken"   ? std::string(f.T("His team has already signed two others for next season."))
                            : k == "renewed" ? strf(f.T("He has already renewed until %d."), u.until)
                                             : std::string(f.T("His contract runs as far as it can go for now."));
    if (!n) {
        nothing(f, f.T("Not this one"), why);
        return;
    }
    l.cur = std::clamp(l.cur, 0, n - 1);
    if (choosing.sure && l.cur != choosing.sure_of)
        choosing.sure = false;
    auto closed = [&](const Choice &c) { return c.what == Do::stop && f.d.hand.few && !u.stops; };
    int chosen = -1;
    list(f, kPicker, kRows, kMargin, 292, 1100, 104, n, true, [&](int i, const RowAt &q) {
        const Choice &c = rows[static_cast<size_t>(i)];
        const uint32_t ink = closed(c) ? (q.lit ? kSoftOnWhite : 0x8C8F94FF) : q.ink;
        const float w = put(s, 1130, q.cy, body(28, i == now ? ink : closed(c) ? ink : q.soft, kRight, true), i == now ? std::string(f.T("Now")) + ", " + c.when : c.when, 460);
        put(s, kMargin, q.cy, head(60, ink), c.text, 1040 - w, 34);
        if (q.open && !closed(c))
            chosen = i;
    });
    const Choice at = rows[static_cast<size_t>(l.cur)];
    const float x = 1410, wide = r - x;
    float y = 360;
    put(s, x, y, head(44), at.what == Do::years ? strf(f.T("Until %d"), done ? u.until : u.from + at.years) : at.text, wide, 28);
    y += 36;
    auto line = [&](const std::string &text) {
        const Block b = fit_block(s, body(25), text, wide, 3);
        const float hh = std::max(60.0f, b.h + 26);
        ov::rect(s.p, x, y, wide, 2, 0xFFFFFF40);
        put_block(s, x, y + (hh - b.h) / 2, b);
        y += hh;
    };
    switch (at.what) {
    case Do::as_is:
        if (!can) {
            line(why);
            break;
        }
        line(strf(f.T("His contract ends in %d"), u.from));
        line(f.T("From then on, the market decides"));
        break;
    case Do::years:
        if (u.breaks)
            line(f.T("The signing announced for his seat breaks"));
        if (u.costs)
            line(home13::words(f.T("%1 take back their offer to you"), u.team));
        line(f.T("The other teams stop looking at him"));
        line(f.T("No exit clause or quarrel takes him away"));
        line(f.T("You can still move him yourself"));
        line(f.T("It is told in the news"));
        break;
    case Do::keep:
        line(u.team + ", " + at.when);
        if (u.breaks)
            line(f.T("The signing announced for his seat breaks"));
        if (u.costs)
            line(home13::words(f.T("%1 take back their offer to you"), u.team));
        line(f.T("It is told in the news: he changes his mind"));
        if (!u.hand || k == "stays")
            line(f.T("Next year he can think about stopping again, and you can convince him again"));
        if (f.d.hand.shared)
            line(f.T("The game's own market is on too: it can still take him away"));
        break;
    case Do::stop:
    case Do::let_go:
        if (closed(at)) {
            line(f.T("Too few free drivers are left to fill the seats: nobody else can retire this season"));
            break;
        }
        line(f.T("He leaves when the season ends"));
        if (u.loses && !u.stops)
            line(f.T("The signing announced for him breaks"));
        line(home13::words(f.T("%1 look for a driver"), u.team));
        line(f.T("He says goodbye at the last race"));
        if (at.what == Do::stop)
            line(strf(f.T("Once %d starts there is no way back"), next));
        break;
    }
    ov::rect(s.p, x, y, wide, 2, 0xFFFFFF40);
    float bx = 1296;
    if (l.cur != now && !closed(at) && act(f, kButton, bx, 808, choosing.sure ? std::string(f.T("Press again")) : at.what == Do::years ? strf(f.T("Renew until %d"), u.from + at.years) : at.text, choosing.sure ? Button::white : Button::main))
        chosen = l.cur;
    const bool falls = done || (u.breaks && (at.what == Do::years || at.what == Do::keep)) || (at.what == Do::stop && u.loses);
    put(s, 1250, 992, body(22, 0xFFFFFFD8), choosing.sure && falls ? f.T("It is official: breaking it will be big news.") : f.T("You can change your mind until the last race."), r - 1250);
    if (chosen < 0)
        return;
    const Choice pick = rows[static_cast<size_t>(chosen)];
    if (chosen == now) {
        leave_list();
        return;
    }
    if (!choosing.sure && (pick.what == Do::stop || (done && pick.what == Do::as_is) || (u.breaks && (pick.what == Do::years || pick.what == Do::keep)))) {
        choosing.sure = true;
        choosing.sure_of = chosen;
        return;
    }
    v13::UiRenew &page = g_ov.hand.renew[choosing.driver_id]; // until the flow thread hands it over again
    if (u.stops) // whatever he chooses, he goes on
        send_hand(HandRequest::What::keep, {}, 0, choosing.driver_id);
    switch (pick.what) {
    case Do::keep:
        send_hand(HandRequest::What::keep, {}, 0, choosing.driver_id);
        page.state = "stays", page.hand = true;
        break;
    case Do::let_go:
        send_hand(HandRequest::What::stop, {}, 0, choosing.driver_id);
        page.state = "stop", page.hand = false;
        break;
    case Do::stop:
        send_hand(HandRequest::What::stop, {}, 0, choosing.driver_id);
        page.stops = page.hand = true;
        break;
    case Do::as_is:
        if (can && u.until)
            send_hand(HandRequest::What::unrenew, {}, 0, choosing.driver_id);
        page.stops = false, page.until = can ? 0 : page.until;
        break;
    case Do::years:
        if (pick.years && u.until != u.from + pick.years)
            send_hand(HandRequest::What::renew, {}, 0, choosing.driver_id, pick.years);
        page.stops = false, page.until = done ? u.until : u.from + pick.years;
        break;
    }
    leave_list();
}

// 1.4.5: what he can do here, and where: it opens by itself the first time, and from Home after that
void guide_page(const Frame &f)
{
    struct Step {
        const char *pad, *key, *text;
    };
    struct Entry {
        const char *name, *what, *place, *page; // place: the section; page: the tab
        Key key;
        const std::string *no;                  // why it isn't here
        std::array<Step, 3> steps;
    };
    const v13::UiGuide &g = f.d.guide;
    static const std::string none;
    const Entry all[] = {
        {f.T("Signings by hand"), f.T("Say who drives for each team next season"), f.T("Grid"), f.T("Next season"), kNext, &g.seats,
         {{{"A", "Enter", f.T("Choose a seat, and then a driver")}, {"X", "C", f.T("On a driver, the years of his contract")}, {"X", "X", f.T("Back on the grid, let the market decide a seat again")}}}},
        {f.T("Contracts"), f.T("Renew a driver, convince one who retires, or have him retire"), f.T("Grid"), f.T("Contracts"), kContracts, &g.contracts,
         {{{"X", "X", f.T("Open what you can do with a driver")}, {"A", "Enter", f.T("Choose: more years, or his last season")}, {}}}},
        {f.T("Your offers"), f.T("Answer the teams, and tell your agent what you want"), f.T("Your future"), f.T("Offers"), kOffers, &g.offers,
         {{{"A", "Enter", f.T("Open an offer and answer it")}, {"LT RT", "Tab", g.agent ? f.T("Go to Agent and say what you want") : f.T("See what your boss and the press say")}, {}}}},
        {f.T("Young drivers"), g.academies ? f.T("Follow Formula 2, and move a young driver to another academy") : f.T("Follow Formula 2 and the drivers without a seat"), f.T("Scouting"), f.T("Formula 2"), kFormula2, &none,
         {{{"A", "Enter", f.T("Open a driver's card, with his whole story")}, g.academies ? Step{"A", "M", f.T("Move him to another academy")} : Step{}, {}}}},
        {f.T("News"), f.T("The rumours, the signings and the deals that fall through"), f.T("Market"), f.T("News"), kStories, &none,
         {{{"A", "Enter", f.T("Read who is in the story")}, {"Y", "N", f.T("See everything you haven't read")}, {}}}},
        {f.T("Your history"), g.books ? f.T("The yearbook of each season, the records and the awards") : f.T("Each season, the records and the awards"), f.T("Archive"), f.T("Season"), kSeason, &none,
         {{g.books ? Step{"A", "J", f.T("Open the yearbook of a season")} : Step{}, {"LT RT", "Tab", f.T("Go to the records and the awards")}, {}}}},
    };
    constexpr int n = static_cast<int>(std::size(all));
    const Stage &s = f.s;
    Listed &l = lists[kPicker];
    if (focus >= kRows && focus < kRows + n)
        l.cur = focus - kRows;
    l.cur = std::clamp(l.cur, 0, n - 1);
    const Entry &e = all[l.cur];
    side_ground(f, 0xE10600, "");
    const float r = kW - kMargin, x = 1410, wide = r - x;
    put_block(s, r, 146, fit_block(s, head(76, kWhite, kRight), e.name, 390, 1, 40));
    put(s, r, 256, body(26, kWhite, kRight), std::string(e.place) + ", " + e.page, 440);
    put(s, kMargin, kTitleY, head(96), choosing.first ? f.T("Silly Season in a minute") : f.T("Guide"), 1250, 50);
    put(s, kMargin, 238, body(26, kSoft), f.T("The driver market moves by itself, race after race. This is what you can do:"), 1110);
    bool open = false;
    list(f, kPicker, kRows, kMargin, 292, 1100, 108, n, true, [&](int i, const RowAt &q) {
        const Entry &o = all[i];
        const bool here = o.no->empty();
        const uint32_t ink = here ? q.ink : q.lit ? kSoftOnWhite : 0x8C8F94FF;
        const float w = put(s, 1130, q.cy, body(26, ink, kRight, true), o.place, 260);
        put(s, kMargin, q.cy - 15, head(50, ink), o.name, 1040 - w, 32);
        put(s, kMargin, q.cy + 26, body(24, here ? q.soft : ink), o.what, 1040 - w);
        open = open || q.open;
    });
    put(s, x, 360, head(44), e.no->empty() ? f.T("How it is done") : f.T("Not now"), wide, 28);
    float y = 396;
    if (!e.no->empty()) {
        ov::rect(s.p, x, y, wide, 2, 0xFFFFFF40);
        put_block(s, x, y + 24, fit_block(s, body(25), *e.no, wide, 5));
    } else {
        float keys = 0;
        for (const Step &t : e.steps)
            if (t.key)
                keys = std::max(keys, ui::text_w(s.p, body(23, kBlack, kCenter, true), ui4::pad_mode ? t.pad : t.key) + 22);
        keys = std::max(keys, 60.0f);
        for (const Step &t : e.steps)
            if (t.key) {
                const char *k = ui4::pad_mode ? t.pad : t.key;
                const float kw = ui::text_w(s.p, body(23, kBlack, kCenter, true), k) + 22;
                const Block b = fit_block(s, body(25), t.text, wide - keys - 24, 3);
                const float hh = std::max(84.0f, b.h + 34);
                ov::rect(s.p, x, y, wide, 2, 0xFFFFFF40);
                ov::rect(s.p, x, y + hh / 2 - 16, kw, 32, kWhite);
                put(s, x + kw / 2, y + hh / 2, body(23, kBlack, kCenter, true), k);
                put_block(s, x + keys + 24, y + (hh - b.h) / 2, b);
                y += hh;
            }
        ov::rect(s.p, x, y, wide, 2, 0xFFFFFF40);
    }
    float bx = 1296;
    open = (e.no->empty() && act(f, kButton, bx, 808, f.T("Take me there"))) || open;
    put_block(s, 1262, 966, fit_block(s, body(22, 0xFFFFFFD8), home13::words(choosing.first ? f.T("It only opens by itself this once. Come back whenever you want: %1, on Home.") : f.T("It is always here: %1, on Home."), ui4::pad_mode ? "RT" : "H"), r - 1262, 2));
    if (open && e.no->empty())
        go_page(e.key);
}

void list_page(const Frame &f)
{
    switch (choosing.what) {
    case Choosing::driver: driver_list(f); break;
    case Choosing::academy: academy_list(f); break;
    case Choosing::team: team_list(f); break;
    case Choosing::renew: renew_page(f); break;
    case Choosing::guide: guide_page(f); break;
    default: break;
    }
    if (!jumped)
        extra.push_back({"B", "Esc", f.T("Back")});
}

} // namespace board
