// 1.3.0: a driver's card, a team's card, two of either side by side, and the search. Each takes the whole page; Esc goes
// back one step (ui4 keeps where each was opened from).

namespace board {

const char *country(const Frame &f, const std::string &nat, std::string &keep)
{
    keep = nat.empty() ? std::string() : ss::text::nationality(f.d.lang, nat);
    return keep.c_str();
}

void small_title(const Stage &s, float x, float &y, float w, std::string_view t)
{
    put(s, x, y + 22, head(42), t, w, 28);
    y += 50;
}
void small_line(const Stage &s, float x, float &y, float w, std::string_view t, uint32_t col = kSoft, bool bold = false)
{
    const Block b = fit_block(s, body(24, col, kLeft, bold), t, w, 2);
    put_block(s, x, y, b);
    y += b.h + 12;
}

// how many the card was opened from, and where he is among them
void place_in_list(const Frame &f)
{
    if (const int i = ui4::browse_index(); i >= 0) {
        extra.push_back({"LB RB", "< >", strf("%d / %d", i + 1, static_cast<int>(ui4::browse.size()))});
    }
    extra.push_back({"B", "Esc", f.T("Back")});
}

void driver_card(const Frame &f, const UiDriverCard &c)
{
    const Stage &s = f.s;
    const OverlayData &d = f.d;
    const float top = s.top() + kNavH, foot = 420;
    const uint32_t col = ui::rgb(under_white(c.col ? c.col : 0x34363B, 0.30f));
    ov::gradient(s.p, s.left(), top, s.right() - s.left(), foot - top, col, ui::shade(col, 0.42f));
    {
        ov::ClipScope clip(s.p, s.left(), top, s.right() - s.left(), foot - top);
        stripes(s, 700, top, foot - top, 5, 200, 70);
        const std::string word = capitals(c.id, c.name);
        const bool accent = std::any_of(word.begin(), word.end(), [](char ch) { return static_cast<unsigned char>(ch) >= 0x80; }); // room for it
        const float full = ui::text_w(s.p, giant(400), word), most = accent ? 330.0f : 400.0f;
        letters(s, kW - 40, accent ? 284.0f : 262.0f, full > 620 ? std::min(most, 400 * 620 / full) : most, word, kWhite, true, kBlack, kRight);
    }
    // who he is
    put(s, kMargin, 156, head(104), c.name, 1130, 60);
    std::string keep, line = place_of(f, c);
    line += ", " + age_line(f, c.age);
    if (*country(f, c.nat, keep))
        line += ", " + keep;
    if (c.number > 0)
        line += ", " + std::to_string(c.number);
    put(s, kMargin, 226, body(28), line, 1130);
    // what is going on: his next team, then his flags
    float x = kMargin;
    if (const auto deal = d.pages.deals.find(c.id); deal != d.pages.deals.end()) {
        const v13::UiDealNow &n = deal->second;
        const std::string said = n.team.empty() ? std::string(f.T("Retires at the end of the season")) : std::string(f.T(status_name(n.status))) + ": " + n.team + (n.years.empty() ? "" : ", " + n.years);
        status_mark(s, x + 13, 265, 13, n.status, kWhite, col);
        put(s, x + 38, 265, body(26, kWhite, kLeft, true), said, 1090);
    }
    std::string flags;
    auto flag = [&](const std::string &t) { flags += (flags.empty() ? "" : ". ") + t; };
    if (c.wants_out) flag(f.T("Wants to leave"));
    if (c.pressure) flag(f.T("Under pressure"));
    if (c.feud) flag(f.T("In a feud with another driver"));
    if (c.clause > 0) flag(strf(f.T("Exit clause: team outside the top %d"), c.clause));
    if (c.backing >= 3) flag(strf(f.T("Sponsors: %.0f M a year"), c.backing));
    if (!c.role.empty() && c.role != "away") flag(std::string(c.role == "reserve" ? f.T("Reserve") : f.T("Academy")) + ": " + c.role_team);
    if (!flags.empty())
        put(s, x, d.pages.deals.count(c.id) ? 301.0f : 265.0f, body(25, 0xFFFFFFE0), flags + ".", 1140);
    float bx = kMargin + 10;
    if (act(f, kButton, bx, 328, f.T("Compare")))
        compare_driver(c.id);
    else if (!c.team_id.empty() && act(f, kButton + 1, bx, 328, f.T("Open the team"), Button::white))
        open_team(c.team_id);
    if (f.live && f.in.key_pressed('C'))
        compare_driver(c.id);
    prefer = kButton;

    // his figures and character
    constexpr float x1 = kMargin, w1 = 412, x2 = 520, w2 = 452, x3 = 1032, w3 = 392, x4 = 1484, w4 = kW - kMargin - x4;
    float y = 462;
    if (c.game_rating > 0) {
        put(s, x1, y + 34, head(92), std::to_string(c.game_rating));
        put(s, x1 + 100, y + 40, body(24, kSoft), f.T("Rating in the game"), w1 - 100);
        y += 90;
    }
    const char *rating_en[] = {"Pace", "Racecraft", "Awareness", "Experience", "Focus"};
    for (int i = 0; i < 5; ++i)
        if (c.rating[i] > 0) {
            figure(s, x1, y + 16, w1, f.T(rating_en[i]), c.rating[i], 170, 40, c.peak[i]);
            y += 44;
        }
    figure(s, x1, y + 16, w1, f.T("Value"), c.value, 170);
    y += 44;
    figure(s, x1, y + 16, w1, f.T("Potential"), c.potential, 170);
    y += 54;
    if (c.ambition >= 0) {
        rule(s, x1, y, w1);
        y += 8;
        const std::pair<float, const char *> traits[] = {{c.ambition, f.T("Ambition")}, {c.loyalty, f.T("Loyalty")}, {c.money, f.T("Money")}};
        for (const auto &[v, label] : traits)
            if (y + 40 <= kListEnd) {
                figure(s, x1, y + 20, w1, label, v * 100, 170, 0);
                y += 42;
            }
    }
    // this season
    y = 440;
    small_title(s, x2, y, w2, f.T("This season"));
    if (c.starts > 0 || c.points > 0) {
        float nx = x2;
        const std::pair<int, const char *> nums[] = {{c.points, f.T("Points")}, {c.wins, f.T("Wins")}, {c.podiums, f.T("Podiums")}, {c.starts, f.T("Races")}};
        for (const auto &[v, label] : nums)
            nx += std::max(put(s, nx, y + 34, head(74), std::to_string(v)), put(s, nx, y + 84, body(22, kSoft), label, 130)) + 26;
        y += 112;
    } else {
        small_line(s, x2, y, w2, c.team.empty() ? f.T("No Formula 1 races this season.") : f.T("No races yet."));
    }
    if (!c.h2h_mate.empty() && c.h2h_ahead + c.h2h_behind > 0)
        small_line(s, x2, y, w2, strf(f.T("Against %s: %d-%d"), home13::surname(c.h2h_mate).c_str(), c.h2h_ahead, c.h2h_behind), kWhite, true);
    if (c.t_rounds > 0)
        small_line(s, x2, y, w2, strf(f.T("On track: overtakes %d, incidents %d, breakdowns %d."), c.t_overtakes, c.t_incidents, c.t_failures));
    else if (c.t_on && !c.team.empty())
        small_line(s, x2, y, w2, f.T("On track: no data yet. It needs the game's UDP telemetry."));
    if (c.values.size() >= 2 && y < 800) {
        const float h = std::min(150.0f, kListEnd - y - 130);
        spark(s, x2, y + 12, w2 - 12, h, c.values, kWhite, 5, &c.values_last);
        put(s, x2, y + h + 38, body(22, kSoft), c.values_last.size() >= 2 ? f.T("Value, race by race; last season in grey") : f.T("Value, race by race"), w2);
        y += h + 66;
    }
    if (c.c_starts > 0 && y + 60 <= kListEnd)
        small_line(s, x2, y, w2, strf(f.T("Career: races %d, wins %d, podiums %d, titles %d."), c.c_starts, c.c_wins, c.c_podiums, c.c_titles));
    if (c.seasons > 0 && y + 34 <= kListEnd)
        small_line(s, x2, y, w2, strf(f.T("Seasons in F1: %d."), c.seasons));
    // who wants him
    y = 440;
    small_title(s, x3, y, w3, f.T("Linked with"));
    int linked = 0;
    for (const v13::UiMoveRow &m : d.pages.moves) {
        if (m.driver_id != c.id || m.steps == 0 || linked >= 4)
            continue;
        rule(s, x3, y, w3);
        tag(s, x3 + 6, y + 32, m.to_code, m.to_col);
        const float ow = m.odds >= 0 ? put(s, x3 + w3, y + 32, head(38, kWhite, kRight), std::to_string(m.odds) + "%") : 0;
        status_label(s, x3 + 94, y + 32, m.status, f.T(status_name(m.status)), 23, w3 - 94 - ow - 14);
        y += 64;
        ++linked;
    }
    if (!linked)
        small_line(s, x3, y, w3, c.player ? f.T("Nobody is asking about you yet.") : f.T("No links right now."));
    y += 16;
    small_title(s, x3, y, w3, f.T("In the news"));
    int told = 0;
    for (const UiNews &n : d.news) {
        if (n.driver_id != c.id || told >= 3 || y + 70 > kListEnd)
            continue;
        const Spot sp = spot(f, kRows + told, x3 - 12, y, w3 + 24, 66);
        if (sp.on)
            ov::rect(s.p, x3 - 12, y, w3 + 24, 66, kWhite);
        put_block(s, x3, y + 6, fit_block(s, head(28, sp.on ? kBlack : kWhite), n.title, w3, 2, 22));
        if (sp.open) {
            ui4::modal = 0;
            ui4::modal_back.clear();
            wanted_story = n.id;
            go(1, 2);
            return;
        }
        y += 70;
        ++told;
    }
    if (!told)
        small_line(s, x3, y, w3, c.player ? f.T("Silence in the paddock, for now.") : f.T("No stories right now."));
    // his contract, his teams, his honours
    y = 440;
    small_title(s, x4, y, w4, f.T("Contract"));
    if (d.pages.hide_contracts)
        small_line(s, x4, y, w4, f.T("Secret in history mode."));
    else if (c.contract > 0)
        small_line(s, x4, y, w4, strf(f.T("Until %d"), c.contract) + (c.salary.empty() || c.salary == "-" ? "" : ", " + strf(f.T("%s a year"), c.salary.c_str())), kWhite, true);
    else
        small_line(s, x4, y, w4, f.T("No contract"));
    y += 12;
    small_title(s, x4, y, w4, f.T("Teams"));
    if (c.path.empty())
        small_line(s, x4, y, w4, c.team.empty() ? std::string(f.T("No F1 team yet.")) : c.team);
    for (size_t i = 0; i < c.path.size() && i < 5; ++i) {
        const UiDriverCard::Step &p = c.path[c.path.size() - 1 - i];
        put(s, x4, y + 22, body(25, kWhite, kLeft, true), std::to_string(p.year));
        tag(s, x4 + 76, y + 22, p.code, p.col);
        put(s, x4 + 160, y + 22, body(24), p.team, w4 - 160);
        y += 46;
    }
    y += 14;
    if (y + 90 <= kListEnd) {
        small_title(s, x4, y, w4, f.T("Honours"));
        if (c.awards.empty())
            small_line(s, x4, y, w4, f.T("None in this career yet.")); // what he won before it isn't known
        for (size_t i = 0; i < c.awards.size() && y + 34 <= kListEnd; ++i)
            small_line(s, x4, y, w4, c.awards[c.awards.size() - 1 - i], kWhite);
    }
    place_in_list(f);
    extra.push_back({"", "C", f.T("Compare")});
}

void team_card(const Frame &f, const UiTeamCard &c)
{
    const Stage &s = f.s;
    const OverlayData &d = f.d;
    const float y0 = s.top() + kNavH, y1 = s.bottom();
    constexpr float at = 780; // the line, on the canvas' foot
    const uint32_t col = ui::rgb(under_white(c.col, 0.30f));
    {
        Lean lean(s.p, kH);
        ov::gradient(s.p, s.left() - 500, y0, at - s.left() + 500, y1 - y0, col, ui::shade(col, 0.34f));
    }
    {
        ov::ClipScope clip(s.p, s.left(), y0, at + 240 - s.left(), y1 - y0);
        stripes(s, 330, y0, y1 - y0, 3, 170, 60);
        letters(s, kMargin - 8, 770, 330, c.code, 0xFFFFFF1C, true, kBlack, kLeft);
    }
    seam(s, at, kH, y0, y1, 16);
    put(s, kMargin, 174, head(124), c.name, 800, 60);
    float x = kMargin;
    auto big = [&](const std::string &v, const char *label) { x += std::max(put(s, x, 288, head(92), v), put(s, x, 350, body(25), label, 200)) + 48; };
    if (c.rank > 0)
        big("P" + std::to_string(c.rank), f.T("Constructors"));
    if (d.round > 0)
        big(std::to_string(c.points), f.T("Points"));
    big(value_text(c.performance), f.T("Car"));
    float y = 410;
    auto line = [&](const char *label, const std::string &v) {
        if (v.empty())
            return;
        const float w = put(s, kMargin, y, body(25, kWhite, kLeft, true), std::string(label) + ":", 300);
        put(s, kMargin + w + 10, y, body(25), v, 800 - (y - 400) * kLean - w);
        y += 40;
    };
    if (*plan_text(f, c.strategy))
        line(f.T("Plan"), plan_text(f, c.strategy));
    line(f.T("Team principal"), c.tp.empty() ? std::string() : c.tp + (c.tp_since > 0 ? ", " + strf(f.T("since %d"), c.tp_since) : std::string()));
    line(f.T("Technical director"), c.td.empty() ? std::string() : c.td + (c.td_rating > 0 ? ", " + value_text(c.td_rating) : std::string()));
    line(f.T("Prestige"), value_text(c.prestige));
    char delta[24] = "";
    if (std::fabs(c.budget_delta) >= 0.5f)
        std::snprintf(delta, sizeof delta, " (%+.0f)", c.budget_delta);
    line(f.T("Budget"), value_text(c.budget) + delta);
    // what it means to you
    const UiSuitor *you = nullptr;
    for (const UiSuitor &t : d.future.suitors)
        if (t.id == c.id)
            you = &t;
    const bool mine = std::any_of(d.future.followed.begin(), d.future.followed.end(), [&](const UiFollowed &t) { return t.id == c.id; });
    if (you)
        line(f.T("Interest in you"), std::to_string(you->interest) + "%" + (you->has_delta && you->delta ? strf(" (%+d)", you->delta) : std::string()));
    float bx = kMargin + 10;
    if (you && you->status != "own" && act(f, kButton, bx, 912, mine ? f.T("Stop following") : f.T("Follow team")))
        request_follow(c.id);
    std::string own;
    for (const UiTeam &t : d.teams)
        if (t.seat[0].player || t.seat[1].player)
            own = t.id;
    if (own == c.id || own.empty())
        for (const UiTeam &t : d.teams)
            if (t.id != c.id && (own == c.id || own.empty()))
                own = t.id;
    if (act(f, kButton + 1, bx, 912, f.T("Compare teams"), Button::white) || (f.live && f.in.key_pressed('C')))
        open_compare(kCompareTeams, own, c.id);
    if (you && f.live && f.in.key_pressed('P'))
        request_follow(c.id);

    // now and next
    const float x2 = 1064, w2 = kW - kMargin - x2, half = w2 / 2 - 24;
    y = 132;
    small_title(s, x2, y, w2, f.T("Now and next season"));
    int id = kRows;
    for (int k = 0; k < 2; ++k) {
        rule(s, x2, y, w2);
        for (int n = 0; n < 2; ++n) {
            const float px = x2 + static_cast<float>(n) * (half + 48);
            const UiDriverCard *dc = d.card(c.now_id[k]);
            std::string under, next_id, next_name;
            Status st = Status::unavailable;
            bool marked = false;
            if (!n && dc && !d.pages.hide_contracts && dc->contract > 0)
                under = strf(f.T("until %d"), dc->contract);
            if (n)
                for (size_t g = 0; g < d.grid.size() && g < d.pages.next.size(); ++g)
                    if (d.grid[g].id == c.id) {
                        const v13::UiNextSeat &q = d.pages.next[g][static_cast<size_t>(k)];
                        next_id = q.id, next_name = q.who;
                        under = q.id.empty() ? std::string() : q.under_contract ? f.T("Under contract") : f.T(status_name(q.status));
                        st = q.status;
                        marked = !q.id.empty() && !q.under_contract;
                    }
            const std::string &who = n ? next_id : c.now_id[k];
            const std::string name = who.empty() ? std::string(n ? f.T("to be decided") : f.T("tag|None")) : n ? next_name : c.now[k];
            const Spot sp = spot(f, id++, px - 10, y + 4, half + 20, 92);
            if (sp.on)
                ov::rect(s.p, px - 10, y + 4, half + 20, 92, kWhite);
            put(s, px, y + 34, head(44, who.empty() ? kSoft : sp.on ? kBlack : kWhite), name, half - (n ? 0 : 130), 27);
            if (!n && dc && dc->values.size() >= 2) { // his season
                put(s, px + half, y + 28, head(34, sp.on ? kBlack : kWhite, kRight), value_text(dc->value));
                spark(s, px + half - 110, y + 52, 100, 30, dc->values, sp.on ? kBlack : kSoft, 3);
            }
            if (marked)
                status_mark(s, px + 11, y + 74, 11, st, sp.on ? status_on_white(st) : status_colour(st), sp.on ? kWhite : kBlack);
            put(s, px + (marked ? 32 : 0), y + 74, body(23, marked && !sp.on ? status_colour(st) : sp.on ? kSoftOnWhite : kSoft), under, half - (n ? 32 : 130));
            if (sp.open && !who.empty())
                open_driver(who);
        }
        arrow(s, x2 + half + 18, y + 46, kSoft, 10);
        y += 100;
    }
    // who they are after
    y += 14;
    small_title(s, x2 - 40, y, w2 + 40, f.T("Comings and goings"));
    int shown = 0;
    for (const v13::UiMoveRow &m : d.pages.moves) {
        const bool comes = m.to_id == c.id, goes = m.from_id == c.id && !m.to_id.empty() && !comes;
        if (!(comes || goes) || m.steps == 0 || shown >= 5)
            continue;
        const float px = x2 - 40, w = w2 + 40;
        const Spot sp = spot(f, id++, px - 10, y, w + 20, 60);
        sp.on ? ov::rect(s.p, px - 10, y, w + 20, 60, kWhite) : rule(s, px, y, w);
        const uint32_t sc = sp.on ? status_on_white(m.status) : status_colour(m.status);
        status_mark(s, px + 12, y + 30, 12, m.status, sc, sp.on ? kWhite : kBlack);
        put(s, px + 40, y + 30, head(38, sp.on ? kBlack : kWhite), m.driver, 380, 26);
        if (goes)
            arrow(s, px + 432, y + 30, sp.on ? kBlack : kSoft);
        team_or(s, px + 460, y + 30, goes ? m.to_code : m.from_code, goes ? m.to_col : m.from_col, f.T("tag|None"));
        put(s, px + 560, y + 30, body(24, sc, kLeft, true), f.T(status_name(m.status)), 190);
        if (m.odds >= 0)
            put(s, px + w, y + 30, head(40, sp.on ? kBlack : kWhite, kRight), std::to_string(m.odds) + "%");
        y += 60;
        ++shown;
        if (sp.open)
            open_driver(m.driver_id);
    }
    if (!shown)
        small_line(s, x2 - 40, y, w2, f.T("Nothing moving right now."));
    // its young drivers and its latest moves
    y = std::max(y + 20, 690.0f);
    const float x3 = 960, w3 = 420, x4 = 1430, w4 = kW - kMargin - x4;
    float a = y, b = y;
    small_title(s, x3, a, w3, f.T("Reserve and juniors"));
    auto open_line = [&](const std::string &who, const std::string &text, bool bold) {
        const Spot sp = spot(f, id++, x3 - 10, a - 2, w3 + 20, 38);
        if (sp.on)
            ov::rect(s.p, x3 - 10, a - 2, w3 + 20, 38, kWhite);
        put(s, x3, a + 17, body(24, sp.on ? kBlack : bold ? kWhite : kSoft, kLeft, bold), text, w3);
        a += 40;
        if (sp.open)
            open_driver(who);
    };
    if (!c.reserve.empty())
        open_line(c.reserve_id, std::string(f.T("Reserve")) + ": " + c.reserve + (!c.reserve_shared.empty() ? " (" + c.reserve_shared + ")" : c.reserve_until > 0 ? ", " + strf(f.T("until %d"), c.reserve_until) : std::string()), true);
    for (size_t i = 0; i < c.juniors.size() && a + 38 <= 1004; ++i)
        if (const UiDriverCard *j = d.card(c.juniors[i].first))
            open_line(j->id, j->name + ", " + age_line(f, j->age) + ", " + value_text(j->value) + "/" + value_text(j->potential), false);
    if (c.juniors.empty() && c.reserve.empty())
        small_line(s, x3, a, w3, f.T("Nobody waiting in the wings."));
    small_title(s, x4, b, w4, f.T("Latest moves"));
    for (size_t i = 0; i < c.moves.size() && b + 34 <= 940; ++i)
        small_line(s, x4, b, w4, c.moves[i]);
    if (c.moves.empty())
        small_line(s, x4, b, w4, f.T("None yet."));
    if (!c.awards.empty() && b + 60 <= 1000)
        small_line(s, x4, b, w4, std::string(f.T("Honours")) + ": " + c.awards.back(), kWhite, true);
    place_in_list(f);
    extra.push_back({"", "C", f.T("Compare")});
    prefer = kButton + 1;
}

// ----- side by side -------------------------------------------------------------------------------

struct Versus {
    std::string label, a, b;
    int better = 0; // -1 the left one, 1 the right one
};

void versus(const Frame &f, bool drivers_, const std::string &ida, const std::string &idb)
{
    const Stage &s = f.s;
    const OverlayData &d = f.d;
    std::string name[2], sub[2], word[2];
    uint32_t col[2] = {};
    std::vector<Versus> rows;
    auto num = [&](const char *label, float a, float b, bool low = false) {
        if (a > 0 || b > 0)
            rows.push_back({label, value_text(a), value_text(b), std::lround(a) == std::lround(b) ? 0 : (a > b) != low ? -1 : 1});
    };
    if (drivers_) {
        const UiDriverCard *c[2] = {d.card(ida), d.card(idb)};
        if (!c[0] || !c[1]) {
            ui4::close_card();
            return;
        }
        for (int i = 0; i < 2; ++i) {
            name[i] = c[i]->name;
            word[i] = capitals(c[i]->id, c[i]->name);
            col[i] = c[i]->col;
            sub[i] = place_of(f, *c[i]) + ", " + age_line(f, c[i]->age);
            if (!d.pages.hide_contracts && c[i]->contract > 0)
                sub[i] += ", " + strf(f.T("until %d"), c[i]->contract);
        }
        num(f.T("Value"), c[0]->value, c[1]->value);
        num(f.T("Potential"), c[0]->potential, c[1]->potential);
        const char *rating_en[] = {"Pace", "Racecraft", "Awareness", "Experience", "Focus"};
        for (int i = 0; i < 5; ++i)
            num(f.T(rating_en[i]), c[0]->rating[i], c[1]->rating[i]);
        if (d.round > 0) {
            num(f.T("Points"), static_cast<float>(c[0]->points), static_cast<float>(c[1]->points));
            num(f.T("Podiums"), static_cast<float>(c[0]->podiums), static_cast<float>(c[1]->podiums));
        }
        if (c[0]->salary.size() > 1 && c[1]->salary.size() > 1)
            rows.push_back({f.T("Salary a year"), c[0]->salary, c[1]->salary, 0});
    } else {
        const UiTeamCard *c[2] = {d.team_card(ida), d.team_card(idb)};
        if (!c[0] || !c[1]) {
            ui4::close_card();
            return;
        }
        for (int i = 0; i < 2; ++i) {
            name[i] = c[i]->name;
            word[i] = c[i]->code;
            col[i] = c[i]->col;
            sub[i] = home13::surname(c[i]->now[0]) + (c[i]->now[1].empty() ? "" : ", " + home13::surname(c[i]->now[1]));
        }
        if (d.round > 0 && c[0]->rank > 0 && c[1]->rank > 0) {
            rows.push_back({f.T("Constructors"), "P" + std::to_string(c[0]->rank), "P" + std::to_string(c[1]->rank), c[0]->rank < c[1]->rank ? -1 : 1});
            num(f.T("Points"), static_cast<float>(c[0]->points), static_cast<float>(c[1]->points));
        }
        num(f.T("Car"), c[0]->performance, c[1]->performance);
        num(f.T("Prestige"), c[0]->prestige, c[1]->prestige);
        num(f.T("Budget"), c[0]->budget, c[1]->budget);
        num(f.T("Technical director"), c[0]->td_rating, c[1]->td_rating);
        auto open = [&](const std::string &id) {
            const auto it = d.pages.open_seats.find(id);
            return it == d.pages.open_seats.end() ? 0 : it->second;
        };
        if (!d.finalised && !d.real)
            rows.push_back({f.T("Seats still open"), std::to_string(open(ida)), std::to_string(open(idb)), 0});
        int interest[2] = {-1, -1};
        for (const UiSuitor &t : d.future.suitors)
            for (int i = 0; i < 2; ++i)
                if (t.id == (i ? idb : ida))
                    interest[i] = t.interest;
        if (interest[0] >= 0 && interest[1] >= 0)
            rows.push_back({f.T("Interest in you"), std::to_string(interest[0]) + "%", std::to_string(interest[1]) + "%", interest[0] == interest[1] ? 0 : interest[0] > interest[1] ? -1 : 1});
    }
    const float y0 = s.top() + kNavH, y1 = s.bottom();
    constexpr float at = 837;
    if (under_white(col[0], 0.30f) == under_white(col[1], 0.30f))
        col[1] = 0x34363B; // team-mates: one side in grey, or the line would part nothing
    const uint32_t a = ui::rgb(under_white(col[0] ? col[0] : 0x55585D, 0.30f)), b = ui::rgb(under_white(col[1] ? col[1] : 0x34363B, 0.30f));
    ov::gradient(s.p, s.left(), y0, s.right() - s.left(), y1 - y0, b, ui::shade(b, 0.4f));
    {
        Lean lean(s.p, kH);
        ov::gradient(s.p, s.left() - 500, y0, at - s.left() + 500, y1 - y0, a, ui::shade(a, 0.4f));
    }
    letters(s, 30, 300, 470, word[0], 0xFFFFFF22, true, kBlack, kLeft);
    letters(s, kW - 30, 300, 470, word[1], 0xFFFFFF22, true, kBlack, kRight);
    seam(s, at, kH, y0, y1, 16);
    put(s, 64, 200, head(124), name[0], 860, 60);
    put(s, 66, 284, body(28), sub[0], 860);
    put(s, kW - 64, 200, head(124, kWhite, kRight), name[1], 740, 60);
    put(s, kW - 66, 284, body(28, kWhite, kRight), sub[1], 740);
    const float h = std::min(90.0f, (1000 - 352) / static_cast<float>(std::max<size_t>(1, rows.size())));
    for (size_t i = 0; i < rows.size(); ++i) {
        const Versus &v = rows[i];
        const float cy = 352 + h * (static_cast<float>(i) + 0.5f), cx = lean_x(at, kH, cy), z = std::min(76.0f, h * 0.86f);
        const float lw = std::min(300.0f, ui::text_w(s.p, body(25, kWhite, kCenter, true), v.label) + 36);
        ov::rect(s.p, cx - lw / 2, cy - 22, lw, 44, kBlack);
        put(s, cx, cy, body(25, kWhite, kCenter, true), v.label, lw - 24);
        put(s, cx - 184, cy, head(z, v.better > 0 ? 0xFFFFFF99 : kWhite, kRight), v.a, 330, 30);
        put(s, cx + 184, cy, head(z, v.better < 0 ? 0xFFFFFF99 : kWhite), v.b, 330, 30);
    }
    // the arrows change the one at the right
    if (f.live) {
        std::vector<std::string> all;
        if (drivers_)
            for (const UiDriver &u : d.drivers)
                all.push_back(u.id);
        else
            for (const UiTeam &t : d.teams)
                all.push_back(t.id);
        const int step = f.in.key_typed(VK_RIGHT) || f.in.pad_hit(ov::pad::right) || f.in.pad_hit(ov::pad::rb) ? 1 : f.in.key_typed(VK_LEFT) || f.in.pad_hit(ov::pad::left) || f.in.pad_hit(ov::pad::lb) ? -1 : 0;
        if (step && all.size() > 2) {
            const int n = static_cast<int>(all.size());
            int i = static_cast<int>(std::find(all.begin(), all.end(), idb) - all.begin());
            i = i >= n ? (step > 0 ? -1 : 0) : i;
            do
                i = (i + step + n) % n;
            while (all[static_cast<size_t>(i)] == ida);
            ui4::modal_id = ida + "|" + all[static_cast<size_t>(i)];
        }
    }
    extra.push_back({"LB RB", "< >", drivers_ ? f.T("Change driver") : f.T("Change team")});
    extra.push_back({"B", "Esc", f.T("Back")});
}

// ----- the search ---------------------------------------------------------------------------------

void search(const Frame &f, float t)
{
    using namespace ui4;
    const Stage &s = f.s;
    const OverlayData &d = f.d;
    if (t > 0.05f) // not the key that opened it
        type_into(f.in, gquery);
    struct Hit {
        int kind;
        const std::string *id, *name;
        std::string sub, code;
        uint32_t col;
        float score;
    };
    static std::vector<Hit> hits;
    hits.clear();
    const std::string q = lower(gquery);
    auto has = [&](const std::string &x) { return !q.empty() && lower(x).find(q) != std::string::npos; };
    for (const UiTeamCard &c : d.team_cards)
        if (has(c.name) || (!q.empty() && lower(c.code) == q))
            hits.push_back({K_TEAM, &c.id, &c.name, f.T("Team"), c.code, c.col, 1000});
    for (const UiDriverCard &c : d.cards) {
        if (!q.empty() && !has(c.name) && !has(c.team))
            continue;
        const std::string ln = lower(c.name), last = lower(home13::surname(c.name));
        const bool starts = !q.empty() && (ln.rfind(q, 0) == 0 || last.rfind(q, 0) == 0);
        hits.push_back({K_DRIVER, &c.id, &c.name, place_of(f, c), c.code, c.col,
                        c.value + (starts ? 60.0f : 0.0f) + (has(c.name) ? 20.0f : 0.0f)});
    }
    std::stable_sort(hits.begin(), hits.end(), [](const Hit &a, const Hit &b) { return a.score > b.score; });
    if (hits.size() > 9)
        hits.resize(9);
    ov::rect(s.p, s.left(), s.top(), s.right() - s.left(), s.bottom() - s.top(), kBlack);
    // what is typed
    const std::string shown = gquery.empty() ? std::string(f.T("Search a driver or a team")) : gquery;
    const float w = put(s, kMargin, 190, head(110, gquery.empty() ? 0x55585DFF : kWhite), shown, 1700, 60);
    if (std::fmod(ui::clock_s(), 1.0f) < 0.55f)
        ov::rect(s.p, kMargin + (gquery.empty() ? -14.0f : w + 10), 138, 6, 100, kRed);
    ov::rect(s.p, kMargin, 262, 1824, 6, kWhite);
    const int n = static_cast<int>(hits.size());
    if (!n)
        put(s, kMargin, 330, body(28, kSoft), f.T("Nobody by that name."), 1000);
    for (int i = 0; i < n; ++i) {
        const Hit &h = hits[static_cast<size_t>(i)];
        const float y = 278 + 80 * static_cast<float>(i), cy = y + 40;
        const Spot sp = spot(f, kRows + i, s.left(), y, s.right() - s.left(), 80);
        sp.on ? ov::rect(s.p, s.left(), y, s.right() - s.left(), 80, kWhite) : rule(s, kMargin, y, 1824);
        team_or(s, kMargin + 6, cy, h.code, h.col, h.kind == K_TEAM ? f.T("Team") : f.T("tag|None"));
        put(s, 170, cy, head(52, sp.on ? kBlack : kWhite), *h.name, 900, 30);
        put(s, kW - kMargin, cy, body(26, sp.on ? kSoftOnWhite : kSoft, kRight), h.sub, 600);
        if (sp.open) {
            const std::string id = *h.id; // the search waits underneath: Esc goes back to it
            h.kind == K_TEAM ? open_team(id) : open_driver(id);
            return;
        }
    }
    prefer = kRows;
    extra.push_back({"B", "Esc", f.T("Back")});
}

// the open card, in place of the page; false when there is none (any more)
bool card_page(const Frame &f)
{
    using namespace ui4;
    if (!modal)
        return false;
    const float t = std::chrono::duration<float>(Clock::now() - modal_at).count();
    const std::string id = modal_id;
    if (modal == K_SEARCH) {
        search(f, t);
    } else if (modal == K_DRIVER) {
        const UiDriverCard *c = f.d.card(id);
        if (!c) {
            close_card();
            return modal != 0;
        }
        driver_card(f, *c);
    } else if (modal == K_TEAM) {
        const UiTeamCard *c = f.d.team_card(id);
        if (!c) {
            close_card();
            return modal != 0;
        }
        team_card(f, *c);
    } else {
        const size_t bar = id.find('|');
        versus(f, modal == kCompareDrivers, id.substr(0, bar), bar == std::string::npos ? std::string() : id.substr(bar + 1));
    }
    return true;
}

} // namespace board
