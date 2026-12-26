// 1.3.0: the names as people say them. The game hands out "Mercedes-AMG PETRONAS Formula One Team" and "George RUSSELL";
// a headline needs "Mercedes" and "George Russell". Flow thread. Included by plugin.cpp before home_data.inl.

namespace home13 {

// a letter in small, whatever our languages' alphabet
std::string small_letter(const std::string &s)
{
    const unsigned char a = static_cast<unsigned char>(s[0]);
    if (s.size() == 1)
        return std::string(1, a >= 'A' && a <= 'Z' ? static_cast<char>(a + 32) : s[0]);
    if (s.size() != 2)
        return s;
    unsigned c = (a & 0x1Fu) << 6 | (static_cast<unsigned char>(s[1]) & 0x3Fu);
    if (c >= 0xC0 && c <= 0xDE && c != 0xD7)
        c += 0x20;
    else if ((c >= 0x100 && c <= 0x137 && c != 0x130 && c % 2 == 0) || (c >= 0x14A && c <= 0x177 && c % 2 == 0))
        ++c;
    else if ((c >= 0x139 && c <= 0x148 && c % 2) || (c >= 0x179 && c <= 0x17E && c % 2))
        ++c;
    else if (c >= 0x410 && c <= 0x42F)
        c += 0x20;
    return {static_cast<char>(0xC0 | c >> 6), static_cast<char>(0x80 | (c & 0x3F))};
}

// "George RUSSELL" -> "George Russell", "Nyck DE VRIES" -> "Nyck de Vries"; a name already written normally stays
std::string tidy_name(const std::string &name)
{
    static const std::set<std::string> particles = {"DE", "DI", "DA", "DEL", "DER", "VAN", "VON", "LA", "LE"}, numbers = {"II", "III", "IV"};
    static const std::string curly = "\xE2\x80\x99";
    std::string out;
    size_t at = 0;
    int word = 0;
    while (at <= name.size()) {
        size_t end = name.find(' ', at);
        if (end == std::string::npos)
            end = name.size();
        const std::string w = name.substr(at, end - at);
        if (!out.empty())
            out += ' ';
        if (word > 0 && (w == "JR" || w == "JR." || w == "SR" || w == "SR.")) {
            out += w[0] == 'J' ? "Jr" : "Sr";
            out += w.size() > 2 ? "." : "";
        } else if (w.size() > 1 && ss::text::upper(w) == w && w.find('.') == std::string::npos && !numbers.count(w)) {
            const bool particle = word > 0 && end < name.size() && particles.count(w);
            if (w.size() == 2 && word == 0) { // "JJ"
                out += w;
            } else {
                bool first = !particle;
                for (size_t i = 0; i < w.size();) {
                    const unsigned char c = static_cast<unsigned char>(w[i]);
                    const size_t n = c < 0x80 ? 1 : c < 0xE0 ? 2 : c < 0xF0 ? 3 : 4;
                    const std::string letter = w.substr(i, n);
                    out += first ? letter : small_letter(letter);
                    first = letter == "-" || letter == "'" || letter == curly;
                    i += n;
                }
            }
        } else {
            out += w;
        }
        ++word;
        at = end + 1;
    }
    return out;
}

// a whole word (or words) of a text, not a part of a longer one
bool word_at(const std::string &s, size_t at, size_t n)
{
    auto letter = [](char c) { return std::isalnum(static_cast<unsigned char>(c)) || static_cast<unsigned char>(c) >= 0x80; };
    return (at == 0 || !letter(s[at - 1])) && (at + n >= s.size() || !letter(s[at + n]));
}

// what everybody calls a team. The order matters: "McLaren Mercedes" is McLaren, "Red Bull Toro Rosso" is Toro Rosso
std::string short_team(const std::string &name)
{
    static const char *const known[] = {"Toro Rosso", "AlphaTauri", "Racing Bulls", "Red Bull", "McLaren", "Force India", "Racing Point", "Williams", "Haas",
                                        "Alfa Romeo", "BMW Sauber", "Sauber", "Audi", "Cadillac", "Aston Martin", "Alpine", "Lotus", "Caterham", "Marussia", "Manor",
                                        "Virgin", "Brawn", "Super Aguri", "Spyker", "Jordan", "Minardi", "Jaguar", "Renault", "Toyota", "HRT", "Konnersport", "APXGP",
                                        "Ferrari", "Honda", "Mercedes"};
    const std::string low = [&] {
        std::string s = name;
        for (char &c : s)
            c = c >= 'A' && c <= 'Z' ? static_cast<char>(c + 32) : c;
        return s;
    }();
    for (const char *k : known) {
        std::string want = k;
        for (char &c : want)
            c = c >= 'A' && c <= 'Z' ? static_cast<char>(c + 32) : c;
        const size_t at = low.find(want);
        if (at == std::string::npos || !word_at(low, at, want.size()))
            continue;
        // "Brabham Honda" runs Honda's engines: a maker's name at the end is only the team's after "Scuderia"
        static const std::set<std::string> makers = {"honda", "mercedes", "ferrari", "renault", "toyota", "audi", "cadillac", "lotus"};
        if (makers.count(want) && at > 0 && at + want.size() == low.size() && low.rfind("scuderia ", 0) != 0)
            continue;
        return k;
    }
    // a team nobody knows (Team & Driver Editor): without its surname
    std::string s = name;
    for (const char *tail : {" Formula One Team", " Formula 1 Team", " F1 Team", " Racing Team", " Team"})
        if (const size_t n = std::strlen(tail); s.size() > n + 2 && low.compare(low.size() - n, n, [&] {
                std::string t = tail;
                for (char &c : t)
                    c = c >= 'A' && c <= 'Z' ? static_cast<char>(c + 32) : c;
                return t;
            }()) == 0)
            return s.substr(0, s.size() - n);
    return s;
}

// the names a career uses that read differently here
struct Tidy {
    std::unordered_map<std::string, std::string> whole;         // a field that holds just the name
    std::vector<std::pair<std::string, std::string>> inside;    // in a sentence, the longest first
    size_t mark = 0;                                            // the same names, the same mark

    explicit Tidy(const ss::State &st)
    {
        auto add = [&](const std::string &raw, const std::string &want) {
            if (raw.empty() || raw == want)
                return;
            whole[raw] = want;
            inside.push_back({raw, want});
            if (const std::string up = ss::text::upper(raw); up != raw)
                inside.push_back({up, ss::text::upper(want)}); // headlines
        };
        std::map<std::string, int> taken; // two teams never get the same name
        for (const ss::Team &t : st.teams)
            if (t.active)
                ++taken[short_team(t.name)];
        for (const ss::Team &t : st.teams)
            if (const std::string want = short_team(t.name); taken[want] < 2)
                add(t.name, want);
        for (const auto &[id, d] : st.drivers)
            if (const std::string want = tidy_name(d.name); want != d.name && !whole.count(d.name)) {
                whole[d.name] = want;
                if (d.name.find(' ') != std::string::npos) // a name of one word could be any word of a sentence
                    inside.push_back({d.name, want});
            }
        std::stable_sort(inside.begin(), inside.end(), [](const auto &a, const auto &b) { return a.first.size() > b.first.size(); });
        for (const auto &[raw, want] : inside)
            mark = mark * 1000003 + std::hash<std::string>{}(raw) * 31 + std::hash<std::string>{}(want);
    }
    void name(std::string &s) const
    {
        if (auto it = whole.find(s); it != whole.end())
            s = it->second;
    }
    void text(std::string &s) const
    {
        for (const auto &[raw, want] : inside)
            for (size_t at = s.find(raw); at != std::string::npos;) {
                const bool whole_word = word_at(s, at, raw.size());
                if (whole_word)
                    s.replace(at, raw.size(), want);
                at = s.find(raw, at + (whole_word ? want.size() : 1));
            }
    }
    void operator()(OverlayData &o) const
    {
        if (whole.empty())
            return;
        auto news = [&](UiNews &n) {
            text(n.title);
            text(n.body);
            for (std::string &x : n.older)
                text(x);
        };
        for (UiNews &n : o.news)
            news(n);
        text(o.press_question);
        // Home was built from the rest while it still had the game's names
        for (std::string *x : {&o.home.front.title, &o.home.front.note, &o.home.front.note2, &o.home.you.title, &o.home.you.text})
            text(*x);
        for (std::string &a : o.press_answers)
            text(a);
        for (UiRumour &r : o.rumours)
            name(r.driver), name(r.from), name(r.to);
        for (UiDeal &d : o.deals)
            name(d.driver), name(d.team);
        for (UiStandin &x : o.standins)
            name(x.driver), name(x.out), name(x.team);
        for (std::vector<UiMove> *list : {&o.moves_year, &o.history, &o.cover_moves})
            for (UiMove &m : *list)
                name(m.driver), name(m.from), name(m.to);
        for (std::vector<UiTeam> *list : {&o.grid, &o.teams})
            for (UiTeam &t : *list)
                name(t.name), name(t.seat[0].name), name(t.seat[1].name);
        for (std::vector<UiDriver> *list : {&o.drivers, &o.free_agents, &o.f2})
            for (UiDriver &d : *list)
                name(d.name), name(d.team), name(d.last_team);
        for (UiScout &x : o.scout)
            name(x.name), name(x.team);
        for (UiDriverCard &c : o.cards) {
            name(c.name), name(c.team), name(c.h2h_mate), name(c.role_team);
            for (UiDriverCard::Step &x : c.path)
                name(x.team);
            for (std::string &x : c.links)
                text(x);
        }
        for (UiTeamCard &c : o.team_cards) {
            name(c.name), name(c.reserve), name(c.reserve_shared);
            for (int k = 0; k < 2; ++k)
                name(c.now[k]), name(c.next[k]);
            for (std::vector<std::string> *list : {&c.links, &c.moves})
                for (std::string &x : *list)
                    text(x);
        }
        for (std::vector<UiLink> &chain : o.chains)
            for (UiLink &l : chain)
                name(l.driver), name(l.from), name(l.to), name(l.waits);
        for (UiLink &l : o.waiting)
            name(l.driver), name(l.from), name(l.to), name(l.waits);
        for (UiStanding &x : o.standings)
            name(x.name);
        for (UiRecord &x : o.records)
            name(x.name);
        for (UiAward &a : o.awards)
            name(a.name);
        for (UiAuditTeam &t : o.audit.teams)
            name(t.name), name(t.reserve), name(t.seat[0].driver), name(t.seat[1].driver), name(t.seat[0].game), name(t.seat[1].game);
        for (std::string &x : o.audit.free_best)
            name(x);
        UiFuture &f = o.future;
        name(f.name), name(f.team), name(f.ahead), name(f.behind);
        for (UiSuitor &x : f.suitors)
            name(x.name);
        for (UiFollowed &x : f.followed)
            name(x.name), name(x.coming), name(x.seat[0].name), name(x.seat[1].name), name(x.seat[0].to), name(x.seat[1].to);
        for (UiNews &n : f.stories)
            news(n);
        name(o.player_team), name(o.teammate), name(o.scout_team);
        text(o.report.lead_title), text(o.report.lead_text);
        for (std::string &x : o.report.headlines)
            text(x);
    }
};

// the names of a career: made once for each time the panel's data is built (it goes through every driver), as long as a
// TidyOnce is alive; else made for whoever asks
std::shared_ptr<const Tidy> g_tidy;
const ss::State *g_tidy_of = nullptr;
int g_tidy_once = 0;
std::shared_ptr<const Tidy> tidy_of(const ss::State &st)
{
    if (!g_tidy_once)
        return std::make_shared<const Tidy>(st);
    if (!g_tidy || g_tidy_of != &st) {
        g_tidy = std::make_shared<const Tidy>(st);
        g_tidy_of = &st;
    }
    return g_tidy;
}
struct TidyOnce {
    TidyOnce() { ++g_tidy_once; }
    ~TidyOnce()
    {
        if (!--g_tidy_once)
            g_tidy.reset();
    }
    TidyOnce(const TidyOnce &) = delete;
    TidyOnce &operator=(const TidyOnce &) = delete;
};

} // namespace home13
