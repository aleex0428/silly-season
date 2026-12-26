// 1.4.0: a driver's Story, the second page of his card: what people remember of him and his rivals. The player's own is in
// his Career too. Included by board.inl.

namespace board {

// the two pages of a driver's card; the same place on both. Tab, LT and RT go from one to the other
bool story_open() { return ui4::modal == kStoryCard; }
void other_card_page()
{
    ui4::modal = story_open() ? static_cast<int>(ui4::K_DRIVER) : kStoryCard;
    focus = prefer = kNothing;
    jumped = true;
}
float card_tabs(const Frame &f, float y)
{
    float x = kMargin;
    const std::pair<const char *, bool> both[] = {{f.T("card|Card"), !story_open()}, {f.T("card|Story"), story_open()}};
    for (const auto &[label, on] : both) {
        const float w = ui::text_w(f.s.p, body(26, kWhite, kLeft, true), label);
        const bool over = f.over(x - 10, y - 24, w + 20, 52);
        put(f.s, x, y, body(26, on || over ? kWhite : 0xFFFFFFC0, kLeft, on), label);
        if (on)
            ov::rect(f.s.p, x, y + 19, w, 6, kRed);
        else if (over && f.in.clicked())
            other_card_page();
        x += w + 32;
    }
    return x;
}

const char *country(const Frame &f, const std::string &nat, std::string &keep)
{
    keep = nat.empty() ? std::string() : ss::text::nationality(f.d.lang, nat);
    return keep.c_str();
}

// how many the card was opened from, and where he is among them
void place_in_list(const Frame &f)
{
    if (const int i = ui4::browse_index(); i >= 0) {
        extra.push_back({"LB RB", "< >", strf("%d / %d", i + 1, static_cast<int>(ui4::browse.size()))});
    }
    extra.push_back({"B", "Esc", f.T("Back")});
}

// who he is, the same over both pages
void card_head(const Frame &f, const UiDriverCard &c)
{
    const Stage &s = f.s;
    put(s, kMargin, 156, head(104), c.name, 1130, 60);
    std::string keep, line = place_of(f, c);
    line += ", " + age_line(f, c.age);
    if (*country(f, c.nat, keep))
        line += ", " + keep;
    if (c.number > 0)
        line += ", " + std::to_string(c.number);
    const float x = card_tabs(f, 224) + 12;
    put(s, x, 224, body(27), line, 1178 - x);
}

// what people remember, the newest first: as many as fit, eight at most. Returns where it ends
float remembered(const Frame &f, const std::vector<v13::UiMilestone> &all, float x, float y, float w, float most_h, float foot)
{
    const Stage &s = f.s;
    if (all.empty())
        return y + put_lines(s, x, y + 10, body(25, kSoft), f.T("Nothing yet. Debuts, first wins, titles, sackings and rivalries stay here."), std::min(w, 760.0f)) + 20;
    const float n = static_cast<float>(all.size()), h = std::clamp((foot - y) / n, 62.0f, most_h);
    const bool tight = h < 84;
    for (const v13::UiMilestone &m : all) {
        if (y + h > foot + 1)
            break;
        const float cy = y + h / 2;
        rule(s, x, y, w);
        put(s, x, cy, head(tight ? 44.0f : 56.0f), std::to_string(m.year), 110);
        const float tx = x + (tight ? 116 : 138), tw = tight ? 74.0f : 90.0f, th = tight ? 34.0f : 40.0f;
        if (!m.code.empty()) {
            para(s, tx, cy - th / 2, tw, th, ui::rgb(m.col));
            put(s, tx + tw / 2, cy, head(tight ? 26.0f : 31.0f, ink_on(m.col), kCenter), m.code, tw - 8);
        }
        const float from = tx + tw + (tight ? 22 : 26), room = x + w - from;
        put(s, from, m.line.empty() ? cy : cy - h * 0.17f, head(tight ? 33.0f : 42.0f, m.bad ? kDown : kWhite), m.title, room, 25);
        put(s, from, cy + h * 0.2f, body(tight ? 21.0f : 24.0f, kSoft), m.line, room);
        y += h;
    }
    return y;
}

// his rivals, the worst first, on the coloured side: how bad it is in three boxes, and why
float rivals(const Frame &f, const std::vector<v13::UiRival> &all, float x, float y, float w, size_t most, float foot)
{
    const Stage &s = f.s;
    if (all.empty()) {
        const Block b = fit_block(s, body(25, 0xFFFFFFD8), f.T("No bad blood with anybody."), w, 2);
        put_block(s, x, y + 14, b);
        return y + b.h + 30;
    }
    for (size_t i = 0; i < all.size() && i < most; ++i) {
        const v13::UiRival &r = all[i];
        const Block why = fit_block(s, body(22, 0xFFFFFFD8), r.line, w - 14, 3);
        const float h = 62 + why.h + 14;
        if (y + h > foot + 1)
            break;
        const Spot sp = spot(f, kRows2 + 100 + static_cast<int>(i), x - 14, y + 2, w + 28, h - 4);
        if (sp.on)
            ov::rect(s.p, x - 14, y + 2, w + 28, h - 4, 0x00000080), ov::rect(s.p, x - 14, y + 2, 6, h - 4, kWhite);
        else
            ov::rect(s.p, x, y, w, 2, 0xFFFFFF40);
        if (r.code.empty())
            tag_none(s, x + 6, y + 34, f.T("tag|None"));
        else
            tag(s, x + 6, y + 34, r.code, r.col);
        put(s, x + 96, y + 34, body(27, kWhite, kLeft, true), r.name, w - 96 - 136);
        for (int k = 0; k < 3; ++k)
            para(s, x + w - 122 + 41 * static_cast<float>(k), y + 21, 34, 26, k < r.level ? kRed : 0xFFFFFF30);
        put_block(s, x + 4, y + 60, why);
        y += h;
        if (sp.open)
            open_driver(r.driver_id);
    }
    return y;
}

void story_card(const Frame &f, const UiDriverCard &c)
{
    const Stage &s = f.s;
    side_ground(f, c.col, capitals(c.id, c.name));
    card_head(f, c);
    put(s, kMargin, 318, head(48), f.T("What people remember"), 1040);
    remembered(f, c.story, kMargin, 356, 1080, 104, 1004);
    put(s, 1384, 474, head(48), f.T("Rivalries"), kW - kMargin - 1384);
    rivals(f, c.rivals, 1384, 510, kW - kMargin - 1384, 4, 1004);
    if (f.live && f.in.key_pressed('C'))
        compare_driver(c.id);
    extra.push_back({"LT RT", "Tab", f.T("Card or story")});
    place_in_list(f);
    extra.push_back({"", "C", f.T("Compare")});
}

} // namespace board
