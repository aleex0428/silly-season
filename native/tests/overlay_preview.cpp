// Draws the F7 market hub and the breaking-news banner on the host, into SVG files, with a market the
// engine plays for a few rounds. The core's overlay is replaced by a small SVG writer, so the layout can be
// checked without the game. Text widths are an estimate of the game's font (Titillium Web SemiBold); for the languages
// drawn in the bundled Exo 2 (pl, cs, cy, ru) they are that font's own advances. Each <text> carries its width (data-w).
//
//   overlay_preview.exe <data/baseline.json> <out dir> [en|es|any code with a data/lang/<code>.json] [rounds] [full]
//
// full (1.2.6, to look for texts that don't fit): also every page scrolled down to its foot, and the pages again with every
// tag, state, sort label and banner kind turned on (the x_*.svg).
#define SILLY_SEASON_PREVIEW 1
#include "../src/plugin.cpp"

#include <cstdarg>
#include <filesystem>

namespace preview {

std::string out;
int next_id = 0;

std::string col(uint32_t rgba, const char *what)
{
    char b[96];
    std::snprintf(b, sizeof b, "%s=\"#%06X\" %s-opacity=\"%.3f\"", what, rgba >> 8, what, (rgba & 0xFF) / 255.0);
    return b;
}

float char_w(uint32_t c)
{
    if (c == ' ')
        return 0.24f;
    if (c == 'i' || c == 'l' || c == 'j' || c == '.' || c == ',' || c == ':' || c == ';' || c == '\'' || c == '!' || c == '|')
        return 0.24f;
    if (c == 'I')
        return 0.27f;
    if (c == 'm' || c == 'w')
        return 0.78f;
    if (c == 'M' || c == 'W')
        return 0.85f;
    if (c >= 'A' && c <= 'Z')
        return 0.62f;
    if (c >= '0' && c <= '9')
        return 0.53f;
    if (c == 'f' || c == 't' || c == 'r')
        return 0.36f;
    return 0.5f;
}

// 1.2.6: a TrueType font's advances, in ems (its cmap format 4 and hmtx tables; no kerning)
struct Ttf {
    std::string b;
    std::unordered_map<uint32_t, float> adv;
    uint32_t u16(size_t o) const { return o + 2 <= b.size() ? static_cast<unsigned char>(b[o]) << 8 | static_cast<unsigned char>(b[o + 1]) : 0; }
    uint32_t u32(size_t o) const { return u16(o) << 16 | u16(o + 2); }
    bool load(const std::string &path)
    {
        std::ifstream f(path, std::ios::binary);
        std::stringstream ss;
        ss << f.rdbuf();
        b = ss.str();
        std::map<std::string, size_t> at;
        for (uint32_t i = 0; i < u16(4); ++i)
            at[b.substr(12 + 16 * i, 4)] = u32(12 + 16 * i + 8);
        if (!at.count("head") || !at.count("hhea") || !at.count("hmtx") || !at.count("cmap"))
            return false;
        const float em = static_cast<float>(u16(at["head"] + 18));
        const uint32_t metrics = u16(at["hhea"] + 34);
        const size_t cmap = at["cmap"];
        for (uint32_t t = 0; t < u16(cmap + 2); ++t) {
            size_t s = cmap + u32(cmap + 4 + 8 * t + 4);
            if (u16(s) != 4)
                continue;
            const uint32_t segs = u16(s + 6) / 2;
            for (uint32_t i = 0; i < segs; ++i) {
                const size_t end_at = s + 14 + 2 * i, start_at = end_at + 2 * segs + 2, delta_at = start_at + 2 * segs, range_at = delta_at + 2 * segs;
                for (uint32_t c = u16(start_at); c <= u16(end_at) && c != 0xFFFF; ++c) {
                    uint32_t range = u16(range_at), g = range ? u16(range_at + range + 2 * (c - u16(start_at))) : c;
                    if (range && !g)
                        continue;
                    g = (g + u16(delta_at)) & 0xFFFF;
                    adv[c] = static_cast<float>(u16(at["hmtx"] + 4 * std::min(g, metrics - 1))) / em;
                }
            }
        }
        return !adv.empty() && em > 0;
    }
};
Ttf exo;
bool other_language = false; // not en or es: accented capitals measure as capitals (those two keep the first estimate)
std::string fonts_dir;       // for the SVG's @font-face
std::set<uint32_t> no_glyph; // letters the font in use lacks

std::vector<uint32_t> codepoints(std::string_view s)
{
    std::vector<uint32_t> cps;
    for (size_t i = 0; i < s.size();) {
        unsigned char c = static_cast<unsigned char>(s[i]);
        uint32_t cp = c;
        int n = c < 0x80 ? 1 : c < 0xE0 ? 2 : c < 0xF0 ? 3 : 4;
        if (n > 1) {
            cp = c & (0x3F >> (n - 1));
            for (int k = 1; k < n && i + k < s.size(); ++k)
                cp = (cp << 6) | (static_cast<unsigned char>(s[i + k]) & 0x3F);
        }
        cps.push_back(cp);
        i += n;
    }
    return cps;
}

float line_w(std::string_view s, float px, float tracking, bool own_font)
{
    float w = 0;
    auto cps = codepoints(s);
    for (uint32_t c : cps) {
        if (own_font) {
            auto it = exo.adv.find(c);
            if (it == exo.adv.end())
                no_glyph.insert(c); // the built-in font draws it
            w += (it == exo.adv.end() ? char_w(c) : it->second) * px + tracking;
            continue;
        }
        w += char_w(other_language && c >= 0xC0 && c <= 0xDE ? 'A' : c >= 0xC0 && c < 0x180 ? 'a' : c) * px + tracking;
    }
    return w;
}

std::vector<std::string> wrap(std::string_view s, float px, float tracking, float max_w, bool own_font)
{
    std::vector<std::string> lines;
    size_t at = 0;
    while (at <= s.size()) {
        size_t nl = s.find('\n', at);
        std::string_view para = s.substr(at, nl == std::string_view::npos ? std::string_view::npos : nl - at);
        if (max_w <= 0) {
            lines.emplace_back(para);
        } else {
            std::string line;
            size_t p = 0;
            while (p <= para.size()) {
                size_t sp = para.find(' ', p);
                std::string_view word = para.substr(p, sp == std::string_view::npos ? std::string_view::npos : sp - p);
                std::string trial = line.empty() ? std::string(word) : line + " " + std::string(word);
                if (!line.empty() && line_w(trial, px, tracking, own_font) > max_w) {
                    lines.push_back(line);
                    line = std::string(word);
                } else {
                    line = trial;
                }
                if (sp == std::string_view::npos)
                    break;
                p = sp + 1;
            }
            lines.push_back(line);
        }
        if (nl == std::string_view::npos)
            break;
        at = nl + 1;
    }
    return lines;
}

std::string esc(std::string_view s)
{
    std::string o;
    for (char c : s)
        o += c == '<' ? "&lt;" : c == '>' ? "&gt;" : c == '&' ? "&amp;" : c == '"' ? "&quot;" : std::string(1, c);
    return o;
}

float W = 1920, H = 1080;

int available() { return 1; }
int on_paint(SwoftyPaintFn, void *, uint32_t *) { return SWOFTY_ASSET_OK; }
int remove_(uint32_t) { return SWOFTY_ASSET_OK; }
void size(const SwoftyPaint *, float *w, float *h)
{
    *w = W;
    *h = H;
}
void rect(SwoftyPaint *, float x, float y, float w, float h, uint32_t c)
{
    char b[160];
    std::snprintf(b, sizeof b, "<rect x=\"%.1f\" y=\"%.1f\" width=\"%.1f\" height=\"%.1f\" ", x, y, w, h);
    out += b + col(c, "fill") + "/>\n";
}
void rect_outline(SwoftyPaint *, float x, float y, float w, float h, float t, uint32_t c)
{
    char b[200];
    std::snprintf(b, sizeof b, "<rect x=\"%.1f\" y=\"%.1f\" width=\"%.1f\" height=\"%.1f\" fill=\"none\" stroke-width=\"%.1f\" ", x + t / 2,
                  y + t / 2, w - t, h - t, t);
    out += b + col(c, "stroke") + "/>\n";
}
void line(SwoftyPaint *, float x0, float y0, float x1, float y1, float t, uint32_t c)
{
    char b[200];
    std::snprintf(b, sizeof b, "<line x1=\"%.1f\" y1=\"%.1f\" x2=\"%.1f\" y2=\"%.1f\" stroke-width=\"%.1f\" stroke-linecap=\"round\" ", x0, y0,
                  x1, y1, t);
    out += b + col(c, "stroke") + "/>\n";
}
void measure_styled(const SwoftyPaint *, const SwoftyTextStyle *s, const char *t, float *w, float *h)
{
    bool own = s->font_id && *s->font_id;
    auto lines = wrap(t, s->px, s->tracking, s->max_width, own);
    float mw = 0;
    for (auto &l : lines)
        mw = std::max(mw, line_w(l, s->px, s->tracking, own));
    *w = mw;
    *h = s->px + (lines.size() - 1) * s->px * s->line_height;
}
void text_styled(SwoftyPaint *, float x, float y, const SwoftyTextStyle *s, const char *t)
{
    bool own = s->font_id && *s->font_id;
    auto lines = wrap(t, s->px, s->tracking, s->max_width, own);
    float h = s->px + (lines.size() - 1) * s->px * s->line_height;
    uint32_t ha = s->align & 0x0f, va = s->align & 0xf0;
    float top = va == ov::align::middle ? y - h / 2 : va == ov::align::bottom ? y - h : va == ov::align::baseline ? y - s->px * 0.78f : y;
    const char *anchor = ha == ov::align::center ? "middle" : ha == ov::align::right ? "end" : "start";
    for (size_t i = 0; i < lines.size(); ++i) {
        char b[260];
        std::snprintf(b, sizeof b,
                      "<text x=\"%.1f\" y=\"%.1f\" font-size=\"%.1f\" letter-spacing=\"%.2f\" text-anchor=\"%s\" ", x,
                      top + i * s->px * s->line_height + s->px * 0.80f, s->px, s->tracking, anchor);
        std::string shadow;
        if (s->shadow_rgba & 0xFF) {
            char f[200];
            std::snprintf(f, sizeof f, " style=\"filter: drop-shadow(%.1fpx %.1fpx %.1fpx rgba(%u,%u,%u,%.2f))\"", s->shadow_dx, s->shadow_dy,
                          s->shadow_blur / 2, s->shadow_rgba >> 24, (s->shadow_rgba >> 16) & 0xFF, (s->shadow_rgba >> 8) & 0xFF,
                          (s->shadow_rgba & 0xFF) / 255.0);
            shadow = f;
        }
        char w[96];
        std::snprintf(w, sizeof w, " data-w=\"%.1f\" data-max=\"%.1f\"%s", line_w(lines[i], s->px, s->tracking, own), s->max_width,
                      own ? " font-family=\"'Exo 2'\"" : "");
        out += b + col(s->rgba, "fill") + shadow + w + ">" + esc(lines[i]) + "</text>\n";
    }
}
void text(SwoftyPaint *p, float x, float y, float px, uint32_t c, const char *t)
{
    SwoftyTextStyle s{};
    s.px = px;
    s.rgba = c;
    s.line_height = 1.2f;
    text_styled(p, x, y, &s, t);
}
void measure(const SwoftyPaint *p, float px, const char *t, float *w, float *h)
{
    SwoftyTextStyle s{};
    s.px = px;
    s.line_height = 1.2f;
    measure_styled(p, &s, t, w, h);
}
// the addon's two textures, drawn as their SVG look-alikes: the glow as a radial gradient, the shadow as a blur
int load_image(const char *id, const char *)
{
    std::string_view i = id;
    return i == "ss_glow" || i == "ss_shadow" || i == "ss_hatch" ? SWOFTY_ASSET_OK : SWOFTY_ASSET_INVALID;
}
int image(SwoftyPaint *, const char *id, float x, float y, float w, float h, uint32_t c)
{
    if (std::string_view(id) == "ss_hatch") { // 1.1.4: the weave tile, as an SVG pattern of the same lines
        int n = next_id++;
        float step = w / 16;
        char b[700];
        std::snprintf(b, sizeof b,
                      "<defs><pattern id=\"h%d\" patternUnits=\"userSpaceOnUse\" x=\"%.1f\" y=\"%.1f\" width=\"%.2f\" height=\"%.2f\">"
                      "<line x1=\"0\" y1=\"%.2f\" x2=\"%.2f\" y2=\"0\" stroke=\"#%06X\" stroke-opacity=\"%.3f\" stroke-width=\"1\"/></pattern></defs>"
                      "<rect x=\"%.1f\" y=\"%.1f\" width=\"%.1f\" height=\"%.1f\" fill=\"url(#h%d)\"/>\n",
                      n, x, y, step, step, step, step, c >> 8, (c & 0xFF) / 255.0, x, y, w, h, n);
        out += b;
        return SWOFTY_ASSET_OK;
    }
    if (std::string_view(id) != "ss_glow")
        return SWOFTY_ASSET_INVALID;
    int n = next_id++;
    char b[600];
    std::snprintf(b, sizeof b,
                  "<defs><radialGradient id=\"r%d\"><stop offset=\"0\" stop-color=\"#%06X\" stop-opacity=\"%.3f\"/>"
                  "<stop offset=\"0.35\" stop-color=\"#%06X\" stop-opacity=\"%.3f\"/>"
                  "<stop offset=\"1\" stop-color=\"#%06X\" stop-opacity=\"0\"/></radialGradient></defs>"
                  "<ellipse cx=\"%.1f\" cy=\"%.1f\" rx=\"%.1f\" ry=\"%.1f\" fill=\"url(#r%d)\"/>\n",
                  n, c >> 8, (c & 0xFF) / 255.0, c >> 8, (c & 0xFF) / 255.0 * 0.4, c >> 8, x + w / 2, y + h / 2, w / 2, h / 2, n);
    out += b;
    return SWOFTY_ASSET_OK;
}
void rect_rounded(SwoftyPaint *, float x, float y, float w, float h, float r, uint32_t c)
{
    char b[200];
    std::snprintf(b, sizeof b, "<rect x=\"%.1f\" y=\"%.1f\" width=\"%.1f\" height=\"%.1f\" rx=\"%.1f\" ", x, y, w, h,
                  std::min(r, std::min(w, h) / 2));
    out += b + col(c, "fill") + "/>\n";
}
void rect_rounded_outline(SwoftyPaint *, float x, float y, float w, float h, float r, float t, uint32_t c)
{
    char b[220];
    std::snprintf(b, sizeof b, "<rect x=\"%.1f\" y=\"%.1f\" width=\"%.1f\" height=\"%.1f\" rx=\"%.1f\" fill=\"none\" stroke-width=\"%.1f\" ",
                  x + t / 2, y + t / 2, w - t, h - t, std::max(0.0f, r - t / 2), t);
    out += b + col(c, "stroke") + "/>\n";
}
void rect_gradient(SwoftyPaint *, float x, float y, float w, float h, float r, uint32_t from, uint32_t to, uint32_t flags)
{
    int id = next_id++;
    bool hz = flags == SWOFTY_GRADIENT_HORIZONTAL;
    char b[400];
    std::snprintf(b, sizeof b,
                  "<defs><linearGradient id=\"g%d\" x1=\"0\" y1=\"0\" x2=\"%d\" y2=\"%d\"><stop offset=\"0\" stop-color=\"#%06X\" stop-opacity=\"%.3f\"/>"
                  "<stop offset=\"1\" stop-color=\"#%06X\" stop-opacity=\"%.3f\"/></linearGradient></defs>\n",
                  id, hz ? 1 : 0, hz ? 0 : 1, from >> 8, (from & 0xFF) / 255.0, to >> 8, (to & 0xFF) / 255.0);
    out += b;
    std::snprintf(b, sizeof b, "<rect x=\"%.1f\" y=\"%.1f\" width=\"%.1f\" height=\"%.1f\" rx=\"%.1f\" fill=\"url(#g%d)\"/>\n", x, y, w, h,
                  std::min(r, std::min(w, h) / 2), id);
    out += b;
}
void circle(SwoftyPaint *, float cx, float cy, float r, uint32_t c)
{
    char b[160];
    std::snprintf(b, sizeof b, "<circle cx=\"%.1f\" cy=\"%.1f\" r=\"%.1f\" ", cx, cy, r);
    out += b + col(c, "fill") + "/>\n";
}
void circle_outline(SwoftyPaint *, float cx, float cy, float r, float t, uint32_t c)
{
    char b[200];
    std::snprintf(b, sizeof b, "<circle cx=\"%.1f\" cy=\"%.1f\" r=\"%.1f\" fill=\"none\" stroke-width=\"%.1f\" ", cx, cy, r - t / 2, t);
    out += b + col(c, "stroke") + "/>\n";
}
void arc(SwoftyPaint *, float cx, float cy, float r, float a0, float a1, float t, uint32_t c)
{
    char b[300];
    if (a1 - a0 >= 6.2831f) {
        std::snprintf(b, sizeof b, "<circle cx=\"%.1f\" cy=\"%.1f\" r=\"%.1f\" fill=\"none\" stroke-width=\"%.1f\" ", cx, cy, r, t);
    } else {
        float x0 = cx + std::cos(a0) * r, y0 = cy + std::sin(a0) * r, x1 = cx + std::cos(a1) * r, y1 = cy + std::sin(a1) * r;
        std::snprintf(b, sizeof b, "<path d=\"M%.1f %.1f A%.1f %.1f 0 %d 1 %.1f %.1f\" fill=\"none\" stroke-width=\"%.1f\" ", x0, y0, r, r,
                      a1 - a0 > 3.14159f ? 1 : 0, x1, y1, t);
    }
    out += b + col(c, "stroke") + "/>\n";
}
void polyline(SwoftyPaint *, const float *xy, uint32_t n, float t, uint32_t c, uint32_t flags)
{
    std::string pts;
    for (uint32_t i = 0; i < n; ++i) {
        char b[48];
        std::snprintf(b, sizeof b, "%.1f,%.1f ", xy[2 * i], xy[2 * i + 1]);
        pts += b;
    }
    char b[64];
    std::snprintf(b, sizeof b, "\" fill=\"none\" stroke-width=\"%.1f\" stroke-linejoin=\"round\" ", t);
    out += std::string(flags ? "<polygon points=\"" : "<polyline points=\"") + pts + b + col(c, "stroke") + "/>\n";
}
void polygon(SwoftyPaint *, const float *xy, uint32_t n, uint32_t c)
{
    std::string pts;
    for (uint32_t i = 0; i < n; ++i) {
        char b[48];
        std::snprintf(b, sizeof b, "%.1f,%.1f ", xy[2 * i], xy[2 * i + 1]);
        pts += b;
    }
    out += "<polygon points=\"" + pts + "\" " + col(c, "fill") + "/>\n";
}
int image_uv(SwoftyPaint *, const char *, float, float, float, float, float, float, float, float, uint32_t) { return SWOFTY_ASSET_UNAVAILABLE; }
int image_nine(SwoftyPaint *, const char *id, float x, float y, float w, float h, float, float, float, float, float scale, uint32_t c)
{
    if (std::string_view(id) != "ss_shadow")
        return SWOFTY_ASSET_INVALID;
    // the texture's shape sits 40 px in from each side and is blurred by about 14 px
    int n = next_id++;
    float m = 40 * scale, blur = 7 * scale;
    char b[460];
    std::snprintf(b, sizeof b,
                  "<defs><filter id=\"f%d\" x=\"-50%%\" y=\"-50%%\" width=\"200%%\" height=\"200%%\"><feGaussianBlur stdDeviation=\"%.1f\"/></filter></defs>"
                  "<rect x=\"%.1f\" y=\"%.1f\" width=\"%.1f\" height=\"%.1f\" rx=\"%.1f\" filter=\"url(#f%d)\" ",
                  n, blur, x + m, y + m, std::max(1.0f, w - 2 * m), std::max(1.0f, h - 2 * m), 14 * scale, n);
    out += b + col(c, "fill") + "/>\n";
    return SWOFTY_ASSET_OK;
}
int image_size(const char *, float *, float *) { return SWOFTY_ASSET_UNAVAILABLE; }
void push_clip(SwoftyPaint *, float x, float y, float w, float h)
{
    int id = next_id++;
    char b[240];
    std::snprintf(b, sizeof b, "<defs><clipPath id=\"c%d\"><rect x=\"%.1f\" y=\"%.1f\" width=\"%.1f\" height=\"%.1f\"/></clipPath></defs><g clip-path=\"url(#c%d)\">\n",
                  id, x, y, w, h, id);
    out += b;
}
void pop_clip(SwoftyPaint *) { out += "</g>\n"; }
void push_transform(SwoftyPaint *, const float *m)
{
    char b[160];
    std::snprintf(b, sizeof b, "<g transform=\"matrix(%f %f %f %f %f %f)\">\n", m[0], m[1], m[2], m[3], m[4], m[5]);
    out += b;
}
void pop_transform(SwoftyPaint *) { out += "</g>\n"; }
void push_opacity(SwoftyPaint *, float o)
{
    char b[64];
    std::snprintf(b, sizeof b, "<g opacity=\"%.3f\">\n", o);
    out += b;
}
void pop_opacity(SwoftyPaint *) { out += "</g>\n"; }
void safe_area(const SwoftyPaint *, float *x, float *y, float *w, float *h)
{
    *x = std::round(W * 0.035f);
    *y = std::round(H * 0.035f);
    *w = W - 2 * *x;
    *h = H - 2 * *y;
}
float ui_scale(const SwoftyPaint *) { return std::min(W / 1920, H / 1080); }
float mouse_x = -1, mouse_y = -1;
int input(const SwoftyPaint *, SwoftyInput *o)
{
    o->x = mouse_x;
    o->y = mouse_y;
    return SWOFTY_ASSET_OK;
}
int focus(int) { return SWOFTY_ASSET_OK; }

const SwoftyOverlay table = {available, on_paint, remove_, size, rect, rect_outline, line, text, measure, load_image, image,
                             rect_rounded, rect_rounded_outline, rect_gradient, circle, circle_outline, arc, polyline, polygon,
                             text_styled, measure_styled, image_uv, image_nine, image_size, push_clip, pop_clip, push_transform,
                             pop_transform, push_opacity, pop_opacity, safe_area, ui_scale, input, focus};

// 1.1.4: the paint bench ("overlay_preview <baseline> bench"): the same layout code with draw calls that only count,
// so what is timed is the addon's own work (layout, measuring, colours), not writing SVG
namespace bench {
long calls = 0, texts = 0;
void c() { ++calls; }
} // namespace bench
const SwoftyOverlay bench_table = {
    available, on_paint, remove_, size,
    [](SwoftyPaint *, float, float, float, float, uint32_t) { bench::c(); },
    [](SwoftyPaint *, float, float, float, float, float, uint32_t) { bench::c(); },
    [](SwoftyPaint *, float, float, float, float, float, uint32_t) { bench::c(); },
    [](SwoftyPaint *, float, float, float, uint32_t, const char *) { bench::c(); ++bench::texts; },
    measure, load_image,
    [](SwoftyPaint *, const char *, float, float, float, float, uint32_t) { bench::c(); return int(SWOFTY_ASSET_OK); },
    [](SwoftyPaint *, float, float, float, float, float, uint32_t) { bench::c(); },
    [](SwoftyPaint *, float, float, float, float, float, float, uint32_t) { bench::c(); },
    [](SwoftyPaint *, float, float, float, float, float, uint32_t, uint32_t, uint32_t) { bench::c(); },
    [](SwoftyPaint *, float, float, float, uint32_t) { bench::c(); },
    [](SwoftyPaint *, float, float, float, float, uint32_t) { bench::c(); },
    [](SwoftyPaint *, float, float, float, float, float, float, uint32_t) { bench::c(); },
    [](SwoftyPaint *, const float *, uint32_t, float, uint32_t, uint32_t) { bench::c(); },
    [](SwoftyPaint *, const float *, uint32_t, uint32_t) { bench::c(); },
    [](SwoftyPaint *, float, float, const SwoftyTextStyle *, const char *) { bench::c(); ++bench::texts; },
    measure_styled,
    [](SwoftyPaint *, const char *, float, float, float, float, float, float, float, float, uint32_t) { bench::c(); return int(SWOFTY_ASSET_OK); },
    [](SwoftyPaint *, const char *, float, float, float, float, float, float, float, float, float, uint32_t) { bench::c(); return int(SWOFTY_ASSET_OK); },
    image_size,
    [](SwoftyPaint *, float, float, float, float) { bench::c(); },
    [](SwoftyPaint *) {},
    [](SwoftyPaint *, const float *) {},
    [](SwoftyPaint *) {},
    [](SwoftyPaint *, float) {},
    [](SwoftyPaint *) {},
    safe_area, ui_scale, input, focus};

void log_(const char *fmt, ...)
{
    va_list a;
    va_start(a, fmt);
    std::vprintf(fmt, a);
    std::printf("\n");
    va_end(a);
}
int no_setting(const char *, uint32_t, SwoftySettingValue *) { return SWOFTY_ASSET_UNAVAILABLE; }

void begin()
{
    out.clear();
    char b[400];
    std::snprintf(b, sizeof b,
                  "<svg xmlns=\"http://www.w3.org/2000/svg\" width=\"%.0f\" height=\"%.0f\" viewBox=\"0 0 %.0f %.0f\" "
                  "font-family=\"'Titillium Web', sans-serif\" font-weight=\"600\">\n"
                  "<style>@import url('https://fonts.googleapis.com/css2?family=Titillium+Web:wght@600&amp;display=block');</style>\n",
                  W, H, W, H);
    out += b;
    if (!exo.adv.empty())
        out += "<style>@font-face{font-family:'Exo 2';font-weight:600;src:url('file:///" + fonts_dir + "/Exo2-SemiBold.ttf')}</style>\n";
    // a stand-in for the game behind the overlay: Team HQ's dark red menus
    out += "<defs><linearGradient id=\"bg\" x1=\"0\" y1=\"0\" x2=\"1\" y2=\"1\"><stop offset=\"0\" stop-color=\"#3a0d18\"/>"
           "<stop offset=\"0.5\" stop-color=\"#140a12\"/><stop offset=\"1\" stop-color=\"#5a1020\"/></linearGradient></defs>"
           "<rect width=\"100%\" height=\"100%\" fill=\"url(#bg)\"/>\n"
           "<text x=\"120\" y=\"240\" font-size=\"120\" fill=\"#ffffff\" fill-opacity=\"0.10\">98 VAL</text>\n";
}

void save(const std::filesystem::path &file)
{
    out += "</svg>\n";
    std::ofstream(file, std::ios::binary) << out;
}

} // namespace preview

static void race(ss::State &st, uint64_t &seed)
{
    auto rnd = [&] {
        seed = seed * 6364136223846793005ull + 1442695040888963407ull;
        return static_cast<double>(seed >> 11) / 9007199254740992.0;
    };
    std::vector<std::pair<double, std::string>> order;
    for (const ss::Team &t : st.teams)
        for (const std::string &who : t.seats)
            if (const ss::Driver *d = st.driver(who))
                order.push_back({t.performance * 0.7 + d->overall() * 0.5 + rnd() * 18.0, who});
    std::sort(order.begin(), order.end(), [](auto &a, auto &b) { return a.first > b.first; });
    for (size_t i = 0; i < order.size(); ++i)
        ss::record_result(st, order[i].second, static_cast<int>(i + 1));
}

// 1.1.4: every F7 page and the driver's card, drawn again and again at 1080p, 720p and 4K: the addon's time per frame
// and the draw calls it makes (the game's own cost per call isn't in it)
static int run_bench(SwoftyApi &api)
{
    using namespace paint_state;
    api.overlay = &preview::bench_table;
    auto past = Clock::now() - std::chrono::seconds(2);
    ov::Input in;
    auto frame_ms = [&] {
        auto t0 = std::chrono::steady_clock::now();
        draw_board(reinterpret_cast<ov::Paint *>(1), in, 0.016f);
        return std::chrono::duration<double, std::milli>(std::chrono::steady_clock::now() - t0).count();
    };
    struct Size {
        float w, h;
        const char *name;
    };
    double all_sum = 0, all_worst = 0;
    int all_n = 0;
    for (Size sz : {Size{1920, 1080, "1080p"}, Size{1280, 720, "720p"}, Size{3840, 2160, "4K"}}) {
        preview::W = sz.w;
        preview::H = sz.h;
        std::printf("\n%s: page                 mean ms   worst ms   calls  texts\n", sz.name);
        auto measure_page = [&](const char *label) {
            for (int w = 0; w < 30; ++w) // warm: the measure cache and the layout settle
                frame_ms();
            double sum = 0, worst = 0;
            const int n = 300;
            preview::bench::calls = preview::bench::texts = 0;
            for (int f = 0; f < n; ++f) {
                double t = frame_ms();
                sum += t;
                worst = std::max(worst, t);
            }
            std::printf("  %-26s %7.3f  %9.3f  %6ld %6ld\n", label, sum / n, worst, preview::bench::calls / n, preview::bench::texts / n);
            all_sum += sum;
            all_n += n;
            all_worst = std::max(all_worst, worst);
        };
        for (int i = 0; i < kPageCount; ++i) {
            tab = i;
            menu_y = -1;
            scroll = scroll_target = 0;
            opened_at = tab_at = past;
            ui4::modal = 0;
            measure_page(kPages[i].en);
        }
        if (!g_ov.drivers.empty()) {
            tab = P_DRIVERS;
            ui4::open_from_list(ui4::K_DRIVER, g_ov.drivers.front().id);
            ui4::modal_at = past;
            measure_page("driver card");
            ui4::modal = 0;
            ui4::modal_back.clear();
        }
    }
    std::printf("\nall pages: mean %.3f ms, worst %.3f ms over %d frames\n", all_n ? all_sum / all_n : 0, all_worst, all_n);
    return 0;
}

// the panel's ui, not the SDK's swofty::ui (since its 1.10 headers): looked up from the anonymous namespace first
namespace {
void load_panel_textures() { ui::load_textures(); }
}

int main(int argc, char **argv)
{
    if (argc < 3) {
        std::printf("overlay_preview <baseline.json> <out dir> [en|es|<code>] [rounds]\n");
        return 2;
    }
    // the overlay's v2/v3 calls ask the core module for its overlay version
    if (!LoadLibraryW(L"swofty_core.dll")) {
        std::printf("swofty_core.dll (the preview's stand-in) is missing next to the exe\n");
        return 1;
    }
    static SwoftyApi api{};
    api.version = SWOFTY_API_VERSION;
    api.log = preview::log_;
    api.setting = preview::no_setting;
    api.overlay = &preview::table;
    swofty::api = &api;
    load_panel_textures();

    std::string lang = argc > 3 ? argv[3] : "en";
    int rounds = argc > 4 ? std::atoi(argv[4]) : 6;
    std::ifstream f(argv[1], std::ios::binary);
    std::stringstream ss_;
    ss_ << f.rdbuf();
    json::Error err;
    json::Value baseline = json::parse(ss_.str(), &err);
    {
        // 1.2.6: the Spanish comes from data/lang/es.json (next to the baseline), loaded as the plugin loads a language
        std::string path = argv[1];
        path = path.substr(0, path.find_last_of("/\\") + 1) + "lang/es.json";
        std::ifstream lf(path, std::ios::binary);
        std::stringstream lt;
        lt << lf.rdbuf();
        std::vector<std::string> keys = ss::text::keys_of(lt.str());
        ss::text::LoadResult r = ss::text::load_language("es", lt.str(), keys);
        if (keys.empty() || !r.ok || r.ignored) {
            std::printf("cannot read %s (%zu keys, %d ignored)\n", path.c_str(), keys.size(), r.ignored);
            return 2;
        }
        // any other language: its own file, and the bundled font for the ones the built-in one can't draw
        if (lang != "en" && lang != "es") {
            const std::string data = std::string(argv[1]).substr(0, std::string(argv[1]).find_last_of("/\\") + 1), file = data + "lang/" + lang + ".json";
            std::ifstream of(file, std::ios::binary);
            std::stringstream ot;
            ot << of.rdbuf();
            ss::text::LoadResult o = ss::text::load_language(lang, ot.str(), keys);
            std::printf("%s: %d good, %d ignored, %d missing\n", file.c_str(), o.good, o.ignored, o.missing);
            if (!o.ok)
                return 2;
            preview::other_language = true;
            if (lang == "pl" || lang == "cs" || lang == "cy" || lang == "ru" || ss::text::table_for(lang)->needs_font) {
                if (!preview::exo.load(data + "fonts/Exo2-SemiBold.ttf")) {
                    std::printf("cannot read the bundled font in %sfonts\n", data.c_str());
                    return 2;
                }
                preview::fonts_dir = std::filesystem::weakly_canonical(data + "fonts").generic_string();
                g_ui_font = kFontId;
            }
        }
    }
    ss::Settings s;
    s.lang = lang;
    s.rumours = ss::Rumours::many;
    s.intensity = ss::Intensity::lively;
    if (!ss::init(g_state, baseline, "f1_career_2025", 20251106, nullptr)) {
        std::printf("init failed\n");
        return 1;
    }
    g_state.career = "preview";
    if (preview::other_language)
        ss::localize(g_state, g_state.local_lang = lang); // the stories are written, shown and saved in it, as the plugin does
                                                          // (en and es stay as the first captures were made)
    g_state.player_name = ss::text::tr(ss::text::lang_of(lang), "You");
    g_loaded = true;
    // the player in a Williams, like a Driver Career start
    {
        std::vector<ss::GridCar> cars;
        for (const ss::Team &t : g_state.teams)
            for (int k = 0; k < 2; ++k)
                cars.push_back({t.id == "williams" && k == 1 ? std::string("player") : t.seats[static_cast<size_t>(k)], t.id,
                                t.id == "williams" && k == 1});
        ss::sync_grid(g_state, cars);
    }
    // the game's ratings screen, as the plugin reads it at Team HQ: the player's from a 2026-11-10 screenshot, the
    // rest a little above the market's model (the game counts perks and the car in)
    ss::observe_game_ratings(g_state, "player", 91, 81, 89, 73, 81, 94);
    for (auto &[id, d] : g_state.drivers)
        if (!d.team.empty() && id != "player" && !d.regen)
            ss::observe_game_ratings(g_state, id, std::min(99.0f, d.overall() + 2.0f), d.experience, d.racecraft,
                                     60.0f + static_cast<float>(id.size() % 30), d.awareness, d.pace);
    // what the game's telemetry would have counted on track (1.1.3)
    for (auto &[id, d] : g_state.drivers)
        if (!d.team.empty()) {
            d.s_overtakes = static_cast<float>(id.size() % 17);
            d.s_incidents = static_cast<float>(id.size() % 4);
            d.s_failures = static_cast<float>(id.size() % 3 == 0 ? 1 : 0);
        }
    ss::season_preview(g_state, s);
    uint64_t seed = 7;
    for (int r = 1; r <= rounds; ++r) {
        race(g_state, seed);
        ss::complete_round(g_state, s, r, 24);
    }
    g_state.seen_news = g_state.next_news_id - 4; // a few unread
    // 1.1.5: a free agent who left F1 for another series (only a season's turn makes one: the preview has none)
    std::string away_id;
    for (auto &[id, d] : g_state.drivers)
        if (d.team.empty() && !d.retired && !d.regen && d.kind == "f1" && d.home.empty() && d.seasons > 0 && id != "player") {
            d.away = "wec";
            away_id = id;
            break;
        }
    // 1.2.2: a stand-in in the next round, still to show in the game, for the Deals page
    if (g_state.standins.empty())
        for (const ss::Team &t : g_state.teams) {
            if (t.id != "haas" || t.seats[0].empty())
                continue;
            for (auto &[id, d] : g_state.drivers)
                if (d.team.empty() && !d.retired && !d.regen && d.kind == "f1" && id != "player" && id != away_id) {
                    g_state.standins.push_back({t.seats[0], id, t.id, 0, g_state.round + 1, 0});
                    break;
                }
            break;
        }
    // 1.2.3: the game's rows for Seat Audit: the market's grid, one seat that differs and one still unread
    {
        g_last_seats.clear();
        g_row_team_stat.clear();
        int n = 0;
        for (const ss::Team &t : g_state.teams) {
            if (!t.active || t.id == "sauber")
                continue; // Sauber: no row read
            g_row_team_stat[t.id] = static_cast<uint32_t>(t.stat);
            for (int k = 0; k < 2; ++k) {
                const ss::Driver *d = g_state.driver(t.seats[static_cast<size_t>(k)]);
                RealSeat s;
                s.team = static_cast<uint32_t>(t.stat);
                s.seat = k;
                s.human = t.seats[static_cast<size_t>(k)] == "player";
                s.driver = d ? static_cast<uint32_t>(d->stat) : 0;
                if (t.id == "alpine" && k == 1)
                    for (auto &[id, fd] : g_state.drivers)
                        if (fd.team.empty() && fd.kind == "f1" && !fd.retired && fd.stat > 0) {
                            s.driver = static_cast<uint32_t>(fd.stat); // the game holds someone else there
                            break;
                        }
                g_last_seats.push_back(s);
                ++n;
            }
        }
        g_last_seats_owner = rows_owner();
        g_grid_valid_now = true;
        g_grid_valid_at = std::time(nullptr);
        for (auto &[id, d] : g_state.drivers)
            if (d.team.empty() && !d.retired && d.kind == "f1")
                g_state.game_seatable.insert(id);
        (void)n;
    }
    // 1.2.2: two followed teams, with their interest at the GP before
    g_state.followed = {"ferrari", "haas"};
    ss::snapshot_interest(g_state, s);
    g_state.interest_prev = g_state.interest_now;
    g_state.interest_prev["ferrari"] -= 9;
    g_state.interest_prev["haas"] += 4;
    // a save round trip, then the chosen language: what the plugin does after loading a career
    ss::from_json(g_state, ss::to_json(g_state));
    if (preview::other_language)
        g_state.local_lang = lang;
    g_state.player_name = ss::text::tr(ss::text::lang_of(lang), "You");
    ss::localize(g_state, lang);
    update_overlay(s);
    std::printf("news %zu, rumours %zu, deals %zu, press %s\n", g_ov.news.size(), g_ov.rumours.size(), g_ov.deals.size(),
                g_ov.press_pending ? "yes" : "no");

    if (std::string(argv[2]) == "bench")
        return run_bench(api);
    std::filesystem::path dir = argv[2];
    std::filesystem::create_directories(dir);
    // every text the player can read, for a language check
    {
        ss::refresh_mails(g_state, s);
        std::ofstream t(dir / "texts.txt", std::ios::binary);
        for (const ss::NewsItem &n : g_state.news)
            t << n.title << "\n" << n.body << "\n\n";
        if (const ss::State::Press *q = ss::press_pending(g_state)) {
            t << q->question << "\n";
            for (const std::string &a : q->answers)
                t << a << "\n";
        }
        for (const ss::State::Mail *m : {&g_state.mail_preview, &g_state.mail_radar, &g_state.mail_grid})
            t << m->subject << "\n" << m->body << "\n\n";
        t << ss::report_rumours(g_state, s) << ss::report_deals(g_state, s) << ss::report_contracts(g_state, s)
          << ss::report_grid(g_state, s) << ss::report_history(g_state, s) << ss::report_driver_market(g_state, s)
          << ss::report_news(g_state, s) << ss::report_stock(g_state, s) << ss::report_f2(g_state, s)
          << ss::report_staff(g_state, s);
    }
    using namespace paint_state;
    auto past = Clock::now() - std::chrono::seconds(2);
    ov::Input in;
    for (int i = 0; i < kPageCount; ++i) {
        preview::begin();
        tab = i;
        menu_y = -1;
        scroll = scroll_target = 0;
        opened_at = tab_at = past;
        preview::mouse_x = i == P_RUMOURS ? 900.0f : -1;
        preview::mouse_y = i == P_RUMOURS ? 380.0f : -1;
        draw_board(reinterpret_cast<ov::Paint *>(1), in, 0.016f);
        char name[32];
        std::snprintf(name, sizeof name, "hub_%02d.svg", i);
        preview::save(dir / name);
    }
    // 1.1.0 phase 4: a driver's card and a team's card over the hub
    {
        auto card = [&](int kind, const std::string &id, int on_tab, const char *file) {
            preview::begin();
            tab = on_tab;
            menu_y = -1;
            scroll = scroll_target = 0;
            opened_at = tab_at = past;
            ui4::modal = 0;
            ui4::modal_back.clear();
            // the page first, so the card opens from its list (it shows "N / M" and steps through it)
            draw_board(reinterpret_cast<ov::Paint *>(1), in, 0.016f);
            preview::out.clear();
            preview::begin();
            ui4::open_from_list(kind, id);
            ui4::modal_at = past;
            draw_board(reinterpret_cast<ov::Paint *>(1), in, 0.016f);
            preview::save(dir / file);
            ui4::modal = 0;
        };
        // the champion's card when the season has one (it shows the honours), else the most valuable driver's
        std::string champion;
        for (const ss::State::Award &a : g_state.awards)
            if (a.key == "champion" && g_ov.card(a.who))
                champion = a.who;
        if (!champion.empty())
            card(ui4::K_DRIVER, champion, P_DRIVERS, "card_driver.svg");
        else if (!g_ov.drivers.empty())
            card(ui4::K_DRIVER, g_ov.drivers.front().id, P_DRIVERS, "card_driver.svg");
        if (!g_ov.grid.empty())
            card(ui4::K_TEAM, g_ov.grid.front().id, P_GRID, "card_team.svg");
        if (!away_id.empty() && g_ov.card(away_id))
            card(ui4::K_DRIVER, away_id, P_FREE, "card_away.svg"); // 1.1.5: OUT OF F1 · WEC
        // the global search, a few letters typed
        preview::begin();
        tab = P_PADDOCK;
        menu_y = -1;
        scroll = scroll_target = 0;
        opened_at = tab_at = past;
        ui4::open_search();
        ui4::gquery = "le";
        ui4::modal_at = past;
        draw_board(reinterpret_cast<ov::Paint *>(1), in, 0.016f);
        preview::save(dir / "search.svg");
        ui4::modal = 0;
        // the press, just answered
        preview::begin();
        tab = P_PRESS;
        opened_at = tab_at = past;
        answered_at = Clock::now() - std::chrono::seconds(1);
        const ss::text::Lang L = ss::text::lang_of(preview::other_language ? lang : std::string("en"));
        answered_q = g_ov.press_question.empty() ? ss::text::q_future(L, 0, "Williams") : g_ov.press_question;
        answered_a = ss::text::a_future(L, 0, 0, "Williams");
        bool was_pending = g_ov.press_pending;
        g_ov.press_pending = false;
        draw_board(reinterpret_cast<ov::Paint *>(1), in, 0.016f);
        preview::save(dir / "press_sent.svg");
        g_ov.press_pending = was_pending;
        answered_a.clear();
        // the grid reveal, all teams in
        preview::begin();
        ui4::reveal_at = Clock::now() - std::chrono::seconds(9);
        draw_reveal(reinterpret_cast<ov::Paint *>(1), in);
        preview::save(dir / "reveal.svg");
        // a bombshell signing's card
        preview::begin();
        ui4::signing = {"Max Verstappen", "Red Bull Racing", "RBR", "Mercedes", "MER", "60 M€", 0x3671C6, 0x27F4D2, 2029, 28, 95};
        ui4::signing_at = Clock::now() - std::chrono::milliseconds(2500);
        draw_signing(reinterpret_cast<ov::Paint *>(1));
        preview::save(dir / "signing.svg");
        // the Team HQ widget
        preview::begin();
        ui4::widget_at = Clock::now() - std::chrono::seconds(2);
        draw_widget(reinterpret_cast<ov::Paint *>(1));
        preview::save(dir / "widget.svg");
        // 1.1.0 overlays, each a few seconds in
        auto shot = [&](const char *file, auto &&draw) {
            preview::begin();
            draw();
            preview::save(dir / file);
        };
        ovl::farewell = {"Fernando Alonso", "Aston Martin", "AST", 0x229971, 22, 410, 32, 106, 2, 44};
        ovl::at = Clock::now() - std::chrono::milliseconds(3200);
        shot("farewell.svg", [&] { draw_farewell(reinterpret_cast<ov::Paint *>(1)); });
        ovl::strip = {ss::text::h_deadline(L, 2), "Two races left before the 2026 grid is set, with 2 seats still to fill: Aston Martin, Alpine.", 2};
        if (preview::other_language)
            ovl::strip.body = ss::text::deadline(L, 0, 2026, 2, 2, "Aston Martin, Alpine");
        ovl::at = Clock::now() - std::chrono::milliseconds(1800);
        shot("strip.svg", [&] { draw_strip(reinterpret_cast<ov::Paint *>(1)); });
        g_ov.report = {1, g_ov.round, g_ov.rounds, 14, 3, 2, 1, 71.4f, 0.8f, {}};
        // 1.1.3: the round's main story on top (the newest signing, else the newest story), two more below
        {
            const UiNews *lead = nullptr;
            for (const UiNews &x : g_ov.news)
                if (x.kind == "official") {
                    lead = &x;
                    break;
                }
            if (!lead && !g_ov.news.empty())
                lead = &g_ov.news.front();
            if (lead) {
                g_ov.report.lead_id = lead->id;
                g_ov.report.lead_kind = lead->kind;
                g_ov.report.lead_title = lead->title;
                std::string line = lead->body.substr(0, lead->body.find('\n'));
                g_ov.report.lead_text = ss::text::first_sentence(line);
            }
            for (const UiNews &x : g_ov.news)
                if ((!lead || x.id != lead->id) && g_ov.report.headlines.size() < 2)
                    g_ov.report.headlines.push_back(x.title);
        }
        ovl::at = Clock::now() - std::chrono::milliseconds(2500);
        shot("report.svg", [&] { draw_report(reinterpret_cast<ov::Paint *>(1)); });
        {
            bool pending = g_ov.press_pending;
            if (!pending) {
                g_ov.press_pending = true;
                g_ov.press_question = ss::text::q_future(L, 0, "Williams");
                g_ov.press_answers = {ss::text::a_future(L, 0, 0, "Williams"), ss::text::a_future(L, 1, 0, "Williams"), ss::text::a_future(L, 2, 0, "Williams")};
            }
            ovl::press_answered = -1;
            ovl::at = Clock::now() - std::chrono::milliseconds(2000);
            shot("press_popup.svg", [&] { draw_press_popup(reinterpret_cast<ov::Paint *>(1), in); });
            g_ov.press_pending = pending;
        }
        ovl::alert = {"Ferrari", "FER", 0xE8002D, 72};
        ovl::alert_at = Clock::now() - std::chrono::milliseconds(1500);
        shot("alert.svg", [&] { draw_alert(reinterpret_cast<ov::Paint *>(1)); });
        {
            // the ceremony with three awards, the second being handed out
            std::vector<UiAward> saved = g_ov.awards;
            g_ov.awards = {{g_ov.year, "improved", "Isack Hadjar", "value +6.2"}, {g_ov.year, "rookie", "Andrea Kimi Antonelli", "116 pts, 1 podiums"},
                           {g_ov.year, "champion", "Lando Norris", "372 pts, 7 wins"}};
            for (UiAward &a : g_ov.awards)
                a.detail = ss::text::award_line(g_ov.lang, a.key, a.detail);
            g_ov.awards_pending = g_ov.year;
            ovl::at = Clock::now() - std::chrono::milliseconds(3900);
            shot("awards.svg", [&] { draw_awards(reinterpret_cast<ov::Paint *>(1), in); });
            g_ov.awards = saved;
        }
        {
            g_ov.cover_pending = g_ov.year + 1;
            g_ov.cover_moves.clear();
            for (const UiMove &m : g_ov.history)
                if (g_ov.cover_moves.size() < 6)
                    g_ov.cover_moves.push_back(m);
            ovl::at = Clock::now() - std::chrono::seconds(5);
            shot("cover.svg", [&] { draw_cover(reinterpret_cast<ov::Paint *>(1), in); });
        }
    }
    // the banner, two seconds in
    preview::begin();
    ss::NewsItem n;
    n.kind = "official";
    n.driver = "carlos_sainz-jr";
    for (const UiTeam &t : g_ov.teams) // the team the story names (Ferrari), so the chip and the livery match the text
        if (t.code == "FER")
            n.to = t.id;
    n.title = lang == "en" ? "OFFICIAL: NEW SIGNING" : "OFICIAL: NUEVO FICHAJE";
    n.body = lang == "en" ? "Carlos Sainz joins Ferrari from Williams on a deal until 2027. The team calls it \"the missing piece\"."
                          : "Carlos Sainz ficha por Ferrari desde Williams con contrato hasta 2027. El equipo lo llama \"la pieza que faltaba\".";
    if (preview::other_language) {
        const ss::text::Lang l = ss::text::lang_of(lang);
        n.title = ss::text::h_signing(l, 0, "Carlos Sainz", "Ferrari", false);
        n.body = ss::text::signing(l, 0, "Carlos Sainz", "Ferrari", "Williams", 2027, "transfer") + " " +
                 ss::text::boss_quote(l, 0, "Carlos Sainz", "Ferrari", "transfer");
    }
    g_ov.banners.clear(); // this story first: a driver and a team, the banner's full look
    g_ov.banners.push_back(n);
    banner_on = false;
    draw_banner(reinterpret_cast<ov::Paint *>(1));
    banner_at = Clock::now() - std::chrono::milliseconds(2500);
    preview::out.clear();
    preview::begin();
    draw_banner(reinterpret_cast<ov::Paint *>(1));
    preview::save(dir / "banner.svg");
    // 1.1.3: the compact panel (720p, and the "Large" size at 1080p) on the pages with long lists, and the header while
    // Progressive's real year is being read
    auto hub_shot = [&](int page, float w, float h, float scale, bool waiting, const char *file) {
        preview::W = w;
        preview::H = h;
        float was_scale = g_ov.scale;
        bool was_waiting = g_ov.waiting_year;
        g_ov.scale = scale;
        g_ov.waiting_year = waiting;
        preview::begin();
        tab = page;
        menu_y = -1;
        scroll = scroll_target = 0;
        opened_at = tab_at = past;
        preview::mouse_x = preview::mouse_y = -1;
        draw_board(reinterpret_cast<ov::Paint *>(1), in, 0.016f);
        preview::save(dir / file);
        g_ov.scale = was_scale;
        g_ov.waiting_year = was_waiting;
        preview::W = 1920;
        preview::H = 1080;
    };
    hub_shot(P_DRIVERS, 1280, 720, 1.0f, false, "hub_720_drivers.svg");
    hub_shot(P_RUMOURS, 1280, 720, 1.0f, false, "hub_720_rumours.svg");
    hub_shot(P_STANDINGS, 1280, 720, 1.0f, false, "hub_720_standings.svg");
    hub_shot(P_DRIVERS, 1920, 1080, 1.12f, false, "hub_large_drivers.svg");
    hub_shot(P_STANDINGS, 1920, 1080, 1.12f, false, "hub_large_standings.svg");
    hub_shot(P_PADDOCK, 1920, 1080, 1.0f, true, "hub_waiting_year.svg");
    hub_shot(P_PADDOCK, 1280, 720, 1.0f, true, "hub_720_waiting_year.svg");
    if (argc > 5 && std::string(argv[5]) == "full") {
        auto hub = [&](int page, const std::string &file, float w = 1920, float h = 1080, float scale = 1.0f) {
            float at = 0;
            for (int part = 0; part < 12; ++part) {
                preview::W = w;
                preview::H = h;
                float was = g_ov.scale;
                g_ov.scale = scale;
                preview::begin();
                tab = page;
                menu_y = -1;
                scroll = scroll_target = at;
                opened_at = tab_at = past;
                preview::mouse_x = preview::mouse_y = -1;
                draw_board(reinterpret_cast<ov::Paint *>(1), in, 0.016f);
                g_ov.scale = was;
                preview::save(dir / (file + (part ? "_" + std::to_string(part) : "") + ".svg"));
                float room = h * 0.6f; // less than the visible content, so every line shows whole once
                if (at + h * 0.75f >= content_h)
                    break;
                at += room;
            }
            preview::W = 1920;
            preview::H = 1080;
        };
        auto cycle = [](auto &list, auto &&set) {
            int i = 0;
            for (auto &x : list)
                set(x, i++);
        };
        const char *kinds[] = {"rumour", "talks", "official", "retirement", "sacking", "collapse", "pressure", "player", "press", "standin", "staff",
                               "clause", "feud", "talents", "f2", "grid", "deadline", "domino", "refusal", "wants_out", "strategy", "awards", "media",
                               "scout", "number", "swap", "sponsor", "principal", "farewell", "academy", "reserve", "market"};
        const char *moves[] = {"transfer", "renewal", "promotion", "comeback", "retirement", "sacked", "replaced", "promoted", "demoted", "left"};
        const char *plans[] = {"title", "rebuild", "youth", "survival", "contend"};
        const char *traits[] = {"ambition", "loyalty", "money"};
        for (int i = 0; i < kPageCount; ++i) // the pages as they are, to the foot
            hub(i, "y_hub_" + std::to_string(i));
        OverlayData plain = g_ov;
        cycle(g_ov.news, [&](UiNews &x, int i) { x.kind = kinds[i % std::size(kinds)]; x.unread = true; });
        cycle(g_ov.history, [&](UiMove &x, int i) { x.kind = moves[i % std::size(moves)]; });
        while (g_ov.moves_year.size() < 10 && !g_ov.history.empty())
            g_ov.moves_year.push_back(g_ov.history[g_ov.moves_year.size() % g_ov.history.size()]);
        cycle(g_ov.moves_year, [&](UiMove &x, int i) { x.kind = moves[i % std::size(moves)]; });
        cycle(g_ov.deals, [&](UiDeal &x, int i) { x.kind = moves[i % 4]; });
        for (std::vector<UiTeam> *list : {&g_ov.teams, &g_ov.grid})
            cycle(*list, [&](UiTeam &x, int i) { x.strategy = plans[i % std::size(plans)]; x.td_rating = 55.0f + 9.0f * static_cast<float>(i % 5); });
        cycle(g_ov.grid, [&](UiTeam &x, int i) {
            for (int s = 0; s < 2; ++s) {
                x.seat[s].game = (i + s) % 3 == 0 ? -1 : (i + s) % 3 == 1 ? 0 : 2;
                x.seat[s].fresh = (i + s) % 2 == 0;
                if (x.seat[s].player)
                    x.seat[s].renew = true;
            }
        });
        if (g_ov.grid.size() > 2)
            g_ov.grid[1].seat[1] = {};
        cycle(g_ov.drivers, [&](UiDriver &x, int i) {
            x.pressure = i % 4 == 0;
            x.clause = i % 4 <= 1;
            x.feud = i % 4 == 2;
            x.trait = traits[i % 3];
        });
        cycle(g_ov.free_agents, [&](UiDriver &x, int i) {
            x.role = i % 4 == 0 ? "reserve" : i % 4 == 1 ? "academy" : i % 4 == 2 ? "away" : "";
            x.role_code = i % 4 == 2 ? ss::text::series_code(g_ov.lang, "formula_e") : i % 4 < 2 ? "FER" : "";
            x.role_col = 0xE8002D;
            x.trait = i % 4 == 3 ? traits[i % 3] : "";
            if (i % 5 == 4)
                x.last_team.clear();
            x.kind = i % 5 == 4 ? (i % 2 ? "f2" : "legend") : x.kind;
        });
        cycle(g_ov.scout, [&](UiScout &x, int i) {
            x.status = i % 3 == 0 ? "free" : i % 3 == 1 ? "expiring" : "f2";
            x.interest = i % 3;
            x.trait = traits[i % 3];
        });
        cycle(g_ov.audit.teams, [&](UiAuditTeam &x, int i) {
            for (int s = 0; s < 2; ++s) {
                x.seat[s].state = (i * 2 + s) % 6;
                x.seat[s].game = "Andrea Kimi Antonelli";
            }
        });
        g_ov.audit.read = false;
        cycle(g_ov.standings, [&](UiStanding &x, int i) { x.wins = 10 + i; x.podiums = 10 + i; });
        cycle(g_ov.future.suitors, [&](UiSuitor &x, int i) { x.status = i == 0 ? "own" : i % 3 == 0 ? "keen" : i % 3 == 1 ? "watching" : "cold"; x.open = i % 2; });
        cycle(g_ov.future.followed, [&](UiFollowed &x, int i) {
            x.has_delta = true;
            x.coming = "Andrea Kimi Antonelli";
            x.seat[0].state = i % 2 ? 1 : 2;
            x.seat[0].to = i % 2 ? "" : "Red Bull Racing";
            x.seat[1].state = i % 2 ? 2 : 3;
            x.seat[1].to.clear();
        });
        g_at_hq = true;
        for (int i = 0; i < kPageCount; ++i) {
            g_rebuild_armed = i % 2 == 1;
            hub(i, "x_hub_" + std::to_string(i));
        }
        hub(P_AUDIT, "x_small_audit", 1280, 720);
        for (int page : {P_PADDOCK, P_FUTURE, P_GRID, P_DEALS, P_SCOUT, P_FREE, P_CONTRACTS, P_DRIVERS})
            hub(page, "x_large_" + std::to_string(page), 1920, 1080, 1.12f);
        // your word, your team's mood, My Team against the rest, a season that's final
        for (int v = 0; v < 4; ++v) {
            g_ov.future.loyalty = v % 2 ? 1 : -1;
            g_ov.loyalty = v - 1;
            g_ov.future.comfort = v == 0 ? 2 : v == 1 ? 1 : v == 2 ? -1 : -2;
            g_ov.future.push = true;
            g_ov.future.own_team = v >= 2;
            g_ov.future.own_rank = 11;
            g_ov.future.own_points = 112;
            g_ov.future.ahead = v == 2 ? "" : "Red Bull Racing";
            g_ov.future.behind = "Aston Martin";
            hub(P_FUTURE, "x_future_" + std::to_string(v));
            hub(P_PADDOCK, "x_paddock_" + std::to_string(v));
        }
        for (int s = 0; s < 6; ++s) { // the header's status, one by one
            g_ov.waiting_year = s == 0;
            g_ov.open_seats = s == 1 ? 3 : 0;
            g_ov.finalised = s == 2 || s == 3;
            g_ov.real = s == 3 || s == 4;
            g_ov.deadline = s == 5 ? 1 : 0;
            hub(P_PADDOCK, "x_status_" + std::to_string(s));
            hub(P_PADDOCK, "x_status_720_" + std::to_string(s), 1280, 720);
        }
        g_ov.waiting_year = g_ov.finalised = g_ov.real = false;
        g_ov.deadline = plain.deadline;
        // every order and filter of the tables
        for (int page : {P_RUMOURS, P_DRIVERS, P_FREE, P_SCOUT})
            for (int s = 0; s < 5; ++s) {
                preview::begin();
                tab = page;
                scroll = scroll_target = 0;
                opened_at = tab_at = past;
                ui4::sort_key = s % (page == P_RUMOURS ? 3 : page == P_FREE ? 4 : 5);
                ui4::filter = page == P_RUMOURS ? "" : s < 3 ? "trait:" + std::string(traits[s]) : "";
                draw_board(reinterpret_cast<ov::Paint *>(1), in, 0.016f);
                ui4::filter.clear();
                preview::save(dir / ("x_sort_" + std::to_string(page) + "_" + std::to_string(s) + ".svg"));
                ui4::sort_key = 0;
            }
        // the cards with every flag
        for (int v = 0; v < 6 && !g_ov.cards.empty(); ++v) {
            UiDriverCard &c = *std::max_element(g_ov.cards.begin(), g_ov.cards.end(), [](const UiDriverCard &a, const UiDriverCard &b) { return a.value < b.value; });
            c.nat = v % 2 ? "uae" : "switzerland";
            c.clause = v < 3 ? 5 : 0;
            c.wants_out = c.pressure = c.feud = v < 3;
            c.backing = 25;
            c.seasons = v ? 12 : 1;
            c.role = v < 3 ? "" : v == 3 ? "reserve" : v == 4 ? "academy" : "away";
            c.role_team = v == 5 ? ss::text::series_code(g_ov.lang, "formula_e") : "Red Bull Racing";
            if (v >= 3) {
                c.team.clear();
                c.code.clear();
                c.kind = v == 3 ? "legend" : v == 4 ? "f2" : "f1";
            }
            c.c_starts = 410, c.c_wins = 106, c.c_podiums = 203, c.c_titles = 7, c.c_teams = 5;
            c.t_on = true;
            c.t_rounds = v == 1 ? 0 : 20;
            c.t_overtakes = 104, c.t_incidents = 12, c.t_failures = 11;
            c.awards.clear();
            if (v % 2)
                for (const char *key : {"champion", "constructors", "rookie", "overachiever", "improved"})
                    c.awards.push_back(ss::text::award_title(g_ov.lang, key) + " 2026");
            c.contract = v == 4 ? 0 : c.contract;
            if (v == 2)
                c.path.clear();
            c.rating[4] = v % 2 ? 90.0f : 0.0f;
            preview::begin();
            tab = P_DRIVERS;
            scroll = scroll_target = 0;
            opened_at = tab_at = past;
            ui4::open_card(ui4::K_DRIVER, c.id);
            ui4::modal_at = past;
            draw_board(reinterpret_cast<ov::Paint *>(1), in, 0.016f);
            preview::save(dir / ("x_card_" + std::to_string(v) + ".svg"));
            ui4::modal = 0;
            ui4::modal_back.clear();
        }
        // every kind of banner, and the smaller overlays with every plan
        for (size_t i = 0; i < std::size(kinds); ++i) {
            ss::NewsItem b = n;
            b.kind = kinds[i];
            g_ov.banners.clear();
            for (int more = 0; more < 3; ++more)
                g_ov.banners.push_back(b);
            banner_on = false;
            draw_banner(reinterpret_cast<ov::Paint *>(1));
            banner_at = Clock::now() - std::chrono::milliseconds(2500);
            preview::begin();
            draw_banner(reinterpret_cast<ov::Paint *>(1));
            preview::save(dir / ("x_banner_" + std::string(kinds[i]) + ".svg"));
        }
        auto overlay = [&](const std::string &file, auto &&draw) {
            preview::begin();
            draw();
            preview::save(dir / file);
        };
        for (size_t i = 0; i < std::size(plans); ++i) {
            for (UiTeam &t : g_ov.teams)
                t.strategy = plans[i];
            ovl::alert = {"Ferrari", "FER", 0xE8002D, 72};
            ovl::alert_at = Clock::now() - std::chrono::milliseconds(1500);
            overlay("x_alert_" + std::to_string(i) + ".svg", [&] { draw_alert(reinterpret_cast<ov::Paint *>(1)); });
            g_ov.cover_pending = 2027;
            ovl::at = Clock::now() - std::chrono::seconds(6);
            overlay("x_cover_" + std::to_string(i) + ".svg", [&] { draw_cover(reinterpret_cast<ov::Paint *>(1), in); });
        }
        for (int v = 0; v < 5; ++v) { // each award handed out: five in a row
            g_ov.awards.clear();
            for (const char *key : {"improved", "overachiever", "rookie", "constructors", "champion"})
                g_ov.awards.push_back({g_ov.year, key, "Andrea Kimi Antonelli", ss::text::award_detail(g_ov.lang, key, 372, 11, 6.2f)});
            g_ov.awards_pending = g_ov.year;
            ovl::at = Clock::now() - std::chrono::milliseconds(2500 + 2200 * v);
            overlay("x_awards_" + std::to_string(v) + ".svg", [&] { draw_awards(reinterpret_cast<ov::Paint *>(1), in); });
        }
        for (int left = 0; left < 3; ++left) {
            g_ov.deadline = left;
            g_ov.finalised = false;
            g_ov.unread = 99;
            ui4::widget_at = Clock::now() - std::chrono::seconds(2);
            overlay("x_widget_" + std::to_string(left) + ".svg", [&] { draw_widget(reinterpret_cast<ov::Paint *>(1)); });
            g_ov.report.delta = left ? 0.0f : 1.2f;
            g_ov.report.lead_id = left;
            ovl::at = Clock::now() - std::chrono::milliseconds(2500);
            overlay("x_report_" + std::to_string(left) + ".svg", [&] { draw_report(reinterpret_cast<ov::Paint *>(1)); });
        }
        // the pages with nothing to show yet
        {
            OverlayData none;
            none.lang = plain.lang;
            none.year = plain.year;
            none.rounds = plain.rounds;
            none.version = plain.version + 1000;
            g_ov = none;
            for (int i = 0; i < kPageCount; ++i)
                hub(i, "x_empty_" + std::to_string(i));
        }
        g_ov = plain;
    }
    if (!preview::no_glyph.empty()) {
        std::printf("letters the bundled font lacks (the built-in one draws them, or '?'):");
        for (uint32_t c : preview::no_glyph)
            std::printf(" U+%04X", c);
        std::printf("\n");
    }
    std::printf("wrote %d hub pages and the banner to %s\n", kPageCount, dir.string().c_str());
    return 0;
}
