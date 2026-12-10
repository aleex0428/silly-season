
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
    bool es = s.lang != "en";
    std::array<Text, R_COUNT> t;
    const ss::Driver *me = st.observer || st.real ? nullptr : st.driver(st.player);

    if (me) {
        float v = ss::driver_value(*me);
        t[R_VALUE].value = one1(v) + (std::fabs(me->trend) >= 0.05f ? " (" + signed1(me->trend) + ")" : "");
        std::string form = me->form >= 0.35f ? (es ? "en racha" : "on fire")
                           : me->form >= 0.10f ? (es ? "buena" : "good")
                           : me->form > -0.10f ? (es ? "normal" : "steady")
                           : me->form > -0.35f ? (es ? "floja" : "poor")
                                               : (es ? "muy mala" : "awful");
        std::string d = (es ? "Forma: " : "Form: ") + form + ". ";
        d += me->contract > 0 ? (es ? "Contrato hasta " : "Contract until ") + std::to_string(me->contract) + ". "
                              : std::string(es ? "Sin contrato. " : "No contract. ");
        if (me->game_overall > 0)
            d += (es ? "Valoración del juego: " : "Game rating: ") + std::to_string(static_cast<int>(std::lround(me->game_overall))) + ". ";
        d += me->trend >= 0.05f ? (es ? "Tu valor sube." : "Your value is rising.")
             : me->trend <= -0.05f ? (es ? "Tu valor baja." : "Your value is falling.")
                                   : (es ? "Tu valor se mantiene." : "Your value holds.");
        t[R_VALUE].description = d;
    } else {
        t[R_VALUE].value = "-";
        t[R_VALUE].description = es ? "Silly Season sigue el mercado de pilotos de esta partida." : "Silly Season follows this career's driver market.";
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
                        (x.seat_open ? (es ? " (asiento libre)" : " (seat open)") : "");
            ++n;
        }
        if (top) {
            t[R_SUITORS].value = st.team(top->team)->name;
            t[R_SUITORS].description = (es ? "Te siguen: " : "Following you: ") + list + ".";
        } else {
            t[R_SUITORS].value = es ? "Nadie aún" : "Nobody yet";
            t[R_SUITORS].description = es ? "Ningún equipo pregunta por ti todavía. Los resultados cambian eso."
                                          : "No team is asking about you yet. Results change that.";
        }
    } else {
        t[R_SUITORS].value = "-";
        t[R_SUITORS].description = es ? "Solo en Driver Career." : "Driver Career only.";
    }

    {
        int unread = ss::unread(st);
        t[R_NEWS].value = unread > 0 ? std::to_string(unread) + (es ? " sin leer" : " unread")
                                     : std::string(es ? "Al día" : "Up to date");
        std::string d;
        int n = 0;
        for (auto it = st.news.rbegin(); it != st.news.rend() && n < 3; ++it, ++n)
            d += (n ? " | " : "") + it->title;
        t[R_NEWS].description = d.empty() ? std::string(es ? "Sin noticias todavía." : "No news yet.") : d;
    }

    {
        int dl = s.deadline && !st.real && !st.finalised ? ss::deadline_races_left(st) : 0;
        t[R_MARKET].value = st.finalised ? std::string(es ? "Parrilla cerrada" : "Grid settled")
                            : dl > 0     ? (es ? "Cierre: " : "Deadline: ") + std::to_string(dl) + (es ? (dl == 1 ? " carrera" : " carreras") : (dl == 1 ? " race" : " races"))
                                         : std::string(es ? "Abierto" : "Open");
        int rumours = 0, signings = 0, talks = 0;
        for (const ss::NewsItem &n : st.news)
            if (n.year == st.year) {
                rumours += n.kind == "rumour";
                signings += n.kind == "official";
            }
        for (const ss::Deal &d : st.deals)
            talks += d.stage == ss::Stage::talks || d.stage == ss::Stage::agreed;
        t[R_MARKET].description = es ? std::to_string(rumours) + " rumores, " + std::to_string(talks) + " negociaciones y " +
                                           std::to_string(signings) + " fichajes oficiales esta temporada."
                                     : std::to_string(rumours) + " rumours, " + std::to_string(talks) + " talks and " +
                                           std::to_string(signings) + " done deals this season.";
    }

    if (const ss::State::Press *q = ss::press_pending(st)) {
        std::string d = q->question;
        for (size_t i = 0; i < q->answers.size() && i < 3; ++i)
            d += " " + std::to_string(i + 1) + ") " + q->answers[i];
        t[R_PRESS].description = d;
    } else {
        t[R_PRESS].description = es ? "No hay preguntas de la prensa ahora." : "No questions from the press right now.";
    }

    t[R_OPEN].value = panel_key_label();
    t[R_OPEN].description = es ? std::string("Abre el panel del mercado: noticias, fichajes, parrilla, contratos y tu futuro. También con ") +
                                     panel_key_label() + " o Back + Y."
                               : std::string("Opens the market panel: news, deals, grid, contracts and your future. Also with ") +
                                     panel_key_label() + " or Back + Y.";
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

void write(const ss::State &st, const ss::Settings &s)
{
    std::array<Text, R_COUNT> t = build(st, s);
    swofty::Result first = swofty::Result::ok;
    for (int k = 0; k < R_COUNT; ++k) {
        std::string row = std::string(kBase) + ".o" + std::to_string(k);
        if (k != R_PRESS) {
            swofty::Result r = swofty::ui::set_text(row + ".value", cut(t[static_cast<size_t>(k)].value, 40));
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
