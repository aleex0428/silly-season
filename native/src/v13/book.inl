// 1.4.2: the yearbook: a season on one page, made to be photographed. The panel opens it from Archive > Season (board::reading)
// and it comes on screen by itself once, after the awards (onscreen::book). Included by board.inl.

namespace board {

// grow: 0 to 1, as it comes in
void book_page(const Stage &s, const ss::text::Lang &lang, const v13::UiBook &b, float grow)
{
    auto T = [&](const char *en) { return tr(lang, en); };
    const float y0 = s.top(), y1 = s.bottom(), at = kH / 2, mid = 852;
    const uint32_t team = b.col ? b.col : 0x34363B, c = ui::rgb(under_white(team, 0.30f));
    ov::rect(s.p, s.left(), y0, s.right() - s.left(), y1 - y0, kBlack);
    // the champion's side
    const float a = lean_x(mid, at, y0), z = lean_x(mid, at, y1);
    ov::gradient(s.p, s.left(), y0, a - s.left() + 2, y1 - y0, c, ui::shade(c, 0.36f), false);
    for (int i = 0; i < 3; ++i)
        para(s, 250 + 190 * static_cast<float>(i), y0, 80, y1 - y0, 0xFFFFFF0D);
    if (!b.letters.empty()) {
        const float full = ui::text_w(s.p, giant(480), b.letters), size = full > 650 ? 480 * 650 / full : 480;
        letters(s, 44, 830, size, b.letters, 0x00000026, true, c, kLeft);
    }
    const float pts[8] = {a, y0, a + 4, y0, a + 4, y1, z, y1};
    ov::polygon(s.p, pts, 4, kBlack);
    seam(s, mid, at, y0, y1, 16);
    ui::logo(s.p, 56, 44, 72);
    put(s, 156, 68, body(27, kWhite, kLeft, true), T("Silly Season yearbook"), 560);
    put(s, 156, 100, body(24, 0xFFFFFFE0), b.season, 560);
    {
        ov::OpacityScope fade(s.p, grow);
        const std::string year = std::to_string(b.year);
        const float full = ui::text_w(s.p, giant(280), year), size = full > 660 ? 280 * 660 / full : 280;
        letters(s, 56 - (1 - grow) * 80, 290, size, year, kWhite, true, kBlack, kLeft);
    }
    put(s, 56, 452, body(29), T("World champion"), 640);
    const Block name = fit_block(s, head(116), b.champion, 650, 2, 64);
    put_block(s, 56, 478, name);
    float y = 478 + name.h + 24;
    put(s, 56, y, body(27), b.line, 640);
    y = std::max(y + 46, 752.0f);
    for (size_t i = 0; i < b.rest.size(); ++i, y += 58) {
        const float w = std::min(560.0f, lean_x(mid, at, y + 58) - 56 - 60);
        ov::rect(s.p, 56, y, w, 2, 0xFFFFFF40);
        put(s, 56, y + 29, head(38), std::to_string(i + 2), 40);
        const float pw = put(s, 56 + w, y + 29, head(38, kWhite, kRight), b.rest[i].second);
        put(s, 106, y + 29, body(26, kWhite, kLeft, true), b.rest[i].first, w - 70 - pw);
    }
    // his year, the market, and what people will remember. The left side follows the line
    constexpr float r = 1864;
    auto left = [&](float yy) { return lean_x(mid, at, yy) + 46; };
    y = 92;
    if (!b.mine.empty()) {
        const float x = left(58);
        put(s, x, y, head(56), T("Your year"), r - x, 34);
        const float w = (r - x) / static_cast<float>(std::max<size_t>(4, b.mine.size()));
        for (size_t i = 0; i < b.mine.size(); ++i) {
            const float fx = x + w * static_cast<float>(i);
            put(s, fx, y + 100, head(112), b.mine[i].first, w - 24, 54);
            put_block(s, fx, y + 162, fit_block(s, body(24, 0xFFFFFFE0), b.mine[i].second, w - 20, 2));
        }
        y += 280;
    }
    if (!b.market.empty()) {
        const float x = left(y - 28);
        put(s, x, y, head(50), T("The market"), r - x, 32);
        y += 36;
        for (const v13::UiBook::Row &q : b.market) {
            rule(s, x, y, r - x);
            if (!q.code.empty())
                tag(s, r - kTagW - 6, y + 33, q.code, q.col);
            put(s, x, y + 33, body(24, kSoft), q.label, 236);
            put(s, x + 252, y + 33, head(40), q.text, r - x - 252 - 100, 25);
            y += 66;
        }
        y += 52;
    }
    if (!b.moments.empty()) {
        const float x = left(y - 28);
        put(s, x, y, head(50), T("What will be remembered"), r - x, 32);
        y += 36;
        for (const auto &[when, what] : b.moments) {
            rule(s, x, y, r - x);
            put(s, x, y + 31, body(24, kSoft), when, 136);
            put(s, x + 150, y + 31, body(28, kWhite, kLeft, true), what, r - x - 150);
            y += 62;
        }
    }
}

const v13::UiBook *book_of(int year)
{
    for (const v13::UiBook &b : g_ov.books)
        if (b.year == year)
            return &b;
    return nullptr;
}

void read_book(const Frame &f)
{
    const int n = static_cast<int>(f.d.books.size());
    if (!n) {
        reading = {};
        return;
    }
    if (f.live) {
        const int step = f.in.key_typed(VK_RIGHT) || f.in.pad_hit(ov::pad::right) ? -1 : f.in.key_typed(VK_LEFT) || f.in.pad_hit(ov::pad::left) ? 1 : 0;
        const int to = std::clamp(reading.at + step, 0, n - 1);
        if (to != reading.at)
            reading.at = to, reading.since = 0;
        if (f.in.key_pressed('H') || f.in.pad_hit(ov::pad::x))
            reading.clean = !reading.clean;
    }
    reading.at = std::clamp(reading.at, 0, n - 1);
    reading.since += f.dt;
    book_page(f.s, f.d.lang, f.d.books[static_cast<size_t>(reading.at)], ui::g_lite ? 1.0f : ui::ease_out(reading.since / 0.5f));
    const bool click = f.live && f.in.clicked();
    if (reading.clean) {
        reading.clean = !click; // the mouse brings the keys back
        return;
    }
    const bool pad = ui4::pad_mode;
    float x = 1864;
    // each can be clicked: nothing else on this page can
    auto hint = [&](const char *k, const char *what) {
        const float w = std::max(29.0f, ui::text_w(f.s.p, body(21, kBlack, kCenter, true), k) + 18) + 9 + ui::text_w(f.s.p, body(21, kSoft), what), cy = f.s.bottom() - 31;
        x -= w;
        key(f.s, x, cy, k, what);
        const bool hit = click && f.over(x - 8, cy - 23, w + 16, 46);
        x -= 30;
        return hit;
    };
    const bool back = hint(pad ? "B" : "Esc", f.T("Back")), hide = hint(pad ? "X" : "H", f.T("Hide the keys"));
    if (n > 1) {
        if (hint(">", "") && reading.at > 0)
            --reading.at, reading.since = 0;
        if (hint("<", f.T("Season")) && reading.at < n - 1)
            ++reading.at, reading.since = 0;
    }
    if (hide)
        reading.clean = true;
    if (back) {
        reading = {};
        jumped = true;
    }
}

} // namespace board
