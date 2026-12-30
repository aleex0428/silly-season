// 1.3.0: the new panel's frame: the six sections, the bell, the controls, what is picked and where it leads. The pages
// draw inside it (home.inl, market.inl, future.inl, grid.inl, scouting.inl, cards.inl). Paint
// thread only; included by kit.inl.

namespace board {
using namespace look;
using Clock = std::chrono::steady_clock;

constexpr const char *section_en[] = {"Home", "Market", "Your future", "Grid", "Scouting", "Archive"};
constexpr int kCount = static_cast<int>(std::size(section_en));
constexpr int kBell = kCount; // the notifications: a section of their own, opened from the bell
constexpr float kNavH = 92;

// what can be picked on a page
constexpr int kNothing = -1, kFront = 0, kAction = 1, kNews = 10, kSide = 20;

int section = 0;
int focus = kNothing;
int prefer = kNothing;               // what a page picks when nothing is
bool jumped = false;                  // another page or a card opened on this frame: what is left of this one picks nothing
std::vector<int> trail;               // what was picked under each open card: Esc comes back to it
bool by_keys = false;                // the pick moved with the keys on this frame: a list brings it into view
struct Item {
    int id;
    float x, y, w, h;
};
std::vector<Item> items, items_last; // what this frame and the last one let you pick
bool enter = false;                  // Enter or A on this frame
float mouse_x = -1, mouse_y = -1;    // where the mouse was: it only picks when it moves
bool mouse_known = false;            // false after closing: a still mouse isn't one that moved
int since = -1; // the last story there was the last time the panel opened: what came after is new
Clock::time_point front_at; // the front page's entrance

struct Frame {
    const Stage &s;
    const ov::Input &in; // empty under an open card
    const OverlayData &d;
    float mx, my;
    float dt;
    bool live; // it takes the keys
    bool over(float x, float y, float w, float h) const { return in.x >= 0 && mx >= x && mx < x + w && my >= y && my < y + h; }
    const char *T(const char *en) const { return tr(d.lang, en); }
};

void forget(); // where every list was (below)
void put_away(); // what was open over a page (below)
void open_notices(); // notices.inl
int generation = 0; // the career the panel shows (paint() tells it)

void reset()
{
    section = 0;
    focus = prefer = kNothing;
    trail.clear();
    forget();
    items.clear();
    items_last.clear();
    since = -1;
}

bool about_you(const UiNews &n) { return n.kind == "player" || n.kind == "press" || n.kind == "press_reply"; }

// the panel opens: where it was left, or on Home when there is something new
void opened()
{
    put_away();
    focus = kNothing;
    mouse_known = false;
    front_at = Clock::now();
    since = g_ov.seen_news;
    if ((!g_ov.news.empty() && g_ov.news.front().id > since) || section == kBell)
        section = 0;
    open_notices(); // the ones read last time leave the unread list
}

// the player read these stories (or puts them back as unread): on screen now, and in the career at the next flow tick
void mark_read(const std::vector<int> &ids, bool read)
{
    for (v13::UiNotice &n : g_ov.notices.list)
        if (std::any_of(ids.begin(), ids.end(), [&](int id) { return n.holds(id); }))
            n.unread = !read;
    for (UiNews &n : g_ov.news)
        if (std::find(ids.begin(), ids.end(), n.id) != ids.end())
            n.unread = !read;
    g_ov.notices.count();
    g_ov.unread = g_ov.notices.unread;
    std::lock_guard lock(g_notice_lock);
    g_notice_requests.push_back({generation, read ? NoticeRequest::What::read : NoticeRequest::What::unread, ids});
}
// the whole of a story, by any of its items
void mark_story(int id)
{
    if (const v13::UiNotice *n = g_ov.notices.with(id); n && n->unread)
        mark_read(std::vector<int>(n->ids), true);
}

// ----- picking ------------------------------------------------------------------------------------

struct Spot {
    bool on = false, open = false;
};
// from, to: the heights it can be seen between, for the row of a list
// lean: the box leans as the logo does, around its middle height
Spot spot(const Frame &f, int id, float x, float y, float w, float h, float from = -1e6f, float to = 1e6f, bool lean = false, bool hover = true)
{
    items.push_back({id, x, y, w, h});
    const bool over = f.over(lean ? x - (f.my - y - h / 2) * kLean : x, y, w, h) && f.my >= from && f.my < to;
    const bool moved = mouse_known && (std::fabs(f.mx - mouse_x) > 0.5f || std::fabs(f.my - mouse_y) > 0.5f);
    if (over && ((moved && hover) || f.in.clicked()))
        focus = id;
    return {focus == id, (over && f.in.clicked()) || (enter && focus == id)};
}

// the closest one that way: what lies level with the picked one first
int next_to(const std::vector<Item> &all, int from, int dx, int dy)
{
    const Item *at = nullptr;
    for (const Item &i : all)
        if (i.id == from)
            at = &i;
    if (!at)
        return from;
    int best = from;
    float best_score = 1e9f;
    for (const Item &i : all) {
        if (i.id == from)
            continue;
        const float cx = i.x + i.w / 2 - (at->x + at->w / 2), cy = i.y + i.h / 2 - (at->y + at->h / 2);
        const float along = dx ? cx * static_cast<float>(dx) : cy * static_cast<float>(dy);
        if (along < 2)
            continue;
        const float gap = dx ? std::max({0.0f, i.y - (at->y + at->h), at->y - (i.y + i.h)}) : std::max({0.0f, i.x - (at->x + at->w), at->x - (i.x + i.w)});
        const float ahead = dx ? (dx > 0 ? i.x - (at->x + at->w) : at->x - (i.x + i.w)) : (dy > 0 ? i.y - (at->y + at->h) : at->y - (i.y + i.h));
        if (ahead < -1)
            continue; // beside it, not that way
        const float score = ahead + 4 * gap + 0.02f * (std::fabs(cx) + std::fabs(cy));
        if (score < best_score) {
            best_score = score;
            best = i.id;
        }
    }
    return best;
}

// ----- the frame ----------------------------------------------------------------------------------

void bell(const Stage &s, float cx, float cy, uint32_t col)
{
    const float pts[] = {cx - 13, cy + 7, cx - 9, cy + 2, cx - 9, cy - 5, cx - 7, cy - 10, cx - 3, cy - 13, cx + 3, cy - 13,
                         cx + 7, cy - 10, cx + 9, cy - 5, cx + 9, cy + 2, cx + 13, cy + 7};
    ov::polyline(s.p, pts, 10, 2.6f, col, true);
    ov::line(s.p, cx - 4, cy + 12, cx + 4, cy + 12, 3.4f, col);
}

std::string round_line(const OverlayData &d)
{
    if (d.waiting_year)
        return {};
    return d.round > 0 ? strf(tr(d.lang, "Round %d of %d, %d"), d.round, d.rounds, d.year) : strf(tr(d.lang, "Season %d"), d.year);
}

// what the market is doing now
std::string market_line(const OverlayData &d)
{
    auto T = [&](const char *en) { return std::string(tr(d.lang, en)); };
    return d.waiting_year     ? T("Reading the real season")
           : d.open_seats > 0 ? T("Waiting for the game to confirm it")
           : d.finalised      ? (d.real ? T("Next season's grid is final") : T("Next season's grid is made"))
           : d.real           ? T("It follows the real season")
           : d.deadline       ? (d.deadline == 1 ? T("Deadline day: last race") : T("Deadline day: 2 races left"))
                              : strf(tr(d.lang, "Market open until Round %d"), d.rounds);
}

extern std::array<int, kCount + 1> tab_of; // pages.inl
bool tabbed() { return section > 0 && section < kCount; }
void go(int to_section, int to_tab);
bool go_bell = false; // to the notifications, or back from them

void nav(const Frame &f)
{
    const Stage &s = f.s;
    // at the top of the screen, also of one taller than 16:9
    const float up = s.top(), my = f.my - up;
    ov::push_translate(s.p, 0, up);
    if (section != 0 || ui4::modal || f.d.waiting_year || f.d.no_market) {
        ov::rect(s.p, s.left(), 0, s.right() - s.left(), kNavH, kBar);
    } else {
        ov::gradient(s.p, s.left(), 0, s.right() - s.left(), kNavH + 60, 0x00000080, 0x00000000);
    }
    constexpr float kLogo = 68;
    ui::logo(s.p, kMargin - 0.225f * kLogo, 12, kLogo);
    // the round and the market, and the bell
    float right = kW - kMargin;
    const int unread = f.d.notices.unread, unread_you = f.d.notices.unread_you;
    const bool bell_on = section == kBell && !f.d.no_market && !f.d.waiting_year;
    if (bell_on) {
        const float w = 28 + (unread > 0 ? 12 + std::max(30.0f, ui::text_w(s.p, body(23, kWhite, kCenter, true), unread > 99 ? "99+" : std::to_string(unread)) + 16) : 0);
        ov::rect(s.p, right - w - 24, 0, w + 48, kNavH, kWhite);
    }
    if (unread > 0)
        right -= badge(s, right - std::max(30.0f, ui::text_w(s.p, body(23, kWhite, kCenter, true), unread > 99 ? "99+" : std::to_string(unread)) + 16), 46, unread) + 12;
    bell(s, right - 14, 46, bell_on ? kBlack : kWhite);
    if (f.in.clicked() && f.mx > right - 40 && f.mx < kW - kMargin + 10 && my >= 0 && my < kNavH)
        go_bell = true;
    right -= bell_on ? 76.0f : 52.0f;
    const std::string line1 = round_line(f.d), line2 = market_line(f.d);
    const float line_w = std::max(ui::text_w(s.p, body(23, kWhite, kRight, true), line1), ui::text_w(s.p, body(22, kSoft, kRight), line2));
    put(s, right, 31, body(23, kWhite, kRight, true), line1);
    put(s, right, 60, body(22, 0xFFFFFFD0, kRight), line2, 460);
    // the sections, a size smaller in the languages that need it
    const float x0 = 136, room = right - std::min(line_w, 460.0f) - 30 - x0;
    // his own: what is unread and the offers that wait for his answer, each once
    const int count[kCount] = {0, unread - unread_you, unread_you - f.d.notices.unread_offers + f.d.offers.waiting, 0, 0, 0};
    float size = 38;
    auto width = [&](int i, float z) { return ui::text_w(s.p, head(z), f.T(section_en[i])) + 40 + (count[i] > 0 ? 9 + std::max(30.0f, ui::text_w(s.p, body(23, kWhite, kCenter, true), count[i] > 99 ? "99+" : std::to_string(count[i])) + 16) : 0); };
    for (; size > 26; size -= 2) {
        float all = 12;
        for (int i = 0; i < kCount; ++i)
            all += width(i, size);
        if (all <= room)
            break;
    }
    float x = x0;
    for (int i = 0; i < kCount; ++i) {
        const float w = width(i, size);
        const bool on = i == section && !f.d.no_market, over = f.mx >= x && f.mx < x + w && my >= 0 && my < kNavH && f.in.x >= 0;
        if (on) {
            const float a = lean_x(x, kNavH / 2, 0), b = lean_x(x, kNavH / 2, kNavH), ww = w + 12;
            const float pts[8] = {a, 0, a + ww, 0, b + ww, kNavH, b, kNavH};
            ov::polygon(s.p, pts, 4, kWhite);
            x += 6;
        }
        const float tw = put(s, x + 20, 46, head(size, on ? kBlack : over ? kWhite : 0xFFFFFFC8), f.T(section_en[i]));
        if (count[i] > 0)
            badge(s, x + 20 + tw + 9, 45, count[i]);
        if (over && f.in.clicked() && (!on || ui4::modal)) {
            ui4::modal = 0;
            ui4::modal_back.clear();
            go(i, tab_of[static_cast<size_t>(i)]);
        }
        x += w + (on ? 6 : 0);
    }
    ov::pop_transform(s.p);
}

} // namespace board

#include "pages.inl"
#include "home.inl"
#include "market.inl"
#include "story.inl"
#include "future.inl"
#include "offers.inl"
#include "hand.inl"  // 1.4.2
#include "agent.inl" // 1.4.2
#include "book.inl"  // 1.4.2
#include "grid.inl"
#include "scouting.inl"
#include "cards.inl"
#include "notices.inl"

namespace board {

void forget()
{
    lists = {};
    tab_of = {};
    wanted_story = 0;
    forget_notices();
    against_game = false;
    answering = {};
    choosing = {};
    reading = {};
}

void put_away()
{
    choosing = {};
    reading = {};
    answering = {};
}

// Esc and B leave what is open over the page, and close nothing (paint() asks)
bool inside_page() { return choosing_improvement() || choosing_from_list() || (reading.on && !ui4::modal); }
// on next season's grid X gives a seat of his back to the market
bool x_gives_back() { return section == 3 && page_key() == kNext && !choosing_from_list() && hand_seat_picked().yours; }
// 1.4.3: and in Contracts it renews the driver picked
bool x_renews() { return section == 3 && page_key() == kContracts && !choosing_from_list() && !contract_picked().empty(); }

void controls(const Frame &f)
{
    const bool pad = ui4::pad_mode, card = ui4::modal != 0;
    static std::vector<Control> all; // paint thread: kept to spare an allocation a frame
    all.clear();
    const bool lists_here = choosing_from_list();
    bool leave_after = false, guide_after = false;
    const bool offers_here = !card && ((section == 2 && (page_key() == kOffers || page_key() == kAgent)) || lists_here || (section == 3 && page_key() == kNext && g_ov.hand.on)); // buttons there, more than pages
    all.push_back({"A", "Enter", choosing.what == Choosing::guide && lists_here ? f.T("guide|Go") : offers_here ? f.T("Choose") : f.T("board|Open")});
    for (Control &c : extra)
        all.push_back(std::move(c));
    if (!card && !lists_here) {
        if (section == 0 && !g_ov.waiting_year && !g_ov.no_market) // 1.4.5
            all.push_back({"RT", "H", f.T("Guide")});
        if (tabbed())
            all.push_back({"LT RT", "Tab", f.T("Page")});
        all.push_back({"LB RB", "Q E", f.T("Section")});
        if (section != kBell) // it says its own, before what may not fit
            all.push_back({"Y", "N", f.T("Notifications")});
        all.push_back({section == kBell || (section == 2 && page_key() == kOverview && f.d.future.on) || x_gives_back() || x_renews() ? "" : "X", "/", f.T("Search")});
    }
    all.push_back({!card && !lists_here && ov::v7() ? "B" : panel_key_label(), panel_key_label(), f.T("Close")}); // where B is only ours
    // in a language that doesn't fit, the last ones but Close give way
    auto width = [&](const Control &c) {
        const char *k = pad ? c.pad : c.key;
        return *k ? std::max(29.0f, ui::text_w(f.s.p, body(21, kBlack, kCenter, true), k) + 18) + 9 + ui::text_w(f.s.p, body(21, kSoft), c.what) + 30 : 0.0f;
    };
    auto total = [&] {
        float w = 0;
        for (const Control &c : all)
            w += width(c);
        return w;
    };
    const float room = section != 0 && !card ? 1150.0f : 1800.0f;
    while (all.size() > 2 && total() > room)
        all.erase(all.end() - 2);
    float x = kMargin;
    for (const Control &c : all)
        if (*(pad ? c.pad : c.key)) {
            const float w = key(f.s, x, f.s.bottom() - 31, pad ? c.pad : c.key, c.what);
            if (lists_here && f.in.clicked() && f.over(x - 6, f.s.bottom() - 54, w + 12, 46) && !std::strcmp(c.key, "Esc")) // the mouse's way back
                leave_after = true;
            if (section == 0 && !card && !lists_here && f.in.clicked() && f.over(x - 6, f.s.bottom() - 54, w + 12, 46) && !std::strcmp(c.key, "H")) // 1.4.5: and to the guide
                guide_after = true;
            x += w + 30;
        }
    if (leave_after)
        leave_list();
    if (guide_after)
        open_list(Choosing::guide);
}

void page(const Frame &f)
{
    if (choosing_from_list()) {
        list_page(f);
        return;
    }
    if (section == 0) {
        home(f);
        return;
    }
    if (section == kBell) {
        notices(f);
        return;
    }
    switch (page_key()) {
    case kMoves: moves(f); break;
    case kTimeline: timeline(f); break;
    case kStories: stories(f); break;
    case kOverview: overview(f); break;
    case kOffers: offers(f); break;
    case kAgent: agent(f); break;
    case kPress: press(f); break;
    case kCareer: career(f); break;
    case kDrivers: drivers(f); break;
    case kTeams: teams(f); break;
    case kNext: next_season(f); break;
    case kContracts: contracts(f); break;
    case kStandings: standings(f); break;
    case kShortlist: shortlist(f); break;
    case kFormula2: prospects(f, true); break;
    case kFree: prospects(f, false); break;
    case kSeason: season(f); break;
    case kRecords: records(f); break;
    case kAwards: awards(f); break;
    default: break;
    }
}

void draw(ov::Paint *p, const ov::Input &in, float dt)
{
    static const ov::Input none;
    static bool lt_was = false, rt_was = false; // the triggers are analog: a pull past 60% is a press
    device_input(in);
    const bool was_card = ui4::modal != 0;
    const bool stepping = ui4::browse_index() >= 0;
    const std::string card_was = ui4::modal_id;
    if (choosing_improvement() && (in.key_pressed(VK_ESCAPE) || in.pad_hit(ov::pad::b))) // back to the offer (paint() leaves the panel open)
        leave_improvement();
    else if (choosing_from_list() && (in.key_pressed(VK_ESCAPE) || in.pad_hit(ov::pad::b)))
        leave_list();
    const bool was_reading = reading.on && !was_card; // its keys are its own, also the one that closes it
    if (was_reading && (in.key_pressed(VK_ESCAPE) || in.pad_hit(ov::pad::b)))
        reading = {};
    card_input(in); // Esc closes the card, the arrows step through its list
    const bool card = ui4::modal != 0, stepped = card && card_was != ui4::modal_id;
    if (stepped)
        focus = prefer = kNothing;
    by_keys = go_bell = false;
    // a card closed: what it was opened from is picked again
    const size_t depth = card ? ui4::modal_back.size() + 1 : 0;
    while (trail.size() > depth) {
        focus = trail.back();
        trail.pop_back();
        by_keys = true;
    }
    const bool live = !in.key_pressed(VK_ESCAPE) && !(was_card && in.pad_hit(ov::pad::b)), typing = ui4::modal == ui4::K_SEARCH;
    const bool blocked = g_ov.waiting_year || g_ov.no_market;
    enter = live && (in.key_pressed(VK_RETURN) || in.pad_hit(ov::pad::a));
    const bool lt = in.pad_connected && in.pad_lt > 0.6f, rt = in.pad_connected && in.pad_rt > 0.6f;
    const bool lt_hit = lt && !lt_was, rt_hit = rt && !rt_was;
    lt_was = lt;
    rt_was = rt;
    if (lt_hit || rt_hit)
        ui4::pad_mode = true;
    if (live && was_reading) {
        enter = false;
    } else if (live) {
        if (!card && !blocked && choosing_from_list()) { // LT, RT and Tab: whom it shows
            const int step = rt_hit || (in.key_pressed(VK_TAB) && !in.key_down(VK_SHIFT)) ? 1 : lt_hit || in.key_pressed(VK_TAB) ? -1 : 0;
            if (step && choosing.what == Choosing::driver)
                next_group(step), enter = false;
        } else if (!card && !blocked) {
            const bool answers = section == 2 && page_key() == kPress && g_ov.press_pending; // 1-3 are its answers
            int to = section, tab = 0;
            if (in.key_pressed('E') || in.pad_hit(ov::pad::rb))
                to = section == kBell ? 0 : (section + 1) % kCount;
            if (in.key_pressed('Q') || in.pad_hit(ov::pad::lb))
                to = section == kBell ? kCount - 1 : (section + kCount - 1) % kCount;
            for (int i = 0; i < kCount && !answers; ++i)
                if (in.key_pressed(static_cast<uint32_t>('1' + i)) || in.key_pressed(static_cast<uint32_t>(VK_NUMPAD1 + i)))
                    to = i;
            if (rt_hit || (in.key_pressed(VK_TAB) && !in.key_down(VK_SHIFT)))
                tab = 1;
            if (lt_hit || (in.key_pressed(VK_TAB) && in.key_down(VK_SHIFT)))
                tab = -1;
            if (to != section) {
                go(to, tab_of[static_cast<size_t>(to)]);
                enter = false;
            } else if (tab && section == kBell) {
                step_group(tab);
                enter = false;
            } else if (tab && section != 0) {
                const int n = tabs_in(section).count;
                go(section, (tab_of[static_cast<size_t>(section)] + tab + n) % n);
                enter = false;
            }
            else if (section == 0 && (rt_hit || in.key_pressed('H'))) { // 1.4.5
                open_list(Choosing::guide);
                enter = false;
            }
            // Back + Y closes the panel: that Y isn't the bell
            if (in.key_pressed('N') || (in.pad_hit(ov::pad::y) && !in.pad_held(ov::pad::back)))
                go_bell = true;
            // on Your future's first page X follows a team; on the bell's, it marks a story as read
            const bool x_is_taken = section == kBell || (section == 2 && page_key() == kOverview && g_ov.future.on) || x_gives_back() || x_renews();
            if (in.key_pressed(VK_OEM_2) || in.key_pressed(VK_DIVIDE) || (in.pad_hit(ov::pad::x) && !x_is_taken)) {
                trail = {focus};
                ui4::open_search();
                focus = prefer = kNothing;
                enter = false;
            }
        }
        if (card && was_card && (ui4::modal == ui4::K_DRIVER || story_open()) && (rt_hit || lt_hit || in.key_pressed(VK_TAB))) {
            other_card_page(); // 1.4.0: the card's two pages
            enter = false;
        }
        const bool sideways = !(stepping && card) && ui4::modal != kCompareDrivers && ui4::modal != kCompareTeams;
        int dx = 0, dy = 0;
        if (sideways && (in.key_typed(VK_RIGHT) || in.pad_hit(ov::pad::right))) dx = 1;
        else if (sideways && (in.key_typed(VK_LEFT) || in.pad_hit(ov::pad::left))) dx = -1;
        else if (in.key_typed(VK_DOWN) || in.pad_hit(ov::pad::down)) dy = 1;
        else if (in.key_typed(VK_UP) || in.pad_hit(ov::pad::up)) dy = -1;
        if (dy && stepping && card) {
            // left and right go through the list the card came from: up and down reach everything on it, in order
            const auto at = std::find_if(items_last.begin(), items_last.end(), [](const Item &i) { return i.id == focus; });
            if (at != items_last.end() && (dy > 0 ? at + 1 != items_last.end() : at != items_last.begin()))
                focus = (at + dy)->id;
        } else if (dx || dy) {
            const bool from_side = focus >= kButton && focus < kButton + 10;
            focus = next_to(items_last, focus, dx, dy);
            if (from_side && dx < 0 && section == kBell && !card)
                focus = picked_notice();
            else if (from_side && dx < 0 && !card && choosing_from_list())
                focus = kRows + lists[kPicker].cur;
            else if (from_side && dx < 0 && section == 2 && !card && page_key() == kOffers)
                focus = kRows + lists[kOffers].cur;
            else if (from_side && dx < 0 && section != 0 && !card && focus >= kRows && focus < kRows2)
                focus = kRows + lists[page_key()].cur; // back to the row the side is about
            by_keys = true;
        }
        // a page of rows at a time
        if (!typing && (in.key_typed(VK_NEXT) || in.key_typed(VK_PRIOR) || in.key_pressed(VK_HOME) || in.key_pressed(VK_END)) && focus >= kRows) {
            const int base = focus >= kRows2 ? kRows2 : kRows;
            int last = base;
            for (const Item &i : items_last)
                if (i.id >= base && i.id < base + 1000)
                    last = std::max(last, i.id);
            const int want = in.key_pressed(VK_HOME) ? base : in.key_pressed(VK_END) ? last : focus + (in.key_typed(VK_NEXT) ? 8 : -8);
            focus = std::clamp(want, base, last);
            by_keys = true;
        }
    }
    {
        const Stage s(p);
        const ov::Input &use = live ? in : none;
        const Frame f{s, use, g_ov, live ? s.mouse_x(in) : -1, live ? s.mouse_y(in) : -1, dt, live};
        items.clear();
        extra.clear();
        prefer = kNothing;
        jumped = false;
        ov::rect(p, s.left(), s.top(), s.right() - s.left(), s.bottom() - s.top(), kBlack);
        if (g_ov.no_market) {
            notice(s, kMargin, 300, 1100, Status::unavailable, f.T("No market in this career"),
                   f.T("Silly Season doesn't work with this season's data. It works with the game's own careers and with Progressive Career."));
        } else if (g_ov.waiting_year) {
            notice(s, kMargin, 300, 1100, Status::pending, f.T("Reading the real season"),
                   f.T("Silly Season tells the year at your next Team HQ visit, and the market opens then."));
        } else if (reading.on && !card) {
            read_book(f);
        } else if (!card_page(f)) {
            page(f);
        }
        if (!reading.on || card) {
            nav(f);
            controls(f);
        }
        mouse_known = live;
        mouse_x = f.mx;
        mouse_y = f.my;
    }
    if (go_bell && !blocked) {
        const bool back = section == kBell && !ui4::modal;
        ui4::modal = 0;
        ui4::modal_back.clear();
        if (back) {
            go(before_bell, tab_of[static_cast<size_t>(before_bell)]);
        } else {
            open_bell(0);
        }
    }
    if (jumped) { // the next frame draws the new page, and picks there
        items_last.clear();
        return;
    }
    // something is always picked: what the page prefers, else its main action, else the first there is
    if (std::none_of(items.begin(), items.end(), [](const Item &i) { return i.id == focus; })) {
        focus = items.empty() ? kNothing : items.front().id;
        for (const Item &i : items)
            if (i.id == kAction)
                focus = kAction;
        for (const Item &i : items)
            if (i.id == prefer)
                focus = prefer;
    }
    items_last = items;
}

} // namespace board
