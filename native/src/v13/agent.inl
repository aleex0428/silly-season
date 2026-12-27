// 1.4.2: Your future > Agent: what he asks his agent for, what it has done, and how it stands. Included by board.inl after
// offers.inl; what he asks for goes to the flow thread (take_hand_request).

namespace board {

void agent(const Frame &f)
{
    const Stage &s = f.s;
    const v13::UiAgent &a = f.d.agent;
    if (!a.on) {
        side_ground(f, f.d.player_col, f.d.player_code);
        title(f, f.T("Your future"));
        nothing(f, a.why, a.why_text);
        return;
    }
    slab(s, lean_x(1000, kH, s.bottom()), s.top() + kNavH, s.bottom(), a.col ? a.col : 0x34363B, {});
    title(f, f.T("Your future"), 1240);
    // what he wants: one of four
    put(s, kMargin, 262, head(46), f.T("What do you want?"), 960, 30);
    struct Task {
        const char *aim;
        std::string label, line;
    };
    const Task tasks[] = {{"team", a.aim == "team" && !a.team.empty() ? home13::words(f.T("Get me into %1"), a.team) : std::string(f.T("Get me into a team")), a.aim == "team" ? f.T("Press again for another team") : f.T("You say which one")},
                          {"better", f.T("Find me something better"), f.T("The best team that could want you")},
                          {"stay", home13::words(f.T("Keep me at %1"), a.own), f.T("Your boss forgives more, and thinks of a new deal sooner")},
                          {"listen", f.T("Just listen"), f.T("Only tell me what you hear")}};
    float y = 296;
    for (int i = 0; i < 4; ++i, y += 100) {
        constexpr float w = 1000, h = 90;
        const Task &t = tasks[i];
        const bool on = a.aim == t.aim;
        const Spot sp = spot(f, kRows + i, kMargin, y, w, h);
        const uint32_t ink = sp.on ? kBlack : a.settled ? 0x8C8F94FF : kWhite, soft = sp.on ? kSoftOnWhite : kSoft;
        ov::rect(s.p, kMargin, y, w, h, sp.on ? kWhite : kBar);
        if (on)
            ov::rect(s.p, kMargin, y, 8, h, kRed);
        const float rw = on && !a.settled ? put(s, kMargin + w - 24, y + h / 2, body(24, ink, kRight, true), i == 3 ? f.T("Listening") : f.T("Working on it"), 260) : 0;
        put(s, kMargin + 28, y + 32, head(42, ink), t.label, w - 80 - rw, 27);
        put(s, kMargin + 28, y + 66, body(22, soft), t.line, w - 80 - rw);
        if (sp.open && !a.settled) {
            if (i == 0)
                open_list(Choosing::team);
            else if (!on)
                send_agent(t.aim, {});
            if (jumped)
                return;
        }
    }
    y += 12;
    put(s, kMargin, y + 14, head(46), f.T("What your agent has done"), 900, 30);
    y += 48;
    if (a.done.empty())
        put_block(s, kMargin, y + 8, fit_block(s, body(25, kSoft), a.aim == "listen" ? f.T("Nothing yet: you haven't asked for anything.") : f.T("Nothing yet. It takes a race or two."), 880, 2));
    for (size_t i = 0; i < a.done.size() && y + 80 <= kListEnd + 2; ++i, y += 80) {
        const v13::UiAgent::Done &d = a.done[i];
        constexpr float w = 920;
        rule(s, kMargin, y, w);
        put(s, kMargin, y + 40, body(23, kSoft), d.when, 124);
        put(s, 184, y + 25, body(26, kWhite, kLeft, true), d.title, w - 230);
        put(s, 184, y + 57, body(22, kSoft), d.what, w - 230);
        if (d.change)
            change(s, kMargin + w, y + 40, static_cast<float>(d.change), 42, kRight, false, true);
    }
    // the agent, and how it stands
    constexpr float lx = 1290, r = kW - kMargin, vx = 1540, vw = r - vx;
    put(s, lx, 150, body(26), f.T("Your agent"), r - lx);
    put(s, lx, 208, head(88), a.name, r - lx, 48);
    put_block(s, lx, 254, fit_block(s, body(25), a.lead, r - lx, 1));
    y = 306;
    if (a.interest >= 0) {
        ov::rect(s.p, lx, y, r - lx, 2, 0xFFFFFF40);
        put(s, lx, y + 46, body(25, 0xFFFFFFE0), f.T("Their interest"), vx - lx - 16);
        const float pw = put(s, r, y + 34, head(52, kWhite, kRight), std::to_string(a.interest) + "%");
        bar(s, vx + 4, y + 20, vw - pw - 26, 28, static_cast<float>(a.interest) / 100, kWhite, 0x00000060);
        put(s, vx, y + 72, body(22, 0xFFFFFFD8), a.work > 0 ? strf(f.T("%d of it thanks to your agent"), a.work) : std::string(f.T("All of it is your own work so far")), vw);
        y += 100;
    }
    for (const v13::UiAgent::Fact &q : a.facts) {
        const Block note = fit_block(s, body(22, 0xFFFFFFD8), q.note, vw, 2);
        const float h = 92 + (note.h > 40 ? 26.0f : 0.0f);
        ov::rect(s.p, lx, y, r - lx, 2, 0xFFFFFF40);
        put(s, lx, y + 44, body(25, 0xFFFFFFE0), q.label, vx - lx - 16);
        put(s, vx, y + 31, head(42), q.value, vw, 26);
        put_block(s, vx, y + 51, note);
        y += h;
    }
    if (y > 310) {
        ov::rect(s.p, lx, y, r - lx, 2, 0xFFFFFF40);
        y += 28;
    }
    if (!a.settled) {
        if (a.leak) {
            float x = 1270;
            const bool sure = choosing.leak_sure && focus == kButton;
            choosing.leak_sure = sure;
            const float bx = lean_x(1006, kH, y + kButtonH) + 50;
            x = std::max(x, bx);
            if (act(f, kButton, x, y, sure ? f.T("Press again to leak it") : f.T("Leak it to the press"), sure ? Button::white : Button::quiet)) {
                if (sure) {
                    send_agent("leak", {});
                    choosing.leak_sure = false;
                } else {
                    choosing.leak_sure = true;
                }
            }
            y += kButtonH + 22;
        }
        if (!a.leak_note.empty()) {
            const Block b = fit_block(s, body(22, 0xFFFFFFD8), a.leak_note, r - lx, 2);
            put_block(s, lx, y, b);
            y += b.h + 26;
        }
    }
    if (!a.heard.empty() && y + 110 < kListEnd) {
        put(s, lx, y + 20, head(42), f.T("What your agent hears"), r - lx, 28);
        y += 50;
        for (const v13::UiAgent::Heard &q : a.heard) {
            if (y + 50 > kListEnd + 4)
                break;
            ov::rect(s.p, lx, y, r - lx, 2, 0xFFFFFF40);
            const char *say = q.smoke ? f.T("Smoke") : f.T("There is something in it");
            const float tw = put(s, r, y + 25, body(24, q.smoke ? kSoft : kWhite, kRight, !q.smoke), say, 250);
            put(s, lx, y + 25, body(25), q.text, r - lx - tw - 20);
            y += 50;
        }
    }
    prefer = kRows + (a.aim == "team" ? 0 : a.aim == "better" ? 1 : a.aim == "stay" ? 2 : 3);
}

} // namespace board
