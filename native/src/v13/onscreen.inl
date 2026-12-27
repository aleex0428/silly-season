// 1.3.0: the rest of what comes on screen by itself: the white panel (what is about the player), the strip (the smaller
// news), the reports around a race, the full-screen moments and the Team HQ card. Included by overlays.inl after band.inl;
// paint thread only.

namespace onscreen {
using namespace look;
using place::Box;
using place::Corner;

const char *T(const char *en) { return tr(g_ov.lang, en); }

// a key on white, where the white ones don't show
float dark_key(const Stage &s, float x, float cy, std::string_view name, std::string_view what)
{
    const ov::TextStyle ks = body(21, kWhite, kCenter, true);
    const float kw = std::max(29.0f, ui::text_w(s.p, ks, name) + 18);
    ov::rect(s.p, x, cy - 14, kw, 28, kBlack);
    put(s, x + kw / 2, cy, ks, name);
    return what.empty() ? kw : kw + 9 + put(s, x + kw + 9, cy, body(23, kSoftOnWhite), what);
}

// the time it has left, along its foot
void time_left(const Stage &s, float x, float y, float w, float left, uint32_t col) { ov::rect(s.p, x, y, w * std::clamp(left, 0.0f, 1.0f), 5, col); }

// ----- the white panel ----------------------------------------------------------------------------

struct Panel {
    Status status = Status::pending;
    uint32_t edge = kRed;
    std::string kicker, title, text, key, what;
    std::vector<std::string> answers;
    int picked = -1; // the answer just given
    std::string done;
};
constexpr float kPanelW = 800;

void white_panel(const Stage &s, const Panel &n, float in, float left)
{
    const float w = kPanelW - 84;
    const Block title = fit_block(s, head(72, kBlack), n.title, w, 2, 42), text = fit_block(s, body(26, 0x2A2B2EFF), n.text, w, 3, 21);
    const float rows = 50 * static_cast<float>(n.answers.size());
    const float h = 72 + title.h + (n.text.empty() ? 0 : text.h + 18) + (n.answers.empty() ? 0 : rows + 18) + 78;
    const Corner c = place::corner();
    const Box box(s, kPanelW, h, false, c);
    ov::push_translate(s.p, (c.right ? 1 : -1) * (1 - in) * (kPanelW + 120), 0);
    const float x = box.x, y = box.y, tx = x + 46;
    ui::shadow(s.p, x, y, kPanelW, h, 1, 1.8f);
    ov::rect(s.p, x, y, kPanelW, h, kWhite);
    ov::rect(s.p, x, y, 14, h, n.edge);
    status_label(s, tx, y + 42, n.status, n.kicker, 25, w, true);
    float at = y + 68;
    put_block(s, tx, at, title);
    at += title.h + 18;
    if (!n.text.empty()) {
        put_block(s, tx, at, text);
        at += text.h + 18;
    }
    for (size_t i = 0; i < n.answers.size(); ++i, at += 50) {
        const bool on = static_cast<int>(i) == n.picked, off = n.picked >= 0 && !on;
        if (on)
            ov::rect(s.p, x + 14, at, kPanelW - 14, 48, 0xDFF5E7FF);
        const float kw = dark_key(s, tx, at + 24, std::to_string(i + 1), {});
        put(s, tx + kw + 14, at + 24, body(26, off ? 0x8C8F94FF : kBlack, kLeft, on), n.answers[i], w - kw - 14);
    }
    const float foot = y + h - 38;
    if (!n.done.empty())
        put(s, tx, foot, body(24, kUpOnWhite, kLeft, true), n.done, w);
    else if (!n.key.empty())
        dark_key(s, tx, foot, n.key, n.what);
    time_left(s, x + 14, y + h - 5, kPanelW - 14, left, n.edge);
    ov::pop_transform(s.p);
}

// a team that starts or stops wanting him
bool interest(ov::Paint *p)
{
    constexpr float hold = 6.5f;
    const float t = place::secs(ovl::at);
    float in = 0;
    if (!place::time(t, hold, in))
        return false;
    const Stage s(p);
    const UiAlert &a = ovl::alert;
    Panel n;
    n.status = a.lost ? Status::cancelled : Status::negotiating;
    n.edge = ui::rgb(a.col);
    n.kicker = T("Interest in you");
    n.title = home13::words(a.lost ? T("%1 have cooled on you") : T("%1 want you"), a.team);
    n.text = strf(T("Interest: %d%%."), a.interest);
    n.key = panel_key_label();
    n.what = T("Your future");
    white_panel(s, n, in, 1 - (t - place::kIn) / hold);
    return true;
}

// 1.4.0: his offers and his boss: what happened, and two buttons. The keys stay the game's: 1 and 2, which its menus don't
// use, or the panel's own. false: its time is over, or he sent it away
bool call(ov::Paint *p, const ov::Input &keys)
{
    constexpr float hold = 10.0f, w = kPanelW - 100;
    const float t = place::secs(ovl::at);
    float in = 0;
    if (!place::time(t, hold, in))
        return false;
    const Stage s(p);
    const v13::UiCall &c = ovl::told;
    Block title = fit_block(s, head(76, kBlack), c.title, w, 1, 56); // a line, a size smaller, before two
    if (title.cut)
        title = fit_block(s, head(60, kBlack), c.title, w, 2, 42);
    const Block text = fit_block(s, body(26, 0x2A2B2EFF), c.text, w, 4, 21);
    const float h = 28 + title.h + 14 + text.h + 26 + kButtonH + 34;
    const Corner corner = place::corner();
    const Box box(s, kPanelW, h, false, corner);
    ov::push_translate(p, (corner.right ? 1 : -1) * (1 - in) * (kPanelW + 120), 0);
    const float x = box.x, y = box.y, tx = x + 54;
    ui::shadow(p, x, y, kPanelW, h, 1, 1.8f);
    ov::rect(p, x, y, kPanelW, h, kWhite);
    ov::rect(p, x, y, 18, h, c.col ? ui::rgb(c.col) : kRed);
    float at = y + 28;
    put_block(s, tx, at, title);
    at += title.h + 14;
    put_block(s, tx, at, text);
    at += text.h + 26;
    // each button with its key; the second has none on a pad, whose buttons are all the game's: it goes by itself
    device_input(keys);
    const bool pad = ui4::pad_mode;
    float bx = tx + 4;
    int used = 0;
    const std::pair<const std::string *, const char *> buttons[] = {{&c.button, pad ? "Back + Y" : "1"}, {&c.later, "2"}};
    for (int i = 0; i < (pad ? 1 : 2); ++i) {
        const auto &[label, k] = buttons[i];
        const float kw = std::max(29.0f, ui::text_w(p, body(21, kWhite, kCenter, true), k) + 18), bw = kw + 14 + std::min(330.0f, ui::text_w(p, head(35), *label)) + 52;
        const uint32_t ink = i ? kBlack : kWhite;
        para(s, bx, at, bw, kButtonH, i ? 0xE4E5E7FF : kRed);
        ov::rect(p, bx + 24, at + kButtonH / 2 - 14, kw, 28, ink);
        put(s, bx + 24 + kw / 2, at + kButtonH / 2, body(21, i ? kWhite : kBlack, kCenter, true), k);
        put(s, bx + 24 + kw + 14, at + kButtonH / 2, head(35, ink), *label, 330, 24);
        // the mouse: the box as it is on the screen, scaled from its corner
        const float ax = corner.right ? s.right() - kMargin : s.left() + kMargin, ay = corner.top ? place::kTopLine : place::kFootLine;
        const float mx = ax + (s.mouse_x(keys) - ax) / corner.size, my = ay + (s.mouse_y(keys) - ay) / corner.size;
        if (t > 0.4f && (keys.key_pressed('1' + i) || keys.key_pressed(VK_NUMPAD1 + i) || (keys.clicked() && mx >= bx && mx < bx + bw && my >= at && my < at + kButtonH)) && !pad)
            used = i + 1;
        bx += bw + 14;
    }
    time_left(s, x + 18, y + h - 5, kPanelW - 18, 1 - (t - place::kIn) / hold, c.col ? ui::rgb(c.col) : kRed);
    ov::pop_transform(p);
    if (used == 1)
        g_open_request = true; // paint() opens the panel on its page at the next frame
    return used != 2;
}

// a story about him
bool yours(ov::Paint *p, const ov::Input &keys)
{
    if (ovl::told.on())
        return call(p, keys);
    constexpr float hold = 7.0f;
    const float t = place::secs(ovl::at);
    float in = 0;
    if (!place::time(t, hold, in))
        return false;
    const Stage s(p);
    const ss::NewsItem &x = ovl::story;
    Panel n;
    if (!board::state_of(x.kind, n.status))
        n.status = Status::negotiating;
    if (const UiTeam *team = ovl::team_by_id(!x.to.empty() ? x.to : x.from))
        n.edge = ui::rgb(team->col);
    n.kicker = T("About you");
    n.title = x.title;
    n.text = x.body;
    n.key = panel_key_label();
    n.what = T("Read it");
    white_panel(s, n, in, 1 - (t - place::kIn) / hold);
    return true;
}

// the press: 1, 2 or 3 answers; the rest of the keys stay the game's
bool press(ov::Paint *p, const ov::Input &in_keys)
{
    constexpr float hold = 24.0f;
    const float t = place::secs(ovl::at);
    const OverlayData &d = g_ov;
    if (ovl::press_answered < 0 && t > 0.4f && d.press_pending)
        for (int i = 0; i < static_cast<int>(d.press_answers.size()) && i < 3; ++i)
            if (in_keys.key_pressed('1' + i) || in_keys.key_pressed(VK_NUMPAD1 + i)) {
                ovl::press_answered = i;
                ovl::press_answered_at = ovl::Clock::now();
                choose_answer(i);
                break;
            }
    const bool answered = ovl::press_answered >= 0;
    if (!answered && !d.press_pending) // answered elsewhere, or too late
        return false;
    float in = 0;
    if (answered) {
        const float gone = place::secs(ovl::press_answered_at);
        if (gone > 1.4f + place::kOut)
            return false;
        in = ui::g_lite ? 1.0f : 1 - ui::ease_out((gone - 1.4f) / place::kOut);
    } else if (!place::time(t, hold, in)) {
        return false;
    }
    const Stage s(p);
    Panel n;
    n.kicker = T("Press conference");
    n.title = T("The press is waiting");
    n.text = answered ? answered::question : d.press_question;
    static std::vector<std::string> asked; // the data goes with the answer: what was on screen stays there
    if (!answered)
        asked.assign(d.press_answers.begin(), d.press_answers.begin() + static_cast<long>(std::min<size_t>(3, d.press_answers.size())));
    n.answers = asked;
    n.picked = ovl::press_answered;
    if (answered)
        n.done = T("Answer sent");
    n.key = panel_key_label();
    n.what = T("Answer later, in the panel");
    white_panel(s, n, in, answered ? 0 : 1 - (t - place::kIn) / hold);
    return true;
}

// ----- the strip ----------------------------------------------------------------------------------

// at the top right, whatever the corner of the rest: it is small, and nothing of the game's is there
bool strip(ov::Paint *p, float t, Status st, bool marked, const std::string &title, const UiTeam *team)
{
    constexpr float hold = 5.5f, h = 76;
    float in = 0;
    if (!place::time(t, hold, in))
        return false;
    const Stage s(p);
    const Corner c{true, true, place::corner().size};
    const Fitted f = fit_text(s, head(38), title, 880, 26);
    const float w = 62 + f.w + (team ? kTagW + 26 : 0) + 56;
    const Box box(s, w, h, true, c);
    ov::push_translate(p, (1 - in) * (w + 80), 0);
    const float x = box.x, y = box.y, cy = y + h / 2;
    const float pts[8] = {x + h * kLean, y, x + w + 60, y, x + w + 60, y + h, x, y + h};
    ui::shadow(p, x, y, w + 60, h, 1, 1.4f);
    ov::polygon(p, pts, 4, kBlack);
    const float bar[8] = {x + h * kLean, y, x + h * kLean + 9, y, x + 9, y + h, x, y + h};
    ov::polygon(p, bar, 4, kRed);
    if (marked)
        status_mark(s, x + 52, cy, 14, st, status_colour(st));
    else
        para(s, x + 46, cy - 13, 13, 26, kSoft);
    put(s, x + 82, cy, f.style, f.text);
    if (team)
        tag(s, x + 82 + f.w + 22, cy, team->code, team->col);
    ov::pop_transform(p);
    return true;
}
bool story(ov::Paint *p)
{
    const ss::NewsItem &x = ovl::story;
    Status st = Status::confirmed;
    const bool marked = board::state_of(x.kind, st);
    return strip(p, place::secs(ovl::at), st, marked, x.title, ovl::team_by_id(!x.to.empty() ? x.to : x.from));
}
bool deadline(ov::Paint *p) { return strip(p, place::secs(ovl::at), Status::pending, true, ovl::strip.title, nullptr); }

// ----- the reports --------------------------------------------------------------------------------

struct Line {
    bool marked = false;
    Status status = Status::confirmed;
    std::string code; // a team's letters instead of the mark
    uint32_t col = 0;
    std::string what, value;
    float change = 0; // instead of the value
    bool changes = false;
};

void card(const Stage &s, const std::string &title, const std::string &sub, const std::vector<Line> &lines, const std::string &foot, bool foot_key, float in, float left)
{
    constexpr float w = 660;
    const float h = 156 + 62 * static_cast<float>(lines.size()) + 74;
    const Corner c = place::corner();
    const Box box(s, w, h, false, c);
    ov::push_translate(s.p, (c.right ? 1 : -1) * (1 - in) * (w + 120), 0);
    const float x = box.x, y = box.y, tx = x + 34, tw = w - 68;
    ui::shadow(s.p, x, y, w, h, 1, 1.8f);
    ov::rect(s.p, x, y, w, h, kBlack);
    ov::rect(s.p, x, y, w, 9, kRed);
    put(s, tx, y + 62, head(66), title, tw, 40);
    put(s, tx, y + 118, body(25, kSoft), sub, tw);
    float at = y + 150;
    for (const Line &l : lines) {
        rule(s, tx, at, tw);
        const float cy = at + 31;
        if (!l.code.empty())
            tag(s, tx + 4, cy, l.code, l.col);
        else if (l.marked)
            status_mark(s, tx + 14, cy, 13, l.status, status_colour(l.status));
        else
            para(s, tx + 7, cy - 12, 12, 24, kSoft);
        const float vw = l.changes ? change(s, tx + tw, cy, l.change, 42) : put(s, tx + tw, cy, head(42, kWhite, kRight), l.value);
        const float from = l.code.empty() ? 44.0f : kTagW + 24;
        put(s, tx + from, cy, body(26), l.what, tw - from - vw - 18);
        at += 62;
    }
    rule(s, tx, at, tw);
    if (foot_key)
        key(s, tx, at + 38, panel_key_label(), foot);
    else
        put(s, tx, at + 38, body(23, kSoft), foot, tw);
    time_left(s, x, y + h - 5, w, left, kRed);
    ov::pop_transform(s.p);
}

// after a race: what changed for him, then the market
bool report(ov::Paint *p)
{
    constexpr float page = 7.0f;
    const float t = place::secs(ovl::at), whole = 2 * (place::kIn + page) + place::kOut;
    if (t > whole)
        return false;
    const Stage s(p);
    const OverlayData &d = g_ov;
    const UiReport &r = d.report;
    static std::vector<Line> lines;
    lines.clear();
    const bool second = t > place::kIn + page + place::kOut;
    const float at = second ? t - (place::kIn + page + place::kOut) : t;
    float in = 0;
    if (!place::time(at, page - (second ? place::kOut : 0.0f), in))
        return second ? false : true;
    const float left = 1 - (at - place::kIn) / page;
    if (!second) {
        if (d.has_player && r.value > 0) {
            Line v;
            v.code = d.player_code.size() <= 3 ? d.player_code : std::string();
            v.col = d.player_col;
            v.what = T("Your value");
            v.changes = std::fabs(r.delta) >= 0.05f;
            v.change = r.delta;
            v.value = std::to_string(static_cast<int>(std::lround(r.value)));
            lines.push_back(v);
        }
        if (r.position > 0)
            lines.push_back({false, Status::confirmed, "", 0, T("Drivers' championship"), strf("P%d", r.position)});
        const UiSuitor *keen = nullptr;
        for (const UiSuitor &x : d.future.suitors)
            if (x.status == "keen" && (!keen || x.interest > keen->interest))
                keen = &x;
        if (d.offers.deal) // 1.4.0: agreed with one, or with offers in front of him, that is what counts
            lines.push_back({true, d.offers.deal_status, "", 0, home13::words(d.offers.deal_own ? T("You stay at %1") : T("You go to %1"), d.offers.deal_team), std::to_string(d.year + 1)});
        else if (d.offers.waiting > 0)
            lines.push_back({true, Status::negotiating, "", 0, T("Offers waiting for your answer"), std::to_string(d.offers.waiting)});
        else if (keen)
            lines.push_back({false, Status::confirmed, keen->code, keen->col, T("Interest in you"), strf("%d%%", keen->interest)});
        if (!r.lead_title.empty()) {
            Line n;
            n.marked = board::state_of(r.lead_kind, n.status);
            n.what = r.lead_title;
            lines.push_back(n);
        }
        card(s, strf(T("After Round %d"), r.round), T("What it changed for you"), lines, r.lead_id ? T("Read the story") : T("Open the panel"), true, in, left);
    } else {
        lines.push_back({true, Status::confirmed, "", 0, T("Confirmed"), std::to_string(r.signings)});
        lines.push_back({true, Status::rumour, "", 0, T("Rumours and talks"), std::to_string(r.rumours)});
        lines.push_back({true, Status::negotiating, "", 0, T("Teams that want you"), std::to_string(r.keen)});
        for (const std::string &x : r.headlines)
            if (lines.size() < 5)
                lines.push_back({false, Status::confirmed, "", 0, x, ""});
        card(s, T("Market"), strf(T("What moved in Round %d"), r.round), lines, T("Read them all"), true, in, left);
    }
    return true;
}

// before a race: what is at stake
bool before(ov::Paint *p)
{
    constexpr float hold = 9.0f;
    const float t = place::secs(ovl::at);
    float in = 0;
    if (!place::time(t, hold, in))
        return false;
    const Stage s(p);
    const v13::UiBefore &b = shows::stakes;
    static std::vector<Line> lines;
    lines.clear();
    for (const v13::UiBefore::Line &x : b.lines)
        lines.push_back({x.marked, x.status, x.code, x.col, x.what, x.value});
    card(s, b.title, T("What is at stake"), lines, b.foot, false, in, 1 - (t - place::kIn) / hold);
    return true;
}

// ----- full screen --------------------------------------------------------------------------------

void whole(const Stage &s, uint32_t col) { ov::rect(s.p, s.left(), s.top(), s.right() - s.left(), s.bottom() - s.top(), col); }
// a colour from a leaning line to the right edge; the line stands at x at the middle height
void right_side(const Stage &s, float x, uint32_t team, float dim = 0.42f)
{
    const float y0 = s.top(), y1 = s.bottom(), a = lean_x(x, kH / 2, y0), b = lean_x(x, kH / 2, y1), r = s.right();
    const uint32_t c = ui::rgb(under_white(team ? team : 0x34363B, 0.30f));
    ov::gradient(s.p, b, y0, r - b, y1 - y0, c, ui::shade(c, dim), false);
    for (int i = 0; i < 3; ++i)
        para(s, a + 190 + 260 * static_cast<float>(i), y0, 90, y1 - y0, 0xFFFFFF0D);
    const float pts[8] = {b - 4, y0, a, y0, b, y1, b - 4, y1}; // past the colour's edge: no line shows
    ov::polygon(s.p, pts, 4, kBlack);
    seam(s, x, kH / 2, y0, y1, 20);
}
void skip_key(const Stage &s, const char *what) { key(s, kMargin, kH - 60, ui4::pad_mode ? "A" : "Enter", what); }

// the driver a name of the awards is, for his letters and his team
const UiDriverCard *driver_named(const std::string &name)
{
    for (const UiDriverCard &c : g_ov.cards)
        if (c.name == name)
            return &c;
    return nullptr;
}

bool awards(ov::Paint *p, const ov::Input &in)
{
    static int now = 0;
    static ovl::Clock::time_point since, mine;
    if (mine != ovl::at) { // a new ceremony
        mine = since = ovl::at;
        now = 0;
    }
    const OverlayData &d = g_ov;
    static std::vector<const UiAward *> list;
    list.clear();
    for (const UiAward &a : d.awards)
        if (a.year == d.awards_pending)
            list.push_back(&a);
    std::reverse(list.begin(), list.end()); // the champion first
    const int n = static_cast<int>(list.size());
    float t = place::secs(since);
    if ((t > 0.5f && ovl::skip_pressed(in)) || t > 6.0f) {
        ++now;
        since = ovl::Clock::now();
        t = 0;
    }
    if (now >= n)
        return false;
    const Stage s(p);
    const UiAward &a = *list[static_cast<size_t>(now)];
    const float grow = ui::g_lite ? 1.0f : ui::ease_out(t / 0.5f);
    const UiDriverCard *who = driver_named(a.name);
    const UiTeam *team = nullptr;
    for (const UiTeam &x : d.teams)
        if (x.name == a.name)
            team = &x;
    const uint32_t col = who ? who->col : team ? team->col : 0;
    whole(s, kBlack);
    right_side(s, 760 + (1 - grow) * 500, col);
    const std::string word = who ? board::capitals(who->id, who->name) : team ? team->code : home13::first_three(home13::surname(a.name));
    const float full = ui::text_w(p, giant(520), word), size = full > 860 ? 520 * 860 / full : 520;
    {
        ov::OpacityScope fade(p, grow);
        letters(s, 1390, kH / 2, size, word, kWhite, true);
    }
    put(s, kMargin, 118, head(56), strf(T("Season awards %d"), d.awards_pending), 640, 34);
    put(s, kMargin, 366, body(34, ui::rgb(over_black(col ? col : 0xB4B6BA)), kLeft, true), ss::text::award_title(d.lang, a.key), 560);
    const Block name = fit_block(s, head(112), a.name, 540, 3, 60);
    put_block(s, kMargin, 396, name);
    put_block(s, kMargin, 396 + name.h + 26, fit_block(s, body(28, kSoft), a.detail, 520, 3, 22));
    for (int i = 0; i < n; ++i)
        para(s, kMargin + 6 + 96 * static_cast<float>(i), kH - 130, 84, 14, i <= now ? kWhite : 0x4A4C50FF);
    skip_key(s, now + 1 < n ? T("Next") : T("Continue"));
    return true;
}

// 1.4.2: the season's yearbook, once. It waits for him: it is there to be read, and photographed
bool book(ov::Paint *p, const ov::Input &in)
{
    static bool clean = false;
    static ovl::Clock::time_point mine;
    if (mine != ovl::at) {
        mine = ovl::at;
        clean = false;
    }
    const float t = place::secs(ovl::at);
    const v13::UiBook *b = board::book_of(ovl::book_local);
    if (!b || (t > 0.8f && ovl::skip_pressed(in)) || t > 120.0f)
        return false;
    if (in.key_pressed('H') || in.pad_hit(ov::pad::x))
        clean = !clean;
    const Stage s(p);
    board::book_page(s, g_ov.lang, *b, ui::g_lite ? 1.0f : ui::ease_out(t / 0.6f));
    if (clean)
        return true;
    const char *next = T("Continue"), *hide = T("Hide the keys"), *k1 = ui4::pad_mode ? "A" : "Enter", *k2 = ui4::pad_mode ? "X" : "H";
    auto wide = [&](const char *k, const char *what) { return std::max(29.0f, ui::text_w(p, body(21, kBlack, kCenter, true), k) + 18) + 9 + ui::text_w(p, body(21, kSoft), what); };
    float x = 1864 - wide(k1, next);
    key(s, x, s.bottom() - 31, k1, next);
    key(s, x - 30 - wide(k2, hide), s.bottom() - 31, k2, hide);
    return true;
}

bool cover(ov::Paint *p, const ov::Input &in)
{
    const float t = place::secs(ovl::at);
    if ((t > 0.8f && ovl::skip_pressed(in)) || t > 14.0f)
        return false;
    const OverlayData &d = g_ov;
    const Stage s(p);
    const float grow = ui::g_lite ? 1.0f : ui::ease_out(t / 0.6f);
    whole(s, kBlack);
    // the brand's red up to the line, black after it
    const float x = 1090, y0 = s.top(), y1 = s.bottom(), a = lean_x(x, kH / 2, y0), b = lean_x(x, kH / 2, y1);
    ov::gradient(s.p, s.left(), y0, a - s.left(), y1 - y0, kRed, 0x5E0400FF, false);
    for (int i = 0; i < 3; ++i)
        para(s, 250 + 250 * static_cast<float>(i), y0, 80, y1 - y0, 0xFFFFFF10);
    const float pts[8] = {a, y0, a + 4, y0, a + 4, y1, b, y1};
    ov::polygon(s.p, pts, 4, kBlack);
    seam(s, x, kH / 2, y0, y1, 20);
    {
        ov::OpacityScope fade(p, grow);
        const std::string year = std::to_string(d.cover_pending);
        const float full = ui::text_w(p, giant(470), year), size = full > 900 ? 470 * 900 / full : 470;
        letters(s, kMargin - (1 - grow) * 120, 350, size, year, kWhite, true, kBlack, kLeft);
    }
    put(s, kMargin, 680, head(100), T("A new season starts"), 860, 56);
    put(s, kMargin, 768, body(28), d.cover_moves.empty() ? std::string(T("The same grid as last year.")) : strf(T("Moves this winter: %d"), static_cast<int>(d.cover_moves.size())), 820);
    if (!d.cover_moves.empty()) {
        constexpr float lx = 1230, w = 1872 - lx;
        put(s, lx, 150, head(56), T("Who moved this winter"), w, 34);
        float y = 200;
        for (size_t i = 0; i < d.cover_moves.size() && i < 10; ++i, y += 78) {
            const UiMove &m = d.cover_moves[i];
            const float ia = ui::g_lite ? 1.0f : ui::ease_out((t - 0.5f - 0.12f * static_cast<float>(i)) / 0.35f);
            if (ia <= 0)
                break;
            ov::OpacityScope fade(p, ia);
            rule(s, lx, y, w);
            put(s, lx, y + 39, head(48), m.driver, w - 230, 28);
            board::team_or(s, 1872 - 2 * kTagW - 46, y + 39, m.from_code, m.from_col, T("tag|None"));
            board::arrow(s, 1872 - kTagW - 34, y + 39, kWhite, 9);
            board::team_or(s, 1872 - kTagW - 4, y + 39, m.to_code, m.to_col, T("tag|None"));
        }
    }
    skip_key(s, T("Continue"));
    return true;
}

// next season's grid, a team at a time
bool reveal(ov::Paint *p, const ov::Input &in)
{
    const OverlayData &d = g_ov;
    const float t = place::secs(ui4::reveal_at);
    constexpr float step = 2.1f;
    const int n = static_cast<int>(d.grid.size());
    const float all = step * static_cast<float>(n) + 2.5f;
    if ((t > 0.6f && ovl::skip_pressed(in)) || t > all || !n)
        return false;
    const Stage s(p);
    const int now = std::clamp(static_cast<int>(t / step), 0, n - 1);
    const float lt = t - step * static_cast<float>(now), grow = ui::g_lite ? 1.0f : ui::ease_out(lt / 0.4f);
    const UiTeam &tm = d.grid[static_cast<size_t>(now)];
    const uint32_t c = ui::rgb(under_white(tm.col, 0.30f));
    ov::gradient(p, s.left(), s.top(), s.right() - s.left(), s.bottom() - s.top(), c, ui::shade(c, 0.38f), false);
    stripes(s, 150, s.top(), s.bottom() - s.top(), 5, 400, 90, 0.05f);
    put(s, kMargin, 118, head(96), tm.name + " " + std::to_string(d.year + 1), 1300, 50);
    put(s, kW - kMargin, 112, body(28, kWhite, kRight, true), strf(T("Team %d of %d"), now + 1, n));
    seam(s, 940, 540, 240, 940, 16);
    // where a driver is now, for the ones who come
    auto from_of = [&](const std::string &id) -> const UiTeam * {
        for (const UiTeam &x : d.teams)
            for (const UiSeat &q : x.seat)
                if (!id.empty() && q.id == id && x.id != tm.id)
                    return &x;
        return nullptr;
    };
    for (int k = 0; k < 2; ++k) {
        const UiSeat &q = tm.seat[k];
        const float cx = k ? 1420.0f : 480.0f;
        ov::OpacityScope fade(p, grow);
        ov::push_translate(p, (k ? 1 : -1) * (1 - grow) * 160, 0);
        const bool nobody = q.name.empty();
        const std::string word = nobody ? std::string("?") : board::capitals(q.id, q.name);
        const float full = ui::text_w(p, giant(430), word), size = full > 720 ? 430 * 720 / full : 430;
        letters(s, cx, 460, size, word, kWhite, !nobody, c);
        put(s, cx, 760, head(66, kWhite, kCenter), nobody ? std::string(T("To be decided")) : q.name, 800, 38);
        std::string note;
        if (!nobody) {
            const UiTeam *from = from_of(q.id);
            const UiDriverCard *card = d.card(q.id);
            note = from            ? home13::words(T("Comes from %1"), from->name)
                   : q.fresh       ? std::string(card && card->seasons == 0 ? T("First season in Formula 1") : T("Back on the grid"))
                                   : std::string(T("Same team"));
        }
        put(s, cx, 824, body(28, kWhite, kCenter), note, 800);
        ov::pop_transform(p);
    }
    const float w = (kW - 2 * kMargin) / static_cast<float>(n);
    for (int i = 0; i < n; ++i)
        para(s, kMargin + 4 + w * static_cast<float>(i), kH - 130, w - 12, 20, i < now ? ui::rgb(d.grid[static_cast<size_t>(i)].col) : i == now ? kWhite : 0x00000060);
    skip_key(s, T("Skip"));
    return true;
}

// the market closes: the season in moves
bool summary(ov::Paint *p, const ov::Input &in)
{
    const float t = place::secs(ovl::at);
    if ((t > 0.8f && ovl::skip_pressed(in)) || t > 16.0f)
        return false;
    const Stage s(p);
    const ss::NewsItem &x = shows::review;
    whole(s, kBlack);
    ov::gradient(p, s.left(), s.top(), s.right() - s.left(), 300 - s.top(), ui::shade(kRed, 0.55f), kBlack, false);
    ui::logo(p, kMargin - 0.225f * 68, 60, 68);
    put(s, kMargin, 218, head(118), x.title, 1700, 60);
    float y = 330;
    size_t at = 0;
    int i = 0;
    while (at < x.body.size() && y < 930) {
        size_t end = x.body.find('\n', at);
        if (end == std::string::npos)
            end = x.body.size();
        const std::string line = x.body.substr(at, end - at);
        at = end + 1;
        if (line.empty())
            continue;
        const float ia = ui::g_lite ? 1.0f : ui::ease_out((t - 0.25f * static_cast<float>(i)) / 0.4f);
        ov::OpacityScope fade(p, std::max(0.0f, ia));
        rule(s, kMargin, y, kW - 2 * kMargin);
        // "Signing of the year: ...": what it is, and who
        const size_t colon = line.find(": ");
        if (i && colon != std::string::npos && colon < 60) {
            put(s, kMargin, y + 48, body(28, kSoft), line.substr(0, colon), 560);
            const Block b = fit_block(s, head(50), line.substr(colon + 2), kW - 2 * kMargin - 600, 2, 26);
            put_block(s, kMargin + 600, y + std::max(16.0f, 48 - b.h / 2), b);
        } else {
            put(s, kMargin, y + 48, head(54), line, kW - 2 * kMargin, 30);
        }
        y += 100;
        ++i;
    }
    skip_key(s, T("Continue"));
    return true;
}

// ----- the Team HQ card ---------------------------------------------------------------------------

void widget(ov::Paint *p)
{
    constexpr float hold = 11.0f;
    const OverlayData &d = g_ov;
    float in = 0;
    if (!place::time(place::secs(ui4::widget_at), hold, in))
        return;
    const Stage s(p);
    const size_t n = std::min<size_t>(3, d.news.size());
    const float w = 640, h = 96 + 58 * static_cast<float>(std::max<size_t>(1, n)) + 62;
    const Box box(s, w, h, false, Corner{true, true, place::corner().size});
    ov::push_translate(p, (1 - in) * (w + 120), 0);
    const float x = box.x, y = box.y, tx = x + 28, tw = w - 56;
    ui::shadow(p, x, y, w, h, 1, 1.6f);
    ov::rect(p, x, y, w, h, kBlack);
    ov::rect(p, x, y, w, 9, kRed);
    ui::logo(p, tx - 0.225f * 44, y + 30, 44);
    put(s, tx + 58, y + 53, head(42), board::round_line(d), tw - 150, 28);
    if (d.unread > 0) {
        const float bw = std::max(30.0f, ui::text_w(p, body(23, kWhite, kCenter, true), d.unread > 99 ? "99+" : std::to_string(d.unread)) + 16);
        badge(s, tx + tw - bw, y + 53, d.unread);
        board::bell(s, tx + tw - bw - 28, y + 53, kWhite);
    }
    float at = y + 94;
    if (!n)
        put(s, tx, at + 29, body(25, kSoft), T("The paddock is quiet"), tw);
    for (size_t i = 0; i < n; ++i, at += 58) {
        const UiNews &q = d.news[i];
        rule(s, tx, at, tw);
        Status st;
        if (board::state_of(q.kind, st))
            status_mark(s, tx + 13, at + 29, 12, st, status_colour(st));
        else
            para(s, tx + 6, at + 18, 11, 22, kSoft);
        put(s, tx + 40, at + 29, head(32, q.unread ? kWhite : kSoft), q.title, tw - 44, 23);
    }
    key(s, tx, y + h - 34, panel_key_label(), T("Open the panel"));
    ov::pop_transform(p);
}

} // namespace onscreen
