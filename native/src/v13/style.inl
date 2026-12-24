// 1.3.0: the look of the new panel and overlays ("Front Page"): colours, letters, sizes and the canvas. Every page and
// overlay takes them from here; none has its own. Included by kit.inl, after the shared parts (paint thread only).
//
// Everything is drawn on a canvas of 1920 x 1080: Stage scales it to the screen and centres it, so nothing below knows
// the resolution. The core scales text from its distance field, so it stays sharp, and keeps its layouts between sizes.

namespace look {

// the nine states (status.hpp), by name: the SDK has a Status of its own
using v13::kStatusCount;
using v13::Status;
using v13::status_colour;
using v13::status_name;
using v13::status_of;
using v13::status_solid;

// ----- colours (RGBA) -----------------------------------------------------------------------------
constexpr uint32_t kBlack = 0x000000FF, kWhite = 0xFFFFFFFF;
constexpr uint32_t kRed = 0xF0140AFF;                                  // the brand, what is unread and the main action; nothing else
constexpr uint32_t kBar = 0x111214FF, kPanel = 0x17181AFF, kLine = 0x2C2D30FF; // the top bar, a raised box, a hairline
constexpr uint32_t kSoft = 0xB4B6BAFF, kSoftOnWhite = 0x55585DFF;      // secondary text
constexpr uint32_t kUp = status_colour(Status::confirmed), kDown = status_colour(Status::rejected);
constexpr uint32_t kUpOnWhite = 0x0B8F49FF, kAmberOnWhite = 0xB36B00FF, kDownOnWhite = 0xC22417FF;

// ----- measures -----------------------------------------------------------------------------------
constexpr float kW = 1920, kH = 1080;
constexpr float kLean = 0.2493f;   // the logo's slant (14 degrees): how far right a line goes for each pixel up
constexpr float kMargin = 48;
constexpr float kMinText = 21;     // the smallest letter, at 1080p

// ----- the canvas ---------------------------------------------------------------------------------
struct Stage {
    ov::Paint *p;
    float W = 0, H = 0;   // the screen, in its own pixels
    float k = 1;          // screen pixels per canvas pixel
    float x0 = 0, y0 = 0; // where the canvas starts
    explicit Stage(ov::Paint *paint)
        : p(paint)
    {
        ov::size(p, &W, &H);
        k = std::max(0.01f, std::min(W / kW, H / kH));
        x0 = (W - kW * k) / 2;
        y0 = (H - kH * k) / 2;
        const float m[6] = {k, 0, 0, k, x0, y0};
        ov::push_transform(p, m);
    }
    ~Stage() { ov::pop_transform(p); }
    Stage(const Stage &) = delete;
    Stage &operator=(const Stage &) = delete;
    // the screen's edges on the canvas: grounds and colours run to them on a screen that isn't 16:9
    float left() const { return -x0 / k; }
    float right() const { return kW + x0 / k; }
    float top() const { return -y0 / k; }
    float bottom() const { return kH + y0 / k; }
    // the mouse, from the screen to the canvas
    float mouse_x(const ov::Input &in) const { return (in.x - x0) / k; }
    float mouse_y(const ov::Input &in) const { return (in.y - y0) / k; }
};

// draws leaning as the logo does, around the height y: what is drawn at y stays, what is above goes right
struct Lean {
    ov::Paint *p;
    Lean(ov::Paint *paint, float y)
        : p(paint)
    {
        const float m[6] = {1, 0, -kLean, 1, kLean * y, 0};
        ov::push_transform(p, m);
    }
    ~Lean() { ov::pop_transform(p); }
    Lean(const Lean &) = delete;
    Lean &operator=(const Lean &) = delete;
};

// where a line that leans is at a height, from where it is at another
constexpr float lean_x(float x, float y, float at) { return x + (y - at) * kLean; }

// ----- letters ------------------------------------------------------------------------------------
constexpr const char *kHeadFont = "ss_head", *kBodyFont = "ss_body", *kBoldFont = "ss_bold", *kBigFont = "ss_big";
struct FontFile {
    const char *id, *file;
};
constexpr FontFile kFonts[] = {{kHeadFont, "data/fonts/SofiaSansExtraCondensed-Black.ttf"},
                               {kBodyFont, "data/fonts/SofiaSansSemiCondensed-Medium.ttf"},
                               {kBoldFont, "data/fonts/SofiaSansSemiCondensed-Bold.ttf"},
                               {kBigFont, "data/fonts/SofiaSansExtraCondensed-Big.ttf"}};

// at start-up; false when the core can't load one of them: everything is drawn with the launcher's own letters
inline bool load_fonts()
{
    if (!ov::v5()) {
        swofty::log("[silly-season] fonts: this launcher can't load them; the panel uses its own");
        return false;
    }
    for (const FontFile &f : kFonts)
        if (const ov::Result r = ov::load_font(f.id, f.file); r != ov::Result::ok && r != ov::Result::late) {
            swofty::log("[silly-season] font %s: %s", f.file, ov::name(r));
            return false;
        }
    return true;
}

inline const char *font_or_none(const char *id) { return g_fonts_ready.load(std::memory_order_relaxed) ? id : ""; }

constexpr uint32_t kLeft = ov::align::left, kCenter = ov::align::center, kRight = ov::align::right;

// the core centres the capitals and the tails of g, p, y together: the capitals alone look high beside an icon or in a
// row. This brings their own middle to where the text is asked for
constexpr float kDrop = 0.095f;
// the giant letters' font has no g, p or y: the core centres its capitals alone, right where they are asked for
constexpr float kBigDrop = 0;

// black or white, what reads best on a team's colour (0xRRGGBB): by its luminance as the eye sees it
inline uint32_t ink_on(uint32_t c)
{
    auto lin = [&](int shift) {
        const float v = static_cast<float>((c >> shift) & 0xFF) / 255.0f;
        return v <= 0.04045f ? v / 12.92f : std::pow((v + 0.055f) / 1.055f, 2.4f);
    };
    return 0.2126f * lin(16) + 0.7152f * lin(8) + 0.0722f * lin(0) > 0.30f ? kBlack : kWhite;
}

// a team's colour (0xRRGGBB) light enough for letters on black: towards white until it reads (4.5 to 1)
inline uint32_t over_black(uint32_t c)
{
    auto lum = [](uint32_t x) {
        auto lin = [&](int shift) {
            const float v = static_cast<float>((x >> shift) & 0xFF) / 255.0f;
            return v <= 0.04045f ? v / 12.92f : std::pow((v + 0.055f) / 1.055f, 2.4f);
        };
        return 0.2126f * lin(16) + 0.7152f * lin(8) + 0.0722f * lin(0);
    };
    for (int i = 0; i < 12 && lum(c) < 0.19f; ++i) {
        uint32_t up = 0;
        for (int shift : {16, 8, 0}) {
            const uint32_t v = (c >> shift) & 0xFF;
            up |= (v + (255 - v) / 6) << shift;
        }
        c = up;
    }
    return c;
}

// a team's colour (0xRRGGBB) dark enough for white letters: its luminance brought down to `most` (0.30: big letters, 0.17:
// a line of text)
inline uint32_t under_white(uint32_t c, float most)
{
    auto lin = [&](int shift) {
        const float v = static_cast<float>((c >> shift) & 0xFF) / 255.0f;
        return v <= 0.04045f ? v / 12.92f : std::pow((v + 0.055f) / 1.055f, 2.4f);
    };
    const float lum = 0.2126f * lin(16) + 0.7152f * lin(8) + 0.0722f * lin(0);
    if (lum <= most)
        return c;
    const float k = most / lum;
    auto back = [&](int shift) {
        const float v = lin(shift) * k, x = v <= 0.0031308f ? v * 12.92f : 1.055f * std::pow(v, 1 / 2.4f) - 0.055f;
        return static_cast<uint32_t>(std::lround(std::clamp(x, 0.0f, 1.0f) * 255)) << shift;
    };
    return back(16) | back(8) | back(0);
}

// headlines, names and figures
inline ov::TextStyle head(float size, uint32_t col = kWhite, uint32_t side = kLeft)
{
    ov::TextStyle s;
    s.font = font_or_none(kHeadFont);
    s.size = std::max(size, kMinText);
    s.rgba = col;
    s.align = side | ov::align::middle;
    s.tracking = -0.01f * s.size;
    s.line_height = 0.88f;
    return s;
}

// the giant letters: capitals and figures only, kept with four times the detail (tools/make_look_fonts.py), so this font
// takes a quarter of the size
constexpr float kBigEm = 4;
inline ov::TextStyle giant(float size, uint32_t col = kWhite, uint32_t side = kCenter)
{
    ov::TextStyle s;
    s.font = font_or_none(kBigFont);
    s.size = s.font.empty() ? size : size / kBigEm;
    s.rgba = col;
    s.align = side | ov::align::middle;
    s.tracking = -0.01f * size;
    return s;
}

// everything else
inline ov::TextStyle body(float size, uint32_t col = kWhite, uint32_t side = kLeft, bool bold = false)
{
    ov::TextStyle s;
    s.font = font_or_none(bold ? kBoldFont : kBodyFont);
    s.size = std::max(size, kMinText);
    s.rgba = col;
    s.align = side | ov::align::middle;
    s.line_height = 1.3f;
    return s;
}

// one line that has to fit in max_w: it shrinks down to min_size, and only then it is cut with "..."
struct Fitted {
    ov::TextStyle style;
    std::string text;
    float w = 0;
};
inline Fitted fit_text(const Stage &s, ov::TextStyle style, std::string_view text, float max_w, float min_size = kMinText)
{
    Fitted f{style, std::string(text), ui::text_w(s.p, style, text)};
    if (f.w <= max_w || max_w <= 0)
        return f;
    const float full = style.size, smaller = std::max(std::max(min_size, kMinText), std::floor(full * max_w / f.w));
    if (smaller < full) {
        f.style.size = smaller;
        f.style.tracking = style.tracking * smaller / full;
        f.w = ui::text_w(s.p, f.style, text);
    }
    if (f.w > max_w) {
        f.text = ui::fit(s.p, f.style, f.text, max_w);
        f.w = ui::text_w(s.p, f.style, f.text);
    }
    return f;
}

// a line of text at (x, y): y is the middle of its capitals, x its left, middle or right as the style says. Returns its width
inline float put(const Stage &s, float x, float y, const ov::TextStyle &style, std::string_view text, float max_w = 0, float min_size = kMinText)
{
    if (text.empty())
        return 0;
    Fitted f = fit_text(s, style, text, max_w, min_size);
    ov::text(s.p, x, y + kDrop * f.style.size, f.style, f.text);
    return f.w;
}

// a text that has to fit in some lines of max_w: it shrinks down to min_size, and only then it loses its last words
struct Block {
    ov::TextStyle style;
    std::string text;
    float h = 0;
    bool cut = false;
};
inline Block fit_block(const Stage &s, ov::TextStyle style, std::string_view text, float max_w, int lines, float min_size = kMinText)
{
    Block b{style, std::string(text), 0, false};
    if (text.empty())
        return b;
    const float full = style.size;
    b.style.align = (style.align & 0x0F) | ov::align::top;
    b.style.max_width = max_w;
    auto fits = [&] {
        float w = 0, h = 0;
        ui::measured(s.p, b.style, b.text, &w, &h);
        b.h = h;
        return w <= max_w + 0.5f && h <= b.style.size * (1 + static_cast<float>(lines - 1) * b.style.line_height) + 0.5f;
    };
    for (;;) {
        if (fits())
            return b;
        if (b.style.size <= std::max(min_size, kMinText))
            break;
        b.style.size = std::max(std::max(min_size, kMinText), b.style.size - std::max(1.0f, std::round(full * 0.05f)));
        b.style.tracking = style.tracking * b.style.size / full;
    }
    b.cut = true;
    std::string whole = b.text;
    while (true) {
        const size_t space = whole.rfind(' ');
        if (space == std::string::npos) { // one word on its own that doesn't fit
            b.text = ui::fit(s.p, b.style, whole, max_w);
            fits();
            return b;
        }
        whole.resize(space);
        b.text = whole + "...";
        if (fits())
            return b;
    }
}
// y is the top of its first line
inline void put_block(const Stage &s, float x, float y, const Block &b)
{
    if (!b.text.empty())
        ov::text(s.p, x, y + kDrop * b.style.size, b.style, b.text);
}

// several lines from the top y, wrapped at max_w. Returns their height
inline float put_lines(const Stage &s, float x, float y, ov::TextStyle style, std::string_view text, float max_w)
{
    style.align = (style.align & 0x0F) | ov::align::top;
    style.max_width = max_w;
    ov::text(s.p, x, y, style, text);
    return ui::text_h(s.p, style, text);
}

} // namespace look
