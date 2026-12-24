// 1.3.0: a story told on screen as a band: the driver's letters on the side he leaves, the headline on the side he goes to.
// Included by overlays.inl after place.inl; paint thread only.

namespace band {
using namespace look;
using Clock = std::chrono::steady_clock;

v13::UiBand now;
Clock::time_point at;
float hold = 7.0f; // set when it starts: one that comes meanwhile doesn't cut it short

void start(v13::UiBand &&b, size_t waiting)
{
    now = std::move(b);
    at = Clock::now();
    hold = waiting ? 5.0f : 7.0f;
}

// false when its time is over
bool draw(ov::Paint *p)
{
    const float t = place::secs(at);
    float in = 0;
    if (!place::time(t, hold, in))
        return false;
    const Stage s(p);
    // small: a stand-in, told in a line
    const float kH = now.compact ? 150.0f : 250.0f, kW13 = now.compact ? 1010.0f : 1310.0f, kSeam = now.compact ? 262.0f : 368.0f;
    const place::Corner c = place::corner();
    const place::Box box(s, kW13, kH, true, c);
    const float y = box.y, foot = y + kH;
    // it comes in from its edge, and the line between the teams a moment behind
    ov::push_translate(p, (c.right ? 1 : -1) * (1 - in) * (kW13 + 120), 0);
    const float x = box.x, seam_x = x + kSeam - (ui::g_lite ? 0.0f : (1 - ui::ease_out((t - 0.12f) / place::kIn)) * kSeam * 0.7f);
    const uint32_t from = ui::rgb(under_white(now.from ? now.from : 0x34363B, 0.30f)), to = ui::rgb(under_white(now.to ? now.to : 0x17181A, 0.17f));
    const float l = c.right ? x : x - 120, r = c.right ? x + kW13 + 120 : x + kW13;
    ui::shadow(p, l, y, r - l + 20, kH, 1, 1.6f);
    {
        Lean lean(p, foot);
        ov::gradient(p, seam_x, y, r - seam_x, kH, to, ui::shade(to, 0.38f), true);
        ov::gradient(p, l, y, seam_x - l, kH, ui::shade(from, 0.35f), from, true);
        ov::rect(p, c.right ? l - 22 : r - 22, y, 22, kH, kRed);
    }
    seam(s, seam_x, foot, y, foot, now.compact ? 12.0f : 18.0f);
    const float big = now.compact ? 112.0f : 184.0f, room = kSeam - 98;
    const float full = ui::text_w(p, giant(big), now.letters), size = full > room ? big * room / full : big;
    letters(s, x + (kSeam + 24) / 2, y + kH / 2, size, now.letters, kWhite, status_solid(now.status), from);
    const float tx = x + kSeam + (now.compact ? 72.0f : 102.0f), w = kW13 - (tx - x) - 56;
    const float ky = now.compact ? 36.0f : 44.0f;
    status_mark(s, tx + 13, y + ky, 13, now.status, kWhite, to);
    put(s, tx + 38, y + ky, body(26, kWhite, kLeft, true), now.kicker, w - 38);
    if (now.compact) {
        put(s, tx, y + 94, head(62), now.title, w, 38);
    } else {
        put(s, tx, y + 112, head(88), now.title, w, 50);
        put(s, tx, y + 182, body(26), now.text, w - 24);
    }
    ov::pop_transform(p);
    return true;
}

} // namespace band
