// 1.3.0: what the new panel's pages are made of: the title and its tabs, lists that scroll, the order and the filter, the
// team-coloured side with the details of what is picked, and the controls of each page. Included by board.inl.

namespace board {

// every list remembers what was picked and where it was
enum Key { kMoves, kTimeline, kStories, kOverview, kPress, kCareer, kDrivers, kTeams, kNext, kContracts, kStandings, kShortlist, kFormula2, kFree, kSeason, kRecords, kAwards,
           kConstructors, kCard, kOffers, kAgent, kPicker, kKeys }; // 1.4.2: his agent, and the list that opens over a page
struct Listed {
    int cur = 0;
    float scroll = 0, target = 0;
    int sort = 0, filter = 0;
};
std::array<Listed, kKeys> lists;

struct Frame;
struct TabDef {
    const char *en;
    Key key;
};
struct SectionTabs {
    const TabDef *tabs;
    int count;
};
constexpr TabDef market_en[] = {{"Moves", kMoves}, {"Timeline", kTimeline}, {"News", kStories}};
constexpr TabDef future_en[] = {{"Overview", kOverview}, {"Offers", kOffers}, {"Agent", kAgent}, {"Press", kPress}, {"Career", kCareer}};
constexpr TabDef future_alone_en[] = {{"Overview", kOverview}, {"Offers", kOffers}, {"Press", kPress}, {"Career", kCareer}}; // 1.4.2: "Your agent" off
constexpr TabDef future_less_en[] = {{"Overview", kOverview}, {"Press", kPress}, {"Career", kCareer}}; // 1.4.0: "Contract offers" off
constexpr TabDef grid_en[] = {{"Drivers", kDrivers}, {"Teams", kTeams}, {"Next season", kNext}, {"Contracts", kContracts}, {"Standings", kStandings}};
constexpr TabDef scouting_en[] = {{"Shortlist", kShortlist}, {"Formula 2", kFormula2}, {"Free agents", kFree}};
constexpr TabDef archive_en[] = {{"Season", kSeason}, {"Records", kRecords}, {"Awards", kAwards}};
constexpr SectionTabs kTabs[] = {{nullptr, 0}, {market_en, 3}, {future_en, 5}, {grid_en, 5}, {scouting_en, 3}, {archive_en, 3}};
std::array<int, kCount + 1> tab_of{};

// a section's pages as they are now
SectionTabs tabs_in(int s) { return s != 2 || g_ov.agent.tab ? kTabs[s] : g_ov.offers.tab ? SectionTabs{future_alone_en, 4} : SectionTabs{future_less_en, 3}; }
Key page_key()
{
    const SectionTabs t = tabs_in(section);
    return t.tabs[std::clamp(tab_of[static_cast<size_t>(section)], 0, t.count - 1)].key;
}

// 1.4.2: the list that is open over a page (hand.inl), and the yearbook (book.inl)
struct Choosing {
    enum What { nothing, driver, academy, team, renew, guide } what = nothing;
    std::string team_id, driver_id; // the seat's team, or the young driver
    bool first = false;  // 1.4.5: the guide opened by itself
    int seat = 0, filter = 0;
    int from = kNothing; // what was picked under it
    bool sure = false, sure_back = false, leak_sure = false;
    int sure_of = kNothing;  // 1.4.3: the button that waits for its second press
    int years = 0;           // the contract he gives, and the driver it is for
    std::string years_for;
} choosing;
// opened from the archive
struct Reading {
    bool on = false, clean = false; // clean: without the keys, for the photograph
    int at = 0;                     // in g_ov.books, the newest first
    float since = 0;
} reading;

// a tab of a section, from anywhere
void go(int to_section, int to_tab)
{
    section = to_section;
    tab_of[static_cast<size_t>(to_section)] = to_tab;
    focus = kNothing;
    prefer = kNothing;
    choosing = {};
    reading = {};
    trail.clear();
    items_last.clear();
    jumped = true;
}
// a page, wherever its tab is now; one that isn't there: its section's first
void go_page(Key key)
{
    for (int s = 1; s < kCount; ++s)
        for (int i = 0; i < kTabs[s].count; ++i)
            if (kTabs[s].tabs[i].key == key) {
                const SectionTabs t = tabs_in(s);
                int at = 0;
                for (int k = 0; k < t.count; ++k)
                    if (t.tabs[k].key == key)
                        at = k;
                go(s, at);
                return;
            }
}

constexpr float kTitleY = 158, kListEnd = 1012, kSideAt = 1200, kTextX = 1384, kTextW = kW - kMargin - kTextX;
constexpr int kChipSort = 30, kChipFilter = 31, kChipA = 32, kChipB = 33, kChipC = 34, kButton = 40, kRows = 1000, kRows2 = 2000;

// ----- the title and the tabs ---------------------------------------------------------------------

float tabs(const Frame &f, float x, float cy, float room)
{
    const SectionTabs t = tabs_in(section);
    float size = 26;
    // 1.4.0: the offers that wait for him, beside their tab
    auto count = [&](int i) { return t.tabs[i].key == kOffers ? f.d.offers.waiting : 0; };
    auto wide = [&](int i) { return count(i) > 0 ? 12 + badge_w(f.s, count(i)) : 0.0f; };
    auto all = [&] {
        float w = 0;
        for (int i = 0; i < t.count; ++i)
            w += ui::text_w(f.s.p, body(size, kWhite, kLeft, true), f.T(t.tabs[i].en)) + wide(i) + 30;
        return w;
    };
    while (size > kMinText && all() > room)
        size -= 1;
    int &on = tab_of[static_cast<size_t>(section)];
    on = std::clamp(on, 0, t.count - 1);
    for (int i = 0; i < t.count; ++i) {
        const bool lit = i == on;
        const float label = ui::text_w(f.s.p, body(size, kWhite, kLeft, true), f.T(t.tabs[i].en)), w = label + wide(i);
        const bool over = f.over(x - 10, cy - 24, w + 20, 52);
        put(f.s, x, cy, body(size, lit || over ? kWhite : kSoft, kLeft, lit), f.T(t.tabs[i].en));
        if (count(i) > 0)
            badge(f.s, x + label + 12, cy - 1, count(i));
        if (lit)
            ov::rect(f.s.p, x, cy + 21, w, 6, kRed);
        if (t.tabs[i].key == kPress && f.d.press_pending && !lit)
            para(f.s, x + w + 6, cy - 13, 10, 12, kRed);
        if (over && f.in.clicked() && !lit)
            go(section, i);
        x += w + 30;
    }
    return x;
}

// end: where the row may reach (a page without the coloured side has the whole width)
void title(const Frame &f, std::string_view text, float end = 1390)
{
    const float w = put(f.s, kMargin, kTitleY, head(96), text, 620, 60);
    tabs(f, kMargin + w + 34, kTitleY + 14, end - kMargin - w - 34);
}

// ----- controls of this page ----------------------------------------------------------------------

struct Control {
    const char *pad, *key;
    std::string what;
};
std::vector<Control> extra; // this frame's, after "Open"

// ----- order and filter ---------------------------------------------------------------------------

float chip(const Frame &f, int id, float x, float cy, const char *k, const std::string &label, bool &hit)
{
    const float kw = std::max(29.0f, ui::text_w(f.s.p, body(21, kBlack, kCenter, true), k) + 18), w = kw + 9 + ui::text_w(f.s.p, body(22, kWhite), label) + 24;
    const Spot sp = spot(f, id, x - 6, cy - 21, w, 42);
    if (sp.on)
        ov::rect(f.s.p, x - 6, cy - 21, w, 42, 0x3A3C40FF);
    ov::rect(f.s.p, x, cy - 14, kw, 28, sp.on ? kWhite : 0x55585DFF);
    put(f.s, x + kw / 2, cy, body(21, sp.on ? kBlack : kWhite, kCenter, true), k);
    put(f.s, x + kw + 9, cy, body(22, sp.on ? kWhite : kSoft), label);
    hit = hit || sp.open;
    return w + 10;
}

// 1.4.2: what he asks his agent for ("leak" too), and a seat he gives back to the market
void send_agent(const std::string &aim, const std::string &team)
{
    std::lock_guard lock(g_hand_lock);
    g_hand_requests.push_back({generation, HandRequest::What::agent, team, aim, 0});
}
void unpick(const std::string &team, int seat)
{
    {
        std::lock_guard lock(g_hand_lock);
        g_hand_requests.push_back({generation, team.empty() ? HandRequest::What::unpick_all : HandRequest::What::unpick, team, {}, seat});
    }
    for (auto &[id, pair] : g_ov.hand.seats) // until the flow thread hands the grid over again
        for (int k = 0; k < 2; ++k)
            if (team.empty() || (id == team && k == seat))
                pair[static_cast<size_t>(k)].yours = false;
}
void next_group(int step)
{
    choosing.filter = (choosing.filter + step + 4) % 4;
    choosing.sure = false;
    lists[kPicker].cur = 0;
    lists[kPicker].scroll = lists[kPicker].target = 0;
    focus = kNothing;
    items_last.clear();
}

// the line above a list: how it is sorted (S), what it shows (F) and how many. Changing either goes back to the top
float toolbar(const Frame &f, Key key, float cy, const std::vector<std::string> &sorts, const std::vector<std::string> &filters, int count, float right)
{
    Listed &l = lists[key];
    float x = kMargin;
    bool sort = f.live && !sorts.empty() && f.in.key_pressed('S'), filter = f.live && !filters.empty() && f.in.key_pressed('F');
    if (!sorts.empty()) {
        l.sort = std::clamp(l.sort, 0, static_cast<int>(sorts.size()) - 1);
        x += chip(f, kChipSort, x, cy, "S", std::string(f.T("Sort:")) + " " + sorts[static_cast<size_t>(l.sort)], sort);
    }
    if (!filters.empty()) {
        l.filter = std::clamp(l.filter, 0, static_cast<int>(filters.size()) - 1);
        x += chip(f, kChipFilter, x, cy, "F", std::string(f.T("Show:")) + " " + filters[static_cast<size_t>(l.filter)], filter);
    }
    if (sort)
        l.sort = (l.sort + 1) % static_cast<int>(sorts.size());
    if (filter)
        l.filter = (l.filter + 1) % static_cast<int>(filters.size());
    if (sort || filter)
    {
        l.cur = 0, l.scroll = l.target = 0;
        if (focus >= kRows)
            focus = kRows;
    }
    if (count >= 0)
        put(f.s, right, cy, body(22, kSoft, kRight), std::to_string(count));
    return x;
}

// ----- lists --------------------------------------------------------------------------------------

struct RowAt {
    float y, cy;     // its top and its middle
    bool lit;        // the picked one: on white
    bool open;       // Enter, A or a click on it
    uint32_t ink, soft, ground;
};

// the seat of next season's grid that is picked (grid.inl)
v13::UiHandSeat hand_seat_picked();

// a list that scrolls, whole rows at a time. Every row can be picked, also those out of sight: the arrows bring them in.
// keep: what was picked stays on white while something else has the focus (the side shows its details)
template <class Row> void list(const Frame &f, Key key, int base, float x, float y, float w, float rh, int n, bool keep, Row &&row, float bleed = -1, float end = kListEnd)
{
    Listed &l = lists[key];
    if (n <= 0)
        return;
    const float h = std::floor((end - y) / rh) * rh, most = std::max(0.0f, rh * static_cast<float>(n) - h);
    const float left = bleed >= 0 ? x - bleed : f.s.left(), wide = x + w - left;
    const bool mine = focus >= base && focus < base + n;
    if (mine)
        l.cur = focus - base;
    l.cur = std::clamp(l.cur, 0, n - 1);
    if (mine && by_keys)
        l.target = std::clamp(l.target, static_cast<float>(l.cur + 1) * rh - h, static_cast<float>(l.cur) * rh);
    if (f.live && f.over(left, y, wide, h) && f.in.wheel != 0)
        l.target -= f.in.wheel * rh * 2;
    if (f.live && mine && f.in.pad_connected && std::fabs(f.in.pad_ry) > 0.2f)
        l.target -= f.in.pad_ry * 1400 * f.dt;
    l.target = std::clamp(l.target, 0.0f, most);
    const float rest = std::round(l.target / rh) * rh; // it stops on a whole row
    l.scroll = ui::g_lite ? rest : l.scroll + (rest - l.scroll) * std::min(1.0f, f.dt * 16);
    if (std::fabs(rest - l.scroll) < 0.6f)
        l.scroll = rest;
    {
        ov::ClipScope clip(f.s.p, left, y, wide, h);
        for (int i = 0; i < n; ++i) {
            const float ry = y + static_cast<float>(i) * rh - l.scroll;
            const Spot sp = spot(f, base + i, left, ry, wide, rh, y, y + h);
            if (ry + rh < y + 0.5f || ry > y + h - 0.5f)
                continue;
            const bool lit = sp.on || (keep && !(focus >= base && focus < base + n) && l.cur == i);
            if (lit)
                ov::rect(f.s.p, left, ry, wide, rh, kWhite);
            else if (ry > y + 1)
                rule(f.s, x, ry, w);
            row(i, RowAt{ry, ry + rh / 2, lit, sp.open, lit ? kBlack : kWhite, lit ? kSoftOnWhite : kSoft, lit ? kWhite : kBlack});
        }
    }
    rule(f.s, x, y, w);
    if (most > 0) { // where it is
        const float bh = std::max(40.0f, h * h / (h + most));
        ov::rect(f.s.p, x + w + 5, y, 3, h, kLine);
        ov::rect(f.s.p, x + w + 5, y + (h - bh) * (l.scroll / most), 3, bh, kSoft);
    }
    if (prefer == kNothing)
        prefer = base + l.cur;
}

void mark(const Stage &s, float x, const RowAt &r, Status st, float size = 12) { status_mark(s, x, r.cy, size, st, r.lit ? status_on_white(st) : status_colour(st), r.ground); }
void said(const Stage &s, float x, const RowAt &r, Status st, std::string_view text, float max_w, float size = 26)
{
    status_mark(s, x + size / 2, r.cy, size / 2, st, r.lit ? status_on_white(st) : status_colour(st), r.ground);
    put(s, x + size * 1.42f, r.cy, body(size, r.lit ? kBlack : status_colour(st), kLeft, true), text, max_w - size * 1.42f);
}

// a team's letters, or a grey box when there is none
void team_or(const Stage &s, float x, float cy, const std::string &code, uint32_t col, std::string_view none)
{
    if (code.empty())
        tag_none(s, x, cy, none);
    else
        tag(s, x, cy, code, col);
}

void arrow(const Stage &s, float x, float cy, uint32_t col, float z = 8)
{
    const float pts[6] = {x, cy - z, x + z * 1.2f, cy, x, cy + z};
    ov::polyline(s.p, pts, 3, z * 0.42f, col);
}

// ----- the coloured side --------------------------------------------------------------------------

void side_ground(const Frame &f, uint32_t team, const std::string &word)
{
    // its line stands where the texts expect it, whatever the screen's height
    slab(f.s, lean_x(kSideAt, kH, f.s.bottom()), f.s.top() + kNavH, f.s.bottom(), team ? team : 0x34363B, word);
}

// lines under each other: a label at the left and its value at the right
struct Facts {
    const Stage &s;
    float x, y, w;
    float step = 52;
    uint32_t line = 0xFFFFFF40;
    void operator()(std::string_view label, std::string_view value, uint32_t col = kWhite)
    {
        if (value.empty())
            return;
        ov::rect(s.p, x, y, w, 2, line);
        const float vw = put(s, x + w, y + step / 2, body(26, col, kRight, true), value, w * 0.62f);
        put(s, x, y + step / 2, body(25, 0xFFFFFFD8), label, w - vw - 16);
        y += step;
    }
};

// a figure with its bar
// peak: how high he can go, paler behind
void figure(const Stage &s, float x, float cy, float w, std::string_view label, float v, float label_w = 150, float from = 40, float peak = 0)
{
    put(s, x, cy, body(25), label, label_w - 10);
    if (peak > v + 0.5f) {
        bar(s, x + label_w, cy - 8, w - label_w - 66, 16, (peak - from) / (100 - from), 0xFFFFFF60, 0xFFFFFF38);
        bar(s, x + label_w, cy - 8, w - label_w - 66, 16, (v - from) / (100 - from), kWhite, 0);
    } else {
        bar(s, x + label_w, cy - 8, w - label_w - 66, 16, (v - from) / (100 - from), kWhite, 0xFFFFFF38);
    }
    put(s, x + w, cy, head(40, kWhite, kRight), std::to_string(static_cast<int>(std::lround(v))));
}

// a button that can be picked: picked, a line under it. Returns true when it is used
bool act(const Frame &f, int id, float &x, float y, std::string_view label, Button kind = Button::main)
{
    const float w = button_w(f.s, label);
    const Spot sp = spot(f, id, x - 8, y, w + 16, kButtonH);
    button(f.s, x, y, label, kind, false, false);
    if (sp.on)
        para(f.s, x - 10, y + kButtonH + 8, w, 7, kWhite);
    x += w + 12;
    return sp.open;
}

void opened_card(int kind, const std::string &id)
{
    trail.resize(ui4::modal ? ui4::modal_back.size() + 1 : 0, kNothing);
    trail.push_back(focus);
    ui4::browse.clear();
    ui4::open_card(kind, id);
    focus = prefer = kNothing;
    jumped = true;
}
void open_driver(const std::string &id)
{
    if (!g_ov.card(id))
        return;
    opened_card(ui4::K_DRIVER, id);
}
void open_team(const std::string &id)
{
    if (!g_ov.team_card(id))
        return;
    opened_card(ui4::K_TEAM, id);
}
// from a list: the card steps through it
void open_from(int kind, const std::string &id, std::vector<std::string> all)
{
    kind == ui4::K_TEAM ? open_team(id) : open_driver(id);
    // each once, and only those who have a card (a driver who retired years ago has none)
    std::vector<std::string> list;
    for (std::string &x : all)
        if (std::find(list.begin(), list.end(), x) == list.end() && (kind == ui4::K_TEAM ? g_ov.team_card(x) != nullptr : g_ov.card(x) != nullptr))
            list.push_back(std::move(x));
    if (ui4::modal == kind && ui4::modal_back.empty()) {
        ui4::browse = std::move(list);
        ui4::browse_kind = kind;
    }
}

// two drivers or two teams, side by side (cards.inl)
constexpr int kCompareDrivers = 4, kCompareTeams = 5;
constexpr int kStoryCard = ui4::K_STORY; // a driver's card, on its second page (story.inl)
void open_compare(int kind, const std::string &a, const std::string &b)
{
    if (a.empty() || b.empty() || a == b)
        return;
    opened_card(kind, a + "|" + b);
}
std::string player_id()
{
    for (const UiDriver &d : g_ov.drivers)
        if (d.player)
            return d.id;
    return {};
}
// a driver against the player; the player, against his team-mate or the best of the rest
void compare_driver(const std::string &id)
{
    const std::string me = player_id();
    if (!me.empty() && id != me) {
        open_compare(kCompareDrivers, me, id);
        return;
    }
    const UiDriverCard *c = g_ov.card(id);
    std::string other;
    for (const UiDriver &d : g_ov.drivers)
        if (d.id != id && (other.empty() || (c && !c->code.empty() && d.code == c->code)))
            other = d.id;
    open_compare(kCompareDrivers, id, other);
}

// where he is: his team, or what he is without one
std::string place_of(const Frame &f, const UiDriverCard &c)
{
    return !c.team.empty() ? c.team
           : c.role == "away" ? std::string(f.T("Races in")) + " " + c.role_team
           : c.role == "reserve" ? std::string(f.T("Reserve")) + ", " + c.role_team
           : c.kind == "f2" ? std::string(f.T("Formula 2")) + (c.role_team.empty() ? "" : ", " + c.role_team)
           : c.role == "academy" ? std::string(f.T("Academy")) + ", " + c.role_team
           : c.kind == "legend" ? std::string(f.T("Legend")) : std::string(f.T("Free agent"));
}

std::string age_line(const Frame &f, int age) { return strf(f.T("%d years old"), age); }
std::string capitals(const std::string &id, const std::string &name)
{
    // the letters of the front page, for a driver already on it; else the first three of his surname
    if (g_ov.home.front.driver_id == id && !id.empty())
        return g_ov.home.front.letters;
    const UiDriverCard *c = g_ov.card(id);
    return c && !c->letters.empty() ? c->letters : home13::first_three(home13::surname(name));
}

// the details of a driver on the coloured side: who he is, his figures, his season, and the two buttons
void driver_side(const Frame &f, const std::string &id, const std::vector<std::string> &all, const std::string &under = {}, const std::vector<std::pair<std::string, std::string>> &facts = {})
{
    const Stage &s = f.s;
    const UiDriverCard *c = f.d.card(id);
    if (!c)
        return;
    side_ground(f, c->col, capitals(id, c->name));
    const float r = kW - kMargin;
    const Block b = fit_block(s, head(92, kWhite, kRight), c->player ? c->name : home13::surname(c->name), 420, 1, 54);
    put_block(s, r, 140, b);
    std::string sub = !under.empty() ? under : c->team;
    sub += (sub.empty() ? "" : ", ") + age_line(f, c->age);
    put(s, r, 262, body(26, kWhite, kRight), sub, 420);
    float y = 330;
    const char *rating_en[] = {"Pace", "Racecraft", "Awareness", "Experience", "Focus"};
    const float *v = c->rating; // the card's order: pace, racecraft, awareness, experience, focus
    if (v[0] > 0) {
        for (int i = 0; i < 5; ++i)
            if (v[i] > 0) {
                figure(s, kTextX + 24, y, kTextW - 24, f.T(rating_en[i]), v[i], 166, 40, c->peak[i]);
                y += 50;
            }
    }
    figure(s, kTextX + 24, y, kTextW - 24, f.T("Value"), c->value, 166);
    y += 50;
    figure(s, kTextX + 24, y, kTextW - 24, f.T("Potential"), c->potential, 166);
    y += 44;
    Facts line{s, kTextX - 10, y, kTextW + 10, 46};
    for (const auto &[label, value] : facts)
        if (line.y < 846)
            line(label, value);
    if (c->values.size() >= 2 && line.y < 780)
        spark(s, kTextX - 24, line.y + 14, kTextW + 14, std::min(90.0f, 872 - line.y - 24), c->values);
    float x = 1322;
    if (act(f, kButton, x, 912, f.T("Open the card")))
        open_from(ui4::K_DRIVER, id, all);
    else if (act(f, kButton + 1, x, 912, f.T("Compare"), Button::white))
        compare_driver(id);
    if (f.live && f.in.key_pressed('C'))
        compare_driver(id);
    extra.push_back({"", "C", f.T("Compare")});
}

// what a page says when it has nothing to show
void nothing(const Frame &f, std::string_view what, std::string_view why, Status st = Status::unavailable) { notice(f.s, kMargin, 290, 1000, st, what, why); }

} // namespace board
