// Draws the F7 panel and what comes on screen by itself, on the host, into SVG files, with a market the engine plays for a
// few rounds. The core's overlay is replaced by a small SVG writer, so the layout can be checked without the game. Text
// widths are the bundled letters' own advances. Each <text> carries its width (data-w).
//
//   overlay_preview.exe <data/baseline.json> <out dir> [en|es|any code with a data/lang/<code>.json] [rounds]
//                                               every page, card and overlay, and every text of the market (texts.txt)
//   overlay_preview.exe <data/baseline.json> home <lang> <rounds> <out dir>   the same without the texts
//   overlay_preview.exe <data/baseline.json> v13 <out dir>                    the pieces of the look, at several sizes
//   overlay_preview.exe <data/baseline.json> bench [lang] [rounds]            what drawing each one costs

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
    float cap = 0, base = 0; // in ems: the capitals' height, and where the core puts the foot of the letters in their line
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
        std::unordered_map<uint32_t, uint32_t> glyph;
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
                    glyph[c] = g;
                }
            }
        }
        if (adv.empty() || em <= 0 || !at.count("glyf") || !at.count("loca"))
            return !adv.empty() && em > 0;
        // as the core's hud_ttf.hpp measures a font: a letter it lacks counts as the empty box every font has
        auto box = [&](uint32_t c, size_t field) {
            const uint32_t g = glyph.count(c) ? glyph[c] : 0;
            const size_t from = u16(at["head"] + 50) ? u32(at["loca"] + 4 * g) : 2 * u16(at["loca"] + 2 * g);
            return static_cast<float>(static_cast<int16_t>(u16(at["glyf"] + from + field))) / em;
        };
        cap = box('H', 8);
        float below = -1;
        for (uint32_t c : {'g', 'j', 'p', 'q', 'y'})
            below = std::max(below, -box(c, 4));
        base = (1 - cap - below) / 2 + cap;
        return true;
    }
};
// a font the addon loads, as the preview knows it: its advances, what the SVG calls it, and where its letters stand in
// their line (the core centres the capitals and the descenders in the box; the launcher's own font keeps its 0.80)
struct Face {
    std::string id, family, file;
    int weight = 600;
    float base = 0.80f;
    Ttf ttf;
};
std::vector<Face> faces;
const Face *face_of(const char *id)
{
    if (id && *id)
        for (const Face &f : faces)
            if (f.id == id)
                return &f;
    return nullptr;
}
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

float line_w(std::string_view s, float px, float tracking, bool own_font, const Face *face = nullptr)
{
    float w = 0;
    auto cps = codepoints(s);
    for (uint32_t c : cps) {
        if (own_font) {
            const Ttf &ttf = face->ttf;
            auto it = ttf.adv.find(c);
            if (it == ttf.adv.end())
                no_glyph.insert(c); // the built-in font draws it
            w += (it == ttf.adv.end() ? char_w(c) : it->second) * px + tracking;
            continue;
        }
        w += char_w(other_language && c >= 0xC0 && c <= 0xDE ? 'A' : c >= 0xC0 && c < 0x180 ? 'a' : c) * px + tracking;
    }
    return w;
}

std::vector<std::string> wrap(std::string_view s, float px, float tracking, float max_w, bool own_font, const Face *face = nullptr)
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
                if (!line.empty() && line_w(trial, px, tracking, own_font, face) > max_w) {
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
// the scale of the transforms pushed now (the core gives an outline's width in screen pixels)
std::vector<float> scales;
float scale_now()
{
    float k = 1;
    for (float s : scales)
        k *= s;
    return k > 0 ? k : 1;
}
void measure_styled(const SwoftyPaint *, const SwoftyTextStyle *s, const char *t, float *w, float *h)
{
    bool own = s->font_id && *s->font_id;
    const Face *face = face_of(s->font_id);
    auto lines = wrap(t, s->px, s->tracking, s->max_width, own, face);
    float mw = 0;
    for (auto &l : lines)
        mw = std::max(mw, line_w(l, s->px, s->tracking, own, face));
    *w = mw;
    *h = s->px + (lines.size() - 1) * s->px * s->line_height;
}
void text_styled(SwoftyPaint *, float x, float y, const SwoftyTextStyle *s, const char *t)
{
    bool own = s->font_id && *s->font_id;
    const Face *face = face_of(s->font_id);
    auto lines = wrap(t, s->px, s->tracking, s->max_width, own, face);
    float h = s->px + (lines.size() - 1) * s->px * s->line_height;
    uint32_t ha = s->align & 0x0f, va = s->align & 0xf0;
    float top = va == ov::align::middle ? y - h / 2 : va == ov::align::bottom ? y - h : va == ov::align::baseline ? y - s->px * 0.78f : y;
    const float base = face ? face->base : 0.80f;
    const char *anchor = ha == ov::align::center ? "middle" : ha == ov::align::right ? "end" : "start";
    for (size_t i = 0; i < lines.size(); ++i) {
        char b[260];
        std::snprintf(b, sizeof b,
                      "<text x=\"%.1f\" y=\"%.1f\" font-size=\"%.1f\" letter-spacing=\"%.2f\" text-anchor=\"%s\" ", x,
                      top + i * s->px * s->line_height + s->px * base, s->px, s->tracking, anchor);
        std::string shadow;
        if (s->shadow_rgba & 0xFF) {
            char f[200];
            std::snprintf(f, sizeof f, " style=\"filter: drop-shadow(%.1fpx %.1fpx %.1fpx rgba(%u,%u,%u,%.2f))\"", s->shadow_dx, s->shadow_dy,
                          s->shadow_blur / 2, s->shadow_rgba >> 24, (s->shadow_rgba >> 16) & 0xFF, (s->shadow_rgba >> 8) & 0xFF,
                          (s->shadow_rgba & 0xFF) / 255.0);
            shadow = f;
        }
        if ((s->outline_rgba & 0xFF) && s->outline_px > 0) { // grows outwards from the letter, behind it; its width comes in screen pixels
            char o[160];
            std::snprintf(o, sizeof o, " paint-order=\"stroke\" stroke-width=\"%.2f\" ", 2 * s->outline_px / scale_now());
            shadow += o + col(s->outline_rgba, "stroke");
        }
        char w[200];
        if (face)
            std::snprintf(w, sizeof w, " data-w=\"%.1f\" data-max=\"%.1f\" font-family=\"%s\" font-weight=\"%d\"", line_w(lines[i], s->px, s->tracking, own, face),
                          s->max_width, face->family.c_str(), face->weight);
        else
            std::snprintf(w, sizeof w, " data-w=\"%.1f\" data-max=\"%.1f\"", line_w(lines[i], s->px, s->tracking, own), s->max_width);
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
    scales.push_back(std::sqrt(std::fabs(m[0] * m[3] - m[1] * m[2])));
}
void pop_transform(SwoftyPaint *)
{
    out += "</g>\n";
    scales.pop_back();
}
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
    for (const Face &f : faces)
        out += "<style>@font-face{font-family:'" + f.family + "';font-weight:" + std::to_string(f.weight) + ";src:url('file:///" + fonts_dir + "/" + f.file + "')}</style>\n";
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

#include "samples.inl"
#include "player_samples.inl"
#include "look_sheet.inl"

// 1.1.4: everything the addon draws, again and again: its time per frame and the draw calls it makes (the game's own cost
// per call isn't in it)
static int run_bench(SwoftyApi &api)
{
    using Clock = std::chrono::steady_clock;
    api.overlay = &preview::bench_table;
    const auto past = Clock::now() - std::chrono::seconds(2);
    ov::Input in;
    double all_sum = 0, all_worst = 0;
    int all_n = 0;
    std::printf("\n1080p: page                 mean ms   worst ms   calls  texts\n");
    // a page or a card of the panel, as it stands
    auto measure = [&](const std::string &label) {
        double sum = 0, worst = 0;
        for (int f = 0; f < 230; ++f) {
            const auto t0 = std::chrono::steady_clock::now();
            board::draw(reinterpret_cast<ov::Paint *>(1), in, 0.016f);
            const double t = std::chrono::duration<double, std::milli>(std::chrono::steady_clock::now() - t0).count();
            if (f == 29)
                preview::bench::calls = preview::bench::texts = 0;
            if (f >= 30) {
                sum += t;
                worst = std::max(worst, t);
            }
        }
        std::printf("  %-26s %7.3f  %9.3f  %6ld %6ld\n", label.c_str(), sum / 200, worst, preview::bench::calls / 200, preview::bench::texts / 200);
        all_sum += sum;
        all_n += 200;
        all_worst = std::max(all_worst, worst);
    };
    // everything that comes on screen by itself
    for (int k = 0; k < 14; ++k) {
        const UiShow w = board::sample_show();
        ovl::alert = w.alert, ovl::strip = w.strip, ovl::story = w.story, shows::review = w.story, shows::stakes = g_ov.before;
        band::now = w.band;
        ovl::press_answered = -1;
        double sum = 0, worst = 0;
        preview::bench::calls = preview::bench::texts = 0;
        band::at = ovl::at = Clock::now() - std::chrono::seconds(2);
        for (int f = 0; f < 330; ++f) {
            const auto t0 = std::chrono::steady_clock::now();
            sheet::draw_sample(reinterpret_cast<ov::Paint *>(1), w.kind, in);
            const double t = std::chrono::duration<double, std::milli>(std::chrono::steady_clock::now() - t0).count();
            sum += f >= 30 ? t : 0;
            worst = f >= 30 ? std::max(worst, t) : 0;
        }
        std::printf("  %-26s %7.3f  %9.3f  %6ld %6ld\n", ("on screen: " + std::to_string(k)).c_str(), sum / 300, worst, preview::bench::calls / 330, preview::bench::texts / 330);
    }
    // Home, with each kind of front page
    const v13::UiFront own_front = g_ov.home.front;
    for (int i = 0; i <= board::kSamples; ++i) {
        board::reset();
        board::opened();
        g_ov.home.front = i ? board::sample_front(g_ov.lang, i) : own_front;
        board::front_at = past;
        measure("Home " + std::to_string(i));
    }
    g_ov.home.front = own_front;
    for (int s = 1; s < 6; ++s)
        for (int i = 0; i < board::tabs_in(s).count; ++i) {
            board::reset();
            board::opened();
            board::go(s, i);
            measure(std::string("") + board::tabs_in(s).tabs[i].en);
        }
    // the bell with 500 notifications, and the most that can wait for the screen
    {
        const v13::UiNotices was = g_ov.notices;
        for (int i = 0; g_ov.notices.list.size() < 500 && !was.list.empty(); ++i) {
            v13::UiNotice n = was.list[static_cast<size_t>(i) % was.list.size()];
            n.id = 100000 + i;
            n.ids = {n.id};
            n.round = 1 + i / 20;
            n.unread = i % 3 == 0;
            g_ov.notices.list.push_back(std::move(n));
        }
        g_ov.notices.count();
        board::reset();
        board::opened();
        board::open_bell(0);
        board::looking.all = true;
        measure("the bell, 500");
        g_ov.notices = was;
    }
    board::reset();
    board::open_driver(g_ov.drivers.front().id);
    measure("driver card");
    ui4::modal = 0;
    board::open_team(g_ov.teams.front().id);
    measure("team card");
    ui4::modal = 0;
    ui4::open_search();
    measure("search");
    ui4::modal = 0;
    // 1.4.0: his offers, his boss and the stories
    {
        using namespace player_samples;
        const std::string lang = g_ov.lang.code;
        const ss::State was = g_state;
        auto with = [&](Offers which) {
            g_state = was;
            put(g_state, which);
            put_story(g_state, g_state.player, true);
            put_story(g_state, "charles_leclerc", true);
            update_overlay(settings_in(lang));
            board::reset();
            board::opened();
        };
        with(Offers::three);
        board::go_page(board::kOffers);
        measure("Offers");
        board::focus = board::kAsk;
        board::answering.asking = true;
        measure("Offers, an improvement");
        board::reset();
        board::go_page(board::kOverview);
        measure("Overview, the boss");
        board::reset();
        board::go_page(board::kCareer);
        measure("Career, the story");
        board::reset();
        board::open_driver("charles_leclerc");
        board::other_card_page();
        measure("driver card, Story");
        ui4::modal = 0;
        with(Offers::agreed);
        board::go_page(board::kOffers);
        measure("Offers, agreed");
        with(Offers::closed);
        board::go_page(board::kOffers);
        measure("Offers, all closed");
        const auto t0 = Clock::now();
        for (int i = 0; i < 50; ++i)
            update_overlay(settings_in(lang));
        std::printf("  the panel's data, built: %.2f ms\n", std::chrono::duration<double, std::milli>(Clock::now() - t0).count() / 50);
        g_state = was;
    }
    std::printf("\nthe panel: mean %.3f ms, worst %.3f ms over %d frames\n", all_n ? all_sum / all_n : 0, all_worst, all_n);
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
    {
        // 1.3.0: the new look's letters
        const std::string data = std::string(argv[1]).substr(0, std::string(argv[1]).find_last_of("/\\") + 1);
        preview::fonts_dir = std::filesystem::weakly_canonical(data + "fonts").generic_string();
        for (const look::FontFile &f : look::kFonts) {
            const std::string file = std::string(f.file).substr(std::string(f.file).find_last_of('/') + 1);
            const bool is_head = std::string_view(f.id) == look::kHeadFont, bold = std::string_view(f.id) == look::kBoldFont;
            const bool is_big = std::string_view(f.id) == look::kBigFont;
            preview::Face face{f.id, f.id, file, is_head || is_big ? 900 : bold ? 700 : 500, 0, {}};
            if (!face.ttf.load(data + "fonts/" + file)) {
                std::printf("cannot read %s\n", file.c_str());
                return 2;
            }
            face.base = face.ttf.base;
            // what the look asks for is the middle of the capitals
            if (const float off = (face.base - 0.5f - face.ttf.cap / 2) / (is_big ? look::kBigEm : 1) + (is_big ? look::kBigDrop : look::kDrop); off > 0.01f || off < -0.01f) {
                std::printf("%s: its capitals stand %.3f of their size away from where they are asked for\n", file.c_str(), off);
                return 3;
            }
            preview::faces.push_back(std::move(face));
        }
        g_fonts_ready = true;
    }
    if (std::string(argv[2]) == "v13") {
        sheet::all(argc > 3 ? argv[3] : "v13");
        return 0;
    }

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
    // the bell: some read, some not, and what teams think of him
    ss::notices_start(g_state);
    ss::add_own_notice(g_state, "keen", "mercedes", 82);
    ss::add_own_notice(g_state, "cooled", "williams", 41);
    update_overlay(s);
    std::printf("news %zu, rumours %zu, deals %zu, press %s\n", g_ov.news.size(), g_ov.rumours.size(), g_ov.deals.size(),
                g_ov.press_pending ? "yes" : "no");

    if (std::string(argv[2]) == "player") { // 1.4.0: overlay_preview.exe <baseline> player <lang> <rounds> <dir>
        sheet::player_pages(argc > 5 ? argv[5] : "v13", lang);
        return 0;
    }
    if (std::string(argv[2]) == "next") { // 1.4.2
        sheet::next_pages(argc > 5 ? argv[5] : "v13", lang);
        return 0;
    }
    if (std::string(argv[2]) == "home") {
        sheet::pages(argc > 5 ? argv[5] : "v13", lang);
        return 0;
    }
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
    sheet::pages(dir, lang);
    return 0;
}
