// 1.3.0: Scouting (Shortlist, Formula 2, Free agents) and Archive (Season, Records, Awards).

namespace board {

void shortlist(const Frame &f)
{
    const Stage &s = f.s;
    const OverlayData &d = f.d;
    if (d.scout.empty()) {
        title(f, f.T("Scouting"));
        nothing(f, f.T("The scout has no names yet"), d.real ? f.T("In history mode the real drivers come, so there is nobody to scout.") : f.T("The list fills once drivers are available for next season."));
        return;
    }
    static std::vector<const UiScout *> rows;
    rows.clear();
    Listed &l = lists[kShortlist];
    for (const UiScout &u : d.scout)
        if (l.filter == 0 || (l.filter == 1 && u.status == "free") || (l.filter == 2 && u.status == "expiring") || (l.filter == 3 && u.status == "f2"))
            rows.push_back(&u);
    float best = 0;
    for (const UiScout &u : d.scout)
        best = std::max(best, u.fit);
    const int by = l.sort, n = static_cast<int>(rows.size());
    std::stable_sort(rows.begin(), rows.end(), [&](const UiScout *a, const UiScout *b) {
        return by == 1 ? a->value > b->value : by == 2 ? a->potential > b->potential : by == 3 ? a->age < b->age : by == 4 ? a->name < b->name : a->fit > b->fit;
    });
    std::vector<std::string> all;
    for (const UiScout *u : rows)
        all.push_back(u->id);
    auto status = [&](const UiScout &u) { return u.status == "free" ? f.T("Free agent") : u.status == "expiring" ? f.T("Contract ending") : f.T("Formula 2"); };
    auto fit = [&](const UiScout &u) { return static_cast<int>(std::lround(100 * std::clamp(1.0f - (best - u.fit) / 25.0f, 0.1f, 1.0f))); };
    l.cur = std::clamp(l.cur, 0, std::max(0, n - 1));
    if (n) {
        const UiScout &u = *rows[static_cast<size_t>(focus >= kRows && focus < kRows + n ? focus - kRows : l.cur)];
        std::vector<std::pair<std::string, std::string>> facts = {{f.T("Would come"), u.interest >= 2 ? f.T("Keen") : u.interest == 1 ? f.T("Open to it") : f.T("Hard to convince")}, {f.T("Salary a year"), u.salary}};
        if (!u.trait.empty())
            facts.push_back({f.T("Character"), trait_text(f, u.trait)});
        driver_side(f, u.id, all, u.team.empty() ? std::string(status(u)) : u.team, facts);
    }
    title(f, f.T("Scouting"));
    toolbar(f, kShortlist, 234, {f.T("Fit"), f.T("Value"), f.T("Potential"), f.T("Age"), f.T("Name")}, {f.T("filter|All"), f.T("Free agents"), f.T("Contract ending"), f.T("Formula 2")}, n, 1168);
    if (!n) {
        nothing(f, f.T("Nothing here"), f.T("Try another filter."));
        return;
    }
    const float hy = 276;
    put(s, kMargin, hy, body(22, kSoft), d.scout_own ? std::string(f.T("For your second seat; you sign them in My Team")) : !d.scout_team.empty() ? home13::words(f.T("Beside you at %1"), d.scout_team) : std::string(f.T("For your team's seat next season")), 440);
    put(s, 640, hy, body(22, kSoft, kRight), f.T("Age"), 90);
    put(s, 780, hy, body(22, kSoft, kRight), f.T("Value"), 120);
    put(s, 940, hy, body(22, kSoft, kRight), f.T("Potential"), 150);
    put(s, 1160, hy, body(22, kSoft, kRight), f.T("Fit"), 200);
    list(f, kShortlist, kRows, kMargin, 298, 1120, 79, n, true, [&](int i, const RowAt &r) {
        const UiScout &u = *rows[static_cast<size_t>(i)];
        put(s, kMargin, r.cy, head(46, r.ink), u.name, 420, 28);
        if (!u.code.empty())
            tag(s, 490, r.cy, u.code, u.col);
        else
            tag_none(s, 490, r.cy, u.status == "f2" ? "F2" : f.T("tag|None"));
        put(s, 640, r.cy, body(27, r.ink, kRight), std::to_string(d.card(u.id) ? d.card(u.id)->age : u.age));
        put(s, 780, r.cy, head(46, r.ink, kRight), value_text(u.value));
        put(s, 940, r.cy, head(46, r.ink, kRight), value_text(u.potential));
        put(s, 1160, r.cy, head(56, r.ink, kRight), std::to_string(fit(u)) + "%");
        if (r.open)
            open_from(ui4::K_DRIVER, u.id, all);
    });
}

// Formula 2's table and the free agents: the same columns
void prospects(const Frame &f, bool f2)
{
    const Stage &s = f.s;
    const OverlayData &d = f.d;
    const std::vector<UiDriver> &from = f2 ? d.f2 : d.free_agents;
    const Key key = f2 ? kFormula2 : kFree;
    const char *head_text = f2 ? f.T("Formula 2") : f.T("Free agents");
    if (from.empty()) {
        title(f, head_text);
        nothing(f, f2 ? f.T("No Formula 2 table yet") : f.T("Nobody is free now"), f2 ? f.T("It fills as the season goes on.") : f.T("Drivers without a seat show here."));
        return;
    }
    Listed &l = lists[key];
    static std::vector<std::pair<int, const UiDriver *>> rows; // his place, and him
    rows.clear();
    for (size_t i = 0; i < from.size(); ++i) {
        const UiDriver &u = from[i];
        if (f2 || l.filter == 0 || (l.filter == 1 && u.role == "reserve") || (l.filter == 2 && u.role == "academy") || (l.filter == 3 && u.role == "away") || (l.filter == 4 && u.role.empty()))
            rows.push_back({static_cast<int>(i) + 1, &u});
    }
    const int by = l.sort, n = static_cast<int>(rows.size());
    if (by || !f2)
        std::stable_sort(rows.begin(), rows.end(), [&](const auto &x, const auto &y) {
            const UiDriver *a = x.second, *b = y.second;
            const int k = f2 ? by - 1 : by;
            return k == 1 ? a->value > b->value : k == 2 ? a->age < b->age : k == 3 ? a->name < b->name : a->potential > b->potential;
        });
    std::vector<std::string> all;
    for (const auto &r : rows)
        all.push_back(r.second->id);
    auto role = [&](const UiDriver &u) {
        return u.role == "reserve" ? std::string(f.T("Reserve")) : u.role == "academy" ? std::string(f.T("Academy")) : u.role == "away" ? std::string(f.T("Races in")) + " " + u.role_code : u.kind == "legend" ? std::string(f.T("Legend")) : u.kind == "f2" && !f2 ? std::string(f.T("Formula 2")) : std::string();
    };
    l.cur = std::clamp(l.cur, 0, std::max(0, n - 1));
    if (n) {
        const auto &[place, u] = rows[static_cast<size_t>(focus >= kRows && focus < kRows + n ? focus - kRows : l.cur)];
        std::vector<std::pair<std::string, std::string>> facts;
        if (f2)
            facts.push_back({f.T("In the table"), "P" + std::to_string(place)});
        if (const std::string r = role(*u); !r.empty() && u->role != "away")
            facts.push_back({f.T("Role"), u->role_code.empty() ? r : r + ", " + u->role_code});
        if (!u->last_team.empty())
            facts.push_back({f.T("Last team"), u->last_team});
        if (!u->trait.empty())
            facts.push_back({f.T("Character"), trait_text(f, u->trait)});
        driver_side(f, u->id, all, f2 ? std::string(f.T("Formula 2")) : u->role == "away" ? role(*u) : std::string(f.T("Free agent")), facts);
    }
    title(f, head_text);
    std::vector<std::string> sorts = {f.T("Potential"), f.T("Value"), f.T("Age"), f.T("Name")};
    if (f2)
        sorts.insert(sorts.begin(), f.T("Position"));
    const float after = toolbar(f, key, 234, sorts, f2 ? std::vector<std::string>{} : std::vector<std::string>{f.T("filter|All"), f.T("Reserves"), f.T("Academies"), f.T("In other series"), f.T("Without a role")}, n, 1168);
    if (!n) {
        nothing(f, f.T("Nothing here"), f.T("Try another filter."));
        return;
    }
    // 1.4.2: a young driver, to another academy
    if (const std::string &who = rows[static_cast<size_t>(std::clamp(focus >= kRows && focus < kRows + n ? focus - kRows : l.cur, 0, n - 1))].second->id; d.hand.young.count(who)) {
        bool hit = f.live && f.in.key_pressed('M');
        chip(f, kChipA, after, 234, "M", f.T("Move to an academy"), hit);
        if (hit) {
            open_list(Choosing::academy);
            choosing.driver_id = who;
            return;
        }
    }
    const float hy = 276;
    put(s, 116, hy, body(22, kSoft), f.T("Driver"), 380);
    put(s, 560, hy, body(22, kSoft), f2 ? f.T("Academy") : f.T("Role"), 200);
    put(s, 860, hy, body(22, kSoft, kRight), f.T("Age"), 90);
    put(s, 1000, hy, body(22, kSoft, kRight), f.T("Value"), 120);
    put(s, 1160, hy, body(22, kSoft, kRight), f.T("Potential"), 150);
    list(f, key, kRows, kMargin, 298, 1120, 71, n, true, [&](int i, const RowAt &r) {
        const auto &[place, u] = rows[static_cast<size_t>(i)];
        put(s, kMargin, r.cy, body(27, r.soft, kLeft, true), std::to_string(f2 ? place : i + 1));
        put(s, 116, r.cy, head(44, r.ink), u->name, 420, 28);
        if (u->role == "away") {
            put(s, 560, r.cy, body(24, r.soft), role(*u), 220);
        } else if (!u->role_code.empty()) {
            tag(s, 566, r.cy, u->role_code, u->role_col);
            if (!f2)
                put(s, 652, r.cy, body(24, r.soft), role(*u), 140);
        } else {
            put(s, 560, r.cy, body(24, r.soft), role(*u), 220);
        }
        put(s, 860, r.cy, body(27, r.ink, kRight), std::to_string(u->age));
        put(s, 1000, r.cy, head(46, r.ink, kRight), value_text(u->value));
        put(s, 1160, r.cy, head(46, r.ink, kRight), value_text(u->potential));
        if (r.open)
            open_from(ui4::K_DRIVER, u->id, all);
    });
}

// ----- the archive --------------------------------------------------------------------------------

const char *move_text(const Frame &f, const std::string &k)
{
    return k == "transfer" ? f.T("Transfer") : k == "renewal" ? f.T("Renewal") : k == "promotion" ? f.T("Promotion") : k == "comeback" ? f.T("Comeback") : k == "retirement" ? f.T("Retires")
           : k == "sacked" ? f.T("Sacked") : k == "replaced" ? f.T("Comes in") : k == "promoted" ? f.T("Promoted") : k == "demoted" ? f.T("Demoted") : f.T("Leaves F1");
}

void season(const Frame &f)
{
    using Group = v13::UiMoveRow::Group;
    const Stage &s = f.s;
    const OverlayData &d = f.d;
    Listed &l = lists[kSeason];
    std::vector<int> years = {d.year};
    for (const v13::UiPastMove &m : d.pages.history)
        if (std::find(years.begin(), years.end(), m.year) == years.end())
            years.push_back(m.year);
    std::sort(years.rbegin(), years.rend());
    std::vector<std::string> names;
    for (int y : years)
        names.push_back(std::to_string(y));
    l.filter = std::clamp(l.filter, 0, static_cast<int>(years.size()) - 1);
    const int year = years[static_cast<size_t>(l.filter)];
    title(f, strf(f.T("Season %d"), year), kW - kMargin);
    float after = kMargin;
    if (years.size() > 1)
        after = toolbar(f, kSeason, 232, {}, names, -1, 0);
    if (book_of(year)) { // 1.4.2
        bool hit = f.live && f.in.key_pressed('J');
        chip(f, kChipA, after, 232, "J", f.T("Open the yearbook"), hit);
        if (hit) {
            reading = {true};
            for (size_t i = 0; i < d.books.size(); ++i)
                if (d.books[i].year == year)
                    reading.at = static_cast<int>(i);
            jumped = true;
            return;
        }
    }
    // the year in figures
    static std::vector<const v13::UiPastMove *> rows;
    rows.clear();
    int out = 0, renewals = 0;
    for (const v13::UiPastMove &m : d.pages.history)
        if (m.year == year) {
            rows.push_back(&m);
            out += m.kind == "retirement" || m.kind == "left";
            renewals += m.kind == "renewal";
        }
    float x = kMargin;
    auto big = [&](int v, const char *label, uint32_t col = kWhite) {
        const float w = std::max(put(s, x, 322, head(130, col), std::to_string(v)), put(s, x, 404, body(26), label, 330));
        x += w + 70;
    };
    if (year == d.year) {
        int sealed = 0, talks = 0, rumours = 0;
        for (const v13::UiMoveRow &m : d.pages.moves) {
            sealed += m.group == Group::signed_up && m.steps == 4;
            talks += m.group == Group::open && m.steps >= 2;
            rumours += m.group == Group::open && m.steps == 1;
        }
        big(sealed, f.T("Signed"));
        big(talks, f.T("In talks"));
        big(rumours, f.T("Rumours"));
        if (!d.real && !d.finalised)
            big(d.home.open_seats, f.T("Seats still open"), kRed);
        big(static_cast<int>(rows.size()) - renewals, f.T("Moves made"));
    } else {
        big(static_cast<int>(rows.size()) - renewals - out, f.T("Moves made"));
        big(renewals, f.T("Renewals"));
        big(out, f.T("Exits"));
    }
    put(s, kMargin, 480, head(48), f.T("The moves of the year"), 1000);
    std::vector<std::string> all;
    for (const v13::UiPastMove *m : rows)
        all.push_back(m->driver_id);
    if (rows.empty())
        put(s, kMargin, 546, body(26, kSoft), f.T("Nobody has changed seats yet."), 1000);
    list(f, kSeason, kRows, kMargin, 512, 1130, 71, static_cast<int>(rows.size()), false, [&](int i, const RowAt &r) {
        const v13::UiPastMove &m = *rows[static_cast<size_t>(i)];
        put(s, kMargin, r.cy, body(23, r.soft), m.round > 0 ? strf(f.T("Round %d"), m.round) : std::string(f.T("Winter")), 130);
        put(s, 194, r.cy, head(42, r.ink), m.driver, 430, 27);
        put(s, 646, r.cy, body(25, r.soft), move_text(f, m.kind), 250);
        team_or(s, 926, r.cy, m.from_code, m.from_col, f.T("tag|None"));
        arrow(s, 1014, r.cy, r.ink);
        team_or(s, 1044, r.cy, m.to_code, m.to_col, f.T("tag|None"));
        if (r.open)
            open_from(ui4::K_DRIVER, m.driver_id, all);
    });
    // who went up and down since the first race, or who won that year's awards
    const float x2 = 1250, w2 = kW - kMargin - x2;
    if (year == d.year) {
        put(s, x2, 480, head(48), f.T("Up and down this season"), w2);
        std::vector<std::pair<float, const UiDriverCard *>> move;
        for (const UiDriver &u : d.drivers)
            if (const UiDriverCard *c = d.card(u.id)) { // from his first race of the season: 0 while he wasn't in it
                const auto first = std::find_if(c->values.begin(), c->values.end(), [](float v) { return v > 1; });
                if (c->values.end() - first >= 2)
                    move.push_back({c->values.back() - *first, c});
            }
        std::stable_sort(move.begin(), move.end(), [](const auto &a, const auto &b) { return a.first > b.first; });
        if (move.empty())
            put(s, x2, 546, body(26, kSoft), f.T("The changes show after two races."), w2);
        while (move.size() > 7)
            move.erase(move.begin() + static_cast<long>(move.size() / 2));
        float y = 512;
        for (size_t i = 0; i < move.size(); ++i, y += 71) {
            const UiDriverCard &c = *move[i].second;
            const Spot sp = spot(f, kRows2 + static_cast<int>(i), x2 - 16, y, w2 + 32, 71);
            sp.on ? ov::rect(s.p, x2 - 16, y, w2 + 32, 71, kWhite) : rule(s, x2, y, w2);
            team_or(s, x2 + 6, y + 35.5f, c.code, c.col, f.T("tag|None"));
            put(s, x2 + 96, y + 35.5f, head(42, sp.on ? kBlack : kWhite), c.name, w2 - 220, 27);
            change(s, kW - kMargin, y + 35.5f, move[i].first, 46, kRight, sp.on);
            if (sp.open)
                open_driver(c.id);
        }
    } else {
        put(s, x2, 480, head(48), f.T("Awards"), w2);
        float y = 512;
        for (const UiAward &a : d.awards)
            if (a.year == year && y + 76 <= kListEnd) {
                rule(s, x2, y, w2);
                put(s, x2, y + 24, body(23, kSoft), ss::text::award_title(d.lang, a.key), w2);
                put(s, x2, y + 56, head(38), a.name, w2, 26);
                y += 82;
            }
        if (y < 513)
            put(s, x2, 546, body(26, kSoft), f.T("None yet."), w2);
    }
}

void records(const Frame &f)
{
    const Stage &s = f.s;
    const OverlayData &d = f.d;
    title(f, f.T("Records"), kW - kMargin);
    if (d.records.empty()) {
        nothing(f, f.T("No records yet"), f.T("They start with the first race of your career."));
        return;
    }
    const float h = std::min(150.0f, (kListEnd - 236) / static_cast<float>(d.records.size()));
    for (size_t i = 0; i < d.records.size(); ++i) {
        const UiRecord &r = d.records[i];
        const float y = 236 + h * static_cast<float>(i), cy = y + h / 2;
        const UiDriverCard *who = nullptr;
        for (const UiDriverCard &c : d.cards)
            if (c.name == r.name)
                who = &c;
        const Spot sp = spot(f, kRows + static_cast<int>(i), s.left(), y, s.right() - s.left(), h);
        sp.on ? ov::rect(s.p, s.left(), y, s.right() - s.left(), h, kWhite) : rule(s, kMargin, y, 1824);
        const uint32_t ink = sp.on ? kBlack : kWhite, soft = sp.on ? kSoftOnWhite : kSoft;
        const char *what = r.key == "titles" ? f.T("Most titles") : r.key == "wins" ? f.T("Most wins") : r.key == "podiums" ? f.T("Most podiums") : r.key == "starts" ? f.T("Most races") : f.T("Most points");
        put(s, 300, cy, head(std::min(130.0f, h * 0.86f), ink, kRight), std::to_string(r.value));
        put(s, 350, cy, body(28, soft), what, 380);
        put(s, 760, cy, head(64, ink), r.name, 640, 34);
        put(s, kW - kMargin - 110, cy, body(25, soft, kRight), r.detail, 320);
        if (who && !who->code.empty())
            tag(s, kW - kMargin - 78, cy, who->code, who->col);
        if (sp.open && who)
            open_driver(who->id);
    }
    prefer = kRows;
}

void awards(const Frame &f)
{
    const Stage &s = f.s;
    const OverlayData &d = f.d;
    title(f, f.T("Awards"), kW - kMargin);
    if (d.awards.empty()) {
        nothing(f, f.T("No awards yet"), f.T("They are handed out when the season ends."));
        return;
    }
    // newest season first, the champion on top of each
    static std::vector<const UiAward *> rows;
    rows.clear();
    for (const UiAward &a : d.awards)
        rows.push_back(&a);
    auto rank = [](const UiAward *a) { return a->key == "champion" ? 0 : a->key == "constructors" ? 1 : a->key == "rookie" ? 2 : a->key == "overachiever" ? 3 : 4; };
    std::stable_sort(rows.begin(), rows.end(), [&](const UiAward *a, const UiAward *b) { return a->year != b->year ? a->year > b->year : rank(a) < rank(b); });
    list(f, kAwards, kRows, kMargin, 236, 1820, 86, static_cast<int>(rows.size()), false, [&](int i, const RowAt &r) {
        const UiAward &a = *rows[static_cast<size_t>(i)];
        const bool first = i == 0 || rows[static_cast<size_t>(i) - 1]->year != a.year;
        put(s, kMargin, r.cy, head(56, first ? r.ink : r.soft), std::to_string(a.year));
        put(s, 210, r.cy, body(27, r.soft, kLeft, true), ss::text::award_title(d.lang, a.key), 400);
        put(s, 650, r.cy, head(a.key == "champion" ? 62.0f : 48.0f, r.ink), a.name, 620, 30);
        put(s, 1860, r.cy, body(26, r.soft, kRight), a.detail, 540);
        if (r.open) {
            for (const UiDriverCard &c : d.cards)
                if (c.name == a.name) {
                    open_driver(c.id);
                    return;
                }
            for (const UiTeamCard &c : d.team_cards)
                if (c.name == a.name) {
                    open_team(c.id);
                    return;
                }
        }
    });
}

} // namespace board
