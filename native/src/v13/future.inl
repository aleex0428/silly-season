// 1.3.0: Your future: Overview (who wants you, what you are worth), Press (the question and its answers) and Career. The
// Offers are in offers.inl (1.4.0). With "Your boss" on, Overview has him where your value and the stories were, and those
// are in Career.

namespace board {

// the player's team in the constructors' order, from 1; 0: not known
int own_rank(const OverlayData &d)
{
    if (d.future.own_team)
        return d.future.own_rank;
    for (const UiTeam &t : d.teams)
        if (t.seat[0].player || t.seat[1].player)
            return t.rank;
    return 0;
}

// his value, race by race; the chart's height
void value_chart(const Frame &f, float x, float y, float w, float h)
{
    const Stage &s = f.s;
    const std::vector<float> &v = f.d.future.values;
    if (v.size() >= 2) {
        spark(s, x, y, w - 12, h, v, kWhite, 6);
        put(s, x, y + h + 34, body(23, kSoft), strf(f.T("Round %d"), 1));
        put(s, x + w, y + h + 34, body(23, kSoft, kRight), strf(f.T("Round %d"), static_cast<int>(v.size())));
    } else {
        put_block(s, x, y, fit_block(s, body(25, kSoft), f.T("The line starts after two races."), w, 2));
    }
}

// what is said about him, from the top y down to foot
void said_of_you(const Frame &f, float x, float y, float w, float foot, int lines = 1)
{
    const Stage &s = f.s;
    const std::vector<UiNews> &all = f.d.future.stories;
    if (all.empty())
        put(s, x, y + 18, body(25, kSoft), f.T("Silence in the paddock, for now."), w);
    const float h = 78 + 28 * static_cast<float>(lines - 1); // lines: of the story's first sentence
    for (size_t i = 0; i < all.size() && y + h - 4 <= foot; ++i, y += h) {
        const UiNews &n = all[i];
        const Spot sp = spot(f, kRows2 + static_cast<int>(i), x - 16, y, w + 32, h - 2);
        if (sp.on)
            ov::rect(s.p, x - 16, y, w + 32, h - 2, kWhite);
        put(s, x, y + 24, head(32, sp.on ? kBlack : kWhite), n.title, w, 23);
        const std::string first = ss::text::first_sentence(std::string_view(n.body).substr(0, n.body.find('\n')));
        if (lines == 1)
            put(s, x, y + 55, body(22, sp.on ? kSoftOnWhite : kSoft), first, w, 21);
        else
            put_block(s, x, y + 43, fit_block(s, body(22, sp.on ? kSoftOnWhite : kSoft), first, w, lines));
        if (sp.open) {
            wanted_story = n.id;
            go(1, 2);
        }
    }
}

// his principal: how much he trusts him and why, what is expected, what he asked for and what he said
void boss_block(const Frame &f, float x, float w)
{
    using Said = v13::UiBoss::Said;
    const Stage &s = f.s;
    const v13::UiBoss &b = f.d.boss;
    const float r = x + w;
    const float tw = put(s, r, 466, head(72, kWhite, kRight), std::to_string(b.trust));
    put(s, x, 468, head(48), f.T("Your boss"), w - tw - 30);
    const float ow = put(s, r, 516, body(24, kSoft, kRight), f.T("trust, out of 100"), w * 0.45f);
    if (!b.name.empty()) {
        const float nw = put(s, x, 516, body(25, kWhite, kLeft, true), b.name, w - ow - 190);
        put(s, x + nw + 10, 516, body(24, kSoft), f.T("team principal"), w - ow - nw - 40);
    }
    bar(s, x + 3, 540, w - 6, 20, static_cast<float>(b.trust) / 100, kWhite, 0x1C1D20FF);
    // the last three things that moved it; under them, all there is room for: a second request or promise goes first, then
    // the letters get smaller
    constexpr float kReason = 42, kHead = 38, kGap = 12, y0 = 576;
    struct Line {
        Block text;
        const Said *said; // null: the goal's own line
    };
    struct Part {
        const char *title;
        std::vector<Line> lines;
        const Said *now = nullptr; // beside the title
    };
    const Said goal{b.goal_status, b.goal_now};
    static std::vector<Part> parts; // paint thread: kept to spare an allocation a frame
    auto lay = [&](float size, size_t asked, size_t promised) {
        parts.clear();
        const uint32_t ink = 0xFFFFFFE6;
        if (!b.goal.empty())
            parts.push_back({f.T("What your boss expects"), {{fit_block(s, body(size, ink), b.goal, w, 2), nullptr}}, &goal});
        for (const auto &[title, all, most] : {std::tuple{f.T("What you asked for"), &b.asked, asked}, std::tuple{f.T("What you said"), &b.promised, promised}}) {
            if (all->empty())
                continue;
            parts.push_back({title, {}, nullptr});
            for (size_t i = 0; i < all->size() && i < most; ++i)
                parts.back().lines.push_back({fit_block(s, body(size, ink), (*all)[i].text, w - 36, 2), &(*all)[i]});
        }
        float h = kReason * static_cast<float>(std::max<size_t>(1, b.reasons.size())) + kGap;
        for (const Part &p : parts) {
            h += kHead + kGap;
            for (const Line &l : p.lines)
                h += l.text.h + 6;
        }
        return y0 + h - kGap <= kListEnd + 4;
    };
    lay(24, 2, 2) || lay(24, 2, 1) || lay(24, 1, 1) || lay(22, 1, 1) || lay(21, 1, 1);
    float y = y0;
    if (b.reasons.empty()) {
        rule(s, x, y, w);
        put(s, x, y + kReason / 2, body(24, kSoft), f.T("Nothing has moved it yet."), w);
        y += kReason;
    }
    for (const v13::UiBoss::Reason &q : b.reasons) {
        rule(s, x, y, w);
        change(s, x + 46, y + kReason / 2, static_cast<float>(q.change), 32, kRight, false, true);
        put(s, x + 68, y + kReason / 2, body(24), q.why, w - 68);
        y += kReason;
    }
    rule(s, x, y, w);
    y += kGap;
    for (const Part &p : parts) {
        float nw = 0;
        if (p.now && !p.now->text.empty()) { // how it stands, at the right of the title
            nw = std::min(300.0f, ui::text_w(s.p, body(24, kWhite, kLeft, true), p.now->text) + 34);
            status_label(s, r - nw, y + 18, p.now->status, p.now->text, 24, nw + 1);
            nw += 24;
        }
        put(s, x, y + 17, head(34), p.title, w - nw, 25);
        y += kHead;
        for (const Line &l : p.lines) {
            if (l.said)
                status_mark(s, x + 12, y + 15, 11, l.said->status, status_colour(l.said->status));
            put_block(s, x + (l.said ? 36 : 0), y, l.text);
            y += l.text.h + 6;
        }
        y += kGap;
    }
}

void overview(const Frame &f)
{
    const Stage &s = f.s;
    const UiFuture &u = f.d.future;
    if (!u.on) {
        title(f, f.T("Your future"), kW - kMargin);
        nothing(f, f.T("Your future is still a blank page"),
                f.d.real ? f.T("In history mode the season goes as it really went: no team asks about you.") : f.T("The market gets to know you once you're back at Team HQ with the grid loaded."));
        return;
    }
    // the head, in your team's colour
    const float top = s.top() + kNavH, foot = 424;
    const uint32_t col = ui::rgb(under_white(u.col ? u.col : 0x55585D, 0.30f));
    ov::gradient(s.p, s.left(), top, s.right() - s.left(), foot - top, col, ui::shade(col, 0.36f));
    {
        ov::ClipScope clip(s.p, s.left(), top, s.right() - s.left(), foot - top);
        stripes(s, 760, top, foot - top, 5, 220, 80);
        letters(s, kW - 40, 268, 380, u.code, 0xFFFFFF24, true, kBlack, kRight);
    }
    title(f, f.T("Your future"), kW - kMargin);
    float x = kMargin;
    auto big = [&](const std::string &v, const char *label) {
        if (v.empty())
            return;
        const float w = std::max(put(s, x, 288, head(118), v), put(s, x, 366, body(25), label, 330));
        x += w + 58;
    };
    big(u.game_rating > 0 ? std::to_string(u.game_rating) : std::string(), f.T("Rating in the game"));
    big(std::to_string(static_cast<int>(std::lround(u.value))), f.T("Market value"));
    big(std::to_string(static_cast<int>(std::lround(u.potential))), f.T("Potential"));
    if (!f.d.pages.hide_contracts)
        big(u.contract > 0 ? std::to_string(u.contract) : std::string(), f.T("Contract ends"));
    if (const int r = own_rank(f.d); r > 0 && f.d.round > 0)
        big("P" + std::to_string(r), f.T("Constructors"));
    // how things stand between you and your team; the boss says it better
    if (!f.d.boss.on) {
        std::string mood;
        auto add = [&](const char *t) { mood += (mood.empty() ? "" : ". ") + std::string(t); };
        if (u.loyalty) add(u.loyalty > 0 ? f.T("You have promised to stay") : f.T("You are listening to offers"));
        if (u.comfort) add(u.comfort >= 2 ? f.T("Your team backs you") : u.comfort == 1 ? f.T("Good terms with your team") : u.comfort == -1 ? f.T("Tension with your team") : f.T("Your team has doubts about you"));
        if (u.push) add(f.T("You asked for reinforcements"));
        if (!mood.empty())
            put(s, kMargin, 402, body(24, 0xFFFFFFD8), mood + ".", 1500);
    }
    // who wants you
    put(s, kMargin, 462, head(48), f.T("Who wants you"), 700);
    if (u.suitors.empty())
        put(s, kMargin, 524, body(26, kSoft), f.T("Nobody is asking about you yet."), 1000);
    std::vector<std::string> all;
    for (const UiSuitor &t : u.suitors)
        all.push_back(t.id);
    auto followed = [&](const std::string &id) { return std::any_of(u.followed.begin(), u.followed.end(), [&](const UiFollowed &t) { return t.id == id; }); };
    list(f, kOverview, kRows, kMargin, 494, 1096, 74, static_cast<int>(u.suitors.size()), false, [&](int i, const RowAt &r) {
        const UiSuitor &t = u.suitors[static_cast<size_t>(i)];
        const bool own = t.status == "own", mine = followed(t.id);
        tag(s, kMargin + 6, r.cy, t.code, t.col);
        put(s, 142, r.cy, body(27, r.ink, kLeft, true), t.name, 190);
        if (mine)
            para(s, 340, r.cy - 9, 9, 18, kRed);
        bar(s, 368, r.cy - 19, 330, 38, static_cast<float>(t.interest) / 100, ui::rgb(t.col), r.lit ? 0xD9DADCFF : 0x1C1D20FF);
        put(s, 800, r.cy, head(46, r.ink, kRight), std::to_string(t.interest) + "%");
        if (t.has_delta && t.delta)
            change(s, 868, r.cy, static_cast<float>(t.delta), 30, kRight, r.lit, true);
        const auto free = f.d.pages.open_seats.find(t.id);
        const bool open = free != f.d.pages.open_seats.end() && free->second > 0;
        if (!t.note.empty()) { // 1.4.0: where its offer stands
            put(s, 888, r.cy, body(23, r.ink, kLeft, true), t.note, 250);
        } else if (own) {
            put(s, 888, r.cy, body(23, r.soft), f.T("Wants to keep you"), 250);
        } else {
            put(s, 888, r.cy - 15, body(23, r.ink, kLeft, true), t.status == "keen" ? f.T("Keen") : t.status == "watching" ? f.T("Watching") : f.T("Cool"), 250);
            put(s, 888, r.cy + 16, body(22, r.soft), open ? f.T("Seat open") : f.T("Both seats taken"), 250);
        }
        if (r.lit && f.live && (f.in.key_pressed('P') || (f.in.pad_hit(ov::pad::x))))
            request_follow(t.id);
        if (r.open)
            open_from(ui4::K_TEAM, t.id, all);
    });
    extra.push_back({"X", "P", f.T("Follow team")});
    const float x2 = 1216, w2 = kW - kMargin - x2;
    if (f.d.boss.on) { // 1.4.0: his boss; the value and the stories are in Career
        boss_block(f, x2, w2);
        return;
    }
    // your value, and what is said
    put(s, x2, 462, head(48), f.T("Your value, race by race"), w2);
    value_chart(f, x2, 506, w2, 150);
    float y = 726;
    if (u.own_team) {
        rule(s, x2, y, w2);
        std::string line = u.ahead.empty() ? std::string(f.T("You lead the constructors")) : strf(f.T("%d pts behind %s"), u.gap_ahead, u.ahead.c_str());
        put(s, x2, y + 30, body(25, kWhite, kLeft, true), line, w2);
        if (!u.behind.empty())
            put(s, x2, y + 64, body(25, kSoft), strf(f.T("%d pts ahead of %s"), u.gap_behind, u.behind.c_str()), w2);
        y += 96;
    }
    rule(s, x2, y, w2);
    put(s, x2, y + 36, head(44), f.T("What they say about you"), w2);
    said_of_you(f, x2, y + 66, w2, kListEnd);
}

// ----- the press ----------------------------------------------------------------------------------

void press(const Frame &f)
{
    const Stage &s = f.s;
    const OverlayData &d = f.d;
    side_ground(f, d.player_col, d.player_code);
    title(f, f.T("Press"));
    const float since_answer = std::chrono::duration<float>(Clock::now() - answered::at).count();
    if (!d.press_pending || d.press_answers.empty()) {
        if (!answered::answer.empty() && since_answer < 20) {
            status_label(s, kMargin, 270, Status::confirmed, f.T("Your answer is out"), 27, 900);
            put_block(s, kMargin, 310, fit_block(s, head(76), answered::answer, 1080, 3, 44));
            put(s, kMargin, 640, body(26, kSoft), f.T("The paddock's reaction lands in the news."), 1000);
        } else {
            nothing(f, f.T("No questions waiting"), f.T("The press will find you after a few races. Your answers move the market."));
        }
        return;
    }
    put(s, kMargin, 262, body(27, kSoft), f.T("A journalist asks"));
    const Block q = fit_block(s, head(104), d.press_question, 1080, 3, 52);
    put_block(s, kMargin, 290, q);
    const int n = std::min<int>(static_cast<int>(d.press_answers.size()), 4);
    float y = std::max(610.0f, 290 + q.h + 40);
    const float h = std::min(92.0f, (1000 - y) / static_cast<float>(n) - 12);
    for (int i = 0; i < n; ++i, y += h + 12) {
        const Spot sp = spot(f, kRows + i, kMargin, y, 1090, h);
        para(s, kMargin + h * kLean / 2, y, 1070, h, sp.on ? kWhite : 0x1F2023FF);
        ov::rect(s.p, kMargin + 38, y + h / 2 - 17, 34, 34, sp.on ? kRed : kWhite);
        put(s, kMargin + 55, y + h / 2, body(25, sp.on ? kWhite : kBlack, kCenter, true), std::to_string(i + 1));
        const Block a = fit_block(s, head(42, sp.on ? kBlack : kWhite), d.press_answers[static_cast<size_t>(i)], 940, 2, 26);
        put_block(s, kMargin + 98, y + (h - a.h) / 2, a);
        if (sp.open || (f.live && (f.in.key_pressed(static_cast<uint32_t>('1' + i)) || f.in.key_pressed(static_cast<uint32_t>(VK_NUMPAD1 + i))))) {
            choose_answer(i);
            return;
        }
    }
    prefer = kRows;
    if (d.has_player) {
        const UiSuitor *keen = nullptr;
        for (const UiSuitor &t : d.future.suitors)
            if (t.status != "own" && (!keen || t.interest > keen->interest))
                keen = &t;
        const float r = kW - kMargin;
        put_block(s, r, 520, fit_block(s, body(27, kWhite, kRight), f.T("Your team reads the papers too."), kTextW - 10, 2));
        if (d.offers.deal) // 1.4.0
            put_block(s, r, 610, fit_block(s, body(27, kWhite, kRight), home13::words(d.offers.deal_own ? f.T("You have agreed to stay at %1.") : f.T("You have a deal with %1."), d.offers.deal_team), kTextW - 10, 3));
        else if (keen)
            put_block(s, r, 610, fit_block(s, body(27, kWhite, kRight), strf(f.T("Keenest on you: %s, %d%%."), keen->name.c_str(), keen->interest), kTextW - 10, 3));
    }
    extra.push_back({"", "1-3", f.T("Answer")});
}

// ----- your career --------------------------------------------------------------------------------

void career(const Frame &f)
{
    const Stage &s = f.s;
    const OverlayData &d = f.d;
    const UiDriverCard *c = d.card(player_id());
    if (!c) {
        title(f, f.T("Your career"));
        nothing(f, f.T("Who are you?"), f.T("Your team shows here once the game reports it at Team HQ."));
        return;
    }
    const float edge = 1200; // where the coloured side stands on the foot
    side_ground(f, c->col, capitals(c->id, c->name));
    title(f, f.T("Your career"));
    const bool boss = d.boss.on; // his value and what is said of him are here then, not in Overview
    float x = kMargin;
    const std::pair<int, const char *> big[] = {{std::max(1, c->c_seasons), f.T("Seasons")}, {c->c_starts, f.T("Races")}, {c->c_wins, f.T("Wins")}, {c->c_podiums, f.T("Podiums")}, {c->c_points, f.T("Points")}, {c->c_titles, f.T("Titles")}};
    for (const auto &[v, label] : big) {
        const float w = std::max(put(s, x, 276, head(112), std::to_string(v)), put(s, x, 348, body(24), label, 200));
        x += w + 46;
    }
    // against his team-mate, this season
    if (!c->h2h_mate.empty() && c->h2h_ahead + c->h2h_behind > 0 && x < 1080) {
        const float w = put(s, x, 276, head(112, kSoft), strf("%d-%d", c->h2h_ahead, c->h2h_behind), 250, 60);
        put(s, x, 348, body(24), home13::words(f.T("Against %1"), home13::surname(c->h2h_mate)), std::max(w, 1330 - x));
    }
    // his teams, this season and the ones ahead
    put(s, kMargin, 414, head(44), f.T("Your path"));
    {
        struct Step {
            std::string year, team;
            uint32_t col;
            int kind; // 0 raced, 1 next, 2 nothing yet
        };
        std::vector<Step> steps;
        for (const UiDriverCard::Step &p : c->path)
            if (p.year < d.year)
                steps.push_back({std::to_string(p.year), p.team, p.col, 0});
        while (steps.size() > 2)
            steps.erase(steps.begin());
        steps.push_back({std::to_string(d.year), c->team, c->col, 0});
        const auto deal = d.pages.deals.find(c->id);
        const bool stays = !d.pages.hide_contracts && c->contract > d.year,
                   known = deal != d.pages.deals.end() && !deal->second.team.empty() && (!stays || status_solid(deal->second.status)); // talk isn't a contract
        steps.push_back({std::to_string(d.year + 1), known ? deal->second.team : stays ? c->team : std::string("?"), known ? deal->second.col : c->col, known && !status_solid(deal->second.status) ? 1 : known || stays ? 0 : 2});
        const float w = (boss ? 700.0f : 1200.0f) / static_cast<float>(steps.size());
        for (size_t i = 0; i < steps.size(); ++i) {
            const Step &p = steps[i];
            const float px = kMargin + 20 + w * static_cast<float>(i), h = 112, y = 444, o = h * kLean / 2;
            const uint32_t ground = under_white(p.col ? p.col : 0x55585D, 0.30f);
            if (p.kind == 0) {
                para(s, px, y, w - 14, h, ui::rgb(ground));
            } else {
                const float pts[8] = {px + o, y, px + w - 14 + o, y, px + w - 14 - o, y + h, px - o, y + h};
                ov::polyline(s.p, pts, 4, 4, p.kind == 1 ? status_colour(deal->second.status) : kLine, true);
            }
            put(s, px + 30, y + 38, head(46, p.kind == 2 ? kSoft : kWhite), p.year);
            put(s, px + 24, y + 80, body(24, p.kind == 2 ? kSoft : kWhite, kLeft, true), p.team, w - 62);
        }
    }
    // his value, beside the path; what is said of him, beside what people remember
    float wide = 1130;
    if (boss) {
        const float vx = 800, vw = 440;
        put(s, vx, 414, head(44), f.T("Your value, race by race"), vw, 28);
        value_chart(f, vx, 450, vw, 76);
        wide = 676;
        const float sx = 760, sw = edge - 24 - sx;
        put(s, sx, 616, head(44), f.T("What they say about you"), sw, 28);
        rule(s, sx, 648, sw);
        said_of_you(f, sx, 654, sw, kListEnd, 2);
    }
    put(s, kMargin, 616, head(44), f.T("What people remember"), wide, 28);
    remembered(f, c->story, kMargin, 648, wide, 82, kListEnd);
    const float r = kW - kMargin;
    if (d.pages.best > 0) {
        put(s, r, 140, body(26, kWhite, kRight), f.T("Best result this season"), 400);
        put(s, r, 222, head(130, kWhite, kRight), "P" + std::to_string(d.pages.best));
        put(s, r, 304, body(26, kWhite, kRight), strf(f.T("Round %d"), d.pages.best_round));
    }
    // his honours, and his rivals with what is left
    float y = 366;
    put(s, r, y, head(44, kWhite, kRight), f.T("Honours"), 420, 28);
    if (c->awards.empty())
        put(s, r, y + 44, body(25, 0xFFFFFFD8, kRight), f.T("None yet."), 400);
    for (size_t i = 0; i < c->awards.size() && i < 3; ++i)
        put(s, r, y + 44 + 36 * static_cast<float>(i), body(25, kWhite, kRight, true), c->awards[c->awards.size() - 1 - i], 420);
    put(s, 1352, 560, head(44), f.T("Rivalries"), r - 1352, 28);
    rivals(f, c->rivals, 1352, 592, r - 1352, 2, 896);
    float bx = 1322;
    if (act(f, kButton, bx, 912, f.T("Open the card")))
        open_driver(c->id);
    else if (act(f, kButton + 1, bx, 912, f.T("Compare"), Button::white))
        compare_driver(c->id);
    prefer = kButton;
}

} // namespace board
