// 1.3.0: Market: Moves (every deal, whoever leaves, the stand-ins), Timeline (what each move opens) and News.

namespace board {

void moves_side(const Frame &f, const v13::UiMoveRow &m, const std::vector<std::string> &all)
{
    const Stage &s = f.s;
    const uint32_t col = m.to_col ? m.to_col : m.from_col;
    side_ground(f, col, !m.to_code.empty() ? m.to_code : m.from_code);
    const float r = kW - kMargin;
    const char *state = f.T(status_name(m.status));
    const float sw = put(s, r, 146, body(27, kWhite, kRight, true), state, 400); // on a team's colour the state's own doesn't read
    status_mark(s, r - sw - 24, 146, 13, m.status, kWhite, 0x17181CFF);
    put(s, r, 222, head(92, kWhite, kRight), m.you ? m.driver : home13::surname(m.driver), 420, 50);
    if (!m.to.empty())
        put(s, r, 304, head(72, kWhite, kRight), m.to, 420, 44);
    if (m.steps > 0) { // how far it is
        const char *steps_en[] = {"Rumour", "Negotiating", "Pending", "Confirmed"};
        const float w = 118, x0 = r - 4 * w;
        for (int i = 0; i < 4; ++i)
            para(s, x0 + w * static_cast<float>(i) + 4, 378, w - 8, 14, i < m.steps ? kWhite : 0xFFFFFF38);
        put(s, r, 418, body(23, kSoft, kRight), f.T(steps_en[std::clamp(m.steps - 1, 0, 3)]), 440);
    }
    const UiDriverCard *c = f.d.card(m.driver_id);
    const UiTeamCard *now = f.d.team_card(m.from_id), *next = f.d.team_card(m.to_id);
    Facts line{s, kTextX - 14, 470, kTextW + 14};
    line(f.T("From"), m.from);
    line(f.T("Seasons"), m.group == v13::UiMoveRow::Group::standin || m.steps == 0 ? std::string() : m.years);
    if (m.group == v13::UiMoveRow::Group::standin)
        line(f.T("In for"), m.note), line(f.T("When"), m.years);
    if (now && next && now->rank > 0 && next->rank > 0 && now != next)
        line(f.T("Constructors"), strf("P%d > P%d", now->rank, next->rank));
    if (c && !f.d.pages.hide_contracts && c->contract > 0 && m.group != v13::UiMoveRow::Group::standin)
        line(f.T("Contract now"), std::to_string(c->contract));
    line(f.T("Waits for"), m.waits);
    if (!m.source.empty())
        line(f.T("Source"), m.source + (m.reliability > 0 ? strf(", %d/5", m.reliability) : std::string()));
    float x = 1322;
    if (act(f, kButton, x, 912, f.T("Open the card")))
        open_from(ui4::K_DRIVER, m.driver_id, all);
    else if ((!m.to_id.empty() || !m.from_id.empty()) && act(f, kButton + 1, x, 912, f.T("Open the team"), Button::white))
        open_team(!m.to_id.empty() ? m.to_id : m.from_id);
}

void moves(const Frame &f)
{
    using Group = v13::UiMoveRow::Group;
    const Stage &s = f.s;
    static std::vector<const v13::UiMoveRow *> rows;
    rows.clear();
    const int show = lists[kMoves].filter;
    for (const v13::UiMoveRow &m : f.d.pages.moves)
        if (show == 0 || (show == 1 && m.group == Group::open) || (show == 2 && m.group == Group::signed_up) || (show == 3 && m.you) || (show == 4 && m.group == Group::standin) ||
            (show == 5 && m.group == Group::closed))
            rows.push_back(&m);
    if (f.d.pages.moves.empty()) {
        title(f, f.T("Market"));
        nothing(f, f.T("No moves yet"), f.T("Rumours start from the second race."));
        return;
    }
    std::vector<std::string> all;
    for (const v13::UiMoveRow *m : rows)
        all.push_back(m->driver_id);
    lists[kMoves].cur = std::clamp(lists[kMoves].cur, 0, std::max(0, static_cast<int>(rows.size()) - 1));
    if (!rows.empty())
        moves_side(f, *rows[static_cast<size_t>(focus >= kRows && focus < kRows + static_cast<int>(rows.size()) ? focus - kRows : lists[kMoves].cur)], all);
    title(f, f.T("Market"));
    toolbar(f, kMoves, 236, {}, {f.T("filter|All"), f.T("Open deals"), f.T("filter|Signed"), f.T("About you"), f.T("Stand-ins"), f.T("Fallen through")}, static_cast<int>(rows.size()), 1168);
    if (rows.empty()) {
        nothing(f, f.T("Nothing here"), f.T("Try another filter."));
        return;
    }
    list(f, kMoves, kRows, kMargin, 268, 1120, 74, static_cast<int>(rows.size()), true, [&](int i, const RowAt &r) {
        const v13::UiMoveRow &m = *rows[static_cast<size_t>(i)];
        const bool closed = m.group == Group::closed;
        put(s, kMargin, r.cy, head(44, closed ? r.soft : r.ink), m.driver, 330, 28);
        team_or(s, 402, r.cy, m.from_code, m.from_col, f.T("tag|None"));
        arrow(s, 486, r.cy, r.ink);
        team_or(s, 512, r.cy, m.to_code, m.to_col, f.T("tag|None"));
        said(s, 612, r, m.status, m.group == Group::standin ? f.T("Stand-in") : f.T(status_name(m.status)), 262);
        put(s, 886, r.cy, body(25, r.ink), m.years, 176);
        if (m.odds >= 0)
            put(s, 1160, r.cy, head(44, r.ink, kRight), std::to_string(m.odds) + "%");
        if (r.open)
            open_from(ui4::K_DRIVER, m.driver_id, all);
    });
}

// ----- the timeline -------------------------------------------------------------------------------

void timeline(const Frame &f)
{
    const Stage &s = f.s;
    const OverlayData &d = f.d;
    title(f, f.T("Market"), kW - kMargin);
    if (d.chains.empty()) {
        nothing(f, f.T("No chains yet"), f.T("When a signing leaves a seat open, the chain starts here."));
    } else {
        Listed &l = lists[kTimeline];
        const int n = static_cast<int>(d.chains.size());
        l.filter = std::clamp(l.filter, 0, n - 1);
        std::vector<std::string> names;
        for (int i = 0; i < n; ++i)
            names.push_back(strf(f.T("Chain %d of %d"), i + 1, n));
        if (n > 1)
            toolbar(f, kTimeline, 240, {}, names, -1, 0);
        const std::vector<UiLink> &chain = d.chains[static_cast<size_t>(std::clamp(l.filter, 0, n - 1))];
        // each move in turn, then the seat the last one leaves
        const int shown = std::min<int>(static_cast<int>(chain.size()), 5);
        const bool open_seat = !chain.empty() && !chain.back().from.empty();
        const int tiles = shown + (open_seat ? 1 : 0);
        const float w = std::min(430.0f, 1824.0f / static_cast<float>(tiles) - 24), y = 300, h = 300, o = h * kLean / 2;
        std::vector<std::string> all;
        for (const UiLink &x : chain)
            all.push_back(x.driver_id);
        for (int i = 0; i < tiles; ++i) {
            const bool seat = i == shown;
            const UiLink &x = chain[static_cast<size_t>(std::min(i, static_cast<int>(chain.size()) - 1))];
            const float tx = kMargin + o + static_cast<float>(i) * (w + 24), cx = tx + w / 2;
            const Status st = seat ? Status::unavailable : x.stage == 0 ? Status::rumour : x.stage == 1 ? Status::negotiating : x.stage == 2 ? Status::pending : Status::confirmed;
            const uint32_t col = seat ? (x.from_col ? x.from_col : 0x55585D) : (x.to_col ? x.to_col : 0x55585D);
            const bool solid = !seat && status_solid(st);
            const Spot sp = spot(f, kRows + i, tx - o, y, w, h + 170);
            if (solid) {
                para_gradient(s, tx, y, w - 20, h, ui::rgb(under_white(col, 0.30f)), ui::shade(ui::rgb(under_white(col, 0.30f)), 0.6f), false);
            } else {
                para(s, tx, y, w - 20, h, 0x15161AFF);
                const float pts[8] = {tx + o, y, tx + w - 20 + o, y, tx + w - 20 - o, y + h, tx - o, y + h};
                ov::polyline(s.p, pts, 4, 4, ui::rgb(col), true);
            }
            const std::string word = seat ? "?" : capitals(x.driver_id, x.driver);
            const float full = ui::text_w(s.p, giant(200), word), size = std::min(200.0f, 200 * (w - 110) / std::max(1.0f, full));
            letters(s, cx - 10, y + h / 2, size, word, solid ? kWhite : seat ? kSoft : status_colour(st), solid, 0x15161AFF, kCenter, 4);
            if (sp.on)
                para(s, tx - o, y + h + 8, w - 20, 8, kWhite);
            const float cap = tx - o;
            if (seat) {
                put(s, cap, y + h + 56, head(44), x.from, w - 20, 26);
                put(s, cap, y + h + 100, body(24, kSoft), f.T("Its seat is still open"), w - 20);
            } else {
                status_label(s, cap, y + h + 44, st, f.T(status_name(st)), 24, w - 20);
                put(s, cap, y + h + 88, head(44), home13::surname(x.driver), w - 20, 26);
                std::string line = x.to;
                if (x.stage < 3 && x.odds > 0)
                    line += ", " + std::to_string(x.odds) + "%";
                put(s, cap, y + h + 130, body(24, kSoft), line, w - 20);
            }
            if (sp.open)
                seat ? open_team([&] { for (const UiTeam &t : d.teams) if (t.name == x.from) return t.id; return std::string(); }()) : open_from(ui4::K_DRIVER, x.driver_id, all);
        }
        prefer = kRows;
    }
    // the signings that wait for their seat
    if (!d.waiting.empty()) {
        std::string line;
        for (size_t i = 0; i < d.waiting.size() && i < 5; ++i)
            line += (i ? ", " : "") + home13::surname(d.waiting[i].driver) + " (" + d.waiting[i].to + ")";
        const float w = put(s, kMargin, 786, body(25, kWhite, kLeft, true), f.T("Waiting for their seat:"), 500);
        put(s, kMargin + w + 12, 786, body(25, kSoft), line, 1800 - w);
    }
    // the season, race by race
    const std::vector<int> &told = d.pages.told;
    const int rounds = std::max(1, d.rounds);
    if (static_cast<int>(told.size()) > rounds) {
        const int most = std::max(3, *std::max_element(told.begin(), told.end()));
        const float w = 1824.0f / static_cast<float>(rounds), foot = 930;
        for (int i = 1; i <= rounds; ++i) {
            const float x = kMargin + w * static_cast<float>(i - 1), h = 100.0f * static_cast<float>(told[static_cast<size_t>(i)]) / static_cast<float>(most);
            const bool now = i == d.round;
            if (h > 0)
                para(s, x + 6 + h * kLean / 2, foot - 8 - h, w - 14, h, now ? kRed : kWhite);
            ov::rect(s.p, x, foot, w, 4, i <= d.round ? kWhite : kLine);
            if (w > 40 || i % 2 == 1 || now)
                put(s, x + w / 2, foot + 24, body(21, now ? kWhite : kSoft, kCenter, now), std::to_string(i));
        }
        put(s, kMargin, foot + 60, body(23, kSoft), f.T("Moves told each round"), 1700);
    }
}

// ----- the news -----------------------------------------------------------------------------------

int wanted_story = 0; // the race report, or Home, sent the player to it

void stories(const Frame &f)
{
    const Stage &s = f.s;
    const OverlayData &d = f.d;
    static std::vector<const UiNews *> rows;
    rows.clear();
    if (wanted_story)
        lists[kStories].filter = 0;
    const int show = lists[kStories].filter;
    for (const UiNews &n : d.news)
        if (show == 0 || (show == 1 && (n.kind == "official" || n.kind == "swap" || n.kind == "domino" || n.kind == "retirement")) || (show == 2 && (n.kind == "rumour" || n.kind == "talks")) ||
            (show == 3 && about_you(n)) || (show == 4 && (n.kind == "press" || n.kind == "press_reply" || n.kind == "media")))
            rows.push_back(&n);
    if (d.news.empty()) {
        title(f, f.T("Market"));
        nothing(f, f.T("The paddock is quiet"), f.T("No headlines yet: come back after the next race."));
        return;
    }
    if (wanted_story) {
        for (size_t i = 0; i < rows.size(); ++i)
            if (rows[i]->id == wanted_story) {
                focus = kRows + static_cast<int>(i);
                by_keys = true; // into view
            }
        mark_story(wanted_story);
        wanted_story = 0;
    }
    Listed &l = lists[kStories];
    l.cur = std::clamp(l.cur, 0, std::max(0, static_cast<int>(rows.size()) - 1));
    if (!rows.empty()) {
        const UiNews &n = *rows[static_cast<size_t>(focus >= kRows && focus < kRows + static_cast<int>(rows.size()) ? focus - kRows : l.cur)];
        const UiDriverCard *c = d.card(n.driver_id);
        const UiTeamCard *t = d.team_card(n.team_id);
        side_ground(f, t ? t->col : c ? c->col : 0, c ? capitals(c->id, c->name) : t ? t->code : std::string());
        const float r = kW - kMargin;
        put(s, r, 146, body(26, kWhite, kRight, true), n.round > 0 ? strf(f.T("Round %d"), n.round) + ", " + std::to_string(n.year) : std::to_string(n.year), 400);
        const Block b = fit_block(s, head(66, kWhite, kRight), n.title, 420, 4, 38);
        put_block(s, r, 172, b);
        const float y = std::max(470.0f, 172 + b.h + 30);
        const Block text = fit_block(s, body(26), n.body.substr(0, n.body.find('\n')), kTextW - 10, static_cast<int>((n.older.empty() ? 860 - y : 690 - y) / 34), 21);
        put_block(s, kTextX, y, text);
        if (!n.older.empty()) {
            float oy = std::max(y + text.h + 30, 700.0f);
            put(s, kTextX - 20, oy, body(25, kWhite, kLeft, true), f.T("Earlier"));
            oy += 22;
            for (size_t i = 0; i < n.older.size() && oy < 850; ++i, oy += 46) {
                ov::rect(s.p, kTextX - 24, oy, kTextW + 24, 2, 0xFFFFFF40);
                put(s, kTextX - 24, oy + 24, head(30), n.older[i], kTextW + 20, 22);
            }
        }
        float x = 1322;
        if (c && act(f, kButton, x, 912, f.T("Open the card")))
            open_driver(c->id);
        else if (t && act(f, kButton + 1, x, 912, f.T("Open the team"), c ? Button::white : Button::main))
            open_team(t->id);
    }
    title(f, f.T("Market"));
    toolbar(f, kStories, 236, {}, {f.T("filter|All"), f.T("Signings and exits"), f.T("Rumours"), f.T("About you"), f.T("Press")}, static_cast<int>(rows.size()), 1168);
    if (rows.empty()) {
        nothing(f, f.T("Nothing here"), f.T("Try another filter."));
        return;
    }
    list(f, kStories, kRows, kMargin, 268, 1120, 93, static_cast<int>(rows.size()), true, [&](int i, const RowAt &r) {
        const UiNews &n = *rows[static_cast<size_t>(i)];
        Status st;
        if (state_of(n.kind, st, n.topic))
            mark(s, kMargin + 15, r, st, 15);
        else
            para(s, kMargin + 8, r.cy - 13, 14, 26, r.soft);
        const UiTeamCard *t = d.team_card(n.team_id);
        const float room = 1120 - 56 - (t ? kTagW + 40 : 30);
        put(s, kMargin + 56, r.cy - 17, head(41, r.ink), n.title, room, 28);
        std::string first = ss::text::first_sentence(std::string_view(n.body).substr(0, n.body.find('\n')));
        put(s, kMargin + 56, r.cy + 22, body(23, r.soft), first, room, 21);
        if (t)
            tag(s, 1168 - kTagW - 12, r.cy, t->code, t->col);
        if (n.unread)
            para(s, 1168 - (t ? kTagW + 40 : 24), r.cy - 8, 12, 14, kRed);
        if (r.open)
            mark_story(n.id);
        if (r.open)
            n.driver_id.empty() || !d.card(n.driver_id) ? open_team(n.team_id) : open_driver(n.driver_id);
    });
}

} // namespace board
