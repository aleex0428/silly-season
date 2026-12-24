// 1.3.0: Your future: Overview (who wants you, what you are worth), Press (the question and its answers) and Career.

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
    // how things stand between you and your team
    {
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
        if (own) {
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
    // your value, and what is said
    const float x2 = 1216, w2 = kW - kMargin - x2;
    put(s, x2, 462, head(48), f.T("Your value, race by race"), w2);
    if (u.values.size() >= 2) {
        spark(s, x2, 506, w2 - 12, 150, u.values, kWhite, 6);
        put(s, x2, 690, body(23, kSoft), strf(f.T("Round %d"), 1));
        put(s, kW - kMargin, 690, body(23, kSoft, kRight), strf(f.T("Round %d"), static_cast<int>(u.values.size())));
    } else {
        put_block(s, x2, 506, fit_block(s, body(25, kSoft), f.T("The line starts after two races."), w2, 2));
    }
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
    y += 66;
    if (u.stories.empty())
        put(s, x2, y + 18, body(25, kSoft), f.T("Silence in the paddock, for now."), w2);
    for (size_t i = 0; i < u.stories.size() && y + 74 <= kListEnd; ++i, y += 78) {
        const UiNews &n = u.stories[i];
        const Spot sp = spot(f, kRows2 + static_cast<int>(i), x2 - 16, y, w2 + 32, 76);
        if (sp.on)
            ov::rect(s.p, x2 - 16, y, w2 + 32, 76, kWhite);
        put(s, x2, y + 24, head(32, sp.on ? kBlack : kWhite), n.title, w2, 23);
        put(s, x2, y + 55, body(22, sp.on ? kSoftOnWhite : kSoft), ss::text::first_sentence(std::string_view(n.body).substr(0, n.body.find('\n'))), w2, 21);
        if (sp.open) {
            wanted_story = n.id;
            go(1, 2);
        }
    }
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
        if (keen)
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
    side_ground(f, c->col, capitals(c->id, c->name));
    title(f, f.T("Your career"));
    float x = kMargin;
    const std::pair<int, const char *> big[] = {{std::max(1, c->c_seasons), f.T("Seasons")}, {c->c_starts, f.T("Races")}, {c->c_wins, f.T("Wins")}, {c->c_podiums, f.T("Podiums")}, {c->c_points, f.T("Points")}, {c->c_titles, f.T("Titles")}};
    for (const auto &[v, label] : big) {
        const float w = std::max(put(s, x, 300, head(140), std::to_string(v)), put(s, x, 388, body(26), label, 200));
        x += w + 52;
    }
    // his teams, this season and the ones ahead
    put(s, kMargin, 474, head(48), f.T("Your path"));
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
        const float w = 1100.0f / static_cast<float>(steps.size());
        for (size_t i = 0; i < steps.size(); ++i) {
            const Step &p = steps[i];
            const float px = kMargin + 20 + w * static_cast<float>(i), h = 150, y = 512, o = h * kLean / 2;
            const uint32_t ground = under_white(p.col ? p.col : 0x55585D, 0.30f);
            if (p.kind == 0) {
                para(s, px, y, w - 14, h, ui::rgb(ground));
            } else {
                const float pts[8] = {px + o, y, px + w - 14 + o, y, px + w - 14 - o, y + h, px - o, y + h};
                ov::polyline(s.p, pts, 4, 4, p.kind == 1 ? status_colour(deal->second.status) : kLine, true);
            }
            put(s, px + 34, y + 50, head(58, p.kind == 2 ? kSoft : kWhite), p.year);
            put(s, px + 26, y + 106, body(26, p.kind == 2 ? kSoft : kWhite, kLeft, true), p.team, w - 70);
        }
    }
    // against his team-mate
    if (!c->h2h_mate.empty() && c->h2h_ahead + c->h2h_behind > 0) {
        put(s, kMargin, 736, head(48), f.T("Against your team-mate"), 1000);
        const float w0 = put(s, kMargin, 812, head(60), std::string(f.T("You")) + " " + std::to_string(c->h2h_ahead));
        const std::string mate = std::to_string(c->h2h_behind) + " " + home13::surname(c->h2h_mate);
        const float mw = std::min(320.0f, ui::text_w(s.p, head(60), mate)), bx = kMargin + w0 + 30, bw = 1120 - w0 - mw - 90;
        const float share = static_cast<float>(c->h2h_ahead) / static_cast<float>(c->h2h_ahead + c->h2h_behind);
        para(s, bx, 790, bw * share - 4, 44, kWhite);
        para(s, bx + bw * share + 4, 790, bw * (1 - share) - 4, 44, 0x55585DFF);
        put(s, bx + bw + 30, 812, head(60, kSoft), mate, 320, 34);
        put(s, kMargin, 868, body(24, kSoft), f.T("Races finished ahead this season"), 1000);
    }
    const float r = kW - kMargin;
    if (d.pages.best > 0) {
        put(s, r, 150, body(27, kWhite, kRight), f.T("Best result this season"), 420);
        put(s, r, 250, head(170, kWhite, kRight), "P" + std::to_string(d.pages.best));
        put(s, r, 350, body(27, kWhite, kRight), strf(f.T("Round %d"), d.pages.best_round));
    }
    Facts line{s, kTextX, 540, kTextW};
    put(s, kTextX, 512, body(26, kWhite, kLeft, true), f.T("Honours"));
    if (c->awards.empty())
        put(s, kTextX, 566, body(26, 0xFFFFFFD8), f.T("None yet."));
    for (size_t i = 0; i < c->awards.size() && i < 5; ++i)
        line(c->awards[i], " ");
    float bx = 1322;
    if (act(f, kButton, bx, 912, f.T("Open the card")))
        open_driver(c->id);
    else if (act(f, kButton + 1, bx, 912, f.T("Compare"), Button::white))
        compare_driver(c->id);
    prefer = kButton;
}

} // namespace board
