// 1.3.0: the pieces the new panel and overlays are built from. Included after style.inl; canvas pixels, paint thread only.

namespace look {

// ----- shapes -------------------------------------------------------------------------------------

// the closest height that falls between two screen pixels
inline float whole_y(const Stage &s, float y) { return (std::round(y * s.k + s.y0) - s.y0) / s.k; }

// a box that leans, centred where the straight one would be
inline void para(const Stage &s, float x, float y, float w, float h, uint32_t col)
{
    const float o = h * kLean / 2;
    const float pts[8] = {x + o, y, x + w + o, y, x + w - o, y + h, x - o, y + h};
    ov::polygon(s.p, pts, 4, col);
}

inline void para_gradient(const Stage &s, float x, float y, float w, float h, uint32_t from, uint32_t to, bool horizontal = true)
{
    Lean lean(s.p, y + h / 2);
    ov::gradient(s.p, x, y, w, h, from, to, horizontal);
}

// the white line between two sides: x is its middle at the height at
inline void seam(const Stage &s, float x, float at, float y0, float y1, float w = 18, uint32_t col = kWhite)
{
    const float a = lean_x(x, at, y0), b = lean_x(x, at, y1);
    const float pts[8] = {a - w / 2, y0, a + w / 2, y0, b + w / 2, y1, b - w / 2, y1};
    ov::polygon(s.p, pts, 4, col);
}

inline void rule(const Stage &s, float x, float y, float w, uint32_t col = kLine) { ov::rect(s.p, x, y, w, 2, col); }

// the faint stripes over a colour
inline void stripes(const Stage &s, float x, float y, float h, int n, float step, float w, float strength = 0.05f)
{
    for (int i = 0; i < n; ++i)
        para(s, x + step * static_cast<float>(i), y, w, h, ui::alpha(kWhite, strength));
}

// ----- the big letters: solid for what is certain, in outline for what isn't ----------------------

// ground: the colour behind them, which fills the letters in outline
inline void letters(const Stage &s, float x, float y, float size, std::string_view text, uint32_t col, bool solid, uint32_t ground = kBlack,
                    uint32_t side = kCenter, float line = 7)
{
    ov::TextStyle st = giant(size, solid ? col : ground, side);
    if (!solid) {
        st.outline = col;
        st.outline_px = line * s.k; // the core takes it in screen pixels
    }
    ov::text(s.p, x, y + kBigDrop * size, st, text);
}

// letters cut by the seam, each side in its colour. The core only clips to upright boxes: the cut goes down in steps of
// kStep, whose corners (kStep * kLean / 2 = 6 px) stay under the seam. The steps start on whole screen pixels: between
// two that don't, the letters show a hairline. And each stops a hair short of the next: the core rounds a clip outwards,
// and one more row of a see-through letter would be drawn twice
inline void split_letters(const Stage &s, float x, float y, float size, std::string_view text, uint32_t left, uint32_t right, float seam_x, float at)
{
    constexpr float kStep = 48;
    ov::TextStyle a = giant(size, left), b = giant(size, right);
    auto whole_x = [&](float v) { return (std::round(v * s.k + s.x0) - s.x0) / s.k; };
    const float w = ui::text_w(s.p, a, text) / 2 + 8, y0 = y - size * 0.6f, y1 = y + size * 0.55f /* with accents and tails */, ty = y + kBigDrop * size, e = 0.02f / s.k;
    for (float from = y0; from < y1; from += kStep) {
        const float yy = whole_y(s, from), hh = whole_y(s, std::min(from + kStep, y1)) - yy;
        const float cut = std::clamp(whole_x(lean_x(seam_x, at, yy + hh / 2)), x - w, x + w);
        if (cut > x - w) {
            ov::ClipScope clip(s.p, x - w, yy + e, cut - (x - w) - e, hh - 2 * e);
            ov::text(s.p, x, ty, a, text);
        }
        if (cut < x + w) {
            ov::ClipScope clip(s.p, cut + e, yy + e, x + w - cut - e, hh - 2 * e);
            ov::text(s.p, x, ty, b, text);
        }
    }
}

// ----- a team's side ------------------------------------------------------------------------------

// from the seam to the right edge of the screen, in the team's colour (0xRRGGBB), with its letters behind. The seam is
// at x on the foot y1. What is left of it is painted black: draw the slab first, then the page
inline void slab(const Stage &s, float x, float y0, float y1, uint32_t team, std::string_view word)
{
    const uint32_t c = ui::rgb(under_white(team, 0.30f)), dark = ui::shade(c, 0.34f);
    const float r = s.right(), h = y1 - y0, top = lean_x(x, y1, y0);
    ov::gradient(s.p, x, y0, r - x, h, c, dark, false);
    stripes(s, x + (r - x) * 0.45f, y0, h, 3, 130, 60);
    if (!word.empty()) { // behind the texts; a wide one gets smaller
        const float full = ui::text_w(s.p, giant(390), word), room = kW - 40 - top - 40, size = full > room ? 390 * room / full : 390;
        letters(s, kW - 40, y0 + 200, size, word, 0xFFFFFF29, true, kBlack, kRight);
    }
    // they meet on a whole screen pixel: between two, both cover it in part and a lighter line shows
    const float meet = whole_y(s, y0 + h * 0.7f);
    ov::gradient(s.p, x, y0 + h * 0.15f, r - x, meet - y0 - h * 0.15f, 0x00000000, 0x000000B8, false);
    ov::rect(s.p, x, meet, r - x, y1 - meet, 0x000000B8);
    const float pts[6] = {x, y0, top, y0, x, y1};
    ov::polygon(s.p, pts, 3, kBlack);
    seam(s, x + 8, y1, y0, y1, 16);
}

// a team's three letters on its colour. x is its left; returns its width
constexpr float kTagW = 70, kTagH = 34;
inline float tag(const Stage &s, float x, float cy, std::string_view code, uint32_t team, float w = kTagW)
{
    para(s, x, cy - kTagH / 2, w, kTagH, ui::rgb(team));
    put(s, x + w / 2, cy, head(26, ink_on(team), kCenter), code, w - 8);
    return w;
}
// a driver without a team
inline float tag_none(const Stage &s, float x, float cy, std::string_view text, float w = kTagW)
{
    para(s, x, cy - kTagH / 2, w, kTagH, 0x26272AFF);
    put(s, x + w / 2, cy, head(26, kSoft, kCenter), text, w - 8);
    return w;
}

// ----- the nine states ----------------------------------------------------------------------------

// each state has its own shape: it reads without its colour. ground: the colour behind it
inline void status_mark(const Stage &s, float cx, float cy, float r, Status st, uint32_t col, uint32_t ground = kBlack)
{
    ov::Paint *p = s.p;
    const float t = r * 0.25f;
    auto tick = [&] {
        const float pts[6] = {cx - r * 0.45f, cy + r * 0.02f, cx - r * 0.12f, cy + r * 0.35f, cx + r * 0.45f, cy - r * 0.32f};
        ov::polyline(p, pts, 3, r * 0.26f, ground);
    };
    switch (st) {
    case Status::confirmed:
        ov::circle(p, cx, cy, r, col);
        tick();
        break;
    case Status::completed:
        ov::rect(p, cx - r * 0.92f, cy - r * 0.92f, r * 1.84f, r * 1.84f, col);
        tick();
        break;
    case Status::pending: {
        ov::circle_outline(p, cx, cy, r, t, col);
        const float pts[6] = {cx, cy - r * 0.5f, cx, cy + r * 0.05f, cx + r * 0.35f, cy + r * 0.25f};
        ov::polyline(p, pts, 3, r * 0.22f, col);
        break;
    }
    case Status::negotiating: {
        ov::circle_outline(p, cx, cy, r, t, col);
        float pts[2 * 14];
        for (int i = 0; i < 14; ++i) {
            const float a = -1.5708f + 3.14159f * static_cast<float>(i) / 13;
            pts[2 * i] = cx + std::cos(a) * r * 0.9f;
            pts[2 * i + 1] = cy + std::sin(a) * r * 0.9f;
        }
        ov::polygon(p, pts, 14, col);
        break;
    }
    case Status::projected: {
        const float d = r * 0.92f, pts[8] = {cx, cy - d, cx + d, cy, cx, cy + d, cx - d, cy};
        ov::polyline(p, pts, 4, t, col, true);
        break;
    }
    case Status::rumour:
        for (int i = 0; i < 8; ++i) {
            const float a = 0.7854f * static_cast<float>(i);
            ov::arc(p, cx, cy, r - t / 2, a, a + 0.48f, t, col);
        }
        break;
    case Status::rejected: {
        ov::circle(p, cx, cy, r, col);
        const float d = r * 0.36f;
        ov::line(p, cx - d, cy - d, cx + d, cy + d, r * 0.26f, ground);
        ov::line(p, cx - d, cy + d, cx + d, cy - d, r * 0.26f, ground);
        break;
    }
    case Status::cancelled: {
        ov::circle_outline(p, cx, cy, r, t, col);
        const float d = r * 0.62f;
        ov::line(p, cx - d, cy - d, cx + d, cy + d, t, col);
        break;
    }
    case Status::unavailable: ov::rect(p, cx - r * 0.75f, cy - t * 0.7f, r * 1.5f, t * 1.4f, col); break;
    }
}

// the colour a state takes on white, where the bright ones don't read
constexpr uint32_t status_on_white(Status st)
{
    switch (st) {
    case Status::confirmed:
    case Status::completed: return kUpOnWhite;
    case Status::negotiating: return kAmberOnWhite;
    case Status::rejected: return kDownOnWhite;
    case Status::rumour: return 0x7A3FC4FF;
    case Status::projected: return 0x0B74A3FF;
    case Status::pending: return kBlack;
    default: return kSoftOnWhite;
    }
}

// the mark and what it says (its name when text is empty); returns the width
inline float status_label(const Stage &s, float x, float cy, Status st, std::string_view text, float size = 24, float max_w = 0, bool on_white = false)
{
    const uint32_t col = on_white ? status_on_white(st) : status_colour(st);
    status_mark(s, x + size / 2, cy, size / 2, st, col, on_white ? kWhite : kBlack);
    const float gap = size * 0.42f;
    return size + gap + put(s, x + size + gap, cy, body(size, on_white ? kBlack : col, kLeft, true), text, max_w > 0 ? max_w - size - gap : 0);
}

// ----- controls -----------------------------------------------------------------------------------

enum class Button { main, white, quiet };
constexpr float kButtonH = 64;
inline float button_w(const Stage &s, std::string_view label) { return ui::text_w(s.p, head(35, kWhite, kCenter), label) + 60; }
// returns its width
inline float button(const Stage &s, float x, float y, std::string_view label, Button kind = Button::main, bool on_white = false, bool hover = false)
{
    const float w = button_w(s, label);
    uint32_t ground = kind == Button::main ? kRed : kind == Button::white ? kWhite : on_white ? 0xE4E5E7FF : 0x2A2B2EFF;
    if (hover)
        ground = ui::shade(ground, kind == Button::white || (on_white && kind == Button::quiet) ? 0.9f : 1.2f);
    para(s, x, y, w, kButtonH, ground);
    put(s, x + w / 2, y + kButtonH / 2, head(35, kind == Button::white || (on_white && kind == Button::quiet) ? kBlack : kWhite, kCenter), label);
    return w;
}

// a key and what it does; returns the width
inline float key(const Stage &s, float x, float cy, std::string_view name, std::string_view what = {}, uint32_t col = kSoft)
{
    const ov::TextStyle ks = body(21, kBlack, kCenter, true), ws = body(21, col);
    const float kw = std::max(29.0f, ui::text_w(s.p, ks, name) + 18);
    ov::rect(s.p, x, cy - 14, kw, 28, kWhite);
    put(s, x + kw / 2, cy, ks, name);
    return what.empty() ? kw : kw + 9 + put(s, x + kw + 9, cy, ws, what);
}

// how many are unread; returns the width
inline float badge_w(const Stage &s, int n) { return std::max(30.0f, ui::text_w(s.p, body(23, kWhite, kCenter, true), n > 99 ? "99+" : std::to_string(n)) + 16); }
inline float badge(const Stage &s, float x, float cy, int n)
{
    const std::string t = n > 99 ? "99+" : std::to_string(n);
    const ov::TextStyle st = body(23, kWhite, kCenter, true);
    const float w = badge_w(s, n);
    ov::rect(s.p, x, cy - 15, w, 30, kRed);
    put(s, x + w / 2, cy, st, t);
    return w;
}

// a tab and its underline when it is the one open; returns the width
inline float tab(const Stage &s, float x, float cy, std::string_view label, bool on)
{
    const float w = put(s, x, cy, body(26, on ? kWhite : kSoft, kLeft, on), label);
    if (on)
        ov::rect(s.p, x, cy + 20, w, 6, kRed);
    return w;
}

// ----- figures ------------------------------------------------------------------------------------

inline void bar(const Stage &s, float x, float y, float w, float h, float frac, uint32_t col, uint32_t ground = 0x26272AFF)
{
    para(s, x, y, w, h, ground);
    frac = std::clamp(frac, 0.0f, 1.0f);
    if (frac > 0)
        para(s, x, y, w * frac, h, col);
}

// a change, with its sign: green up, red down
inline float change(const Stage &s, float x, float cy, float v, float size, uint32_t side = kRight, bool on_white = false, bool whole = false)
{
    char t[24];
    const bool zero = std::fabs(v) < 0.05f;
    std::snprintf(t, sizeof t, "%s%.*f", zero ? "" : v > 0 ? "+" : "\xE2\x88\x92", whole ? 0 : 1, zero ? 0.0f : std::fabs(v));
    const uint32_t col = zero ? (on_white ? kSoftOnWhite : kSoft) : v > 0 ? (on_white ? kUpOnWhite : kUp) : on_white ? kDownOnWhite : kDown;
    return put(s, x, cy, head(size, col, side), t);
}

// a line over the races; needs two points
// before: last season's, in grey on the same scale
inline void spark(const Stage &s, float x, float y, float w, float h, const std::vector<float> &v, uint32_t col = kWhite, float t = 5, const std::vector<float> *before = nullptr)
{
    if (v.size() < 2)
        return;
    // 0 stands for a race he wasn't on the grid for
    float lo = 1e9f, hi = -1e9f;
    auto range = [&](const std::vector<float> &a) {
        for (float q : a)
            if (q > 1)
                lo = std::min(lo, q), hi = std::max(hi, q);
    };
    range(v);
    const bool two = before && before->size() >= 2;
    if (two)
        range(*before);
    const float room = std::max(0.5f, hi - lo);
    static std::vector<float> pts; // paint thread: kept to spare an allocation a frame
    auto line = [&](const std::vector<float> &a, uint32_t c, float thick) {
        pts.clear();
        for (size_t i = 0; i < a.size(); ++i)
            if (a[i] > 1) {
                pts.push_back(x + w * static_cast<float>(i) / static_cast<float>(a.size() - 1));
                pts.push_back(y + h - (a[i] - lo) / room * h);
            }
        if (pts.size() >= 4)
            ov::polyline(s.p, pts.data(), static_cast<uint32_t>(pts.size() / 2), thick, c);
    };
    if (two)
        line(*before, 0x6B6E73FF, t * 0.7f);
    line(v, col, t);
    if (pts.size() < 2)
        return;
    ov::circle(s.p, pts[pts.size() - 2], pts.back(), t * 1.8f, col);
}

// what a page says instead of a table: loading, nothing yet, an error, waiting for the game, no market
inline float notice(const Stage &s, float x, float y, float w, Status st, std::string_view title, std::string_view text)
{
    const uint32_t col = status_colour(st);
    ov::rect(s.p, x, y, w, 6, col);
    status_mark(s, x + 21, y + 56, 21, st, col);
    put(s, x + 64, y + 56, head(62), title, w - 64, 36);
    return 96 + put_lines(s, x + 64, y + 96, body(26, kSoft), text, std::min(w - 64, 760.0f));
}

} // namespace look
