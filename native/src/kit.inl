// What the panel and the overlays share: textures, colours, measured texts, and the state of the render thread that more than
// one of them uses. Included by plugin.cpp inside its anonymous namespace, after OverlayData and g_ov; then the look
// (v13/style.inl, pieces.inl), the F7 panel (v13/board.inl and its pages) and the overlays (overlays.inl).

namespace ov = swofty::overlay;

namespace ui {

bool g_tex_shadow = false, g_tex_glow = false, g_tex_mark = false;
// the "Panel effects" option off: no shadows, lights or entrance animations (paint thread only)
bool g_lite = false;

inline void load_textures()
{
    ov::Result a = ov::load_image("ss_shadow", "data/ui/shadow.png");
    ov::Result b = ov::load_image("ss_glow", "data/ui/glow.png");
    g_tex_shadow = a == ov::Result::ok || a == ov::Result::late;
    g_tex_glow = b == ov::Result::ok || b == ov::Result::late;
    ov::Result m = ov::load_image("ss_mark", "data/ui/mark.png"); // 1.2.3: the SS monogram
    g_tex_mark = m == ov::Result::ok || m == ov::Result::late;
    swofty::log("[silly-season] overlay textures: shadow %s, glow %s, mark %s", ov::name(a), ov::name(b), ov::name(m));
}

// seconds since the overlay first drew
inline float clock_s()
{
    static const auto start = std::chrono::steady_clock::now();
    return std::chrono::duration<float>(std::chrono::steady_clock::now() - start).count();
}

inline uint32_t rgb(uint32_t c, uint32_t a = 0xFF) { return (c << 8) | a; }
inline uint32_t alpha(uint32_t rgba, float a)
{
    uint32_t al = static_cast<uint32_t>(std::clamp(a * static_cast<float>(rgba & 0xFF), 0.0f, 255.0f));
    return (rgba & 0xFFFFFF00u) | al;
}
inline uint32_t shade(uint32_t rgba, float f) // darker (f < 1) or lighter (f > 1), alpha kept
{
    auto ch = [&](int s) {
        float v = static_cast<float>((rgba >> s) & 0xFF);
        v = f <= 1 ? v * f : v + (255 - v) * (f - 1);
        return static_cast<uint32_t>(std::clamp(v, 0.0f, 255.0f)) << s;
    };
    return ch(24) | ch(16) | ch(8) | (rgba & 0xFF);
}
inline float ease_out(float t)
{
    t = std::clamp(t, 0.0f, 1.0f);
    return 1 - (1 - t) * (1 - t) * (1 - t);
}

// text bounds, remembered: the same strings are measured every frame (the ticker, cut names, wrapped
// cards), and a measure only depends on the style and the text. Paint thread only.
// 1.1.4: keyed by a 64-bit hash of the style and the text (no string built per call), and kept in two generations:
// when the new one fills up the old one goes, so a full cache never forgets everything in one frame (the News page
// had a 16 ms frame when 6000 entries were cleared at once and every text was measured again)
namespace measure_cache {
struct Entry {
    float w, h;
};
inline std::unordered_map<uint64_t, Entry> now, old;
constexpr size_t kGeneration = 3000;

inline uint64_t key(const ov::TextStyle &s, std::string_view t, float extra = 0)
{
    uint64_t h = std::hash<std::string_view>{}(t);
    auto mix = [&](float f) {
        uint32_t bits;
        std::memcpy(&bits, &f, sizeof bits);
        h ^= bits + 0x9E3779B97F4A7C15ull + (h << 6) + (h >> 2);
    };
    mix(s.size);
    mix(s.tracking);
    mix(s.max_width);
    mix(s.line_height);
    mix(extra);
    if (!s.font.empty())
        h ^= std::hash<std::string_view>{}(s.font) + 0x9E3779B97F4A7C15ull + (h << 6) + (h >> 2); // 1.2.6: another font, another width
    return h;
}

inline bool find(uint64_t k, Entry &e)
{
    if (auto it = now.find(k); it != now.end()) {
        e = it->second;
        return true;
    }
    if (auto it = old.find(k); it != old.end()) {
        e = it->second;
        now.emplace(k, e); // still in use: it moves to the new generation
        return true;
    }
    return false;
}

inline void put(uint64_t k, Entry e)
{
    if (now.size() >= kGeneration) {
        old = std::move(now);
        now.clear();
    }
    now.emplace(k, e);
}
} // namespace measure_cache

inline void measured(ov::Paint *p, const ov::TextStyle &s, std::string_view t, float *w, float *h)
{
    uint64_t k = measure_cache::key(s, t);
    measure_cache::Entry e;
    if (measure_cache::find(k, e)) {
        *w = e.w;
        *h = e.h;
        return;
    }
    ov::measure(p, s, t, w, h);
    measure_cache::put(k, {*w, *h});
}

inline float text_w(ov::Paint *p, const ov::TextStyle &s, std::string_view t)
{
    float w = 0, h = 0;
    measured(p, s, t, &w, &h);
    return w;
}
inline float text_h(ov::Paint *p, const ov::TextStyle &s, std::string_view t)
{
    float w = 0, h = 0;
    measured(p, s, t, &w, &h);
    return h;
}

// text cut to a width with "...". 1.1.4: the cut is found by halving (a long story cut to a short card was measured
// once per letter, and every one of those measures went into the cache), and only the cut's length is remembered
inline std::string fit(ov::Paint *p, const ov::TextStyle &s, std::string t, float max_w)
{
    if (text_w(p, s, t) <= max_w)
        return t;
    static std::unordered_map<uint64_t, size_t> cuts; // the text's style, text and width -> how many bytes stay
    uint64_t ck = measure_cache::key(s, t, max_w);
    if (auto it = cuts.find(ck); it != cuts.end())
        return t.substr(0, it->second) + "...";
    // the character boundaries, then the longest start that fits with "..." after it
    std::vector<size_t> ends;
    for (size_t i = 1; i <= t.size(); ++i)
        if (i == t.size() || (static_cast<unsigned char>(t[i]) & 0xC0) != 0x80)
            ends.push_back(i);
    size_t lo = 0, hi = ends.size(); // the answer: ends[lo - 1] bytes (0 when nothing fits)
    while (lo < hi) {
        size_t mid = (lo + hi + 1) / 2;
        float w = 0, h = 0;
        ov::measure(p, s, t.substr(0, ends[mid - 1]) + "...", &w, &h); // not cached: the tries aren't drawn
        if (w <= max_w)
            lo = mid;
        else
            hi = mid - 1;
    }
    size_t keep = lo ? ends[lo - 1] : 0;
    if (cuts.size() >= 4000)
        cuts.clear(); // small entries, rare: a re-cut costs a dozen measures
    cuts.emplace(ck, keep);
    return t.substr(0, keep) + "...";
}

// ----- light and depth ----------------------------------------------------------------------------

// a soft shadow under a rounded box (drawn before the box)
inline void shadow(ov::Paint *p, float x, float y, float w, float h, float k, float strength = 1, uint32_t col = 0x000000FF,
                   float drop = 6)
{
    if (g_lite)
        return;
    if (g_tex_shadow) {
        float s = k, m = 40 * s;
        ov::image_nine(p, "ss_shadow", x - m, y - m + drop * k, w + 2 * m, h + 2 * m, 48, 48, 48, 48, s,
                       alpha(col, 0.55f * strength));
        return;
    }
    for (int i = 4; i >= 1; --i) {
        float g = i * 3.5f * k;
        ov::rect_rounded(p, x - g, y - g + drop * k, w + 2 * g, h + 2 * g, 12 * k + g, alpha(col, 0.07f * strength));
    }
}

// a soft round light of radius r (additive look on the dark panel)
inline void glow(ov::Paint *p, float cx, float cy, float r, uint32_t col)
{
    if (g_lite || r <= 0 || (col & 0xFF) == 0)
        return;
    if (g_tex_glow) {
        ov::image(p, "ss_glow", cx - r, cy - r, 2 * r, 2 * r, col);
        return;
    }
    for (int i = 1; i <= 5; ++i)
        ov::circle(p, cx, cy, r * (1.0f - (i - 1) * 0.19f), alpha(col, 0.16f));
}

// the SS monogram, h tall
inline void logo(ov::Paint *p, float x, float y, float h)
{
    const float tx = x + 0.225f * h;
    glow(p, tx + h / 2, y + h / 2, h * 1.4f, 0xE1060040);
    if (g_tex_mark && ov::image(p, "ss_mark", tx, y, h, h) == ov::Result::ok)
        return;
    ov::rect_rounded(p, tx, y, h, h, h * 0.22f, 0xE10600FF);
    ov::TextStyle s;
    s.size = h * 0.56f;
    s.rgba = 0xF5F5F7FF;
    s.align = ov::align::center | ov::align::middle;
    s.tracking = -0.02f * h;
    ov::text(p, tx + h / 2, y + h / 2, s, "SS");
}

} // namespace ui

// ----- the open card, the search, the grid reveal and the Team HQ card --------------------------------
namespace ui4 {
using Clock = std::chrono::steady_clock;
enum Kind { K_DRIVER = 1, K_TEAM = 2, K_SEARCH = 3, K_STORY = 6 }; // 4 and 5: the comparisons (pages.inl); 6: a driver's Story, the
                                                                  // second page of his card (1.4.0)
// the list a card was opened from: Left/Right step through it
std::vector<std::string> browse;
int browse_kind = 0;
std::string gquery;     // what is typed in the search
int modal = 0;          // the open card: K_DRIVER, K_TEAM, the search or a comparison (board.inl); 0 none
std::string modal_id;
Clock::time_point modal_at;
std::vector<std::pair<int, std::string>> modal_back; // the cards it was opened from
bool reveal_on = false, reveal_manual = false;
Clock::time_point reveal_at;
Clock::time_point widget_at;
bool widget_hq = false;
int widget_unread = -1;
bool pad_mode = false; // 1.1.3: the last input came from a pad (the controls shown are its buttons)

void open_card(int kind, const std::string &id)
{
    if (modal) {
        modal_back.push_back({modal, modal_id});
        browse.clear(); // a card opened from another card: nothing to step through
    }
    modal = kind;
    modal_id = id;
    modal_at = Clock::now();
}

// the card's place in its list (-1: not opened from one)
int browse_index()
{
    if (browse.size() < 2 || (modal == K_STORY ? static_cast<int>(K_DRIVER) : modal) != browse_kind || !modal_back.empty())
        return -1;
    auto it = std::find(browse.begin(), browse.end(), modal_id);
    return it == browse.end() ? -1 : static_cast<int>(it - browse.begin());
}

void browse_step(int step)
{
    int i = browse_index();
    if (i < 0)
        return;
    int n = static_cast<int>(browse.size());
    modal_id = browse[static_cast<size_t>((i + step + n) % n)];
    modal_at = Clock::now() - std::chrono::milliseconds(120); // a quicker entrance than a fresh card
}

void open_search()
{
    gquery.clear();
    browse.clear();
    modal_back.clear();
    modal = K_SEARCH;
    modal_id.clear();
    modal_at = Clock::now();
}

void close_card()
{
    if (!modal_back.empty()) {
        modal = modal_back.back().first;
        modal_id = modal_back.back().second;
        modal_back.pop_back();
    } else {
        modal = 0;
        modal_id.clear();
    }
    modal_at = Clock::now() - std::chrono::seconds(1);
}

std::string lower(std::string s)
{
    for (char &c : s)
        if (c >= 'A' && c <= 'Z')
            c = static_cast<char>(c + 32);
    return s;
}

// typed text into a search box (UTF-32 to UTF-8)
void type_into(const ov::Input &in, std::string &query)
{
    for (uint32_t i = 0; i < in.char_count && i < 16; ++i) {
        uint32_t ch = in.chars[i];
        if (ch < 32 || ch == 127 || query.size() > 24)
            continue;
        if (ch < 0x80) {
            query += static_cast<char>(ch);
        } else if (ch < 0x800) {
            query += static_cast<char>(0xC0 | (ch >> 6));
            query += static_cast<char>(0x80 | (ch & 0x3F));
        }
    }
    if (in.key_typed(VK_BACK) && !query.empty()) {
        query.pop_back();
        while (!query.empty() && (static_cast<unsigned char>(query.back()) & 0xC0) == 0x80)
            query.pop_back();
        if (!query.empty() && (static_cast<unsigned char>(query.back()) & 0xC0) == 0xC0)
            query.pop_back();
    }
}
} // namespace ui4

// the controls shown are those of what was used last
void device_input(const ov::Input &in)
{
    if (in.pad_pressed) {
        ui4::pad_mode = true;
    } else if (in.pressed) {
        ui4::pad_mode = false;
    } else {
        for (uint8_t b : in.keys_pressed)
            if (b) {
                ui4::pad_mode = false;
                break;
            }
    }
}

bool card_input(const ov::Input &in)
{
    bool card_open = ui4::modal != 0;
    if (card_open && (in.key_pressed(VK_ESCAPE) || in.pad_hit(ov::pad::b))) {
        ui4::close_card();
        card_open = ui4::modal != 0;
    }
    // a card opened from a list: Left/Right (LB/RB) step to the list's previous or next one
    if (card_open && (ui4::modal == ui4::K_DRIVER || ui4::modal == ui4::K_TEAM || ui4::modal == ui4::K_STORY)) {
        int step = (in.key_typed(VK_RIGHT) || in.pad_hit(ov::pad::rb) || in.pad_hit(ov::pad::right)) ? 1
                   : (in.key_typed(VK_LEFT) || in.pad_hit(ov::pad::lb) || in.pad_hit(ov::pad::left))  ? -1
                                                                                                       : 0;
        if (step)
            ui4::browse_step(step);
    }
    return card_open;
}

// ----- what the panel asks the flow thread for ---------------------------------------------------------
namespace answered {
std::string question, answer; // the press answer just sent (shown until the paddock reacts)
std::chrono::steady_clock::time_point at;
} // namespace answered

void choose_answer(int i)
{
    if (i < 0 || i >= static_cast<int>(g_ov.press_answers.size()))
        return;
    g_press_answer_id = g_ov.press_id;
    g_press_from_hub = false;
    g_press_answer = i;
    answered::at = std::chrono::steady_clock::now();
    answered::question = g_ov.press_question;
    answered::answer = g_ov.press_answers[static_cast<size_t>(i)];
    g_ov.press_pending = false; // until the flow thread rebuilds the page
}

// 1.2.2: the render thread asks the flow thread to follow a team, or to stop following it
void request_follow(const std::string &team)
{
    std::lock_guard fl(g_follow_lock);
    g_follow_request = team;
}

// 1.2.3: Roster Recovery from the seat check: R arms it, R again within 15 s asks the flow thread to rebuild (Team HQ only)
void request_rebuild()
{
    int64_t now = ms_now();
    if (g_rebuild_armed && now - g_rebuild_armed_ms.load() <= 15000) {
        g_rebuild_armed = false;
        g_rebuild_request = true;
    } else {
        g_rebuild_armed = true;
        g_rebuild_armed_ms = now;
    }
}

#include "v13/style.inl"
#include "v13/pieces.inl"
#include "v13/board.inl" // the F7 panel
#include "overlays.inl"  // what comes on screen by itself, and paint()
