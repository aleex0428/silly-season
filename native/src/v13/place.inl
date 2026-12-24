// 1.3.0: where what comes on screen by itself stands: the corner and the size the player chose, never over the game's own
// buttons (its tabs along the top, "Menu" and "Info" at the bottom right). Included by overlays.inl; paint thread only.

namespace place {
using namespace look;

constexpr float kTopLine = 190, kFootLine = 984; // the game's tabs end above the first, its buttons start below the second

struct Corner {
    bool right = false, top = false;
    float size = 1;
};
Corner corner()
{
    const int c = g_ov.corner; // 0 bottom left, 1 bottom right, 2 top right
    return {c > 0, c == 2, g_ov.overlay_size == 0 ? 0.85f : g_ov.overlay_size == 2 ? 1.15f : 1.0f};
}

// a box of w x h on the canvas, scaled from its corner: draw it at (x, y). edge: it touches the side of the screen
struct Box {
    const Stage &s;
    float x, y;
    bool right;
    Box(const Stage &stage, float w, float h, bool edge, const Corner &c)
        : s(stage), right(c.right)
    {
        const float side = edge ? 0.0f : kMargin, ax = c.right ? s.right() - side : s.left() + side, ay = c.top ? kTopLine : kFootLine;
        x = c.right ? ax - w : ax;
        y = c.top ? ay : ay - h;
        const float m[6] = {c.size, 0, 0, c.size, ax * (1 - c.size), ay * (1 - c.size)};
        ov::push_transform(s.p, m);
    }
    ~Box() { ov::pop_transform(s.p); }
    Box(const Box &) = delete;
    Box &operator=(const Box &) = delete;
};

// how far in it is: 0 out of the screen, 1 in its place. hold: the seconds it stays; false when its time is over
constexpr float kIn = 0.45f, kOut = 0.35f;
bool time(float t, float hold, float &in)
{
    if (t > kIn + hold + kOut)
        return false;
    in = ui::g_lite ? 1.0f : ui::ease_out(t / kIn) * (1 - ui::ease_out((t - kIn - hold) / kOut));
    return true;
}
float secs(std::chrono::steady_clock::time_point at) { return std::chrono::duration<float>(std::chrono::steady_clock::now() - at).count(); }

} // namespace place
