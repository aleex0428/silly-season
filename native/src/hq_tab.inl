
namespace hq_tab {

enum Row { R_VALUE, R_SUITORS, R_NEWS, R_MARKET, R_PRESS, R_OPEN, R_COUNT };
constexpr const char *kBase = "view_model_data.hud_swofty_hub_silly_season";

struct Text {
    std::string value, description;
};

std::array<Text, R_COUNT> g_written;
double g_wait = 0;
bool g_said_result = false;
std::atomic<bool> g_rewrite{false};

std::string cut(std::string s, size_t n)
{
    if (s.size() <= n)
        return s;
    constexpr size_t ellipsis_size = 3;
    if (n <= ellipsis_size)
        return std::string(n, '.');
    size_t end = n - ellipsis_size;
    while (end > 0 && (static_cast<unsigned char>(s[end]) & 0xC0) == 0x80)
        --end;
    s.resize(end);
    while (!s.empty() && (s.back() == ' ' || s.back() == ',' || s.back() == '.'))
        s.pop_back();
    return s + "...";
}

// the same by letters: a two-byte letter counts as one
std::string cut_letters(const std::string &s, size_t n)
{
    size_t letters = 0, keep = 0; // keep: the bytes of the first n - 3 letters, what stays before the "..."
    for (size_t i = 0; i < s.size(); ++i)
        if ((static_cast<unsigned char>(s[i]) & 0xC0) != 0x80 && letters++ == n - 3)
            keep = i;
    return letters <= n ? s : cut(s, keep + 3);
}

std::string signed1(float v)
{
    char b[16];
    std::snprintf(b, sizeof b, "%+.1f", v);
    return b;
}

std::string one1(float v)
{
    char b[16];
    std::snprintf(b, sizeof b, "%.1f", v);
    return b;
}

std::array<Text, R_COUNT> build(const ss::State &st, const ss::Settings &s)
{
    const ss::text::Lang lang = ss::text::lang_of(s.lang);
    std::array<Text, R_COUNT> t;
    const ss::Driver *me = st.observer || st.real ? nullptr : st.driver(st.player);

    if (me) {
        float v = ss::driver_value(*me);
        t[R_VALUE].value = one1(v) + (std::fabs(me->trend) >= 0.05f ? " (" + signed1(me->trend) + ")" : "");
        std::string form = me->form >= 0.35f ? tr(lang, "on fire")
                           : me->form >= 0.10f ? tr(lang, "good")
                           : me->form > -0.10f ? tr(lang, "steady")
                           : me->form > -0.35f ? tr(lang, "poor")
                                               : tr(lang, "awful");
        std::string d = tr(lang, "Form: ") + form + ". ";
        d += me->contract > 0 ? tr(lang, "Contract until ") + std::to_string(me->contract) + ". "
                              : std::string(tr(lang, "No contract. "));
        if (me->game_overall > 0)
            d += tr(lang, "Game rating: ") + std::to_string(static_cast<int>(std::lround(me->game_overall))) + ". ";
        d += me->trend >= 0.05f ? tr(lang, "Your value is rising.")
             : me->trend <= -0.05f ? tr(lang, "Your value is falling.")
                                   : tr(lang, "Your value holds.");
        t[R_VALUE].description = d;
    } else {
        t[R_VALUE].value = "-";
        t[R_VALUE].description = tr(lang, "Silly Season follows this career's driver market.");
    }

    if (me) {
        std::vector<ss::Suitor> all = ss::player_suitors(st, s);
        std::string list;
        const ss::Suitor *top = nullptr;
        int n = 0;
        for (const ss::Suitor &x : all) {
            if (x.status == "own")
                continue;
            const ss::Team *tm = st.team(x.team);
            if (!tm || x.interest <= 0)
                continue;
            if (!top)
                top = &x;
            if (n < 4)
                list += (n ? ", " : "") + tm->name + " " + std::to_string(x.interest) + "%" +
                        (x.seat_open ? tr(lang, " (seat open)") : "");
            ++n;
        }
        // 1.4.0: agreed with one: who else asks doesn't matter any more
        const ss::Offer *deal = nullptr;
        for (const ss::Offer &x : st.me.offers)
            if (ss::player_market(st) && (x.state == "accepted" || x.state == "signed") && x.own == (x.team == st.player_team) && st.team(x.team))
                deal = &x;
        if (deal) {
            const std::string &team = st.team(deal->team)->name;
            t[R_SUITORS].value = team;
            t[R_SUITORS].description = home13::words(deal->own ? tr(lang, "You stay at %1") : deal->state == "signed" ? tr(lang, "You sign for %1") : tr(lang, "You go to %1"), team) + ".";
        } else if (top) {
            t[R_SUITORS].value = st.team(top->team)->name;
            t[R_SUITORS].description = tr(lang, "Following you: ") + list + ".";
        } else {
            t[R_SUITORS].value = tr(lang, "Nobody yet");
            t[R_SUITORS].description = tr(lang, "No team is asking about you yet. Results change that.");
        }
    } else {
        t[R_SUITORS].value = "-";
        t[R_SUITORS].description = tr(lang, "Driver Career only.");
    }

    {
        int unread = unread_shown(st);
        t[R_NEWS].value = unread > 0 ? std::to_string(unread) + tr(lang, " unread")
                                     : std::string(tr(lang, "Up to date"));
        std::string d;
        int n = 0;
        for (auto it = st.news.rbegin(); it != st.news.rend() && n < 3; ++it, ++n)
            d += (n ? " | " : "") + it->title;
        t[R_NEWS].description = d.empty() ? std::string(tr(lang, "No news yet.")) : d;
    }

    {
        int dl = s.deadline && !st.real && !st.finalised ? ss::deadline_races_left(st) : 0;
        t[R_MARKET].value = st.finalised ? std::string(tr(lang, "Grid settled"))
                            : dl > 0     ? tr(lang, "Deadline: ") + std::to_string(dl) + ((dl == 1 ? tr(lang, " race") : tr(lang, " races")))
                                         : std::string(tr(lang, "Open"));
        int rumours = 0, signings = 0, talks = 0;
        for (const ss::NewsItem &n : st.news)
            if (n.year == st.year) {
                rumours += n.kind == "rumour";
                signings += n.kind == "official";
            }
        for (const ss::Deal &d : st.deals)
            talks += d.stage == ss::Stage::talks || d.stage == ss::Stage::agreed;
        t[R_MARKET].description = std::to_string(rumours) + tr(lang, " rumours, ") + std::to_string(talks) + tr(lang, " talks and ") +
                                           std::to_string(signings) + tr(lang, " done deals this season.");
    }

    if (const ss::State::Press *q = ss::press_pending(st)) {
        std::string d = q->question;
        for (size_t i = 0; i < q->answers.size() && i < 3; ++i)
            d += " " + std::to_string(i + 1) + ") " + q->answers[i];
        t[R_PRESS].description = d;
    } else {
        t[R_PRESS].description = tr(lang, "No questions from the press right now.");
    }

    t[R_OPEN].value = panel_key_label();
    t[R_OPEN].description = std::string(tr(lang, "Opens the market panel: news, deals, grid, contracts and your future. Also with ")) +
                                     panel_key_label() + tr(lang, " or Back + Y.");
    return t;
}

bool due(double dt)
{
    bool now = g_rewrite.exchange(false);
    if (!now && (g_wait -= dt) > 0)
        return false;
    g_wait = 1.0;
    return true;
}

void write(ss::State &st, const ss::Settings &s)
{
    std::array<Text, R_COUNT> t;
    {
        const ss::GameWords game(st, s); // the rows are drawn by the game, in its own font
        t = build(st, game.settings);
    }
    for (Text &x : t) {
        x.value = ss::text::for_game(x.value);
        x.description = ss::text::for_game(x.description);
    }
    swofty::Result first = swofty::Result::ok;
    for (int k = 0; k < R_COUNT; ++k) {
        std::string row = std::string(kBase) + ".o" + std::to_string(k);
        if (k != R_PRESS) {
            swofty::Result r = swofty::ui::set_text(row + ".value", cut_letters(t[static_cast<size_t>(k)].value, 40));
            if (k == 0)
                first = r;
        }
        swofty::ui::set_text(row + ".description", cut(t[static_cast<size_t>(k)].description, 196));
    }
    if (!g_said_result || (first != swofty::Result::ok && t[0].value != g_written[0].value)) {
        g_said_result = true;
        log("[silly-season] team hq tab: live rows %s (value \"%s\")", first == swofty::Result::ok            ? "written"
                                              : first == swofty::Result::unavailable ? "unavailable (an older core)"
                                                                                    : "refused",
            t[0].value.c_str());
    }
    g_written = t;
}

void reset()
{
    g_wait = 0;
    g_written = {};
}

}
