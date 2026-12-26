// 1.4.0: Your future > Offers: this season's offers at the left, and at the right the one picked, on its team's colour, with
// what he can do about it. Included by board.inl. Nothing is decided here: what he presses goes to the flow thread
// (take_offer_request), which hands the page over again.

namespace board {

// the improvement he is choosing, and the button that waits for its second press
struct Answering {
    int offer = 0;
    bool asking = false;
    int sure = 0; // a button's id
} answering;

constexpr int kAccept = kButton, kAsk = kButton + 1, kUse = kButton + 2, kDecline = kButton + 3, kAskRole = kButton + 4, kAskGoal = kButton + 5, kAskBack = kButton + 6;

// choosing an improvement: B and Esc go back to the offer, and close nothing
bool choosing_improvement() { return answering.asking && !ui4::modal && section == 2 && page_key() == kOffers; }
void leave_improvement()
{
    answering.asking = false;
    focus = kAsk;
}

void send_offer(int offer, ss::OfferAct act)
{
    {
        std::lock_guard lock(g_offer_lock);
        g_offer_request = {generation, offer, act};
    }
    for (v13::UiOffer &x : g_ov.offers.list) // until the flow thread hands the page over again
        x.accept = x.decline = x.better_role = x.easier_goal = x.use = false;
    answering = {};
    focus = kRows + lists[kOffers].cur;
}

// the page on one offer (0, or one that is gone: the first)
void open_offer(int offer)
{
    go_page(kOffers);
    if (page_key() != kOffers)
        return;
    int at = 0;
    for (size_t i = 0; i < g_ov.offers.list.size(); ++i)
        if (g_ov.offers.list[i].id == offer)
            at = static_cast<int>(i);
    lists[kOffers].cur = at;
    answering = {};
    if (!g_ov.offers.list.empty())
        focus = kRows + at;
}

// one of the buttons under each other, or, when it can't be used, what it is and why not
bool choice(const Frame &f, int id, float y, std::string_view label, bool can, std::string_view why, Button kind = Button::quiet)
{
    const Stage &s = f.s;
    constexpr float x = 1250, w = 622;
    if (!can) {
        put(s, x + 30, y + 20, head(30, 0x8C8F94FF), label, w - 30, 23);
        put(s, x + 30, y + 48, body(22, kSoft), why, w - 30);
        return false;
    }
    const float bw = std::min(w, button_w(s, label));
    const Spot sp = spot(f, id, x - 8, y, bw + 16, kButtonH);
    button(s, x, y, label, kind);
    if (sp.on)
        para(s, x - 8, y + kButtonH + 3, bw, 6, kWhite);
    return sp.open;
}

// the offer picked: its terms and what can be done about it
void offer_side(const Frame &f, const v13::UiOffer &x)
{
    const Stage &s = f.s;
    constexpr float lx = 1290, r = kW - kMargin, step = 76, foot = 1025;
    slab(s, lean_x(1000, kH, s.bottom()), s.top() + kNavH, s.bottom(), x.col, {});
    // the values start after the longest label
    float lw = 200;
    for (const v13::UiOffer::Fact &q : x.facts)
        lw = std::max(lw, ui::text_w(s.p, body(25), q.label));
    lw = std::min(lw, 270.0f);
    const float vx = std::max(1540.0f, lx + lw + 24), vw = r - vx;
    static std::vector<Block> notes; // paint thread: kept to spare an allocation a frame
    notes.clear();
    float extra = 0;
    for (const v13::UiOffer::Fact &q : x.facts) {
        notes.push_back(fit_block(s, body(22, 0xFFFFFFD8), q.note, vw, 2));
        extra += notes.back().h > 40 ? 28.0f : 0.0f;
    }
    // notes of two lines push the top up, where there is room for two of them
    const float up = x.facts.size() > 3 ? std::min(extra, 50.0f) : 0.0f, y0 = 296 - up;
    put(s, lx, 188 - up * 0.8f, head(up > 0 ? 80.0f : 92.0f), x.team, r - lx, 48);
    put(s, lx, 255 - up, body(26), x.lead, r - lx);
    float y = y0;
    for (size_t i = 0; i < x.facts.size(); ++i) {
        const v13::UiOffer::Fact &q = x.facts[i];
        const float h = 92 + (notes[i].h > 40 ? 28.0f : 0.0f);
        ov::rect(s.p, lx, y, r - lx, 2, 0xFFFFFF40);
        put(s, lx, y + 44, body(25, 0xFFFFFFE0), q.label, vx - lx - 16);
        put(s, vx, y + 31, head(42), q.value, vw, 28);
        put_block(s, vx, y + 51, notes[i]);
        y += h;
    }
    y = std::max(y + 14, 690.0f - (x.facts.size() < 3 ? 200.0f : 0.0f));
    if (!x.next.empty()) { // agreed: the rest is the game's
        put(s, 1290, y + 22, head(44), f.T("What happens now"), r - 1290, 30);
        y += 56;
        for (const std::string &line : x.next) {
            const Block b = fit_block(s, body(25), line, r - 1314, 3);
            para(s, 1292, y + 7, 9, 18, kRed);
            put_block(s, 1314, y, b);
            y += b.h + 16;
        }
        return;
    }
    if (!x.live)
        return;
    const v13::UiOffers &all = f.d.offers;
    // four at most, and nothing under the foot's line
    const float down = std::min(step, (foot - 24 - y) / 4);
    auto at = [&](int i) { return y + down * static_cast<float>(i); };
    if (answering.asking) {
        put(s, 1280, at(0) + 20, head(38), f.T("What do you ask for?"), r - 1280, 28);
        put(s, 1280, at(0) + 52, body(22, 0xFFFFFFD8), x.after, r - 1280);
        if (choice(f, kAskRole, at(1), f.T("A better role"), x.better_role, x.no_role, Button::main))
            send_offer(x.id, ss::OfferAct::ask_role);
        else if (choice(f, kAskGoal, at(2), f.T("An easier goal"), x.easier_goal, x.no_goal, Button::main))
            send_offer(x.id, ss::OfferAct::ask_goal);
        else if (choice(f, kAskBack, at(3), f.T("Leave it as it is"), true, {}))
            leave_improvement(), jumped = true;
        put(s, 1235, foot, body(22), f.T("You can ask once, and they may walk away."), r - 1235);
        return;
    }
    // the ones that can't be taken back ask for a second press
    auto sure = [&](int id, float yy, const char *label, const char *again, Button kind, ss::OfferAct act) {
        const bool second = answering.sure == id;
        if (!choice(f, id, yy, second ? again : label, true, {}, second ? Button::white : kind))
            return;
        if (second)
            send_offer(x.id, act);
        else
            answering.sure = id;
    };
    int i = 0;
    const bool pressed = !x.accept && !x.decline; // sent: the page comes back with what came of it
    if (pressed)
        return;
    if (answering.sure && answering.sure != focus)
        answering.sure = 0; // he looked elsewhere
    sure(kAccept, at(i++), f.T("Accept"), f.T("Press again to accept"), Button::main, ss::OfferAct::accept);
    if (answering.offer != x.id)
        return;
    if (choice(f, kAsk, at(i++), f.T("Ask for one improvement"), x.better_role || x.easier_goal, x.no_ask)) {
        answering.asking = true;
        focus = x.better_role ? kAskRole : kAskGoal;
        jumped = true; // the next frame draws the choice, and picks there
    }
    if (x.use || !x.no_use.empty())
        if (choice(f, kUse, at(i++), home13::words(f.T("Use it with %1"), all.own), x.use, x.no_use))
            send_offer(x.id, ss::OfferAct::use);
    if (answering.offer != x.id)
        return;
    sure(kDecline, at(i++), f.T("Turn it down"), f.T("Press again to turn it down"), Button::quiet, ss::OfferAct::decline);
    // what the button he is on does
    const char *what = focus == kAsk    ? f.T("You can ask once, and they may walk away.")
                       : focus == kUse  ? f.T("Your boss hears about it: a better offer, or a bad mood.")
                       : focus == kDecline ? f.T("They will look for somebody else.")
                                           : f.T("You sign it in the game when your contract ends.");
    put(s, 1235, foot, body(22), what, r - 1235);
}

void also_asking(const Frame &f, float y)
{
    const Stage &s = f.s;
    const v13::UiOffers &o = f.d.offers;
    if (o.asking.empty() || y + 100 > kListEnd)
        return;
    put(s, kMargin, y + 24, head(44), f.T("Also asking about you"), 900, 30);
    y += 60;
    constexpr float w = 900, h = 63;
    std::vector<std::string> all;
    for (const v13::UiAsking &t : o.asking)
        all.push_back(t.team_id);
    for (size_t i = 0; i < o.asking.size() && y + h <= kListEnd + 1; ++i, y += h) {
        const v13::UiAsking &t = o.asking[i];
        const Spot sp = spot(f, kRows2 + static_cast<int>(i), s.left(), y, kMargin + w + 16 - s.left(), h);
        const uint32_t ink = sp.on ? kBlack : kWhite;
        sp.on ? ov::rect(s.p, s.left(), y, kMargin + w + 16 - s.left(), h, kWhite) : rule(s, kMargin, y, w);
        tag(s, kMargin + 4, y + h / 2, t.code, t.col);
        const float tw = put(s, kMargin + w, y + h / 2, body(24, sp.on ? kSoftOnWhite : kSoft, kRight), t.text, 420);
        put(s, 142, y + h / 2, body(26, ink, kLeft, true), t.name, w - 120 - tw);
        if (sp.open)
            open_from(ui4::K_TEAM, t.team_id, all);
    }
}

void offers(const Frame &f)
{
    const Stage &s = f.s;
    const v13::UiOffers &o = f.d.offers;
    const int n = static_cast<int>(o.list.size());
    if (!n) {
        side_ground(f, f.d.player_col, f.d.player_code);
        title(f, f.T("Your future"));
        nothing(f, o.why.empty() ? std::string_view(f.T("No offers yet")) : std::string_view(o.why), o.why_text);
        also_asking(f, 520);
        return;
    }
    Listed &l = lists[kOffers];
    if (focus >= kRows && focus < kRows + n)
        l.cur = focus - kRows;
    l.cur = std::clamp(l.cur, 0, n - 1);
    const v13::UiOffer &x = o.list[static_cast<size_t>(l.cur)];
    if (answering.offer != x.id)
        answering = {x.id};
    if (answering.asking && !x.better_role && !x.easier_goal)
        answering.asking = false; // it ended meanwhile
    offer_side(f, x);
    title(f, f.T("Your future"), 1240);
    // the offers, on boxes: the one at the right stays on white
    const float gap = 12, h = n <= 3 ? 128.0f : n == 4 ? 104.0f : 88.0f;
    float y = 262;
    for (int i = 0; i < n; ++i, y += h + gap) {
        const v13::UiOffer &u = o.list[static_cast<size_t>(i)];
        constexpr float w = 1010;
        // the mouse picks an offer with a click: the way to its buttons goes over the others
        const Spot sp = spot(f, kRows + i, kMargin, y, w, h, -1e6f, 1e6f, false, false);
        const bool lit = l.cur == i, closed = !u.live && !u.agreed;
        const uint32_t ink = lit ? kBlack : closed ? 0x8C8F94FF : kWhite, soft = lit ? kSoftOnWhite : closed ? 0x8C8F94FF : kSoft;
        ov::rect(s.p, kMargin, y, w, h, lit ? kWhite : kBar);
        if (!lit) {
            rule(s, kMargin, y, w);
            if (f.over(kMargin, y, w, h))
                ov::rect(s.p, kMargin, y, 6, h, kRed);
        }
        const float cy = y + h / 2;
        {
            ov::OpacityScope dim(s.p, closed && !lit ? 0.55f : 1.0f);
            para(s, kMargin + 26, cy - 22, 92, 44, ui::rgb(u.col));
            put(s, kMargin + 72, cy, head(34, ink_on(u.col), kCenter), u.code, 80);
        }
        const float rw = std::max(put(s, kMargin + w - 26, cy - (u.left.empty() ? 0 : 15), body(25, ink, kRight, true), u.state, 330),
                                  put(s, kMargin + w - 26, cy + 17, body(23, soft, kRight), u.left, 330));
        const std::string name = u.own ? u.team + " \xC2\xB7 " + f.T("renewal") : u.team;
        const float room = w - 144 - 26 - rw - 30;
        put(s, kMargin + 144, cy - (u.line.empty() ? 0 : 16), head(h > 120 ? 52.0f : 46.0f, ink), name, room, 30);
        put(s, kMargin + 144, cy + 25, body(24, soft), u.line, room);
        if (sp.open && !lit) {
            l.cur = i; // clicked: it is the one at the right now
        } else if (sp.open) {
            if (u.live && (u.accept || u.decline)) // to what can be done about it
                focus = kAccept, jumped = false;
            else if (!u.live)
                open_team(u.team_id);
        }
    }
    also_asking(f, std::max(y + 18, 560.0f));
    prefer = kRows + l.cur;
}

} // namespace board
