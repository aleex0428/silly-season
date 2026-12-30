// What comes on screen outside the F7 panel, and paint(): one thing at a time, the most important first (v13/shows.inl),
// only at Team HQ and never while the panel is open. The full-screen moments take the keys; the rest leave them to the
// game. Included by kit.inl, after the panel; paint thread only.

namespace ovl {
using Clock = std::chrono::steady_clock;

// what is on screen now
enum class Show { none, awards, book, cover, summary, press, band, yours, story, strip, interest, report, before };
Show current = Show::none;
Clock::time_point at; // since when

ss::NewsItem story; // a story in the strip, or about him
UiStrip strip;
UiAlert alert;
v13::UiCall told; // 1.4.0: what the story about him says, when it is about his offers or his boss
std::pair<bool, int> opened_in{false, 0}; // where the F7 panel was opened: in a session, and which one (g_sessions)
int press_shown = 0;   // the press question already shown on screen (its id)
int report_shown = 0;  // the race report already shown (its id)
int awards_local = 0;  // the season whose ceremony this session showed (until the flow thread saves it)
int cover_local = 0;
int book_local = 0; // 1.4.2
int press_answered = -1; // the answer just picked on screen (shown for a moment)
Clock::time_point press_answered_at;
int generation_seen = -1; // 1.1.3: the career generation (g_ov_generation) the remembered state belongs to

// it covers the screen and has the keys
bool full() { return current == Show::awards || current == Show::book || current == Show::cover || current == Show::summary; }

// the team of a story (by id), from this season's teams
const UiTeam *team_by_id(const std::string &id)
{
    if (id.empty())
        return nullptr;
    for (const UiTeam &t : g_ov.teams)
        if (t.id == id)
            return &t;
    return nullptr;
}

bool skip_pressed(const ov::Input &in)
{
    return in.key_pressed(VK_ESCAPE) || in.key_pressed(VK_RETURN) || in.pad_hit(ov::pad::a) || in.pad_hit(ov::pad::b) || in.clicked();
}
} // namespace ovl

// 1.1.4: what drawing the F7 panel costs on the render thread (the addon's layout plus the core taking every draw
// call), section by section; one "paint:" line each time the panel closes (tools/swperf.py reads it)
namespace paint_cost {
struct Acc {
    int frames = 0;
    double sum = 0, worst = 0;
    void add(double ms)
    {
        ++frames;
        sum += ms;
        worst = std::max(worst, ms);
    }
};
std::array<Acc, board::kCount + 1> sections{}; // the last: the bell
Acc all;

void add(int section, double ms)
{
    all.add(ms);
    sections[static_cast<size_t>(std::clamp(section, 0, board::kBell))].add(ms);
}

void report()
{
    if (all.frames >= 10) {
        std::string parts;
        for (int i = 0; i <= board::kBell; ++i) {
            const Acc &a = sections[static_cast<size_t>(i)];
            if (!a.frames)
                continue;
            char b[96];
            std::snprintf(b, sizeof b, "%s%s %.2f/%.2f", parts.empty() ? "" : ", ", i < board::kCount ? board::section_en[i] : "Bell", a.sum / a.frames, a.worst);
            parts += b;
        }
        swofty::log("[silly-season] paint: panel %d frame(s), mean %.2f ms, worst %.2f ms (%s)", all.frames,
                    all.sum / all.frames, all.worst, parts.c_str());
    }
    sections = {};
    all = Acc{};
}
} // namespace paint_cost

// The keyboard, while the panel or a full-screen moment has it. The core keeps key presses from the game only while we
// hold the focus: given back with the closing Esc (or Enter) still down, the game took the rest of that press as its own
// Back. So it goes back one frame after the key comes up. A key whose release never comes (Alt+Tab) holds it kMaxWait at
// most. A gamepad's buttons are the core's to keep (hold_pads), also the one that closed us, until it comes up.
namespace keyboard {
constexpr auto kMaxWait = std::chrono::milliseconds(2500);
bool closing = false; // closed, waiting for the key to come up
bool up = false;      // it was up on the last frame
std::chrono::steady_clock::time_point closed_at;

void take()
{
    closing = false;
    ov::focus(true);
    ov::hold_pads(true); // 1.3.0 (launcher 1.13.18): the pad too; before that its buttons reach the game
}

void give_back()
{
    closing = false;
    ov::focus(false);
}

// down now, or a tap that began and ended within this frame
bool close_key_down(const ov::Input &in)
{
    return in.key_down(VK_ESCAPE) || in.key_down(VK_RETURN) || in.key_pressed(VK_ESCAPE) || in.key_pressed(VK_RETURN);
}

// what had the keyboard closed on this frame
void release(const ov::Input &in)
{
    if (!close_key_down(in)) {
        give_back();
        return;
    }
    closing = true;
    up = false;
    closed_at = std::chrono::steady_clock::now();
}

// every frame, before anything can take the keyboard again
void tick(const ov::Input &in)
{
    if (!closing)
        return;
    bool down = close_key_down(in); // down again before the keyboard went back: that press is kept as well
    if ((up && !down) || std::chrono::steady_clock::now() - closed_at > kMaxWait)
        give_back();
    else
        up = !down;
}
} // namespace keyboard

#include "v13/place.inl"
#include "v13/band.inl"
#include "v13/shows.inl"
#include "v13/onscreen.inl"

// render thread: every remembered thing of the overlays, as when the addon loaded
void reset_paint_state()
{
    ovl::current = ovl::Show::none;
    ovl::press_shown = ovl::report_shown = ovl::awards_local = ovl::cover_local = ovl::book_local = 0;
    ovl::press_answered = -1;
    ui4::reveal_on = ui4::reveal_manual = false;
    ui4::modal = 0;
    ui4::modal_back.clear();
    ui4::widget_hq = false;
    ui4::widget_unread = -1;
    board::reset();
    shows::reset();
    g_board_open = false;
    keyboard::give_back();
}

void paint(ov::Paint *p, void *)
{
    using ovl::Show;
    static ovl::Clock::time_point last_frame;
    const auto now = ovl::Clock::now();
    const float dt = last_frame.time_since_epoch().count() ? std::clamp(std::chrono::duration<float>(now - last_frame).count(), 0.0f, 0.1f) : 0.016f;
    last_frame = now;
    const ov::Input in = ov::input(p);
    const int sessions = g_sessions.load();
    const bool hq = g_at_hq.load(); // read before the data: it turns on once this visit's is there
    adopt_overlay(); // 1.1.4: the newest data, then no lock while drawing
    if (int gen = g_ov_generation.load(); gen != ovl::generation_seen) {
        ovl::generation_seen = gen;
        board::generation = gen;
        reset_paint_state();
    }
    shows::visit.arrive(g_ov.stamp, sessions);
    keyboard::tick(in);
    ui::g_lite = !g_ov.effects;
    const bool usable = g_ov.career && g_ov.enabled && !g_in_session.load();
    // 1.1.3: the F7 panel also opens while a session is paused (the pause menu), and closes when the game runs again.
    // The rest still waits for Team HQ. On a core without the pause query, view::paused() is false.
    bool panel_ok = (g_ov.career || g_ov.no_market) && g_ov.enabled && (!g_in_session.load() || swofty::view::paused());
    bool open = g_board_open.load();
    // 1.3.0: the panel belongs to the session (or the menus) it was opened in: a restart, or leaving from the pause menu,
    // closes it too. The pause may still be held then, or already mean nothing
    const std::pair<bool, int> where{g_in_session.load(), sessions};
    if (open && where != ovl::opened_in)
        panel_ok = false;

    // next season's grid, team by team: once it's final, or again from the Grid page
    if (ui4::reveal_on) {
        if (!usable || !onscreen::reveal(p, in)) {
            ui4::reveal_on = false;
            keyboard::release(in);
            if (!ui4::reveal_manual) {
                g_reveal_done = g_ov.year;
                g_ov.reveal_pending = false;
            }
        }
        g_board_open = false;
        return;
    }
    bool toggle = in.key_pressed(panel_key_vk()) || (in.pad_held(ov::pad::back) && in.pad_hit(ov::pad::y));
    if (g_open_request.exchange(false) && !open)
        toggle = true;
    // it closes the card or the search first, or leaves the choice of an improvement
    const bool back = (in.key_pressed(VK_ESCAPE) || in.pad_hit(ov::pad::b)) && !ui4::modal && !(open && board::inside_page());
    if (open && (!panel_ok || toggle || back)) {
        open = false;
        paint_cost::report();
        keyboard::release(in);
        ui4::modal = 0;
        ui4::modal_back.clear();
    } else if (!open && panel_ok && toggle && !ovl::full()) {
        open = true;
        ovl::opened_in = where;
        keyboard::take();
        board::opened();
        // straight to what is on screen
        if (ovl::current == Show::report && g_ov.report.lead_id) {
            board::go(1, 2);
            board::wanted_story = g_ov.report.lead_id;
        } else if (ovl::current == Show::interest) {
            board::mark_story(shows::now.id);
            board::go(2, 0);
        } else if (ovl::current == Show::yours && ovl::told.on()) { // 1.4.0: his offers and his boss
            const int offer = ovl::told.offer;
            board::mark_story(shows::now.id);
            if (offer && g_ov.offers.with(offer))
                board::open_offer(offer);
            else if (ovl::told.page == 1) // 1.4.2
                board::go_page(board::kAgent);
            else if (ovl::told.page == 2)
                board::go_page(board::kNext);
            else
                board::go(2, 0);
        } else if (ovl::current == Show::press && g_ov.press_pending) {
            board::go_page(board::kPress);
        } else if (shows::telling()) {
            board::open_bell(shows::now.id);
        } else if (!g_ov.waiting_year && !g_ov.no_market && g_guide_waits.exchange(false)) { // 1.4.5: once, for who is new
            board::go(0, 0);
            board::open_list(board::Choosing::guide);
            board::choosing.first = true;
            g_guide_shown = true;
        }
        shows::stop(); // the panel has it now
        g_seen_request = true;
    }
    g_board_open = open;
    if (open) {
        const int section = board::section;
        board::draw(p, in, dt);
        paint_cost::add(section, std::chrono::duration<double, std::milli>(ovl::Clock::now() - now).count());
        if (ui4::reveal_on) { // the Grid page's button: the panel makes way for the reveal
            g_board_open = false;
            ui4::modal = 0;
            ui4::modal_back.clear();
        }
        return;
    }
    if (!usable || g_ov.waiting_year) { // 1.1.3: nothing from the baseline's market while the real year is unknown
        if (ovl::full())
            keyboard::release(in);
        ovl::current = Show::none;
        return;
    }
    if (ovl::current == Show::none && hq)
        shows::next();
    bool alive = true;
    switch (ovl::current) {
    case Show::awards:
        alive = onscreen::awards(p, in);
        if (!alive)
            g_awards_done = ovl::awards_local;
        break;
    case Show::book:
        alive = onscreen::book(p, in);
        if (!alive)
            g_book_done = ovl::book_local;
        break;
    case Show::cover:
        alive = onscreen::cover(p, in);
        if (!alive)
            g_cover_done = ovl::cover_local;
        break;
    case Show::summary: alive = onscreen::summary(p, in); break;
    case Show::press: alive = onscreen::press(p, in); break;
    case Show::band: alive = band::draw(p); break;
    case Show::yours: alive = onscreen::yours(p, in); break;
    case Show::story: alive = onscreen::story(p); break;
    case Show::strip: alive = onscreen::deadline(p); break;
    case Show::interest: alive = onscreen::interest(p); break;
    case Show::report: alive = onscreen::report(p); break;
    case Show::before: alive = onscreen::before(p); break;
    case Show::none: break;
    }
    if (!alive) {
        if (ovl::full())
            keyboard::release(in);
        ovl::current = Show::none;
    }

    // the Team HQ card: when the player arrives, and when news comes in, with nothing else on screen
    if (hq && (!ui4::widget_hq || (ui4::widget_unread >= 0 && g_ov.unread > ui4::widget_unread)))
        ui4::widget_at = now;
    ui4::widget_hq = hq;
    ui4::widget_unread = g_ov.unread;
    if (hq && g_ov.hq_widget && g_ov.screen_level >= 0 && ovl::current == Show::none)
        onscreen::widget(p);
}
