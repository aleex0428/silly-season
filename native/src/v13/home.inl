// 1.3.0: Home: the front page (the story of the moment, in the teams' colours), what waits for you on white, what is new
// since your last visit, and next season's open seats or the contracts that end. Included by board.inl.

namespace board {

extern int wanted_story; // market.inl: the story News opens on
void open_offer(int offer); // offers.inl

constexpr float kFrontH = 650, kSeam = 1168, kFoot = 1016;
constexpr uint32_t kNeutral = 0x34363B; // the side of a team that isn't there

// the page's columns
constexpr float kNewsX = 708, kNewsW = 600, kSideX = 1356, kSideW = 516;

// the two sides of the front page and the slanted line between them. in: 0..1, the line sweeps in from the right
void front_ground(const Stage &s, uint32_t from, uint32_t to, float in)
{
    const float top = s.top(), h = kFrontH - top, l = s.left(), r = s.right();
    const uint32_t a = ui::rgb(under_white(from ? from : kNeutral, 0.30f)), b = ui::rgb(under_white(to ? to : kNeutral, 0.30f));
    const float seam_x = kSeam + (1 - in) * (r - kSeam + 260);
    ov::gradient(s.p, l, top, r - l, h, b, ui::shade(b, 0.42f));
    {
        Lean lean(s.p, kFrontH);
        ov::gradient(s.p, l - 400, top, seam_x - l + 400, h, a, ui::shade(a, 0.42f));
    }
    stripes(s, 60, top, h, 5, 200, 70);
    stripes(s, 1420, top, h, 3, 200, 70);
}

void front_words(const Frame &f, const v13::UiFront &x)
{
    const Stage &s = f.s;
    // the title sits on the front page's foot: two lines at most, smaller before a third
    const Block b = fit_block(s, head(138), x.title, 836, 2, 76);
    const float y = kFrontH - 42 - b.h;
    put_block(s, kMargin, y, b);
    if (!x.kicker.empty()) {
        const bool plain = x.kind == v13::UiFront::Kind::you;
        const uint32_t col = status_solid(x.status) ? kWhite : status_colour(x.status);
        const float ky = y - 26;
        if (!plain)
            status_mark(s, kMargin + 14, ky, 14, x.status, col, 0x202226FF);
        put(s, kMargin + (plain ? 0.0f : 40.0f), ky, body(27, col, kLeft, true), x.kicker, 840);
    }
    put(s, kW - kMargin, x.note2.empty() ? 598.0f : 562.0f, body(27, kWhite, kRight, true), x.note, 620);
    put(s, kW - kMargin, 598, body(27, kWhite, kRight), x.note2, 620);
}

void front(const Frame &f, const v13::UiFront &x)
{
    using Kind = v13::UiFront::Kind;
    const Stage &s = f.s;
    const float t = std::chrono::duration<float>(Clock::now() - front_at).count(), in = ui::g_lite ? 1.0f : ui::ease_out(t / 0.5f);
    const bool two = x.kind == Kind::signing || x.kind == Kind::retirement || x.kind == Kind::you;
    const float top = s.top(), l = s.left(), w = s.right() - l;
    constexpr float cx = 1290, cy = 335;
    // the letters never reach the headline's side whole: a wide "MMW" gets smaller
    const float full = ui::text_w(s.p, giant(560), x.letters), size = full > 860 ? 560 * 860 / full : 560;
    if (two) {
        front_ground(s, x.from, x.to, in);
        const float seam_x = kSeam + (1 - in) * (s.right() - kSeam + 260);
        split_letters(s, cx - 60, cy, size, x.letters, ui::alpha(kWhite, 0.32f), kWhite, seam_x, kFrontH);
        seam(s, seam_x, kFrontH, top, kFrontH);
        seam(s, seam_x - 30, kFrontH, top, kFrontH, 10, 0xFFFFFF80);
    } else {
        ov::gradient(s.p, l, top, w, kFrontH - top, 0x26272BFF, 0x121316FF);
        if (x.to)
            ov::gradient(s.p, 960, top, s.right() - 960, kFrontH - top, ui::rgb(x.to, 0), ui::rgb(under_white(x.to, 0.30f), 0x90), true);
        stripes(s, 1150, top, kFrontH - top, 4, 210, 80, 0.035f);
        ov::OpacityScope fade(s.p, in);
        letters(s, cx, cy, size, x.letters, status_colour(x.status), status_solid(x.status), 0x17181CFF, kCenter, 8);
    }
    ov::gradient(s.p, l, 300, w, kFrontH - 300, 0x00000000, 0x000000A8);
    const Spot here = spot(f, kFront, 0, kNavH, kW, kFrontH - kNavH);
    if (here.on) // picked: a white edge
        ov::rect(s.p, l, kFrontH - 10, w, 10, kWhite);
    front_words(f, x);
    if (here.open)
        open_driver(x.driver_id);
}

void you(const Frame &f)
{
    using Go = v13::UiYou::Go;
    const Stage &s = f.s;
    const v13::UiYou &y = f.d.home.you;
    ov::rect(s.p, s.left(), kFrontH, 660 - s.left(), kFoot - kFrontH, kWhite);
    constexpr float w = 580;
    if (!y.kicker.empty())
        status_label(s, kMargin, 695, y.status, y.kicker, 24, w, true);
    Block b = fit_block(s, head(84, kBlack), y.title, w, 1, 58);
    if (b.cut)
        b = fit_block(s, head(58, kBlack), y.title, w, 2, 40);
    put_block(s, kMargin, 722, b);
    float at = 722 + b.h + 14;
    const Block t = fit_block(s, body(24, 0x2A2B2EFF), y.text, w, 2, 21);
    put_block(s, kMargin, at, t);
    at = std::max(868.0f, at + t.h + 20);
    if (y.button.empty())
        return;
    const float bw = button_w(s, y.button);
    const Spot here = spot(f, kAction, kMargin + 8, at, bw, kButtonH);
    button(s, kMargin + 8, at, y.button, Button::main, true, false);
    if (here.on) // picked: a black line under it
        para(s, kMargin + 8 - 10, at + kButtonH + 8, bw, 8, kBlack);
    if (here.open)
        y.go == Go::press ? go_page(kPress) : y.go == Go::offers ? open_offer(y.offer) : go_page(kOverview);
}

// what a story is, for its mark; false: none of the nine (an award, an engineer)
bool state_of(const std::string &kind, Status &out, const std::string &topic = {})
{
    if (const home13::Topic *t = topic.empty() ? nullptr : home13::topic_of(topic)) // 1.4.0
        out = t->status;
    else if (kind == "rumour") out = Status::rumour;
    else if (kind == "talks") out = Status::negotiating;
    else if (kind == "official" || kind == "standin" || kind == "swap") out = Status::confirmed;
    else if (kind == "retirement" || kind == "farewell" || kind == "sacking") out = Status::completed;
    else if (kind == "collapse") out = Status::cancelled;
    else if (kind == "refusal") out = Status::rejected;
    else if (kind == "grid") out = Status::projected;
    else return false;
    return true;
}

void column_title(const Stage &s, float x, float w, std::string_view title, const std::string &note)
{
    const float nw = note.empty() ? 0 : put(s, x + w, 704, body(24, kSoft, kRight), note) + 20;
    put(s, x, 697, head(48), title, w - nw, 32);
}

void news(const Frame &f)
{
    const Stage &s = f.s;
    const OverlayData &d = f.d;
    static std::vector<const UiNews *> rows; // paint thread: kept to spare an allocation a frame
    rows.clear();
    for (const UiNews &n : d.news)
        if (n.id > since && since >= 0 && rows.size() < 4)
            rows.push_back(&n);
    const bool fresh = !rows.empty();
    for (const UiNews &n : d.news)
        if (!fresh && rows.size() < 4)
            rows.push_back(&n);
    column_title(s, kNewsX, kNewsW, fresh ? f.T("Since your last visit") : f.T("Latest news"), d.notices.unread > 0 ? strf(f.T("Unread: %d"), d.notices.unread) : std::string());
    float y = 735;
    for (size_t i = 0; i < rows.size(); ++i, y += 67) {
        const UiNews &n = *rows[i];
        const Spot here = spot(f, kNews + static_cast<int>(i), kNewsX - 24, y, kNewsW + 48, 67);
        const float cy = y + 33.5f;
        const uint32_t ground = here.on ? kWhite : kBlack;
        if (here.on)
            ov::rect(s.p, kNewsX - 24, y, kNewsW + 48, 67, kWhite);
        else
            rule(s, kNewsX, y, kNewsW);
        Status st;
        if (state_of(n.kind, st, n.topic))
            status_mark(s, kNewsX + 12, cy, 12, st, here.on ? status_on_white(st) : status_colour(st), ground);
        else
            para(s, kNewsX + 5, cy - 11, 13, 22, here.on ? kSoftOnWhite : kSoft);
        const UiTeam *team = nullptr;
        for (const UiTeam &t : d.teams)
            if (!n.team_id.empty() && t.id == n.team_id)
                team = &t;
        if (team)
            tag(s, kNewsX + kNewsW - kTagW - 4, cy, team->code, team->col);
        put(s, kNewsX + 42, cy, head(33, here.on ? kBlack : kWhite), n.title, kNewsW - 42 - (team ? kTagW + 24 : 0), 24);
        if (here.open) {
            wanted_story = n.id;
            go(1, 2);
        }
    }
    if (rows.empty())
        put_block(s, kNewsX, y + 6, fit_block(s, body(26, kSoft), f.T("No headlines yet: come back after the next race."), kNewsW, 3, 21));
    else if (rows.size() < 4)
        rule(s, kNewsX, y, kNewsW);
}

void side(const Frame &f)
{
    const Stage &s = f.s;
    const v13::UiHome &h = f.d.home;
    const int next = f.d.year + 1;
    if (h.seats_moving) {
        column_title(s, kSideX, kSideW, strf(f.T("Open seats for %d"), next), std::to_string(h.open_seats));
        constexpr float gap = 11, w = (kSideW - 2 * gap) / 3, th = 124;
        for (size_t i = 0; i < h.seats.size(); ++i) {
            const v13::UiOpenSeat &u = h.seats[i];
            const float x = kSideX + static_cast<float>(i % 3) * (w + gap), y = 737 + static_cast<float>(i / 3) * (th + gap);
            const Spot here = spot(f, kSide + static_cast<int>(i), x, y, w, th);
            ov::rect(s.p, x, y, w, th, here.on ? kWhite : kPanel);
            ov::rect(s.p, x, y, w, 8, ui::rgb(u.col));
            put(s, x + 14, y + 38, head(37, here.on ? kBlack : kWhite), u.code, w - 28);
            status_mark(s, x + 25, y + 84, 11, u.status, here.on ? status_on_white(u.status) : status_colour(u.status), here.on ? kWhite : kPanel);
            put(s, x + 45, y + 84, body(24, here.on ? kBlack : kWhite, kLeft, u.you), u.who, w - 53);
            if (here.open)
                open_team(u.team_id);
        }
        return;
    }
    column_title(s, kSideX, kSideW, f.d.real ? strf(f.T("Moves for %d"), next) : strf(f.T("Contracts ending in %d"), f.d.year), {});
    float y = 735;
    for (size_t i = 0; i < h.endings.size(); ++i, y += 67) {
        const v13::UiEnding &e = h.endings[i];
        const Spot here = spot(f, kSide + static_cast<int>(i), kSideX - 24, y, kSideW + 48, 67);
        const float cy = y + 33.5f;
        if (here.on)
            ov::rect(s.p, kSideX - 24, y, kSideW + 48, 67, kWhite);
        else
            rule(s, kSideX, y, kSideW);
        tag(s, kSideX + 4, cy, e.code, e.col);
        const char *said = e.status == Status::unavailable ? f.T("No deal yet") : f.T(status_name(e.status));
        put(s, kSideX + 92, cy, body(26, here.on ? kBlack : kWhite), e.name, kSideW - 92 - 52 - std::min(170.0f, ui::text_w(s.p, body(24, kWhite, kRight, true), said)));
        const uint32_t sc = here.on ? status_on_white(e.status) : status_colour(e.status);
        put(s, kSideX + kSideW - 32, cy, body(24, sc, kRight, true), said, 170);
        if (e.status != Status::unavailable)
            status_mark(s, kSideX + kSideW - 12, cy, 12, e.status, sc, here.on ? kWhite : kBlack);
        if (here.open)
            open_driver(e.driver_id);
    }
    if (h.endings.empty())
        put(s, kSideX, y + 24, body(26, kSoft), f.d.real ? f.T("No move has been told yet.") : f.T("No contract ends this year."), kSideW);
}

void home(const Frame &f)
{
    front(f, f.d.home.front);
    you(f);
    news(f);
    side(f);
}

} // namespace board
