// 1.3.0: the notifications (the bell): every story, unread or all of them, by round, with its filters at the left and
// what it says at the right. Included by board.inl.

namespace board {

constexpr unsigned kGroupBit[] = {0, v13::kAboutYou, v13::kSignings, v13::kContracts, v13::kRumours, v13::kRaces};
constexpr const char *group_en[] = {"Everything", "About you", "Signings", "Contracts", "Rumours", "Races"};
constexpr int kGroups = static_cast<int>(std::size(group_en));
constexpr int kGroup = 100, kByDriver = 110, kByTeam = 111, kBySeason = 112, kAllRead = 113, kShowUnread = 120, kShowAll = 121;

// how the list is looked at
struct Looking {
    bool all = false; // the read ones too
    int group = 0;
    std::string driver, driver_name, team, team_name; // empty: any
    int season = 0;                                   // 0: any
    int cur = 0;       // the id picked
    int at = 0;        // its place, for when it leaves the list
    int wanted = 0;    // opened from the screen: this one
    float scroll = 0, target = 0;
    std::set<int> kept; // read just now: they stay among the unread ones until the page is opened again
} looking;
int before_bell = 0; // where the bell was opened from

void forget_notices()
{
    looking = {};
    before_bell = 0;
}

// a fresh look at the page: what was read the last time is gone from the unread
void open_notices()
{
    looking.kept.clear();
    looking.all = g_ov.notices.unread == 0;
    looking.at = looking.cur = 0;
    looking.scroll = looking.target = 0;
}

void open_bell(int story)
{
    if (section != kBell)
        before_bell = section;
    open_notices();
    if (story) { // whatever the filters were
        const bool all = looking.all;
        looking = {};
        looking.all = all;
        looking.wanted = story;
    }
    go(kBell, 0);
}

void changed_view()
{
    looking.kept.clear();
    looking.at = looking.cur = 0;
    looking.scroll = looking.target = 0;
    if (focus >= kRows)
        focus = kNothing;
}
void step_group(int by)
{
    looking.group = (looking.group + by + kGroups) % kGroups;
    changed_view();
}

std::vector<const v13::UiNotice *> shown; // the rows of this frame
int picked_notice() { return kRows + std::clamp(looking.at, 0, std::max(0, static_cast<int>(shown.size()) - 1)); }

bool fits(const v13::UiNotice &n, int group)
{
    const Looking &l = looking;
    return (group == 0 || (n.groups & kGroupBit[group])) && (l.driver.empty() || n.driver_id == l.driver) && (l.team.empty() || n.team_id == l.team) &&
           (l.season == 0 || n.year == l.season) && (l.all || n.unread || l.kept.count(n.id));
}

// what its mark says; false: none of the nine
bool state_of_notice(const v13::UiNotice &n, Status &st)
{
    if (n.kind == "keen")
        st = Status::negotiating;
    else if (n.kind == "cooled")
        st = Status::cancelled;
    else if (n.kind == "press")
        st = Status::pending;
    else
        return state_of(n.kind, st, n.topic);
    return true;
}

void set_read(const v13::UiNotice &n, bool read)
{
    if (n.unread != read)
        return;
    if (read)
        looking.kept.insert(n.id);
    mark_read(std::vector<int>(n.ids), read);
}

// where a notification leads: the press room, his own page, the driver or the team
// 1.4.0: an offer of this season leads to it, and what his boss says to his own page
int offer_of(const v13::UiNotice &n)
{
    if (home13::about_offers(n.topic) && n.year == g_ov.year && g_ov.offers.tab)
        for (const v13::UiOffer &x : g_ov.offers.list)
            if (x.team_id == n.team_id)
                return x.id;
    return 0;
}
bool to_his_page(const v13::UiNotice &n) { return n.kind == "keen" || n.kind == "cooled" || (n.kind == "player" && !n.topic.empty()); }
bool leads(const v13::UiNotice &n) { return to_his_page(n) || n.kind == "press" || n.kind == "keen" || n.kind == "cooled" || g_ov.card(n.driver_id) || g_ov.team_card(n.team_id); }
void follow(const v13::UiNotice &n)
{
    if (n.kind == "press")
        go_page(kPress);
    else if (const int offer = offer_of(n))
        open_offer(offer);
    else if (n.topic.rfind("agent_", 0) == 0 && g_ov.agent.tab) // 1.4.2
        go_page(kAgent);
    else if (n.topic == "pick_off")
        go_page(kNext);
    else if (to_his_page(n))
        go(2, 0);
    else if (g_ov.card(n.driver_id))
        open_driver(n.driver_id);
    else
        open_team(n.team_id);
}

void notice_filters(const Frame &f, const v13::UiNotice *n)
{
    const Stage &s = f.s;
    Looking &l = looking;
    constexpr float x = kMargin, w = 270;
    auto line = [&](int id, float y, float h, std::string_view label, const std::string &note, bool on, float size) {
        const Spot sp = spot(f, id, s.left(), y, x + w - s.left(), h);
        if (on)
            ov::rect(s.p, s.left(), y, x + w - s.left(), h, kWhite);
        else if (sp.on)
            ov::rect(s.p, s.left(), y, x + w - s.left(), h, 0x3A3C40FF);
        if (on && sp.on)
            ov::rect(s.p, x + w - 8, y, 8, h, kRed);
        const float nw = note.empty() ? 0 : put(s, x + w - 20, y + h / 2, body(size, on ? kSoftOnWhite : kSoft, kRight), note) + 14;
        put(s, x, y + h / 2, body(size, on ? kBlack : sp.on ? kWhite : id >= kByDriver ? kSoft : kWhite), label, w - 24 - nw);
        return sp.open;
    };
    for (int i = 0; i < kGroups; ++i) {
        const auto many = std::count_if(f.d.notices.list.begin(), f.d.notices.list.end(), [&](const v13::UiNotice &u) { return fits(u, i) && (l.all || u.unread); });
        if (line(kGroup + i, 250 + 58 * static_cast<float>(i), 56, f.T(group_en[i]), many ? std::to_string(many) : std::string(), i == l.group, 27)) {
            l.group = i;
            changed_view();
        }
    }
    rule(s, x, 612, w);
    // by the driver or the team of the story picked, and by season
    std::vector<int> years;
    for (const v13::UiNotice &u : f.d.notices.list)
        if (std::find(years.begin(), years.end(), u.year) == years.end())
            years.push_back(u.year);
    const bool can_driver = !l.driver.empty() || (n && !n->driver_id.empty()), can_team = !l.team.empty() || (n && !n->team_id.empty());
    auto by_driver = [&](bool on) { l.driver = on ? n->driver_id : std::string(), l.driver_name = on ? n->driver : std::string(); };
    auto by_team = [&](bool on) { l.team = on ? n->team_id : std::string(), l.team_name = on ? n->team : std::string(); };
    bool changed = false;
    if (line(kByDriver, 626, 46, l.driver.empty() ? f.T("Driver: any") : home13::words(f.T("Driver: %1"), home13::surname(l.driver_name)), {}, !l.driver.empty(), 24) && can_driver)
        by_driver(l.driver.empty()), changed = true;
    if (line(kByTeam, 674, 46, l.team.empty() ? f.T("Team: any") : home13::words(f.T("Team: %1"), l.team_name), {}, !l.team.empty(), 24) && can_team)
        by_team(l.team.empty()), changed = true;
    if (years.size() > 1 || l.season)
        if (line(kBySeason, 722, 46, l.season ? home13::words(f.T("Season: %1"), std::to_string(l.season)) : std::string(f.T("Season: any")), {}, l.season != 0, 24)) {
            const auto at = std::find(years.begin(), years.end(), l.season);
            l.season = l.season == 0 ? years.front() : at == years.end() || at + 1 == years.end() ? 0 : *(at + 1);
            changed = true;
        }
    if (f.live && f.in.key_pressed('F')) { // his driver, then its team, then any
        if (l.driver.empty() && l.team.empty() && can_driver)
            by_driver(true);
        else if (l.team.empty() && n && !n->team_id.empty())
            by_driver(false), by_team(true);
        else
            by_driver(false), by_team(false);
        changed = true;
    }
    if (changed)
        changed_view();
}

void notice_side(const Frame &f, const v13::UiNotice &n)
{
    const Stage &s = f.s;
    const UiDriverCard *c = f.d.card(n.driver_id);
    const UiTeamCard *t = f.d.team_card(n.team_id);
    side_ground(f, t ? t->col : c ? c->col : 0, c ? capitals(c->id, c->name) : t ? t->code : std::string());
    const float r = kW - kMargin;
    Status st;
    if (state_of_notice(n, st)) {
        const float w = put(s, r, 146, body(26, kWhite, kRight, true), n.kind == "keen" || n.kind == "cooled" ? f.T("Interest in you") : f.T(status_name(st)), 360);
        status_mark(s, r - w - 26, 146, 13, st, kWhite, kBlack);
    }
    const Block b = fit_block(s, head(66, kWhite, kRight), n.title, 420, 4, 38);
    put_block(s, r, 172, b);
    const float y = std::max(470.0f, 172 + b.h + 30), foot = 816;
    const Block text = fit_block(s, body(26), n.body, kTextW - 10, static_cast<int>(((n.older.empty() ? foot : foot - 150) - y) / 34), 21);
    put_block(s, kTextX, y, text);
    if (!n.older.empty()) {
        float oy = std::max(y + text.h + 30, 640.0f);
        put(s, kTextX - 20, oy, body(25, kWhite, kLeft, true), f.T("Earlier"));
        oy += 22;
        for (size_t i = 0; i < n.older.size() && oy + 46 < foot + 10; ++i, oy += 46) {
            ov::rect(s.p, kTextX - 24, oy, kTextW + 24, 2, 0xFFFFFF40);
            put(s, kTextX - 24, oy + 24, head(30), n.older[i], kTextW + 20, 22);
        }
    }
    const std::string open = n.kind == "press" ? f.T(f.d.press_pending ? "Answer" : "Press") : offer_of(n) ? f.T("See the offer") : to_his_page(n) ? f.T("Your future") : c ? f.T("Open the card") : f.T("Open the team");
    const std::string mark = n.unread ? f.T("Mark as read") : f.T("Mark as unread");
    const bool can = leads(n);
    // side by side when they fit, else one over the other
    const bool stacked = can && button_w(s, open) + button_w(s, mark) + 12 > kW - kMargin - 1322;
    float x = 1322;
    bool go_there = can && act(f, kButton, x, 912, open);
    if (stacked)
        x = 1322 + 80 * kLean;
    if (act(f, kButton + 1, x, stacked ? 832.0f : 912.0f, mark, Button::white))
        set_read(n, n.unread);
    if (go_there) {
        const v13::UiNotice was = n; // marking it changes the list
        set_read(n, true);
        follow(was);
    }
}

void notices(const Frame &f)
{
    const Stage &s = f.s;
    auto controls_here = [&](bool rows) {
        extra.push_back({"Y", "N", f.T("Back")});
        extra.push_back({"LT RT", "Tab", f.T("Filter")});
        if (rows)
            extra.push_back({"", "F", f.T("Driver, team")});
    };
    Looking &l = looking;
    static int focus_was = kNothing; // the pick that l.at was worked out from
    if (l.wanted) {
        // the one that was on screen: opened, so read
        if (const v13::UiNotice *n = g_ov.notices.with(l.wanted)) {
            l.cur = n->id;
            l.kept.insert(n->id);
            set_read(*n, true);
            focus = focus_was = kRows; // its place is found below
        }
        l.wanted = 0;
    }
    shown.clear();
    for (const v13::UiNotice &n : f.d.notices.list)
        if (fits(n, l.group))
            shown.push_back(&n);
    const int count = static_cast<int>(shown.size());
    // the one picked: by its place when the keys or the mouse moved, by its id when the list changed under it
    const bool mine = focus >= kRows && focus < kRows + 1000;
    if (mine && focus != focus_was)
        l.at = focus - kRows, l.cur = 0;
    if (l.cur) {
        const auto it = std::find_if(shown.begin(), shown.end(), [&](const v13::UiNotice *n) { return n->id == l.cur; });
        if (it != shown.end())
            l.at = static_cast<int>(it - shown.begin());
    }
    l.at = std::clamp(l.at, 0, std::max(0, count - 1));
    if (mine) {
        if (focus != kRows + l.at)
            by_keys = true; // into view
        focus = count ? kRows + l.at : kNothing;
    }
    focus_was = focus;
    const v13::UiNotice *picked = count ? shown[static_cast<size_t>(l.at)] : nullptr;
    l.cur = picked ? picked->id : 0;

    if (picked)
        notice_side(f, *picked);
    // the title, and unread or all
    const float tw = put(s, kMargin, kTitleY, head(96), f.T("Notifications"), 620, 60);
    float tx = kMargin + tw + 34;
    const int total[] = {f.d.notices.unread, static_cast<int>(f.d.notices.list.size())};
    const char *view_en[] = {"notices|Unread", "filter|All"};
    for (int i = 0; i < 2; ++i) {
        const bool on = l.all == (i == 1);
        const std::string label = std::string(f.T(view_en[i])) + " " + std::to_string(total[i]);
        const float w = ui::text_w(s.p, body(26, kWhite, kLeft, true), label);
        const Spot sp = spot(f, kShowUnread + i, tx - 10, kTitleY - 10, w + 20, 52);
        if (sp.on)
            ov::rect(s.p, tx - 10, kTitleY - 10, w + 20, 45, 0x3A3C40FF);
        put(s, tx, kTitleY + 14, body(26, on || sp.on ? kWhite : kSoft, kLeft, on), label);
        if (on)
            ov::rect(s.p, tx, kTitleY + 35, w, 6, kRed);
        if (sp.open && !on)
            l.all = i == 1, changed_view();
        tx += w + 34;
    }
    if (f.live && f.in.key_pressed('U'))
        l.all = !l.all, changed_view();
    notice_filters(f, picked);
    constexpr float x = 360, w = 808, top = 250, rh = 78, hh = 58;
    const bool any = std::any_of(shown.begin(), shown.end(), [](const v13::UiNotice *n) { return n->unread; });
    if (any) {
        const Spot sp = spot(f, kAllRead, s.left(), 950, kMargin + 270 - s.left(), 50);
        if (sp.on)
            ov::rect(s.p, s.left(), 950, kMargin + 270 - s.left(), 50, 0x3A3C40FF);
        const float kw = ui4::pad_mode ? 0 : key(s, kMargin, 975, "R") + 9;
        const Block b = fit_block(s, body(24, sp.on ? kWhite : kSoft), f.T("Mark all as read"), 262 - kw, 2);
        put_block(s, kMargin + kw, 975 - b.h / 2, b);
        if (sp.open || (f.live && f.in.key_pressed('R'))) {
            std::vector<int> ids;
            for (const v13::UiNotice *n : shown)
                if (n->unread) {
                    l.kept.insert(n->id);
                    ids.insert(ids.end(), n->ids.begin(), n->ids.end());
                }
            mark_read(ids, true);
        }
    }
    if (!count) {
        const bool nothing_at_all = f.d.notices.list.empty();
        const bool filtered = l.group || !l.driver.empty() || !l.team.empty() || l.season;
        notice(s, x, 290, w, nothing_at_all || filtered ? Status::unavailable : Status::completed,
               nothing_at_all ? f.T("The paddock is quiet") : filtered ? f.T("Nothing here") : f.T("You're up to date"),
               nothing_at_all ? f.T("No headlines yet: come back after the next race.") : filtered ? f.T("Try another filter.") : f.T("Every notification is read."));
        controls_here(false);
        if (prefer == kNothing)
            prefer = nothing_at_all || filtered ? kGroup + l.group : kShowAll;
        return;
    }
    extra.push_back({"X", "M", picked->unread ? f.T("Mark as read") : f.T("Mark as unread")});
    extra.push_back({"", "U", l.all ? f.T("notices|Unread") : f.T("filter|All")});
    controls_here(true);
    if (f.live && (f.in.key_pressed('M') || f.in.pad_hit(ov::pad::x)))
        set_read(*picked, picked->unread);

    // the rounds, each with its title
    static std::vector<float> ys; // the top of every row; a round's title is the hh above its first
    ys.resize(static_cast<size_t>(count));
    float all = 0;
    auto heads = [&](int i) { return i == 0 || shown[static_cast<size_t>(i)]->round != shown[static_cast<size_t>(i - 1)]->round || shown[static_cast<size_t>(i)]->year != shown[static_cast<size_t>(i - 1)]->year; };
    for (int i = 0; i < count; ++i) {
        all += heads(i) ? hh + (i ? 10.0f : 0.0f) : 0;
        ys[static_cast<size_t>(i)] = all;
        all += rh;
    }
    const float h = kListEnd - top;
    auto start = [&](int i) { return ys[static_cast<size_t>(i)] - (heads(i) ? hh : 0); }; // where the list can stop
    auto rest_at = [&](float want) { // a row's start: never half a row at the top
        for (int i = 0; i < count; ++i)
            if (start(i) >= want - 0.5f)
                return start(i);
        return start(count - 1);
    };
    const float most = rest_at(std::max(0.0f, all - h));
    if (focus >= kRows && by_keys) {
        if (start(l.at) < l.target)
            l.target = start(l.at);
        else if (ys[static_cast<size_t>(l.at)] + rh > l.target + h)
            l.target = rest_at(ys[static_cast<size_t>(l.at)] + rh - h);
    }
    if (f.live && f.over(x, top, w, h) && f.in.wheel != 0)
        l.target -= f.in.wheel * rh * 2;
    if (f.live && f.in.pad_connected && std::fabs(f.in.pad_ry) > 0.2f)
        l.target -= f.in.pad_ry * 1400 * f.dt;
    l.target = std::clamp(l.target, 0.0f, most);
    const float rest = std::min(most, rest_at(l.target));
    l.scroll = ui::g_lite ? rest : l.scroll + (rest - l.scroll) * std::min(1.0f, f.dt * 16);
    if (std::fabs(rest - l.scroll) < 0.6f)
        l.scroll = rest;
    int opened = -1;
    {
        ov::ClipScope clip(s.p, x - 12, top, w + 24, h);
        for (int i = 0; i < count; ++i) {
            const v13::UiNotice &n = *shown[static_cast<size_t>(i)];
            const float y = top + ys[static_cast<size_t>(i)] - l.scroll;
            const bool whole = y > top - 0.5f && y + rh < top + h + 0.5f; // one cut in half waits for the list to move
            const Spot sp = spot(f, kRows + i, x, y, w, rh, whole ? top : 1e6f, whole ? top + h : 1e6f);
            if (sp.open)
                opened = i;
            if (y + rh < top || y - hh > top + h || (!whole && l.scroll == rest))
                continue;
            if (heads(i))
                put(s, x + 20, y - hh / 2 + 4, head(38), (n.round > 0 ? strf(f.T("Round %d"), n.round) : std::string(f.T("Before the first race"))) + (n.year != f.d.year ? ", " + std::to_string(n.year) : ""), w - 40, 26);
            const bool lit = sp.on || (l.at == i && !(focus >= kRows && focus < kRows + 1000));
            const uint32_t ground = lit ? kWhite : kBlack, soft = lit ? kSoftOnWhite : kSoft, ink = lit ? kBlack : n.unread ? kWhite : 0xFFFFFFA8;
            if (lit)
                ov::rect(s.p, x, y, w, rh, kWhite);
            else
                rule(s, x, y, w);
            Status st;
            const float cy = y + rh / 2;
            if (state_of_notice(n, st))
                status_mark(s, x + 34, cy, 13, st, lit ? status_on_white(st) : ui::alpha(status_colour(st), n.unread ? 1.0f : 0.6f), ground);
            else
                para(s, x + 28, cy - 11, 12, 22, soft);
            put(s, x + 68, cy - 14, head(n.priority == 2 ? 32.0f : 37.0f, ink), n.title, w - 128, 24);
            const std::string sub = !n.older.empty() ? strf(f.T("Earlier stories: %d"), static_cast<int>(n.ids.size()) - 1)
                                                     : ss::text::first_sentence(std::string_view(n.body).substr(0, n.body.find('\n')));
            put(s, x + 68, cy + 20, body(22, n.unread || lit ? soft : 0x77797DFF), sub, w - 128, 21);
            if (n.unread)
                para(s, x + w - 32, cy - 8, 12, 15, kRed);
        }
    }
    if (most > 0) {
        const float bh = std::max(40.0f, h * h / (h + most));
        ov::rect(s.p, x + w + 5, top, 3, h, kLine);
        ov::rect(s.p, x + w + 5, top + (h - bh) * (l.scroll / most), 3, bh, kSoft);
    }
    if (prefer == kNothing)
        prefer = kRows + l.at;
    if (opened >= 0) {
        const v13::UiNotice was = *shown[static_cast<size_t>(opened)]; // marking it changes the list
        set_read(was, true);
        if (leads(was))
            follow(was);
    }
}

} // namespace board
