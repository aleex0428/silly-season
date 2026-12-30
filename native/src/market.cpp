#include "market.hpp"

#include <algorithm>
#include <charconv>
#include <cmath>
#include <cstdio>
#include <type_traits>
#include <functional>
#include <set>

#include "names.hpp"
#include "text.hpp"

namespace ss {

namespace json = swofty::json;

// ---------------------------------------------------------------------------------------------------
// Small helpers

namespace {

struct Rng {
    uint64_t s;
    explicit Rng(uint64_t seed) : s(seed ? seed : 0x9e3779b97f4a7c15ull) {}
    uint64_t next()
    {
        uint64_t z = (s += 0x9e3779b97f4a7c15ull);
        z = (z ^ (z >> 30)) * 0xbf58476d1ce4e5b9ull;
        z = (z ^ (z >> 27)) * 0x94d049bb133111ebull;
        return z ^ (z >> 31);
    }
    double uniform() { return (next() >> 11) * (1.0 / 9007199254740992.0); }
    bool chance(double p) { return uniform() < p; }
    int range(int lo, int hi) { return lo + static_cast<int>(next() % static_cast<uint64_t>(hi - lo + 1)); }
    double normal()
    {
        double u1 = std::max(uniform(), 1e-12), u2 = uniform();
        return std::sqrt(-2.0 * std::log(u1)) * std::cos(6.283185307179586 * u2);
    }
};

uint64_t mix(uint64_t a, uint64_t b)
{
    Rng r(a ^ (b * 0x2545f4914f6cdd1dull));
    return r.next();
}

uint64_t hash_str(std::string_view s)
{
    uint64_t h = 1469598103934665603ull;
    for (char c : s)
        h = (h ^ static_cast<uint8_t>(c)) * 1099511628211ull;
    return h;
}

// The engine's random stream lives in the state, so a reloaded career continues it.
struct StateRng {
    State &st;
    Rng r;
    explicit StateRng(State &s) : st(s), r(s.rng) {}
    ~StateRng() { st.rng = r.s; }
};

float clampf(float v, float lo, float hi) { return std::max(lo, std::min(hi, v)); }

size_t intensity_index(Intensity i) { return i == Intensity::chaos ? 2 : i == Intensity::lively ? 1 : 0; }
double noise_sigma(Intensity i) { return tuning().noise_sigma[intensity_index(i)]; }
double poach_chance(Intensity i) { return tuning().poach_chance[intensity_index(i)]; } // 1.1.5: was 0.20 in realistic
int midseason_cap(Intensity i) { return tuning().midseason_cap[intensity_index(i)]; } // 1.1.5: real F1 has 0-3 a season

float value(const Driver &d) { return d.overall() + tuning().value_form * d.form; }

std::string team_name(const State &st, std::string_view id)
{
    if (const Team *t = st.team(id))
        return t->name;
    return std::string(id);
}

std::string driver_name(const State &st, std::string_view id)
{
    const Driver *d = st.driver(id);
    if (!st.player.empty() && id == st.player && !st.player_name.empty())
        return d && d->kind != "player" ? d->name + " (" + st.player_name + ")" : st.player_name;
    return d ? d->name : std::string(id);
}

text::Lang L(const Settings &s) { return text::lang_of(s.lang); }

// millions a season: grows fast with the driver's level, and big brands pay more
float estimate_salary(const Driver &d, const Team *t)
{
    float base = std::max(0.5f, std::pow(std::max(0.0f, d.overall() - 60.0f), 1.9f) / 22.0f);
    float brand = t ? 0.7f + 0.006f * t->prestige : 1.0f;
    float greed = 1.0f + 0.25f * std::max(0.0f, d.money - 0.5f) * 2.0f; // a driver after the money costs more
    float purse = t ? clampf(0.85f + t->budget / 700.0f, 0.9f, 1.1f) : 1.0f; // a rich team pays a little more
    return std::round(base * brand * greed * purse * 2.0f) / 2.0f;
}

// who reports a rumour: true stories come mostly from reliable outlets, empty ones from tabloids
int pick_outlet(const State &st, Rng &r, bool fake)
{
    int w[text::kOutlets], total = 0;
    bool known = st.outlets.size() == static_cast<size_t>(text::kOutlets);
    for (int i = 0; i < text::kOutlets; ++i) {
        // each outlet's hidden accuracy decides who gets the true stories and who runs the empty ones
        float acc = known ? st.outlets[static_cast<size_t>(i)].accuracy : 0.15f + 0.17f * static_cast<float>(text::outlet_reliability(i) - 1);
        total += w[i] = std::max(1, static_cast<int>(100.0f * (fake ? 1.05f - acc : acc + 0.05f)));
    }
    int x = r.range(1, total);
    for (int i = 0; i < text::kOutlets; ++i)
        if ((x -= w[i]) <= 0)
            return i;
    return 0;
}

// every item is written in English and in the local language, so the language option applies to old news too
using Words = std::function<std::string(text::Lang)>;
const text::Lang kEn{};

text::Lang local_of(const State &st) { return text::lang_of(st.local_lang); }

// an item written in `lang` shows its local text when that is the language shown
bool shows_local(const State &st, const std::string &lang) { return st.view_lang == lang; }

// the English of what is kept in two languages names the player in English too when the game's font can't draw his "You": the
// names in a story are the shown ones ("Oscar Piastri (<You>)"), and the game reads the English one (GameWords)
std::string in_english(const State &st, std::string s)
{
    if (st.player_name.empty() || text::game_draws(st.player_name))
        return s;
    const std::string you = text::tr(kEn, "You");
    for (size_t at = s.find(st.player_name); at != std::string::npos; at = s.find(st.player_name, at + you.size()))
        s.replace(at, st.player_name.size(), you);
    return s;
}

void add_news(State &st, int round, std::string kind, const Words &title, const Words &body, bool official)
{
    NewsItem n;
    n.id = st.next_news_id++;
    n.year = st.year;
    n.round = round;
    n.kind = std::move(kind);
    // 1.2.6: the words this kind of story hasn't used yet this season (text::Telling); 1.2.5 only looked at the headline
    // and the last 4 rounds
    text::Telling telling(st.variants, st.year);
    n.title_en = in_english(st, title(kEn));
    n.body_en = in_english(st, body(kEn));
    const text::Lang local = local_of(st);
    n.lang = st.local_lang;
    n.title_es = title(local);
    n.body_es = body(local);
    // 1.1.3: a list written line by line (the grid, the reserves, the awards) ended in a line break, an empty line
    // under the text wherever it is shown (tools/texts.py found it)
    for (std::string *t : {&n.title_en, &n.body_en, &n.title_es, &n.body_es})
        while (!t->empty() && (t->back() == '\n' || t->back() == ' '))
            t->pop_back();
    n.title = shows_local(st, n.lang) ? n.title_es : n.title_en;
    n.body = shows_local(st, n.lang) ? n.body_es : n.body_en;
    n.official = official;
    st.news.push_back(std::move(n));
    if (st.news.size() > 200)
        st.news.erase(st.news.begin(), st.news.begin() + static_cast<long>(st.news.size() - 200));
}

// the story the last news item tells: its driver, the teams and a signing's contract
void tag_news(State &st, const std::string &driver, const std::string &to, const std::string &from = {}, int until = 0,
              bool big = false)
{
    if (st.news.empty())
        return;
    NewsItem &n = st.news.back();
    n.driver = driver;
    n.to = to;
    n.from = from;
    n.until = until;
    n.big = big;
}

void add_move(State &st, int round, const std::string &driver, const std::string &from, const std::string &to,
              const std::string &kind)
{
    st.history.push_back({st.year, round, driver, from, to, kind});
    if (st.history.size() > 400)
        st.history.erase(st.history.begin(), st.history.begin() + static_cast<long>(st.history.size() - 400));
}

int contract_length(Rng &r, const Driver &d, int year, bool traits = true)
{
    int age = d.age(year);
    if (age >= 36)
        return 1;
    // 1.1.5: as in F1: the stars sign long, rookies and the midfield one or two seasons at a time
    int n = value(d) >= 88 ? r.range(2, 4) : value(d) >= 84 ? r.range(1, 3) : age <= 22 ? r.range(1, 2) : r.range(1, 2);
    // a loyal driver signs for longer; an ambitious star keeps his options open
    if (traits && d.loyalty >= 0.7f && n < 4 && r.chance(0.5))
        ++n;
    if (traits && d.ambition >= 0.75f && value(d) >= 84 && n > 1 && r.chance(0.5))
        --n;
    return n;
}

double retire_chance(const Driver &d, int year, bool contracted_beyond, Intensity in)
{
    if (d.kind == "legend")
        return 0;
    const Tuning &k = tuning();
    int age = d.age(year);
    if (age < k.retire_from_age)
        return 0;
    // 1.1.5: a touch earlier (the real retirements of 2012-2022 came at 37 on average)
    double p = k.retire_by_age[static_cast<size_t>(std::min(age - k.retire_from_age, 11))];
    float v = d.overall();
    if (v < k.retire_weak_below)
        p *= k.retire_weak_mult;
    else if (v > k.retire_strong_above)
        p *= k.retire_strong_mult;
    if (contracted_beyond)
        p *= k.retire_contracted_mult;
    if (in == Intensity::chaos)
        p *= k.retire_chaos_mult;
    return std::min(p, k.retire_max);
}

// 1.1.5: why a driver with a seat retires this season, and how likely (p): the age table, plus a veteran out of
// contract in a car that can't win, who would rather stop (Vettel, Alonso in 2018)
std::string retire_reason(const State &st, const Driver &d, double &p, Intensity in)
{
    p = retire_chance(d, st.year, d.contract > st.year, in);
    std::string why = "age";
    if (d.kind == "legend" || d.team.empty())
        return why;
    int age = d.age(st.year);
    if (age >= 33 && d.contract <= st.year && d.overall() >= 82 && team_rank(st, d.team) >= 5) {
        double extra = tuning().retire_no_car * (in == Intensity::chaos ? 1.4 : in == Intensity::lively ? 1.2 : 1.0);
        if (extra >= p)
            why = "no_car";
        p = std::min(tuning().retire_max, p + extra);
    }
    return why;
}

// 1.1.5: the season a driver last raced. Where the market hasn't written it yet (a new career, a driver added later, a
// save from before 1.1.5) a driver with a seat races this season, and one without a seat who has F1 seasons behind him
// is taken to have raced the one before. Worked out when asked, so a save reads back exactly as it was written.
// 1.1.5: free drivers the game can put in a race seat (raced, or free-agent rows; not juniors): the market keeps enough of
// them that every seat can be filled, so a driver only retires out of a seat while there are plenty
int seatable_free(const State &st)
{
    int n = 0;
    for (const auto &[id, d] : st.drivers)
        if (d.team.empty() && !d.retired && !d.retiring && (d.kind == "f1" || d.kind == "pool") && !st.shielded(id) &&
            st.seatable(id))
            ++n;
    return n;
}
constexpr int kMinFreePool = 12;

int last_raced_of(const State &st, const Driver &d)
{
    if (d.last_raced > 0 || d.kind == "legend" || d.kind == "player")
        return d.last_raced;
    if (!d.team.empty())
        return st.year;
    return d.seasons > 0 || d.kind == "f1" ? st.year - 1 : 0;
}

// --- personality ----------------------------------------------------------------------------------------

// a driver's character, drawn once from the career's seed and his id: the same driver is the same person in
// every career with that seed. Young stars lean ambitious, veterans loyal or after the money.
void draw_traits(uint64_t seed, int year, Driver &d)
{
    if (d.ambition >= 0 && d.loyalty >= 0 && d.money >= 0)
        return;
    Rng r(mix(seed, hash_str(d.id) ^ 0x7ea175ull));
    int age = d.age(year);
    float v = d.overall();
    float amb = 0.50f + (age <= 25 ? 0.12f : age >= 33 ? -0.10f : 0.0f) + (v >= 85 ? 0.10f : 0.0f);
    float loy = 0.45f + (age >= 32 ? 0.10f : 0.0f) + (!d.academy.empty() ? 0.08f : 0.0f);
    float mon = 0.40f + (age >= 31 ? 0.12f : 0.0f) + (d.backing > 0 ? -0.08f : 0.0f);
    d.ambition = clampf(amb + static_cast<float>(r.normal() * 0.20), 0.05f, 0.95f);
    d.loyalty = clampf(loy + static_cast<float>(r.normal() * 0.20), 0.05f, 0.95f);
    d.money = clampf(mon + static_cast<float>(r.normal() * 0.20), 0.05f, 0.95f);
}

void draw_all_traits(State &st)
{
    for (auto &[id, d] : st.drivers)
        draw_traits(st.seed, st.year, d);
}

// the trait that shows most in a driver: "ambition", "loyalty", "money" or "" when none stands out
std::string main_trait(const Driver &d)
{
    float a = d.ambition, l = d.loyalty, m = d.money;
    float top = std::max({a, l, m});
    if (top < 0.68f)
        return {};
    return top == a ? "ambition" : top == l ? "loyalty" : "money";
}

// --- the teams' plans -----------------------------------------------------------------------------------

// 1 = leads the constructors' points; teams not in this career (an optional team the game doesn't show) last
int rank_of(const State &st, const Team &t)
{
    std::vector<const Team *> order;
    for (const Team &x : st.teams)
        if (x.active)
            order.push_back(&x);
    std::stable_sort(order.begin(), order.end(), [](const Team *a, const Team *b) {
        return a->points != b->points ? a->points > b->points : a->performance > b->performance;
    });
    for (size_t i = 0; i < order.size(); ++i)
        if (order[i] == &t)
            return static_cast<int>(i + 1);
    return static_cast<int>(st.teams.size());
}

// how a team builds, from its car, its brand, its money and where it stands
std::string pick_strategy(const State &st, const Team &t)
{
    bool scored = std::any_of(st.teams.begin(), st.teams.end(), [](const Team &x) { return x.points > 0; });
    int rank = scored ? rank_of(st, t) : 0;
    if (t.junior)
        return "youth";
    if (t.performance >= 85 || (scored && rank <= 2))
        return "title";
    if (t.budget < 80 && t.performance < 70)
        return "survival";
    if (t.prestige - t.performance >= 12 || (scored && rank >= 7 && t.prestige >= 75))
        return "rebuild";
    return "contend";
}

// --- deals ----------------------------------------------------------------------------------------------

Deal &add_deal(State &st, Deal deal)
{
    deal.id = st.next_deal_id++;
    st.deals.push_back(std::move(deal));
    return st.deals.back();
}

Deal *deal_by_id(State &st, int id)
{
    for (Deal &d : st.deals)
        if (d.id == id)
            return &d;
    return nullptr;
}

// --- the outlets --------------------------------------------------------------------------------------

void ensure_outlets(State &st)
{
    if (st.outlets.size() == static_cast<size_t>(text::kOutlets))
        return;
    st.outlets.resize(static_cast<size_t>(text::kOutlets));
    Rng r(mix(st.seed, 0x0de75ull));
    for (int i = 0; i < text::kOutlets; ++i) {
        State::Outlet &o = st.outlets[static_cast<size_t>(i)];
        // the starting reputation (1..5) is about right, give or take
        o.accuracy = clampf(0.15f + 0.17f * static_cast<float>(text::outlet_reliability(i) - 1) +
                                static_cast<float>(r.normal() * 0.05),
                            0.08f, 0.92f);
    }
}

// a story the outlet ran came true (official) or fell through
void outlet_scored(State &st, int source, bool hit)
{
    if (source < 0 || source >= static_cast<int>(st.outlets.size()))
        return;
    State::Outlet &o = st.outlets[static_cast<size_t>(source)];
    (hit ? o.hits : o.misses) += 1;
    (hit ? o.season_hits : o.season_misses) += 1;
}

// --- 1.1.0 phase 5: the team principals ---------------------------------------------------------------

// an invented name for the paddock's staff
std::string invent_person(Rng &r, double female)
{
    std::string nat = names::nationality(r.next());
    std::string letters = std::string(1, "BCDFGHKLMPRSTV"[r.next() % 14]) + "AEIOU"[r.next() % 5] + "LNRST"[r.next() % 5];
    return names::first(nat, r.chance(female), r.next()) + " " + names::surname(nat, letters, r.next());
}

// every team has a principal and a budget at the season's start (a new career, or a save from before 1.1.0)
void ensure_principals(State &st)
{
    for (Team &t : st.teams) {
        if (t.tp_name.empty()) {
            Rng tr(mix(st.seed, hash_str(t.id) ^ 0x7e4c4ull));
            t.tp_name = invent_person(tr, 0.12);
            t.tp_since = st.year - tr.range(0, 6);
        }
        if (t.budget_start <= 0)
            t.budget_start = t.budget;
    }
}

// 1.1.0 phase 6: each team's reserve at the start is the game's own (the best of the drivers the career lists as its
// reserves); a team the game gives none waits for the market's first reserve signings
void ensure_reserves(State &st)
{
    if (st.reserves_year != 0 || std::any_of(st.teams.begin(), st.teams.end(), [](const Team &t) { return !t.reserve.empty(); }))
        return;
    for (Team &t : st.teams) {
        const Driver *best = nullptr;
        for (const auto &[id, d] : st.drivers)
            if (d.reserve_of == t.id && d.team.empty() && !d.retired && (!best || value(d) > value(*best)))
                best = &d;
        if (best) {
            t.reserve = best->id;
            t.reserve_until = st.year;
        }
    }
}

} // namespace

// ---------------------------------------------------------------------------------------------------
// Settings parsing

Intensity intensity_of(std::string_view s)
{
    if (s == "caos" || s == "chaos")
        return Intensity::chaos;
    if (s == "movido" || s == "lively")
        return Intensity::lively;
    return Intensity::realistic;
}

Rumours rumours_of(std::string_view s)
{
    if (s == "off" || s == "ninguno")
        return Rumours::off;
    if (s == "pocos" || s == "few")
        return Rumours::few;
    if (s == "muchos" || s == "many")
        return Rumours::many;
    return Rumours::normal;
}

NewsFilter news_of(std::string_view s)
{
    if (s == "ninguna" || s == "none")
        return NewsFilter::none;
    if (s == "oficiales" || s == "official")
        return NewsFilter::official;
    return NewsFilter::all;
}

const char *stage_name(Stage s)
{
    switch (s) {
    case Stage::rumour: return "rumour";
    case Stage::talks: return "talks";
    case Stage::agreed: return "agreed";
    case Stage::official: return "official";
    default: return "collapsed";
    }
}

static Stage stage_of(std::string_view s)
{
    if (s == "talks")
        return Stage::talks;
    if (s == "agreed")
        return Stage::agreed;
    if (s == "official")
        return Stage::official;
    if (s == "collapsed")
        return Stage::collapsed;
    return Stage::rumour;
}

// ---------------------------------------------------------------------------------------------------
// Model helpers

namespace {
float model_overall(const Driver &d)
{
    return 0.40f * d.pace + 0.25f * d.racecraft + 0.20f * d.awareness + 0.15f * d.experience;
}
} // namespace

// the game's own rating once it was read (it is what the player sees in the game); the market's model before
float Driver::overall() const { return game_overall > 0 ? game_overall : model_overall(*this) + rating_shift; }

// the room to grow in the market's model, on top of what the game rates him now
float Driver::potential() const
{
    float model = 0.40f * std::max(pace, pace_peak) + 0.25f * std::max(racecraft, racecraft_peak) +
                  0.20f * std::max(awareness, awareness_peak) + 0.15f * std::max(experience, experience_peak);
    if (game_overall <= 0)
        return model + rating_shift;
    return std::max(game_overall, game_overall + model - model_overall(*this));
}

Team *State::team(std::string_view id)
{
    for (Team &t : teams)
        if (t.id == id)
            return &t;
    return nullptr;
}

const Team *State::team(std::string_view id) const
{
    for (const Team &t : teams)
        if (t.id == id)
            return &t;
    return nullptr;
}

Driver *State::driver(std::string_view id)
{
    auto it = drivers.find(std::string(id));
    return it == drivers.end() ? nullptr : &it->second;
}

const Driver *State::driver(std::string_view id) const
{
    auto it = drivers.find(std::string(id));
    return it == drivers.end() ? nullptr : &it->second;
}

void State::drop_lost_deals()
{
    std::erase_if(deals, [&](const Deal &d) { return !driver(d.driver); });
}

std::string clean_markup(const std::string &s)
{
    if (s.find('{') == std::string::npos)
        return s;
    std::string out;
    int mode = 0; // 1 upper, 2 lower
    for (size_t i = 0; i < s.size();) {
        if (s[i] == '{') {
            size_t end = s.find('}', i);
            if (end != std::string::npos && end - i <= 24) {
                std::string tag = s.substr(i + 1, end - i - 1);
                for (char &c : tag)
                    c = static_cast<char>(std::tolower(static_cast<unsigned char>(c)));
                bool known = tag.rfind("o:", 0) == 0 || tag.rfind("/", 0) == 0 || tag.find(':') != std::string::npos;
                if (known) {
                    mode = tag == "o:upper" ? 1 : tag == "o:lower" ? 2 : tag[0] == '/' ? 0 : mode;
                    i = end + 1;
                    continue;
                }
            }
        }
        unsigned char c = static_cast<unsigned char>(s[i]);
        out += c < 0x80 ? static_cast<char>(mode == 1 ? std::toupper(c) : mode == 2 ? std::tolower(c) : c) : s[i];
        ++i;
    }
    return out;
}

bool State::shielded(const std::string &id) const
{
    if (protected_ids.count(id))
        return true;
    const Driver *d = driver(id);
    if (d && !d->home.empty()) {
        const Team *t = team(d->home);
        return !t || !t->active;
    }
    return false;
}

char State::counted_as(int round) const
{
    auto it = counted.find(season_index);
    if (round < 1 || it == counted.end() || static_cast<size_t>(round) > it->second.size())
        return '-';
    return it->second[static_cast<size_t>(round - 1)];
}

void State::count_round(int round, char how)
{
    if (round < 1 || round > 40 || season_index < 0)
        return;
    std::string &marks = counted[season_index];
    if (marks.size() < static_cast<size_t>(round))
        marks.resize(static_cast<size_t>(round), '-');
    marks[static_cast<size_t>(round - 1)] = how;
    while (counted.size() > 3) // this season and the two before are enough to tell what was counted
        counted.erase(counted.begin());
}

const Offer *State::player_deal() const
{
    if (observer || real || single || player.empty() || player_team.empty())
        return nullptr;
    for (const Offer &o : me.offers)
        if ((o.state == "accepted" || o.state == "signed") && !o.own && o.team != player_team) // HOOK offers: signed too
            if (const Team *t = team(o.team); t && t->active)
                return &o;
    return nullptr;
}

bool State::locked(const Team &t, int seat, const Settings &s) const
{
    const std::string &who = t.seats[static_cast<size_t>(seat)];
    if (!player.empty() && who == player)
        return true;
    if (!player_team.empty() && t.id == player_team) {
        // the player's own seat is never touched; the team-mate's only when protected
        const std::string &other = t.seats[static_cast<size_t>(1 - seat)];
        if (s.protect_teammate)
            return true;
        if (who.empty() && other != player)
            return true; // the player's seat while the game hasn't told us who sits where
    }
    return false;
}

// --- 1.1.0 phase 6: who shares whose academy and reserve -----------------------------------------------------

std::string partner_family(const std::string &family)
{
    // Haas runs Ferrari's young drivers (Bearman's way in); add a pair here to give another team a partner
    if (family == "haas")
        return "ferrari";
    return {};
}

const Team *lead_team(const State &st, const Team &t)
{
    std::string fam = partner_family(t.family);
    if (fam.empty() && t.junior)
        fam = t.family;
    if (fam.empty())
        return &t;
    for (const Team &x : st.teams)
        if (&x != &t && x.family == fam && !x.junior && x.active)
            return &x;
    return &t;
}

std::string reserve_for(const State &st, const Team &t)
{
    if (!t.reserve.empty())
        return t.reserve;
    const Team *lead = lead_team(st, t);
    return lead ? lead->reserve : std::string();
}

bool in_academy(const Team &t, const Driver &d)
{
    if (d.academy.empty())
        return false;
    return d.academy == t.family || d.academy == partner_family(t.family);
}

const Team *reserve_team_of(const State &st, const std::string &driver)
{
    if (driver.empty())
        return nullptr;
    for (const Team &t : st.teams)
        if (t.reserve == driver)
            return &t;
    return nullptr;
}

static void set_seat(State &st, Team &t, int seat, const std::string &driver)
{
    std::string &slot = t.seats[static_cast<size_t>(seat)];
    if (!slot.empty())
        if (Driver *old = st.driver(slot)) {
            old->team.clear();
            old->seat = -1;
        }
    slot = driver;
    if (Driver *d = st.driver(driver)) {
        if (!d->team.empty() && (d->team != t.id || d->seat != seat))
            if (Team *prev = st.team(d->team))
                if (d->seat >= 0 && prev->seats[static_cast<size_t>(d->seat)] == driver)
                    prev->seats[static_cast<size_t>(d->seat)].clear();
        d->team = t.id;
        d->seat = seat;
    }
}

// ---------------------------------------------------------------------------------------------------
// Baseline

static Driver driver_from(const std::string &id, const Value &v)
{
    Driver d;
    d.id = id;
    d.name = std::string(v["name"].as_string(id));
    d.nat = std::string(v["nat"].as_string());
    d.kind = std::string(v["kind"].as_string("pool"));
    d.academy = std::string(v["academy"].as_string());
    d.born = static_cast<int>(v["born"].as_int(2000));
    d.stat = static_cast<int>(v["stat"].as_int(0));
    d.seasons = static_cast<int>(v["seasons"].as_int(0));
    d.pace = static_cast<float>(v["pace"].as_double(70));
    d.racecraft = static_cast<float>(v["racecraft"].as_double(70));
    d.awareness = static_cast<float>(v["awareness"].as_double(70));
    d.experience = static_cast<float>(v["experience"].as_double(50));
    d.initials = std::string(v["initials"].as_string());
    d.female = v["female"].as_bool();
    if (const json::Array *keys = v["name_keys"].if_array())
        for (const Value &k : *keys)
            d.name_keys.emplace_back(k.as_string());
    d.pace_peak = static_cast<float>(v["pace_peak"].as_double(d.pace));
    d.racecraft_peak = static_cast<float>(v["racecraft_peak"].as_double(d.racecraft));
    d.awareness_peak = static_cast<float>(v["awareness_peak"].as_double(d.awareness));
    d.experience_peak = static_cast<float>(v["experience_peak"].as_double(d.experience));
    d.home = std::string(v["home"].as_string());
    return d;
}

// a team of the baseline (careers.<group>.grid names it)
static Team team_from(const std::string &label, const Value &tv, uint64_t seed)
{
    Team t;
    t.id = label;
    t.name = std::string(tv["name"].as_string(label));
    t.code = std::string(tv["code"].as_string());
    t.family = std::string(tv["family"].as_string(label));
    t.stat = static_cast<int>(tv["stat"].as_int(0));
    t.prestige = static_cast<float>(tv["prestige"].as_double(70));
    t.performance = static_cast<float>(tv["performance"].as_double(70));
    t.patience = static_cast<float>(tv["patience"].as_double(0.5));
    t.junior = tv["junior"].as_bool();
    t.colour = static_cast<uint32_t>(tv["colour"].as_int(0x808080));
    t.budget = std::max(50.0f, t.prestige * 1.4f - 20.0f);
    t.optional = tv["optional"].as_bool();
    t.active = !t.optional; // an optional team joins once the game shows it
    Rng tr(mix(seed, hash_str(t.id)));
    std::string nat = names::nationality(tr.next());
    std::string ini = "ABCDEFGHKLMPRSTV";
    std::string letters = std::string(1, ini[tr.next() % ini.size()]) + "AEIOU"[tr.next() % 5] + "LNRST"[tr.next() % 5];
    t.td_name = names::first(nat, tr.chance(0.15), tr.next()) + " " + names::surname(nat, letters, tr.next());
    t.td_rating = clampf(t.performance + static_cast<float>(tr.normal() * 5.0), 55, 95);
    return t;
}

static bool second_of_slot(const Value &baseline, const std::string &group, const std::string &id);

bool init(State &st, const Value &baseline, std::string_view group, uint64_t seed, std::string *error)
{
    const Value &career = baseline["careers"][group];
    if (!career.is_object()) {
        if (error)
            *error = "the baseline has no career " + std::string(group);
        return false;
    }
    st = State{};
    st.group = std::string(group);
    st.year = static_cast<int>(career["year"].as_int(2026));
    st.seed = seed ? seed : 1;
    st.rng = mix(st.seed, hash_str(group));

    std::set<std::string> wanted;
    if (const json::Object *grid = career["grid"].if_object())
        for (const auto &[team, pair] : *grid)
            for (int k = 0; k < 2 && !second_of_slot(baseline, st.group, std::string(team)); ++k)
                wanted.insert(std::string(pair[k].as_string()));
    if (const json::Array *pool = career["pool"].if_array())
        for (const Value &id : *pool)
            wanted.insert(std::string(id.as_string()));
    wanted.erase("");
    for (const std::string &id : wanted)
        st.drivers.emplace(id, driver_from(id, baseline["drivers"][id]));

    if (const json::Object *grid = career["grid"].if_object())
        for (const auto &[label, pair] : *grid) {
            if (second_of_slot(baseline, st.group, std::string(label)))
                continue; // it joins when the game shows it (meet_slot)
            st.teams.push_back(team_from(std::string(label), baseline["teams"][label], st.seed));
            Team &placed = st.teams.back();
            if (!placed.active)
                continue; // its drivers wait off the grid until the game shows the team
            for (int k = 0; k < 2; ++k) {
                std::string id(pair[k].as_string());
                if (!id.empty() && st.driver(id))
                    set_seat(st, placed, k, id);
            }
        }
    const Value &contracts = career["contracts"];
    Rng br(mix(st.seed, 0xbac4ull));
    for (auto &[id, d] : st.drivers) {
        d.reserve_of = std::string(career["reserves"][id].as_string());
        if (d.kind == "reserve" && br.chance(0.35))
            d.backing = static_cast<float>(br.range(3, 25)); // invented drivers only: sponsors of their own
        draw_traits(st.seed, st.year, d);
        if (d.team.empty())
            continue;
        int c = static_cast<int>(contracts[id].as_int(0));
        d.contract = c ? c : st.year + 1;
        d.salary = estimate_salary(d, st.team(d.team));
    }
    // an optional team's drivers hold the contracts of the baseline for when the team shows up
    for (Team &t : st.teams)
        if (!t.active)
            for (int k = 0; k < 2; ++k)
                if (Driver *d = st.driver(std::string(career["grid"][t.id][k].as_string()))) {
                    int c = static_cast<int>(contracts[d->id].as_int(0));
                    d->contract = c ? c : st.year + 1;
                }
    for (Team &t : st.teams)
        t.strategy = pick_strategy(st, t);
    ensure_outlets(st);
    ensure_principals(st);
    ensure_reserves(st);
    return true;
}

// ---------------------------------------------------------------------------------------------------
// The slot Konnersport and APXGP share

std::string slot_team(const State &st, int stat)
{
    const Team *first = nullptr, *now = nullptr;
    for (const Team &t : st.teams) {
        if (!t.optional || t.stat != stat)
            continue;
        if (t.id == st.slot_team)
            return t.id;
        if (!first)
            first = &t;
        if (!now && t.active)
            now = &t;
    }
    return now ? now->id : first ? first->id : std::string();
}

// Two teams of the baseline can share a slot: the first (Konnersport) is in every 2025 market, waiting; the other (APXGP)
// joins only when the game shows its drivers, so a career without it draws exactly what it drew before APXGP was known
static bool second_of_slot(const Value &baseline, const std::string &group, const std::string &id)
{
    const Value &team = baseline["teams"][id];
    if (!team["optional"].as_bool())
        return false;
    if (const json::Object *grid = baseline["careers"][group]["grid"].if_object())
        for (const auto &[label, pair] : *grid) {
            if (label == id)
                return false;
            const Value &other = baseline["teams"][label];
            if (other["optional"].as_bool() && other["stat"].as_int(0) == team["stat"].as_int(-1))
                return true;
        }
    return false;
}

// a team of the baseline this career doesn't have, with its drivers: it waits until the game shows it
static void add_team(State &st, const Value &baseline, const std::string &id)
{
    const Value &pair = baseline["careers"][st.group]["grid"][id];
    Team t = team_from(id, baseline["teams"][id], st.seed);
    t.active = false;
    t.strategy = pick_strategy(st, t);
    st.teams.push_back(t);
    for (int k = 0; k < 2; ++k) {
        std::string who(pair[k].as_string());
        if (!st.driver(who) && !who.empty())
            st.drivers.emplace(who, driver_from(who, baseline["drivers"][who]));
    }
}

void meet_slot(State &st, const Value &baseline, const std::vector<int> &shown, const std::string &named)
{
    const json::Object *grid = baseline["careers"][st.group]["grid"].if_object();
    if (!grid)
        return;
    auto cars = [&](const Value &pair) { // of the cars shown, how many the team's own drivers race
        int n = 0;
        for (int k = 0; k < 2; ++k)
            if (std::string who(pair[k].as_string()); !who.empty())
                n += static_cast<int>(std::count(shown.begin(), shown.end(), static_cast<int>(baseline["drivers"][who]["stat"].as_int(-1))));
        return n;
    };
    for (const auto &[label, pair] : *grid) {
        const std::string id(label);
        if (!second_of_slot(baseline, st.group, id))
            continue;
        std::string first; // whose slot it is
        for (const auto &[other, x] : *grid)
            if (first.empty() && baseline["teams"][other]["optional"].as_bool() &&
                baseline["teams"][other]["stat"].as_int(0) == baseline["teams"][id]["stat"].as_int(-1))
                first = std::string(other);
        const int here = cars(pair), there = cars(baseline["careers"][st.group]["grid"][first]);
        if (!st.team(id) && (here > 0 || named == id)) {
            add_team(st, baseline, id);
            ensure_principals(st);
            for (int k = 0; k < 2; ++k)
                if (Driver *d = st.driver(std::string(pair[k].as_string()))) {
                    if (d->home.empty())
                        d->home = id;
                    d->contract = std::max(d->contract, static_cast<int>(baseline["careers"][st.group]["contracts"][d->id].as_int(st.year + 1)));
                    draw_traits(st.seed, st.year, *d);
                }
        }
        // once told it stays: a driver of the other team in one of its cars (an edited line-up) doesn't change it; both do
        if (named == id || named == first)
            st.slot_team = named;
        else if (st.slot_team.empty() && here + there > 0)
            st.slot_team = here > there ? id : first;
        else if (st.slot_team == first && here >= 2 && there == 0)
            st.slot_team = id;
        else if (st.slot_team == id && there >= 2 && here == 0)
            st.slot_team = first;
    }
}

// `from` as a word of its own (a team's id is part of other ids: "arron_barnes_konnersport") or as plain text
static std::string swapped(const std::string &s, const std::string &from, const std::string &to, bool word)
{
    auto part = [](char c) { return std::isalnum(static_cast<unsigned char>(c)) || c == '_' || c == '-'; };
    std::string out;
    size_t at = 0;
    for (size_t hit; !from.empty() && (hit = s.find(from, at)) != std::string::npos; at = hit + from.size()) {
        const size_t end = hit + from.size();
        const bool whole = (hit == 0 || !part(s[hit - 1])) && (end == s.size() || !part(s[end]));
        out.append(s, at, hit - at);
        out += word && !whole ? from : to;
    }
    return out.append(s, at, std::string::npos);
}

static Value renamed(const Value &v, const std::function<std::string(const std::string &)> &fix)
{
    if (v.is_string())
        return Value(fix(std::string(v.as_string())));
    if (const json::Array *a = v.if_array()) {
        Value out = Value::array();
        for (const Value &x : *a)
            out.push_back(renamed(x, fix));
        return out;
    }
    if (const json::Object *o = v.if_object()) {
        Value out = Value::object();
        for (const auto &[key, x] : *o)
            out[fix(std::string(key))] = renamed(x, fix);
        return out;
    }
    return v;
}

// 1.4.0 and before knew Konnersport only: a career with APXGP, in the same slot of the game, had its season under
// Konnersport's name. Its drivers say it: the team, all it did and every story about it are APXGP's.
static void mend_slot(State &st, const Value &baseline)
{
    if (!st.slot_team.empty() || st.real)
        return;
    const json::Object *grid = baseline["careers"][st.group]["grid"].if_object();
    if (!grid)
        return;
    auto races_for = [&](const Team &t, const Value &pair) {
        return std::any_of(t.seats.begin(), t.seats.end(), [&](const std::string &who) {
            return !who.empty() && (who == pair[0].as_string() || who == pair[1].as_string());
        });
    };
    for (const Team &t : st.teams) {
        const Value &pair = baseline["careers"][st.group]["grid"][t.id];
        if (!t.optional || !t.active || !pair.is_array() || races_for(t, pair))
            continue;
        for (const auto &[label, other] : *grid) {
            const std::string id(label);
            const Value &row = baseline["teams"][id];
            if (id == t.id || !row["optional"].as_bool() || static_cast<int>(row["stat"].as_int(0)) != t.stat || !races_for(t, other))
                continue;
            const std::string was = t.id, name(row["name"].as_string()), first(baseline["teams"][was]["name"].as_string());
            const std::string shown = t.name; // the game's own text for it, when it was read
            State kept = st; // `t` belongs to st: nothing of it is used from here on
            std::erase_if(kept.teams, [&](const Team &x) { return x.id == id; });
            const Value v = renamed(to_json(kept), [&](const std::string &s) {
                std::string out = swapped(s, was, id, true);
                for (const std::string &n : {shown, first}) {
                    out = swapped(out, n, name, false);
                    out = swapped(out, text::upper(n), text::upper(name), false);
                }
                return out;
            });
            State out;
            if (!from_json(out, v))
                return;
            // what a save doesn't hold
            out.legacy_news = st.legacy_news;
            out.view_lang = st.view_lang;
            out.local_lang = st.local_lang;
            out.player_name = st.player_name;
            out.protected_ids = st.protected_ids;
            for (Team &x : out.teams)
                if (x.id == id) {
                    x.name = name;
                    x.code = std::string(row["code"].as_string());
                    x.family = std::string(row["family"].as_string(id));
                    x.colour = static_cast<uint32_t>(row["colour"].as_int(0x808080));
                }
            for (auto &[who, d] : out.drivers)
                if (d.home == id) // Konnersport's own drivers, free agents of this career until now: they stay so
                    d.home = std::string(baseline["drivers"][who]["home"].as_string()) == id ? id : std::string();
            out.slot_team = id;
            out.slot_mended = true;
            st = std::move(out);
            return;
        }
    }
}

void refresh_from_baseline(State &st, const Value &baseline)
{
    mend_slot(st, baseline);
    const Value &career = baseline["careers"][st.group];
    if (const json::Array *pool = career["pool"].if_array())
        for (const Value &v : *pool) {
            std::string id(v.as_string());
            if (!id.empty() && !st.driver(id))
                st.drivers.emplace(id, driver_from(id, baseline["drivers"][id]));
        }
    // a team the baseline added after the career began (Konnersport): it waits until the game shows it
    if (const json::Object *grid = career["grid"].if_object())
        for (const auto &[label, pair] : *grid)
            if (!st.team(label) && !second_of_slot(baseline, st.group, std::string(label)))
                add_team(st, baseline, std::string(label));
    for (auto &[id, d] : st.drivers) {
        const Value &b = baseline["drivers"][id];
        if (d.home.empty() && !d.regen)
            if (std::string home(b["home"].as_string()); !st.slot_mended || home == st.slot_team)
                d.home = std::move(home);
        draw_traits(st.seed, st.year, d);
        if (d.reserve_of.empty() && !d.regen)
            d.reserve_of = std::string(career["reserves"][id].as_string());
        if (d.salary <= 0 && !d.team.empty())
            d.salary = estimate_salary(d, st.team(d.team));
        if (d.initials.empty())
            d.initials = std::string(b["initials"].as_string());
        if (!d.female)
            d.female = b["female"].as_bool();
        if (d.name_keys.empty())
            if (const json::Array *keys = b["name_keys"].if_array())
                for (const Value &k : *keys)
                    d.name_keys.emplace_back(k.as_string());
    }
    // a state saved before teams had colours and technical directors
    for (Team &t : st.teams) {
        const Value &tv = baseline["teams"][t.id];
        if (t.colour == 0x808080)
            t.colour = static_cast<uint32_t>(tv["colour"].as_int(0x808080));
        if (t.td_name.empty()) {
            Rng tr(mix(st.seed, hash_str(t.id)));
            std::string nat = names::nationality(tr.next());
            std::string letters = std::string(1, "BCDFGHKLMPRSTV"[tr.next() % 14]) + "AEIOU"[tr.next() % 5] +
                                  "LNRST"[tr.next() % 5];
            t.td_name = names::first(nat, false, tr.next()) + " " + names::surname(nat, letters, tr.next());
            t.td_rating = t.performance;
        }
    }
    ensure_principals(st); // a team added now (Konnersport) gets its principal too
}

// ---------------------------------------------------------------------------------------------------
// What the game reports

// 1.4.0: the player drives for another team now: what he told or asked his old one stays there, and it is told
static void player_moved(State &st, const std::string &from)
{
    const Team *a = st.team(from), *b = st.team(st.player_team);
    if (!a || !b)
        return;
    st.player_loyalty = st.team_comfort = 0;
    st.push_signing = false;
    st.teammate_wish.clear();
    st.me.requests.clear();
    add_move(st, st.round, st.player, a->id, b->id, "transfer");
    for (Promise &p : st.me.promises)
        if (p.kind == "deal" && p.state == "open") {
            if (st.finalised || p.year < st.year)
                return; // the new season: the deal's own story tells it, wherever he is (judge_deal)
            if (p.team == b->id)
                p.state = "kept"; // he is there before the season ends: told here, and nothing left to judge
        }
    const int pick = st.next_news_id;
    add_news(st, st.round, "player", [&](text::Lang l) { return text::h_player_moved(l, pick, b->name); },
             [&](text::Lang l) { return text::player_moved(l, pick, a->name, b->name); }, true);
    tag_news(st, st.player, b->id, a->id);
}

void sync_grid(State &st, const std::vector<GridCar> &shown)
{
    if (shown.empty())
        return;
    const std::string was_player = st.player, was_team = st.player_team;
    // a reserve standing in counts as the driver he replaces: the seat is still his
    std::vector<GridCar> cars = shown;
    for (GridCar &c : cars)
        for (const State::Standin &sb : st.standins)
            if (c.team == sb.team && c.driver == sb.in)
                c.driver = sb.out;
    std::map<std::string, std::vector<std::pair<std::string, int>>> by_team; // the team's drivers and their game seat
    // 1.1.2: one seat per driver. A read that names a driver twice (the player's row naming his team-mate) keeps the
    // human's car, else the first; the other seat stays empty instead of showing the same driver twice
    std::set<std::string> placed;
    for (const GridCar &c : cars)
        if (c.human && !c.driver.empty())
            placed.insert(c.driver);
    std::set<std::string> humans = placed;
    placed.clear();
    for (const GridCar &c : cars) {
        if (!c.driver.empty() && ((!c.human && humans.count(c.driver)) || !placed.insert(c.driver).second))
            continue;
        if (c.human) {
            st.player = c.driver;
            st.player_team = c.team;
        }
        if (!st.team(c.team) || c.driver.empty())
            continue; // an empty seat says nothing (an optional team isn't shown by one)
        if (!st.driver(c.driver)) {
            Driver d;
            d.id = c.driver;
            d.name = c.driver;
            d.kind = c.human ? "player" : "pool";
            draw_traits(st.seed, st.year, d);
            st.drivers.emplace(c.driver, d);
        }
        by_team[c.team].push_back({c.driver, c.seat});
    }
    // everyone off, then seat the grid as shown: on the game's own seat index when the source gave it, else keeping
    // each driver's seat index where possible. 1.1.3: the market kept its own index before, which could be the other
    // seat of the team (a new season's seat the game refused, a line-up the game orders the other way round); a
    // sacking written to "seat 0" then took the team-mate out of the game's car instead.
    std::map<std::string, std::array<std::string, 2>> old;
    for (Team &t : st.teams)
        old[t.id] = t.seats;
    for (auto &[id, d] : st.drivers) {
        d.team.clear();
        d.seat = -1;
    }
    for (Team &t : st.teams) {
        auto it = by_team.find(t.id);
        t.seats = {"", ""};
        if (t.optional)
            t.active = it != by_team.end(); // the game shows the team (Konnersport) or doesn't
        if (it == by_team.end())
            continue;
        std::vector<std::string> unplaced, rest;
        for (const auto &[who, seat] : it->second) {
            if ((seat == 0 || seat == 1) && t.seats[static_cast<size_t>(seat)].empty())
                t.seats[static_cast<size_t>(seat)] = who;
            else
                unplaced.push_back(who);
        }
        for (const std::string &who : unplaced) {
            int k = old[t.id][0] == who ? 0 : old[t.id][1] == who ? 1 : -1;
            if (k >= 0 && t.seats[static_cast<size_t>(k)].empty())
                t.seats[static_cast<size_t>(k)] = who;
            else
                rest.push_back(who);
        }
        for (const std::string &who : rest)
            for (int k = 0; k < 2; ++k)
                if (t.seats[static_cast<size_t>(k)].empty()) {
                    t.seats[static_cast<size_t>(k)] = who;
                    break;
                }
        for (int k = 0; k < 2; ++k)
            if (Driver *d = st.driver(t.seats[static_cast<size_t>(k)])) {
                d->team = t.id;
                d->seat = k;
                if (d->contract < st.year)
                    d->contract = st.year; // on the grid this season: at least a one-year deal
                d->released = false;       // sacked by the market but still racing (1.0.1: the game kept him): not free
                d->retired = false;        // retired by the market, but the game refused his successor: he races on
            }
    }
    if (!was_team.empty() && st.player == was_player && !st.player_team.empty() && st.player_team != was_team)
        player_moved(st, was_team);
}

void observe_rating(State &st, std::string_view driver, int stat, float v, bool growth)
{
    Driver *d = st.driver(driver);
    if (!d || v <= 0 || v > 100)
        return;
    if (growth && d->regen && d->arc) // HOOK growth: the market develops him; his game row can still hold last winter's numbers
        return;
    switch (stat) {
    case 0: d->experience = v; break;
    case 1: d->racecraft = v; break;
    case 2: d->awareness = v; break;
    case 3: d->pace = v; break;
    default: return;
    }
    d->ratings_seen = true;
}

void record_result(State &st, std::string_view driver, int position, int round)
{
    Driver *d = st.driver(driver);
    // the player counts even in his own My Team team, which the model doesn't hold (the awards)
    if (!d || (d->team.empty() && (d->id != st.player || st.player.empty()) && (d->id != st.own_mate || st.own_mate.empty())))
        return;
    static const int points[] = {25, 18, 15, 12, 10, 8, 6, 4, 2, 1};
    int pts = position >= 1 && position <= 10 ? points[position - 1] : 0;
    // the race, for the team-mate duel: where he finished and for whom
    if (round <= 0)
        round = st.round + 1;
    if (st.counted_as(round) == '-')
        st.count_round(round, 't'); // 1.1.3 (15 Nov): the round is counted (simulate_race marks its own)
    if (round >= 1 && round <= 40) {
        size_t i = static_cast<size_t>(round - 1);
        if (d->race_pos.size() <= i) {
            d->race_pos.resize(i + 1, 0);
            d->race_team.resize(i + 1);
        }
        d->race_pos[i] = position >= 1 ? position : -1;
        d->race_team[i] = d->team.empty() ? std::string("#own") : d->team;
    }
    if (d->starts == 0)
        d->value_start = value(*d);
    d->points += pts;
    d->starts += 1;
    d->wins += position == 1 ? 1 : 0;
    d->podiums += position >= 1 && position <= 3 ? 1 : 0;
    if (d->team.empty())
        return;
    Team *own = st.team(d->team);
    if (own)
        own->points += pts;
    // expected finish from the driver's value among the grid. 1.2.2 (fuzz): a damaged save can name a team that
    // isn't there; his car counts as an average one instead of crashing
    int better = 0, total = 0;
    float mine = d->overall() + 0.5f * ((own ? own->performance : 70.0f) - 70.0f);
    for (const Team &t : st.teams)
        for (const std::string &who : t.seats)
            if (const Driver *o = st.driver(who)) {
                ++total;
                if (o->overall() + 0.5f * (t.performance - 70.0f) > mine)
                    ++better;
            }
    // 1.1.3: his car broke down in this round (the game's telemetry said so): the start counts, his form stays. The
    // game's standings classify a retirement at the back with a position like any other, so the position can't tell.
    if (d->failed_round == round)
        return;
    if (position <= 0)
        position = total ? total : 20; // a retirement counts as last
    float expected = static_cast<float>(better + 1);
    float delta = clampf((expected - static_cast<float>(position)) / 8.0f, -1, 1);
    d->form = clampf(0.75f * d->form + 0.25f * delta, -1, 1);
}

// ---------------------------------------------------------------------------------------------------
// The market planner

namespace {

bool grows_himself(const State &st, const Settings &s, const Driver &d); // HOOK growth: growth.inl
void growth_exits(State &st, const Settings &s, int round);              // HOOK growth

struct Plan {
    std::map<std::string, std::array<std::string, 2>> grid;
    std::vector<Move> moves;                 // transfer, renewal, promotion, comeback, left
    std::map<std::string, int> until;        // new contract end for each signed driver
    std::map<std::string, std::string> kind; // driver -> kind of his move
    std::vector<std::pair<std::string, std::string>> refusals; // driver, team: offers turned down
    std::set<std::string> buyouts;           // "driver|team" refusals of a buy-out (he stays loyal)
};

bool eligible(const Driver &d, const State &st, const Settings &s)
{
    if (d.retired || d.retiring || d.id == st.player || d.kind == "player" || st.shielded(d.id))
        return false;
    return !left_out(d, st, s);
}

float appeal_with(const State &st, const Driver &d, const Team &t, float amb, float loy, float mon);

// what the seat says to the driver over what he expects: > 0 he wants it, < 0 he'd rather not. With the
// personalities off, every driver weighs a seat the same way.
float interest(const State &st, const Driver &d, const Team &t, const Settings &s)
{
    bool on = s.personality && d.ambition >= 0;
    float amb = on ? d.ambition : 0.5f, loy = on ? d.loyalty : 0.5f, mon = on ? d.money : 0.4f;
    float demand = 50.0f + std::max(0.0f, value(d) - 70.0f) * 1.3f * amb;
    return appeal_with(st, d, t, amb, loy, mon) - demand;
}

float seat_score(const State &st, const Settings &s, const Team &t, const Driver &d, const std::string &mate, Rng &r)
{
    float v = value(d);
    float score = v;
    int age = d.age(st.year + 1);
    bool rookie = d.kind == "f2" || d.kind == "reserve" || d.kind == "pool";
    if (rookie && d.seasons >= 2 && grows_himself(st, s, d)) // HOOK growth: with two seasons in F1 behind him he is proven
        rookie = false;
    // the team's plan: a title push wants proven drivers now, a rebuild or a youth team wants upside
    // without the team plans, the old rule: a top car wants proven drivers, a second team young ones
    const std::string plan = s.strategies ? t.strategy : t.performance >= 85 ? "title" : t.junior ? "youth" : "contend";
    bool top = plan == "title";
    bool young_plan = plan == "rebuild" || plan == "youth";
    float stay = s.intensity == Intensity::chaos ? 1.0f : s.intensity == Intensity::lively ? 2.5f : 4.0f; // 1.1.5: was 2/4/6
    if (d.team == t.id) {
        score += stay; // continuity
        if (s.personality && d.loyalty >= 0)
            score += (d.loyalty - 0.5f) * 9.0f; // a loyal driver is easy to keep (1.1.5: 6, with a smaller continuity)
    }
    // 1.1.3, on track: a driver in a lot of incidents worries a team fighting at the front; a racer who passes a lot
    // impresses everyone a little
    if (s.on_track) {
        float extra = std::max(0.0f, d.s_incidents - 2.0f);
        score -= extra * (top ? 1.2f : plan == "contend" ? 0.8f : 0.4f);
        score += std::min(d.s_overtakes, 30.0f) * 0.06f;
    }
    if (s.academies && in_academy(t, d)) {
        // the team's own junior counts for more; a family with a second team or a partner (Racing Bulls, Haas) breaks
        // its rookies in there before the senior team
        bool feeder = t.junior || !partner_family(t.family).empty();
        // it opens the door: a driver already racing for the team stays on his own merits (and his character)
        score += d.team == t.id ? 3.0f : feeder ? 12.0f : 9.0f;
        bool has_feeder = std::any_of(st.teams.begin(), st.teams.end(), [&](const Team &x) {
            return x.active && &x != &t && ((x.junior && x.family == t.family) || partner_family(x.family) == t.family);
        });
        if (rookie && d.seasons == 0) {
            if (has_feeder && !t.junior)
                score -= 8.0f;
            if (feeder)
                score += 4.0f;
        }
    } else if (!d.academy.empty() && d.academy == t.family) {
        score += t.junior ? 10.0f : 6.0f; // the team's own junior (1.1.0's first blocks)
    }
    if (!d.team.empty() && d.team != t.id)
        if (const Team *cur = st.team(d.team))
            if (cur->family == t.family && cur->junior)
                score += 5.0f; // promotion from the second team (Racing Bulls -> Red Bull)
    if (age <= 24) {
        float upside = std::max(0.0f, d.potential() - d.overall());
        score += upside * (t.junior ? 0.9f : young_plan ? 0.8f : top ? 0.25f : plan == "survival" ? 0.4f : 0.55f);
        if (rookie && !top)
            score += t.junior ? 6.0f : young_plan ? 4.5f : 3.0f; // teams outside the top hunt for talent
    }
    if (t.junior && age > 26)
        score -= static_cast<float>(age - 26) * 2.5f; // the second team is for young drivers
    if (d.kind == "legend")
        score -= s.intensity == Intensity::chaos ? 0.0f : 8.0f;
    else if (age >= 33)
        score -= static_cast<float>(age - 32) * (top ? 1.0f : young_plan ? 2.2f : 1.3f);
    else if (plan == "rebuild" && age >= 30)
        score -= static_cast<float>(age - 29) * 0.8f;
    if (rookie && top)
        score -= 5.0f; // top teams want proven drivers
    // 1.1.5: a driver back from a season or three away (out of a seat, or in another series) is a known quantity for
    // a team outside the top: Hülkenberg, Albon, Ricciardo, Bottas came back that way
    if (d.team.empty() && d.seasons >= 2 && last_raced_of(st, d) > 0 && st.year + 1 - last_raced_of(st, d) <= 3 && age <= 36 && !top &&
        d.kind != "legend")
        score += (plan == "survival" ? 4.0f : 2.5f) + std::max(0.0f, v - 76.0f) * 0.35f;
    // the driver's side: a seat he wants is easier to land, one below his standing harder
    if (s.personality && d.ambition >= 0 && !rookie)
        score += clampf(interest(st, d, t, s), -12.0f, 8.0f) * 0.3f;
    if (const Driver *m = st.driver(mate)) {
        // pair a rookie with experience, and the other way round
        if (m->experience < 55 && d.experience > 75)
            score += 2.0f;
        if (m->experience > 85 && d.age(st.year + 1) <= 23)
            score += 1.0f;
        // two drivers who can't stand each other hardly ever share a garage
        score -= 5.0f * static_cast<float>(rivalry_level(st, d.id, m->id)); // HOOK memory: was 15 for any feud
    }
    // a poor team likes a driver who brings sponsors; one fighting to survive loves him
    if (t.budget < 95.0f && d.backing > 0)
        score += d.backing * (95.0f - t.budget) / 60.0f * (plan == "survival" ? 1.6f : 1.0f);
    // the F2 podium gets noticed
    if (d.f2_pos == 1)
        score += 6.0f;
    else if (d.f2_pos == 2)
        score += 4.0f;
    else if (d.f2_pos == 3)
        score += 3.0f;
    else if (d.f2_pos > 0 && d.f2_pos <= 6)
        score += 1.0f;
    // the player asked for him in the press
    if (t.id == st.player_team && d.id == st.teammate_wish)
        score += turned_down(st, s, "mate", d.id) ? 0.0f : 8.0f + 2.0f * static_cast<float>(std::max(0, team_mood(st, s))); // a team happy with him listens more (HOOK boss: not to a wish it refused)
    // the player asked his team for reinforcements: proven drivers move up its list
    if (t.id == st.player_team && st.push_signing && !rookie && !turned_down(st, s, "signing", "")) // HOOK boss: unless it said no
        score += std::max(0.0f, v - 80.0f) * 0.4f;
    score += static_cast<float>(r.normal() * noise_sigma(s.intensity));
    return score;
}

float team_floor(const Team &t) { return 0.60f * t.performance + 0.25f * t.prestige + 8.0f; }

// 1.2.5: this season's moves the market plans around, read from the history once per plan (bench_ab: scanning the
// history for every candidate and seat made a round 17 % slower)
struct RecentMoves {
    std::set<std::pair<std::string, std::string>> sacked; // driver, team: the team sacked him this season
    std::set<std::string> arrived;                          // drivers in their first season with their team
    bool sacked_by(const std::string &driver, const std::string &team) const { return sacked.count({driver, team}) > 0; }
    bool new_arrival(const Driver &d) const { return !d.team.empty() && arrived.count(d.id) > 0; }
};

// HOOK offers: offers.inl has these
float beside_player_at_most(const State &st, const Team &t);                                      // plan_market
bool seat_kept_for_player(const State &st, const std::string &team, const std::string &driver);   // blocker, market_round
float suitor_mood(const State &st, const Settings &s, const std::string &team);                   // player_suitors
std::vector<std::string> settled_there(const State &st, const Team &t, bool agreed);             // player_deal_seat
// HOOK manual: manual.inl has these
const Pick *pick_at(const State &st, const std::string &team, int seat);
bool pushed_out(const State &st, const std::string &driver, const std::string &team);
bool picked_elsewhere(const State &st, const std::string &driver, const std::string &team);
struct Plan;
void plan_picks(const State &st, const Settings &s, uint64_t seed, Plan &plan, std::set<std::string> &assigned);
void tidy_picks(State &st, const Settings &s, bool tell);
void manual_round(State &st, const Settings &s, int round, double progress);
void manual_settled(State &st, const Settings &s);
bool tied(const State &st, const std::string &driver);         // renew.inl: a contract made longer by hand holds him
bool kept_by_hand(const State &st, const std::string &driver); // and it was this season
void renewals_turned(State &st);
void tell_swaps(State &st, int since);
// HOOK agent: agent.inl has these
float agent_interest(const State &st, const Settings &s, const std::string &team); // suitor_mood
float agent_patience(const State &st, const Settings &s);                         // offers_round
bool agent_soothes(const State &st);                                              // trust
int place_of(const State &st, const Driver &d); // memory.inl: his place in the drivers' standings

RecentMoves recent_moves(const State &st)
{
    RecentMoves out;
    for (const Move &m : st.history) {
        if (m.year == st.year && m.kind == "sacked")
            out.sacked.insert({m.driver, m.from});
        if (m.year == st.year - 1 && (m.kind == "transfer" || m.kind == "comeback" || m.kind == "promotion"))
            if (const Driver *d = st.driver(m.driver); d && d->team == m.to) // signed for the team he races for now
                out.arrived.insert(m.driver);
    }
    return out;
}

std::string move_kind(const State &st, const Driver &d, const Team &to)
{
    if (d.team == to.id)
        return "renewal";
    if (!d.team.empty())
        return "transfer";
    if (d.kind == "f2" || d.kind == "reserve" || (d.kind == "pool" && d.age(st.year + 1) <= 24))
        return "promotion";
    return "comeback";
}

// the seat of that team the player's deal gives him next season
int player_deal_seat(const State &st, const Team &t)
{
    const std::vector<std::string> in = settled_there(st, t, false); // a contract that runs on doesn't count when he has signed elsewhere
    auto stays = [&](int k) { // how hard its driver is to move: a free seat first, then one who leaves, then the weaker
        if (pick_at(st, t.id, k)) // HOOK manual: given to somebody
            return 5000.0f;
        const Driver *d = st.driver(t.seats[static_cast<size_t>(k)]);
        if (!d)
            return -1000.0f;
        return value(*d) + (std::find(in.begin(), in.end(), d->id) != in.end() ? 500.0f : 0.0f);
    };
    return stays(0) <= stays(1) ? 0 : 1;
}

Plan plan_market(const State &st, const Settings &s, uint64_t seed)
{
    Rng r(seed);
    Plan plan;
    const RecentMoves recent = recent_moves(st);
    std::set<std::string> assigned;
    std::set<std::string> by_contract; // drivers held by contract (poachable)
    for (const Team &t : st.teams)
        plan.grid[t.id] = {"", ""};

    // 1. locked seats (the player, a protected team-mate)
    for (const Team &t : st.teams)
        for (int k = 0; k < 2; ++k)
            if (st.held(t, k, s) && !t.seats[static_cast<size_t>(k)].empty()) {
                plan.grid[t.id][static_cast<size_t>(k)] = t.seats[static_cast<size_t>(k)];
                assigned.insert(t.seats[static_cast<size_t>(k)]);
            }
    // 1.4.0: the seat of the offer the player accepted: the one its driver leaves, else the weaker driver's
    if (const Offer *deal = st.player_deal()) {
        const Team &t = *st.team(deal->team);
        plan.grid[t.id][static_cast<size_t>(player_deal_seat(st, t))] = st.player;
        assigned.insert(st.player);
    }
    if (!st.picks.empty())
        plan_picks(st, s, seed, plan, assigned); // HOOK manual
    // HOOK renew: who has a contract made longer by hand is in before anybody who comes, in his car or in the other
    if (!st.renewals.empty())
        for (const Team &t : st.teams)
            for (int k = 0; k < 2; ++k) {
                const std::string &who = t.seats[static_cast<size_t>(k)];
                const Driver *d = st.driver(who);
                auto &g = plan.grid[t.id];
                if (!d || assigned.count(who) || !tied(st, who) || !eligible(*d, st, s) || pushed_out(st, who, t.id))
                    continue;
                const int at = g[static_cast<size_t>(k)].empty() ? k : g[static_cast<size_t>(1 - k)].empty() ? 1 - k : -1;
                if (at < 0)
                    continue;
                g[static_cast<size_t>(at)] = who;
                assigned.insert(who);
            }

    // 2. deals already agreed or official
    for (const Deal &deal : st.deals) {
        if (deal.fake || (deal.stage != Stage::agreed && deal.stage != Stage::official) || assigned.count(deal.driver) ||
            recent.sacked_by(deal.driver, deal.team) || pushed_out(st, deal.driver, deal.team)) // HOOK manual
            continue;
        const Team *t = st.team(deal.team);
        const Driver *d = st.driver(deal.driver);
        if (!t || !d || !eligible(*d, st, s) || !st.seatable(d->id))
            continue;
        auto &g = plan.grid[t->id];
        int k = (d->team == t->id && d->seat >= 0 && g[static_cast<size_t>(d->seat)].empty() && !st.held(*t, d->seat, s))
                    ? d->seat
                : g[0].empty() && !st.held(*t, 0, s) ? 0
                : g[1].empty() && !st.held(*t, 1, s) ? 1
                                                        : -1;
        if (k < 0)
            continue;
        g[static_cast<size_t>(k)] = d->id;
        assigned.insert(d->id);
        plan.until[d->id] = deal.until;
        plan.kind[d->id] = deal.kind;
    }

    // 3. drivers under contract for next season keep their seats
    for (const Team &t : st.teams)
        for (int k = 0; k < 2; ++k) {
            const std::string &who = t.seats[static_cast<size_t>(k)];
            const Driver *d = st.driver(who);
            if (!d || assigned.count(who) || !plan.grid[t.id][static_cast<size_t>(k)].empty())
                continue;
            if (d->retiring || d->retired || d->released || d->contract <= st.year || d->wants_out || pushed_out(st, who, t.id)) // HOOK manual
                continue; // wants_out: an exit clause or a feud lets him go despite the contract
            plan.grid[t.id][static_cast<size_t>(k)] = who;
            assigned.insert(who);
            by_contract.insert(who);
        }

    // 4. fill the open seats, best teams first; a driver held by contract can be bought out by a
    //    clearly better team, which opens his seat in turn
    struct Open {
        std::string team;
        int seat;
    };
    std::vector<Open> open;
    for (const Team &t : st.teams)
        for (int k = 0; k < 2; ++k)
            if (t.active && plan.grid[t.id][static_cast<size_t>(k)].empty())
                open.push_back({t.id, k});
    std::set<std::pair<std::string, std::string>> declined; // driver, team: he said no to this team
    // a driver may turn a seat down while a seat he'd rather have is still open
    auto better_open = [&](const Driver &d, const Team &offer) {
        float here = interest(st, d, offer, s);
        for (const Open &o : open)
            if (o.team != offer.id)
                if (const Team *x = st.team(o.team))
                    if (interest(st, d, *x, s) > here + 6.0f && interest(st, d, *x, s) >= -2.0f)
                        return true;
        return false;
    };
    int guard = 0;
    while (!open.empty() && guard++ < 260) {
        auto best_it = std::max_element(open.begin(), open.end(), [&](const Open &a, const Open &b) {
            return st.team(a.team)->attraction() < st.team(b.team)->attraction();
        });
        Open seat = *best_it;
        open.erase(best_it);
        const Team &t = *st.team(seat.team);
        const std::string mate = plan.grid[t.id][static_cast<size_t>(1 - seat.seat)];
        const float at_most = beside_player_at_most(st, t); // HOOK offers: nobody better beside a number one

        const Driver *pick = nullptr;
        float pick_score = -1e9f;
        bool pick_poached = false;
        for (const auto &[id, d] : st.drivers) {
            // the game takes race drivers and free agents only: a reserve would be refused at the new season
            if (!eligible(d, st, s) || declined.count({id, t.id}) || !st.seatable(id) || recent.sacked_by(id, t.id) || pushed_out(st, id, t.id)) // HOOK manual
                continue;
            if (value(d) > at_most) // HOOK offers
                continue;
            bool poach = false;
            if (assigned.count(id)) {
                if (!by_contract.count(id) || d.team.empty() || tied(st, id)) // HOOK renew: nobody buys him out
                    continue;
                const Team *cur = st.team(d.team);
                if (!cur || cur->id == t.id || t.attraction() - cur->attraction() < 8.0f || value(d) < 82.0f || // 1.1.5: 10, 84
                    recent.new_arrival(d)) // 1.2.5
                    continue;
                poach = true;
            }
            float sc = seat_score(st, s, t, d, mate, r);
            if (sc < team_floor(t) - 14.0f)
                continue;
            if (poach)
                sc -= 3.0f;
            if (sc > pick_score) {
                pick = &d;
                pick_score = sc;
                pick_poached = poach;
            }
        }
        bool fallback = !pick;
        if (!pick) {
            // nobody meets the bar: take the best free driver at all
            for (const auto &[id, d] : st.drivers)
                if (eligible(d, st, s) && !assigned.count(id) && st.seatable(id) && !pushed_out(st, id, t.id) && value(d) <= at_most) { // HOOK offers: at_most
                    float sc = value(d);
                    if (sc > pick_score) {
                        pick = &d;
                        pick_score = sc;
                    }
                }
            if (!pick)
                continue;
        }
        if (pick_poached) {
            // a loyal driver is hard to buy out; an ambitious one jumps at a better car
            const Team *cur = st.team(pick->team);
            float pull = cur ? interest(st, *pick, t, s) - interest(st, *pick, *cur, s) : 0.0f;
            double p = poach_chance(s.intensity);
            if (s.personality && pick->ambition >= 0)
                p = clampf(static_cast<float>(p) + (pick->ambition - 0.5f) * 0.4f - (pick->loyalty - 0.5f) * 0.5f +
                               clampf(pull, -10, 10) * 0.01f,
                           0.03f, 0.9f);
            if (!r.chance(p)) {
                // the buy-out fails: the team keeps searching for this seat among the rest
                if (s.personality && pick->loyalty >= 0.6f) {
                    plan.refusals.push_back({pick->id, t.id});
                    plan.buyouts.insert(pick->id + "|" + t.id);
                }
                open.push_back(seat);
                by_contract.erase(pick->id); // not poachable again this pass
                continue;
            }
            // open the seat he leaves
            for (auto &[team_id, g] : plan.grid)
                for (int k = 0; k < 2; ++k)
                    if (g[static_cast<size_t>(k)] == pick->id) {
                        g[static_cast<size_t>(k)].clear();
                        open.push_back({team_id, k});
                    }
            by_contract.erase(pick->id);
        } else if (s.personality && !fallback && !pick->team.empty() && pick->team != t.id && pick->ambition >= 0.6f &&
                   pick->kind != "legend" && interest(st, *pick, t, s) < -6.0f && better_open(*pick, t)) {
            // an ambitious driver turns down a seat below his standing while a better one is still open
            plan.refusals.push_back({pick->id, t.id});
            declined.insert({pick->id, t.id});
            open.push_back(seat);
            continue;
        }
        plan.grid[t.id][static_cast<size_t>(seat.seat)] = pick->id;
        assigned.insert(pick->id);
        std::string kind = move_kind(st, *pick, t);
        plan.kind[pick->id] = kind;
        if (!plan.until.count(pick->id)) {
            Rng lr(mix(seed, hash_str(pick->id)));
            plan.until[pick->id] = st.year + contract_length(lr, *pick, st.year + 1, s.personality);
        }
    }

    // 5. the moves this plan makes
    for (const Team &t : st.teams)
        for (int k = 0; k < 2; ++k) {
            const std::string &who = plan.grid[t.id][static_cast<size_t>(k)];
            const Driver *d = st.driver(who);
            if (!d || st.held(t, k, s) || who == st.player)
                continue;
            auto it = plan.kind.find(who);
            if (it == plan.kind.end())
                continue;
            plan.moves.push_back({st.year, st.round, who, d->team, t.id, it->second});
        }
    for (const Team &t : st.teams)
        for (int k = 0; k < 2; ++k) {
            const std::string &who = t.seats[static_cast<size_t>(k)];
            if (who.empty() || assigned.count(who) || st.held(t, k, s))
                continue;
            const Driver *d = st.driver(who);
            plan.moves.push_back({st.year, st.round, who, t.id, "", d && d->retiring ? "retirement" : "left"});
        }
    return plan;
}

uint64_t plan_seed(const State &st, bool final)
{
    return mix(mix(st.seed, static_cast<uint64_t>(st.year)), final ? 0xf17a1ull : 0x7e57ull);
}

Deal *find_deal(State &st, std::string_view driver)
{
    for (Deal &d : st.deals)
        if (d.driver == driver && d.stage != Stage::collapsed)
            return &d;
    return nullptr;
}

const Move *plan_move(const Plan &plan, std::string_view driver)
{
    for (const Move &m : plan.moves)
        if (m.driver == driver)
            return &m;
    return nullptr;
}

void announce_official(State &st, const Settings &s, Rng &r, Deal &deal, int round, bool real = false, bool swoop = false)
{
    deal.stage = Stage::official;
    deal.waits.clear();
    if (deal.kind == "renewal")
        return; // renewals go in a summary
    const Driver *d = st.driver(deal.driver);
    std::string from = d && !d->team.empty() ? team_name(st, d->team) : "";
    bool bomb = d && value(*d) >= 88 && deal.kind == "transfer";
    // a real move is a bombshell only when the star goes to a car at least as good as his
    if (real && bomb && d) {
        const Team *from_t = st.team(d->team), *to_t = st.team(deal.team);
        bomb = from_t && to_t && to_t->performance >= from_t->performance;
    }
    int pick_sign = r.range(0, 9);
    bool quote = d && r.chance(0.6);
    int pick_quote = quote ? r.range(0, 9) : 0;
    // ambitious drivers sign with a way out if the team doesn't deliver
    const Team *to = st.team(deal.team);
    if (!real && d && to && (deal.kind == "transfer" || deal.kind == "comeback") && d->overall() >= 82 &&
        r.chance(s.personality && d->ambition >= 0 ? 0.1 + 0.4 * d->ambition : 0.3))
        deal.clause = to->performance >= 85 ? 3 : to->performance >= 72 ? 5 : 7;
    // what kind of driver he is, now and then
    std::string trait = d && !real && s.personality && r.chance(0.45) ? main_trait(*d) : std::string();
    std::string from_id = d ? d->team : std::string();
    int pick_trait = r.range(0, 9);
    auto body = [&](text::Lang l) {
        std::string b = text::signing(l, pick_sign, driver_name(st, deal.driver), team_name(st, deal.team), from, deal.until,
                                      deal.kind);
        if (quote)
            b += " " + text::boss_quote(l, pick_quote, d->name, team_name(st, deal.team), deal.kind);
        if (!trait.empty())
            b += " " + text::trait_line(l, pick_trait, trait, d->name);
        if (d && deal.kind == "transfer" && d->overall() >= 80)
            b += " " + text::salary_line(l, pick_sign, estimate_salary(*d, st.team(deal.team)));
        if (d && d->backing >= 5)
            b += " " + text::backing_line(l, pick_sign, d->backing);
        if (deal.clause > 0)
            b += " " + text::clause_line(l, pick_sign, deal.clause);
        return b;
    };
    add_news(st, round, "official",
             [&](text::Lang l) {
                 return swoop ? text::h_swoop(l, pick_sign, driver_name(st, deal.driver), team_name(st, deal.team))
                              : text::h_signing(l, pick_sign, driver_name(st, deal.driver), team_name(st, deal.team), bomb);
             },
             body, true);
    tag_news(st, deal.driver, deal.team, from_id, deal.until, bomb || (swoop && d && value(*d) >= 85));
}

// the seat a deal leads to is still held by a driver under contract whose exit isn't official: the domino
// waits for him. Returns that driver, or "" when the deal is free to go.
// a driver of this team whose exit is known: retiring, released, out of contract, or signed elsewhere
bool exit_known(const State &st, const Driver &o, const std::string &team)
{
    if (o.retiring || o.released || o.contract <= st.year)
        return true;
    for (const Deal &x : st.deals)
        if (x.driver == o.id && x.stage == Stage::official && !x.fake && x.team != team)
            return true;
    return false;
}

// a driver of the team now whom the plan has elsewhere next season (whichever seat he sits in)
std::string leaving(const State &st, const Plan &plan, const std::string &team, const std::string &except, bool known)
{
    const Team *t = st.team(team);
    auto it = plan.grid.find(team);
    if (!t || it == plan.grid.end())
        return {};
    for (const std::string &who : t->seats) {
        const Driver *o = st.driver(who);
        if (!o || who == except || it->second[0] == who || it->second[1] == who)
            continue;
        if (exit_known(st, *o, team) == known)
            return who;
    }
    return {};
}

std::string blocker(const State &st, const Plan &plan, const Deal &deal)
{
    if (seat_kept_for_player(st, deal.team, deal.driver)) // HOOK offers: their last seat waits for his answer
        return st.player;
    const Team *t = st.team(deal.team);
    auto it = plan.grid.find(deal.team);
    if (!t || it == plan.grid.end() || (it->second[0] != deal.driver && it->second[1] != deal.driver))
        return {};
    // a seat that is free already, his own, or one whose driver's exit is known
    for (const std::string &who : t->seats) {
        const Driver *o = st.driver(who);
        if (!o || who == deal.driver || exit_known(st, *o, t->id) || (who == st.player && st.player_deal()))
            return {};
    }
    // both seats held: the driver the plan moves out must go first
    return leaving(st, plan, t->id, deal.driver, false);
}

// the outlets' record: every story that came true or fell through counts once
void score_outlets(State &st)
{
    for (Deal &d : st.deals) {
        if (d.scored || d.source < 0 || (d.stage != Stage::official && d.stage != Stage::collapsed))
            continue;
        d.scored = true;
        outlet_scored(st, d.source, d.stage == Stage::official && !d.fake);
    }
}

// a transfer went official: the seat the driver leaves opens, and the plan's pick for it moves at once
int dominoes(State &st, const Settings &s, Rng &r, const Plan &plan, const std::vector<std::pair<int, std::string>> &opened,
             int round, int budget)
{
    int told = 0;
    for (const auto &[deal_id, from] : opened) {
        if (told >= budget)
            break;
        const Deal *trigger = deal_by_id(st, deal_id);
        const Team *t = st.team(from);
        auto it = plan.grid.find(from);
        if (!trigger || !t || it == plan.grid.end())
            continue;
        std::string leaver = trigger->driver;
        const Driver *ld = st.driver(leaver);
        if (!ld || ld->team != from)
            continue;
        // who the plan brings in at that team (whichever seat the plan gives him)
        std::string next;
        for (const std::string &who : it->second)
            if (const Driver *x = st.driver(who); x && x->team != from && who != leaver)
                next = who;
        const Driver *nd = st.driver(next);
        if (!nd || next == st.player)
            continue;
        auto kind = plan.kind.find(next);
        if (kind == plan.kind.end() || kind->second == "renewal")
            continue;
        Deal *existing = find_deal(st, next);
        if (existing && (existing->fake || existing->team != from))
            continue; // a story about him elsewhere: the plan will sort it out
        int chain_id = trigger->id;
        if (existing) {
            existing->chain = chain_id;
            if (existing->stage != Stage::rumour)
                continue; // already in talks or agreed: nothing new to tell
            existing->stage = Stage::talks;
        } else {
            auto until = plan.until.find(next);
            Deal fresh{next, from, kind->second, st.year + 1, until != plan.until.end() ? until->second : st.year + 2, Stage::talks,
                       false, round};
            fresh.chain = chain_id;
            add_deal(st, fresh);
        }
        std::string leaver_name = driver_name(st, leaver), team = t->name, next_name = driver_name(st, next);
        std::string next_from = nd->team.empty() ? std::string() : team_name(st, nd->team);
        int pick = r.range(0, 9);
        add_news(st, round, "domino", [&](text::Lang l) { return text::h_domino(l, pick, next_name, team); },
                 [&](text::Lang l) { return text::domino(l, pick, leaver_name, team, next_name, next_from); }, false);
        tag_news(st, next, from, nd->team);
        ++told;
    }
    (void)s;
    return told;
}

// offers turned down, told once a season: "X says no to Y"
void refusal_news(State &st, const Settings &s, Rng &r, const Plan &plan, int round, double progress)
{
    if (progress < 0.25 || s.rumours == Rumours::off)
        return;
    for (const auto &[driver, team] : plan.refusals) {
        std::string key = driver + "|" + team;
        if (st.refusals_told.count(key) || driver == st.player)
            continue;
        const Driver *d = st.driver(driver);
        const Team *t = st.team(team);
        if (!d || !t || !r.chance(0.5))
            continue;
        st.refusals_told.insert(key);
        bool buyout = plan.buyouts.count(key) != 0;
        std::string name = d->name, tname = t->name, from = d->team.empty() ? std::string() : team_name(st, d->team);
        std::string trait = main_trait(*d);
        if (trait.empty())
            trait = buyout ? "loyalty" : "ambition";
        int pick = r.range(0, 9);
        add_news(st, round, "refusal", [&](text::Lang l) { return text::h_refusal(l, pick, name, tname); },
                 [&](text::Lang l) { return text::refusal(l, pick, name, tname, from, buyout, trait); }, false);
        tag_news(st, driver, team, d->team);
        return; // one a round
    }
}

// the deadline day opens: the seats still open with two races to go
void deadline_news(State &st, const Settings &s, int round)
{
    st.deadline_told = true;
    auto g = projected_grid(st, s);
    std::string list;
    int open = 0;
    for (const Team &t : st.teams) {
        if (!t.active)
            continue;
        for (const std::string &who : g[t.id])
            if (who.empty()) {
                ++open;
                if (list.find(t.name) == std::string::npos)
                    list += (list.empty() ? "" : ", ") + t.name;
            }
    }
    int left = deadline_races_left(st);
    int year = st.year + 1;
    const int pick = st.next_news_id; // no draw: the market's rng stays as it was
    add_news(st, round, "deadline", [&](text::Lang l) { return text::h_deadline(l, left); },
             [&](text::Lang l) { return text::deadline(l, pick, year, left, open, list); }, true);
}

// rumours, talks and deals for one round
void market_round(State &st, const Settings &s, Rng &r, int round, double progress)
{
    if (round < 2)
        return; // the opening race belongs to the season preview
    Plan plan = plan_market(st, s, plan_seed(st, false));
    int dl = s.deadline ? deadline_races_left(st) : 0;
    std::vector<std::pair<int, std::string>> opened; // transfers made official this round: deal id, the team left

    // existing deals move on, cool off or turn out to be nothing
    for (Deal &deal : st.deals) {
        if (deal.stage == Stage::official || deal.stage == Stage::collapsed)
            continue;
        if (const Pick *p = pick_for(st, deal.driver); p && p->team == deal.team && deal.kind != "renewal" && !deal.fake)
            continue; // HOOK manual: manual_round tells it
        // rumours live a few weekends: the board should never be empty mid-season
        if (deal.fake) {
            if (r.chance(dl ? 0.45 : round - deal.opened >= 2 ? 0.22 : 0.08)) {
                deal.stage = Stage::collapsed;
                if (s.rumours != Rumours::off)
                    { int pick0 = r.range(0, 9);
                    add_news(st, round, "collapse",
                 [&](text::Lang l) { return text::h_collapse(l, pick0, driver_name(st, deal.driver), team_name(st, deal.team), true); },
                 [&](text::Lang l) { return std::string(text::collapse(l, pick0, driver_name(st, deal.driver), team_name(st, deal.team), true)); }, false);
                    tag_news(st, deal.driver, deal.team); }
            }
            continue;
        }
        const Move *m = plan_move(plan, deal.driver);
        bool still = m && m->to == deal.team;
        if (!still && deal.stage < Stage::agreed) {
            // early plans shift with every result: a talk only dies once the shift has lasted
            if (r.chance(dl ? 0.6 : progress < 0.4 ? 0.18 : 0.4)) {
                deal.stage = Stage::collapsed;
                if (s.rumours != Rumours::off)
                    { int pick0 = r.range(0, 9);
                    add_news(st, round, "collapse",
                 [&](text::Lang l) { return text::h_collapse(l, pick0, driver_name(st, deal.driver), team_name(st, deal.team), false); },
                 [&](text::Lang l) { return std::string(text::collapse(l, pick0, driver_name(st, deal.driver), team_name(st, deal.team), false)); }, false);
                    tag_news(st, deal.driver, deal.team); }
            }
            continue;
        }
        if (deal.stage == Stage::rumour && progress >= 0.2 && round - deal.opened >= 1 && r.chance(dl ? 0.6 : 0.35)) {
            deal.stage = Stage::talks;
            if (s.rumours != Rumours::off)
                { int pick0 = r.range(0, 9);
                add_news(st, round, "talks",
                 [&](text::Lang l) { return text::h_talks(l, pick0, driver_name(st, deal.driver), team_name(st, deal.team)); },
                 [&](text::Lang l) { return std::string(text::talks(l, pick0, driver_name(st, deal.driver), team_name(st, deal.team))); }, false);
                tag_news(st, deal.driver, deal.team); }
        } else if (deal.stage == Stage::talks && progress >= 0.38 && r.chance(dl ? 0.6 : 0.30)) {
            deal.stage = Stage::agreed;
        } else if (deal.stage == Stage::agreed && progress >= 0.45 && !st.observer) { // 1.1.5: the summer, as in F1
            // an observer career's deals stay agreed: the game's grid says whether they happen (observe_grid)
            // the domino: the seat's driver must be gone first
            deal.waits = blocker(st, plan, deal);
            if (deal.waits.empty() && r.chance(dl ? 0.75 : 0.35)) {
                const Driver *d = st.driver(deal.driver);
                std::string from = d ? d->team : std::string();
                announce_official(st, s, r, deal, round);
                if (deal.kind == "transfer" && !from.empty())
                    opened.push_back({deal.id, from});
            }
        }
    }

    // the seats those signings leave open move next (references into st.deals end here: dominoes add deals)
    dominoes(st, s, r, plan, opened, round, dl ? 3 : 2);
    refusal_news(st, s, r, plan, round, progress);

    // renewals of the drivers the plan keeps, announced along the way
    if (progress >= 0.42 && !st.observer) // 1.1.5: from before the summer break
        for (const Move &m : plan.moves)
            if (m.kind == "renewal" && !find_deal(st, m.driver) && !seat_kept_for_player(st, m.to, m.driver) && // HOOK offers: kept
                r.chance(dl ? 0.35 : 0.18)) {
                Deal deal{m.driver, m.to, "renewal", st.year + 1, 0, Stage::official, false, round};
                Rng lr(mix(st.seed, hash_str(m.driver) ^ static_cast<uint64_t>(st.year)));
                deal.until = st.year + contract_length(lr, *st.driver(m.driver), st.year + 1, s.personality);
                if (const Pick *p = pick_for(st, m.driver); p && p->until) // HOOK renew: the years he said
                    deal.until = p->until;
                add_deal(st, deal);
                { int pick0 = r.range(0, 9);
                add_news(st, round, "official",
                 [&](text::Lang l) { return text::h_renewal(l, pick0, driver_name(st, m.driver), team_name(st, m.to)); },
                 [&](text::Lang l) { return std::string(text::renewal(l, pick0, driver_name(st, m.driver), team_name(st, m.to), deal.until)); }, true);
                tag_news(st, m.driver, m.to, m.to, deal.until); }
            }

    // deadline day: one move nobody saw coming, signed on the spot
    if (dl && !st.observer && r.chance(s.intensity == Intensity::chaos ? 0.8 : s.intensity == Intensity::lively ? 0.55 : 0.35)) {
        std::vector<const Move *> pool;
        for (const Move &m : plan.moves)
            if ((m.kind == "transfer" || m.kind == "comeback" || m.kind == "promotion") && !find_deal(st, m.driver) &&
                m.driver != st.player)
                pool.push_back(&m);
        if (!pool.empty()) {
            const Move &m = *pool[static_cast<size_t>(r.range(0, static_cast<int>(pool.size()) - 1))];
            auto until = plan.until.find(m.driver);
            Deal fresh{m.driver, m.to, m.kind, st.year + 1, until != plan.until.end() ? until->second : st.year + 2, Stage::agreed,
                       false, round};
            Deal probe = fresh;
            if (blocker(st, plan, probe).empty()) {
                Deal &deal = add_deal(st, fresh);
                const Driver *d = st.driver(m.driver);
                std::string from = d ? d->team : std::string();
                int id = deal.id;
                announce_official(st, s, r, deal, round, false, true);
                if (m.kind == "transfer" && !from.empty())
                    dominoes(st, s, r, plan, {{id, from}}, round, 1);
            }
        }
    }

    // new rumours, until the last couple of races
    if (s.rumours == Rumours::off || progress > 0.92)
        return;
    // fewer rumours early on, the full flow from a third of the season
    double ramp = std::min(1.0, 0.35 + progress * 2.0);
    double p1 = ramp * (s.rumours == Rumours::many ? 0.9 : s.rumours == Rumours::normal ? 0.7 : 0.4);
    double p2 = ramp * (s.rumours == Rumours::many ? 0.5 : s.rumours == Rumours::normal ? 0.25 : 0.0);
    int count = (r.chance(p1) ? 1 : 0) + (r.chance(p2) ? 1 : 0);
    double fake_share = s.intensity == Intensity::chaos ? 0.5 : s.intensity == Intensity::lively ? 0.35 : 0.25;
    for (int i = 0; i < count; ++i) {
        if (!r.chance(fake_share)) {
            std::vector<const Move *> pool;
            for (const Move &m : plan.moves)
                if ((m.kind == "transfer" || m.kind == "promotion" || m.kind == "comeback") && !find_deal(st, m.driver))
                    pool.push_back(&m);
            if (!pool.empty()) {
                const Move &m = *pool[static_cast<size_t>(r.range(0, static_cast<int>(pool.size()) - 1))];
                Deal deal{m.driver, m.to, m.kind, st.year + 1, 0, Stage::rumour, false, round};
                auto it = plan.until.find(m.driver);
                deal.until = it != plan.until.end() ? it->second : st.year + 2;
                deal.source = pick_outlet(st, r, false);
                add_deal(st, deal);
                { int pick0 = r.range(0, 9);
                add_news(st, round, "rumour",
                 [&](text::Lang l) { return text::h_rumour(l, pick0, driver_name(st, m.driver), team_name(st, m.to)); },
                 [&](text::Lang l) { return std::string(text::outlet_label(l, deal.source, outlet_rating(st, deal.source)) + ": " +
                             text::rumour(l, pick0, driver_name(st, m.driver), team_name(st, m.to),
                                          m.from.empty() ? "" : team_name(st, m.from))); }, false);
                tag_news(st, m.driver, m.to, m.from); }
                continue;
            }
        }
        // a rumour with nothing behind it
        std::vector<const Driver *> names;
        for (const Team &t : st.teams)
            for (const std::string &who : t.seats)
                if (const Driver *d = st.driver(who))
                    if (d->id != st.player && !find_deal(st, d->id))
                        names.push_back(d);
        if (names.empty())
            continue;
        const Driver *d = names[static_cast<size_t>(r.range(0, static_cast<int>(names.size()) - 1))];
        const Team *home = st.team(d->team);
        std::vector<const Team *> dest;
        for (const Team &t : st.teams)
            if (t.active && t.id != d->team && t.id != st.player_team && (!home || t.attraction() >= home->attraction() - 6.0f))
                dest.push_back(&t);
        if (dest.empty())
            continue;
        const Team *t = dest[static_cast<size_t>(r.range(0, static_cast<int>(dest.size()) - 1))];
        int source = pick_outlet(st, r, true);
        add_deal(st, {d->id, t->id, "transfer", st.year + 1, 0, Stage::rumour, true, round, source});
        { int pick0 = r.range(0, 9);
        add_news(st, round, "rumour",
                 [&](text::Lang l) { return text::h_rumour(l, pick0, d->name, t->name); },
                 [&](text::Lang l) { return std::string(text::outlet_label(l, source, outlet_rating(st, source)) + ": " + text::fake_rumour(l, pick0, d->name, t->name)); }, false);
        tag_news(st, d->id, t->id, d->team); }
    }
}

// an ambitious star stuck in a slow car wants out despite his contract (once a season, one driver)
void ambition_round(State &st, const Settings &s, Rng &r, int round, double progress)
{
    if (st.ambition_checked || progress < 0.45 || !s.personality)
        return;
    st.ambition_checked = true;
    for (Team &t : st.teams) {
        if (!t.active)
            continue;
        for (int k = 0; k < 2; ++k) {
            Driver *d = st.driver(t.seats[static_cast<size_t>(k)]);
            if (!d || st.locked(t, k, s) || d->id == st.player || d->contract <= st.year || d->wants_out || d->retiring || tied(st, d->id)) // HOOK renew
                continue;
            if (d->ambition < 0.72f || value(*d) < 83 || t.performance >= 80 || team_rank(st, t.id) < 6)
                continue;
            if (!r.chance(0.4))
                continue;
            d->wants_out = true;
            std::string name = d->name, team = t.name;
            int pick = r.range(0, 9);
            add_news(st, round, "wants_out", [&](text::Lang l) { return text::h_wants_out(l, pick, name, team); },
                     [&](text::Lang l) { return text::wants_out(l, pick, name, team); }, false);
            tag_news(st, d->id, "", t.id);
            return;
        }
    }
}

// half way through the season, the teams look at where they stand: a plan can change (at most two told)
void strategy_review(State &st, const Settings &s, int round, double progress)
{
    if (st.strategy_reviewed || progress < 0.5 || !s.strategies)
        return;
    st.strategy_reviewed = true;
    int told = 0;
    for (Team &t : st.teams) {
        if (!t.active)
            continue;
        std::string now = pick_strategy(st, t);
        if (now == t.strategy)
            continue;
        std::string was = t.strategy;
        t.strategy = now;
        if (told >= 2 || (now != "rebuild" && now != "title" && now != "survival"))
            continue; // a quiet change
        ++told;
        std::string name = t.name;
        const int pick = st.next_news_id;
        add_news(st, round, "strategy", [&](text::Lang l) { return text::h_strategy(l, pick, name, now); },
                 [&](text::Lang l) { return text::strategy_switch(l, pick, name, was, now); }, false);
    }
    (void)s;
}

void draw_retirements(State &st, const Settings &s, Rng &r, int round)
{
    st.retirements_drawn = true;
    for (Team &t : st.teams)
        for (int k = 0; k < 2; ++k) {
            Driver *d = st.driver(t.seats[static_cast<size_t>(k)]);
            if (!d || d->id == st.player || d->retiring || pick_for(st, d->id) || kept_by_hand(st, d->id)) // HOOK manual: he has a seat waiting
                continue;
            if (Deal *deal = find_deal(st, d->id); deal && !deal->fake && deal->stage >= Stage::agreed)
                continue; // he has just signed for next season
            double p = 0;
            std::string why = retire_reason(st, *d, p, s.intensity);
            // 1.1.5: with few free drivers the game can seat, only the oldest stop: the seat must be filled
            if (seatable_free(st) <= kMinFreePool / 2 && d->age(st.year) < 40)
                p *= 0.25;
            if (p > 0 && r.chance(p)) {
                d->retiring = true;
                d->exit_reason = why;
                for (Deal &deal : st.deals)
                    if (deal.driver == d->id && deal.stage != Stage::official)
                        deal.stage = Stage::collapsed;
                { int pick0 = r.range(0, 9); int pick1 = r.range(0, 9);
                std::string team = t.name;
                add_news(st, round, "retirement",
                 [&](text::Lang l) { return text::h_retirement(l, pick0, d->name); },
                 [&](text::Lang l) {
                     std::string body = text::retirement(l, pick0, d->name, d->age(st.year), std::max(d->seasons, 1));
                     std::string why_text = text::retirement_reason(l, pick1, why, d->name, team);
                     return why_text.empty() ? body : body + " " + why_text;
                 }, true); }
            }
        }
    growth_exits(st, s, round); // HOOK growth: room for the next generation
}

// 1.1.5: the champion who stops at the very top (Rosberg in 2016), told after the last race: rare, never the player
void top_retirement(State &st, const Settings &s, Rng &r)
{
    Driver *champ = nullptr;
    for (Team &t : st.teams)
        for (const std::string &who : t.seats)
            if (Driver *d = st.driver(who))
                if (!champ || d->points > champ->points)
                    champ = d;
    if (!champ || champ->id == st.player || champ->kind == "player" || champ->kind == "legend" || champ->retiring ||
        champ->points <= 0 || champ->age(st.year) < 30 || st.shielded(champ->id) || pick_for(st, champ->id) || kept_by_hand(st, champ->id)) // HOOK manual
        return;
    for (Team &t : st.teams)
        for (int k = 0; k < 2; ++k)
            if (t.seats[static_cast<size_t>(k)] == champ->id && st.locked(t, k, s))
                return;
    double p = s.intensity == Intensity::chaos ? 0.12 : s.intensity == Intensity::lively ? 0.08 : 0.05;
    if (seatable_free(st) <= kMinFreePool / 2 || !r.chance(p))
        return;
    champ->retiring = true;
    champ->exit_reason = "top";
    for (Deal &deal : st.deals)
        if (deal.driver == champ->id && deal.stage != Stage::official)
            deal.stage = Stage::collapsed;
    std::string team = team_name(st, champ->team);
    int pick0 = r.range(0, 9), pick1 = r.range(0, 9);
    add_news(st, st.round, "retirement", [&](text::Lang l) { return text::h_shock_retirement(l, champ->name); },
             [&](text::Lang l) {
                 return text::retirement(l, pick0, champ->name, champ->age(st.year), std::max(champ->seasons, 1)) + " " +
                        text::retirement_reason(l, pick1, "top", champ->name, team);
             }, true);
    tag_news(st, champ->id, "", champ->team);
}

// 1.1.5: what a driver left without a seat does: "retire" (more likely the older he is), "away" (another series, for a
// driver with a few seasons behind him) or "" (he stays on the market, and may come back)
std::string exit_fate(State &st, const Settings &s, Rng &r, const std::string &id, const std::string &from)
{
    Driver *d = st.driver(id);
    if (!d || d->id == st.player || d->kind == "player" || d->kind == "legend" || d->retiring || d->retired)
        return {};
    int age = d->age(st.year);
    double retire = age >= 35 ? 0.55 : age >= 33 ? 0.25 : age >= 31 ? 0.08 : 0.0;
    if (seatable_free(st) <= kMinFreePool / 2)
        retire = 0; // the market needs him: he stays on it (next season's grid is full already: a small margin does)
    std::string team = team_name(st, from);
    if (retire > 0 && r.chance(retire)) {
        d->retiring = true;
        d->exit_reason = "no_seat";
        int pick0 = r.range(0, 9), pick1 = r.range(0, 9);
        add_news(st, st.round, "retirement", [&](text::Lang l) { return text::h_retirement(l, pick0, d->name); },
                 [&](text::Lang l) {
                     return text::retirement(l, pick0, d->name, age, std::max(d->seasons, 1)) + " " +
                            text::retirement_reason(l, pick1, "no_seat", d->name, team);
                 }, true);
        tag_news(st, d->id, "", from);
        // his farewell card, as farewells() gives the others (it has run for this season already)
        CareerTotals c = career_totals(st, *d);
        if (c.seasons > 0 || c.starts > 0) {
            std::string name = d->name;
            add_news(st, st.round, "farewell", [&](text::Lang l) { return text::h_farewell(l, pick0, name); },
                     [&](text::Lang l) { return text::farewell(l, pick0, name, c.seasons, c.starts, c.wins, c.podiums, c.titles); }, true);
            tag_news(st, d->id, "", from);
        }
        return "retire";
    }
    double away = d->seasons >= 2 && age >= 24 ? (s.intensity == Intensity::chaos ? 0.25 : 0.35) : 0.0;
    if (away > 0 && r.chance(away)) {
        static const char *const series[] = {"wec", "wec", "formula_e", "formula_e", "indycar"};
        d->away = series[r.range(0, 4)];
        int pick0 = r.range(0, 9);
        std::string where = d->away;
        add_news(st, st.round, "official", [&](text::Lang l) { return text::h_away(l, pick0, d->name, where); },
                 [&](text::Lang l) { return text::away(l, pick0, d->name, where, team); }, true);
        tag_news(st, d->id, "", from);
        return "away";
    }
    return {};
}

void midseason(State &st, const Settings &s, Rng &r, int round)
{
    if (st.midseason_moves >= midseason_cap(s.intensity))
        return;
    // 1.1.5: calibrated against 2015-2025 (about one permanent change a season); a family with a second team or an
    // academy is quicker to swap (Red Bull)
    double base = s.intensity == Intensity::chaos ? 0.70 : s.intensity == Intensity::lively ? 0.58 : 0.47;
    for (Team &t : st.teams) {
        if (st.midseason_moves >= midseason_cap(s.intensity))
            break;
        for (int k = 0; k < 2; ++k) {
            if (st.locked(t, k, s))
                continue;
            Driver *d = st.driver(t.seats[static_cast<size_t>(k)]);
            const Driver *mate = st.driver(t.seats[static_cast<size_t>(1 - k)]);
            if (!d || !mate || d->kind == "legend")
                continue;
            if (const Pick *p = pick_for(st, d->id); p && p->team == t.id)
                continue; // HOOK manual: he keeps the seat next season
            if (kept_by_hand(st, d->id))
                continue; // HOOK renew
            bool covered = std::any_of(st.standins.begin(), st.standins.end(),
                                       [&](const State::Standin &sb) { return sb.team == t.id; });
            if (covered)
                continue; // no sacking while a reserve covers a seat of this team
            bool struggling = d->form <= -0.20f && value(*d) < value(*mate) - 2.5f;
            // a title push has no patience; a rebuild or a youth team gives a driver time
            const std::string plan = s.strategies ? t.strategy : std::string("contend");
            double patience = plan == "title"                        ? t.patience * 0.6
                              : plan == "rebuild" || plan == "youth" ? std::min(1.0, t.patience + 0.25)
                                                                     : t.patience;
            bool family = t.junior || std::any_of(st.teams.begin(), st.teams.end(), [&](const Team &x) {
                return x.active && &x != &t && x.junior && x.family == t.family;
            });
            // a family swaps its drivers between its two teams first (sister_swap, from a third of the season)
            if (family && s.living && round < st.rounds * 0.60)
                continue;
            if (!struggling || !r.chance(std::min(0.9, base * (1.0 - patience) * (family ? 1.5 : 1.0))))
                continue;
            // the replacement: the team's own junior or reserve first, then the best free driver. Only a driver the
            // game takes for a race seat now: a reserve (a team, no seat) or a driver without a career row is refused
            const Driver *in = nullptr;
            float best = -1e9f;
            for (const auto &[id, c] : st.drivers) {
                if (!c.team.empty() || c.retired || c.retiring || c.id == st.player || c.kind == "player" || st.shielded(c.id))
                    continue;
                // 1.1.5: not a driver another team has just sacked (with two changes a season, the game turning both
                // down would put him back in his old seat with the other change's contract)
                if (c.released)
                    continue;
                if (left_out(c, st, s))
                    continue;
                if (!st.seatable(c.id))
                    continue;
                if (std::any_of(st.standins.begin(), st.standins.end(),
                                [&](const State::Standin &sb) { return sb.in == c.id; }))
                    continue; // already in a car, standing in

                // phase 6: the team's reserve and its academy drivers are first in line
                float sc = value(c) + static_cast<float>(r.normal() * 2.0);
                if (s.academies)
                    sc += (reserve_for(st, t) == c.id ? 8.0f : 0.0f) + (in_academy(t, c) ? 7.0f : 0.0f);
                else
                    sc += c.academy == t.family ? 6.0f : 0.0f;
                if (sc > best) {
                    best = sc;
                    in = &c;
                }
            }
            if (!in)
                continue;
            std::string out_id = d->id, in_id = in->id;
            // a reserve called up for good leaves his reserve role open (the teams sign again when the grid is final);
            // the change remembers whose reserve he was, in case the game turns it down
            std::string reserve_team;
            for (Team &x : st.teams)
                if (x.reserve == in_id) {
                    reserve_team = x.id;
                    x.reserve.clear();
                }
            State::Change ch;
            ch.other = reserve_team;
            ch.kind = "sacking";
            ch.team = t.id;
            ch.seat = k;
            ch.out = out_id;
            ch.in = in_id;
            ch.out_contract = d->contract;
            ch.in_contract = in->contract;
            ch.round = round;
            add_move(st, round, out_id, t.id, "", "sacked");
            add_move(st, round, in_id, "", t.id, "replaced");
            { int pick0 = r.range(0, 9); int pick1 = r.range(0, 9);
            add_news(st, round, "sacking",
                 [&](text::Lang l) { return text::h_sacking(l, pick0, d->name, t.name); },
                 [&](text::Lang l) { return std::string(text::sacking(l, pick0, d->name, t.name, in->name) + " " +
                         text::boss_quote(l, pick1, d->name, t.name, "sacking")); }, true); }
            tag_news(st, out_id, "", t.id);
            ch.news = st.news.back().id;
            d->released = true;
            d->contract = 0;
            set_seat(st, t, k, in_id);
            Driver *nd = st.driver(in_id);
            nd->contract = st.year;
            nd->form = 0;
            st.pending.push_back({t.id, k, in_id, "midseason"});
            ++st.midseason_moves;
            // any deal of the sacked driver with this team is off
            for (Deal &deal : st.deals)
                if (deal.driver == out_id && deal.team == t.id && deal.stage != Stage::official) {
                    ch.deals.push_back({deal.id, static_cast<int>(deal.stage)});
                    deal.stage = Stage::collapsed;
                }
            st.changes.push_back(std::move(ch));
            break;
        }
    }
}

// a season without race results from the game still moves: form drifts with the gap to the team-mate
void synthetic_form(State &st, Rng &r)
{
    for (Team &t : st.teams)
        for (int k = 0; k < 2; ++k) {
            Driver *d = st.driver(t.seats[static_cast<size_t>(k)]);
            const Driver *m = st.driver(t.seats[static_cast<size_t>(1 - k)]);
            if (!d)
                continue;
            float gap = m ? (d->overall() - m->overall()) / 10.0f : 0.0f;
            d->form = clampf(0.85f * d->form + 0.15f * clampf(gap + static_cast<float>(r.normal() * 0.6), -1, 1), -1, 1);
        }
}

// the driver stock: each grid driver's market value against the last round
void update_stock(State &st)
{
    for (Team &t : st.teams)
        for (const std::string &who : t.seats)
            if (Driver *d = st.driver(who)) {
                float v = value(*d);
                d->trend = d->last_value > 0 ? v - d->last_value : 0.0f;
                d->last_value = v;
                if (st.round >= 1 && st.round <= 40) { // the value chart: one point a round
                    size_t i = static_cast<size_t>(st.round - 1);
                    if (d->values.size() <= i)
                        d->values.resize(i + 1, 0.0f);
                    d->values[i] = std::round(v * 10.0f) / 10.0f;
                }
            }
}

// a driver who keeps losing to his team-mate makes the news before the team acts
void pressure_news(State &st, const Settings &s, Rng &r, int round, double progress)
{
    if (progress < 0.15 || progress > 0.70)
        return;
    for (Team &t : st.teams)
        for (int k = 0; k < 2; ++k) {
            Driver *d = st.driver(t.seats[static_cast<size_t>(k)]);
            const Driver *mate = st.driver(t.seats[static_cast<size_t>(1 - k)]);
            if (!d || !mate || d->pressured || st.locked(t, k, s) || d->id == st.player)
                continue;
            if (d->form <= -0.20f && value(*d) < value(*mate) - 2.0f && r.chance(0.45 * (1.0 - t.patience) + 0.1)) {
                d->pressured = true;
                { int pick0 = r.range(0, 9);
                add_news(st, round, "pressure",
                 [&](text::Lang l) { return text::h_pressure(l, pick0, d->name); },
                 [&](text::Lang l) { return std::string(text::pressure(l, pick0, d->name, t.name)); }, false); }
                return; // one a round is plenty
            }
        }
}

// the player's own market: interest from better teams, or his team wanting to keep him
void player_news(State &st, const Settings &s, Rng &r, int round, double progress)
{
    if (st.player.empty() || st.player_team.empty() || progress < 0.30 || s.rumours == Rumours::off)
        return;
    const Team *own = st.team(st.player_team);
    const Driver *me = st.driver(st.player);
    if (!own || !me)
        return;
    float form = me->form; // from the race results when the core reads them, else 0
    double p = (s.rumours == Rumours::many ? 0.22 : s.rumours == Rumours::normal ? 0.14 : 0.07) * (1.0 + form);
    // what the player told the press: "listening to offers" brings suitors, commitment brings renewal talk
    p *= st.player_loyalty < 0 ? 1.6 : st.player_loyalty > 0 ? 0.8 : 1.0;
    // a team unhappy with him: the paddock smells a way out
    const int mood = team_mood(st, s); // HOOK boss: his principal's trust instead of team_comfort (the draws are the same ones)
    p *= mood < 0 ? 1.3 : 1.0;
    if (!r.chance(p))
        return;
    if (st.player_loyalty + mood > 0 && r.chance(0.4 + 0.1 * std::max(0, mood))) { // HOOK boss
        { int pick0 = r.range(0, 9);
        add_news(st, round, "player",
                 [&](text::Lang l) { return text::h_player_renewal(l, pick0, own->name); },
                 [&](text::Lang l) { return std::string(text::player_renewal(l, pick0, own->name)); }, false); }
        return;
    }
    std::vector<const Team *> suitors;
    for (const Team &t : st.teams)
        if (t.id != own->id && t.attraction() > own->attraction() - 4.0f + (form < 0 ? 6.0f : 0.0f))
            suitors.push_back(&t);
    if (suitors.empty() || r.chance(0.3)) {
        { int pick0 = r.range(0, 9);
        add_news(st, round, "player",
                 [&](text::Lang l) { return text::h_player_renewal(l, pick0, own->name); },
                 [&](text::Lang l) { return std::string(text::player_renewal(l, pick0, own->name)); }, false); }
        return;
    }
    // 1.4.0: the team is one the panel shows after him (the draws stay as they were, so the market's do too)
    const size_t draw = static_cast<size_t>(r.range(0, static_cast<int>(suitors.size()) - 1));
    std::vector<const Team *> keen;
    for (const Suitor &x : player_suitors(st, s))
        if (x.status == "keen" || x.status == "watching")
            if (const Team *k = st.team(x.team))
                keen.push_back(k); // the keenest first
    if (keen.size() > 3)
        keen.resize(3);
    const Team *t = keen.empty() ? own : keen[draw % keen.size()];
    if (keen.empty()) {
        const int pick0 = r.range(0, 9);
        add_news(st, round, "player", [&](text::Lang l) { return text::h_player_renewal(l, pick0, own->name); },
                 [&](text::Lang l) { return std::string(text::player_renewal(l, pick0, own->name)); }, false);
        return;
    }
    { int pick0 = r.range(0, 9);
    add_news(st, round, "player",
                 [&](text::Lang l) { return text::h_player_interest(l, pick0, t->name); },
                 [&](text::Lang l) { return std::string(text::player_interest(l, pick0, t->name)); }, false); }
}

// a stand-in whose race is done hands the seat back
void end_standins(State &st, const Settings &s, int completed)
{
    for (auto it = st.standins.begin(); it != st.standins.end();) {
        if (it->race > completed) {
            ++it;
            continue;
        }
        const Team *t = st.team(it->team);
        if (t && t->seats[static_cast<size_t>(it->seat)] == it->out) {
            st.pending.push_back({it->team, it->seat, it->out, "return"});
            stood_in(st, it->in, it->team, completed); // HOOK memory: a stand-in's first race is a debut too
            const int pick0 = st.next_news_id;
            add_news(st, completed, "standin_return",
                 [&](text::Lang l) { return text::h_standin_return(l, pick0, driver_name(st, it->out), t->name); },
                 [&](text::Lang l) { return std::string(text::standin_return(l, pick0, driver_name(st, it->out), t->name)); }, false);
        }
        it = st.standins.erase(it);
    }
}

// now and then a driver misses a race; his team's reserve, or one of its juniors, drives instead
void maybe_standin(State &st, const Settings &s, Rng &r, int completed)
{
    if (!s.standins || !st.standins.empty() || completed + 1 >= st.rounds)
        return;
    // 1.1.5: about one and a half stand-ins a season in real F1 (2015-2025)
    double p = s.intensity == Intensity::chaos ? 0.12 : s.intensity == Intensity::lively ? 0.085 : 0.065;
    if (!r.chance(p))
        return;
    std::vector<std::pair<Team *, int>> seats;
    for (Team &t : st.teams)
        for (int k = 0; k < 2; ++k) {
            const Driver *d = st.driver(t.seats[static_cast<size_t>(k)]);
            if (d && !st.locked(t, k, s) && d->id != st.player && d->kind != "legend" && d->kind != "player")
                seats.push_back({&t, k});
        }
    if (seats.empty())
        return;
    auto [t, k] = seats[static_cast<size_t>(r.range(0, static_cast<int>(seats.size()) - 1))];
    const Driver *in = nullptr;
    float best = -1e9f;
    for (const auto &[id, c] : st.drivers) {
        if (!c.team.empty() || c.retired || c.retiring || c.kind == "legend" || c.kind == "player" || c.id == st.player ||
            st.shielded(c.id) || !st.seatable(c.id) || c.released) // 1.1.5: not a driver his team has just sacked
            continue;
        float sc;
        if (s.academies) {
            // the team's reserve and its academy drivers: the better of them on the day (the reserve knows the car)
            bool reserve = reserve_for(st, *t) == c.id || c.reserve_of == t->id;
            bool academy = in_academy(*t, c);
            sc = reserve || academy ? 100.0f + value(c) + 3.0f * c.form + (reserve ? 2.0f : 0.0f) : value(c) * 0.1f - (c.kind == "pool" ? 20.0f : 0.0f);
        } else {
            sc = c.reserve_of == t->id ? 100.0f : c.academy == t->family ? 50.0f : 0.0f;
            sc += value(c) * 0.1f;
            if (c.kind == "pool" && c.reserve_of != t->id)
                sc -= 20.0f;
        }
        if (sc > best) {
            best = sc;
            in = &c;
        }
    }
    if (!in)
        return;
    const std::string out = t->seats[static_cast<size_t>(k)];
    st.standins.push_back({out, in->id, t->id, k, completed + 1});
    st.pending.push_back({t->id, k, in->id, "standin"});
    { int pick0 = r.range(0, 9);
    add_news(st, completed, "standin",
                 [&](text::Lang l) { return text::h_standin(l, pick0, in->name, driver_name(st, out)); },
                 [&](text::Lang l) { return std::string(text::standin(l, pick0, driver_name(st, out), t->name, in->name, completed + 1)); }, true); }
}

// the season in a few lines, at the market's close
void season_review(State &st, const Settings &s)
{
    std::string signing, revelation, leap, retired;
    float best_signing = -1, best_upside = -1, best_leap = 0;
    int moves = 0, rookies = 0;
    struct Tribute {
        std::string name;
        int seasons, wins;
    };
    std::vector<Tribute> tributes;
    for (const Move &m : st.history) {
        if (m.year != st.year)
            continue;
        const Driver *d = st.driver(m.driver);
        if (!d)
            continue;
        if (m.kind == "retirement") {
            retired += (retired.empty() ? "" : ", ") + d->name;
            CareerTotals c = career_totals(st, *d); // the tribute: his career in a few numbers
            tributes.push_back({d->name, c.seasons, c.wins});
            continue;
        }
        if (m.kind != "transfer" && m.kind != "promotion" && m.kind != "comeback")
            continue;
        ++moves;
        std::string to = team_name(st, m.to);
        if (m.kind == "promotion") {
            ++rookies;
            float upside = d->potential();
            if (upside > best_upside) {
                best_upside = upside;
                revelation = d->name + " (" + to + ")";
            }
            continue;
        }
        if (value(*d) > best_signing) {
            best_signing = value(*d);
            signing = d->name + " (" + (m.from.empty() ? "-" : team_name(st, m.from)) + " > " + to + ")";
        }
        const Team *a = st.team(m.from), *b = st.team(m.to);
        if (a && b && b->attraction() - a->attraction() > best_leap) {
            best_leap = b->attraction() - a->attraction();
            leap = d->name + " (" + a->name + " > " + b->name + ")";
        }
    }
    add_news(st, st.round, "review",
                 [&](text::Lang l) { return std::string(text::t_review(l, st.year)); },
                 [&](text::Lang l) {
                     std::string farewells;
                     for (const Tribute &t : tributes)
                         farewells += (farewells.empty() ? "" : ", ") + text::tribute(l, t.name, t.seasons, t.wins);
                     return std::string(text::review(l, signing, revelation, leap, farewells.empty() ? retired : farewells, moves, rookies));
                 }, true);
}

// when the game doesn't report race results, a race is simulated: points, form and the constructors' order
void simulate_race(State &st, Rng &r)
{
    std::vector<std::pair<double, std::string>> order;
    for (const Team &t : st.teams)
        for (const std::string &who : t.seats)
            if (const Driver *d = st.driver(who))
                order.push_back({t.performance * 0.7 + d->overall() * 0.5 + r.uniform() * 18.0 - (r.chance(0.06) ? 100.0 : 0.0),
                                 who});
    std::sort(order.begin(), order.end(), [](const auto &a, const auto &b) { return a.first > b.first; });
    for (size_t i = 0; i < order.size(); ++i) // the round being completed (complete_round set st.round to it)
        record_result(st, order[i].second, order[i].first < 0 ? 0 : static_cast<int>(i + 1), st.round);
    st.count_round(st.round, 's'); // 1.1.3 (15 Nov): simulated: the game's results for it, if they come, add nothing
}

// the F2 field: young drivers off the grid. The season's order is seeded, so the mid-season leader is
// usually the champion
void f2_update(State &st, const Settings &s, Rng &r, int round, bool final)
{
    Rng luck(mix(st.seed, 0xf2f2ull ^ static_cast<uint64_t>(st.year)));
    std::vector<std::pair<float, std::string>> field;
    for (const auto &[id, d] : st.drivers) {
        if (!d.team.empty() || d.retired || d.kind != "f2" || d.age(st.year) > 27 || st.shielded(d.id))
            continue;
        float score = d.overall() * 0.7f + d.potential() * 0.2f + static_cast<float>(luck.normal() * 3.0);
        if (final)
            score += static_cast<float>(r.normal() * 1.2);
        field.push_back({score, id});
    }
    std::sort(field.begin(), field.end(), [](const auto &a, const auto &b) { return a.first > b.first; });
    st.f2_table.clear();
    for (const auto &[score, id] : field)
        st.f2_table.push_back(id);
    if (field.empty())
        return;
    const int pick0 = st.year; // a story a season: another wording each year
    if (!final) {
        st.f2_reported = 1;
        const Driver *lead = st.driver(field[0].second);
        add_news(st, round, "f2",
                 [&](text::Lang l) { return std::string(text::t_f2(l, pick0, false)); },
                 [&](text::Lang l) { return std::string(text::f2_leader(l, pick0, lead->name, lead->age(st.year))); }, false);
        return;
    }
    st.f2_reported = 2;
    for (size_t i = 0; i < field.size(); ++i)
        if (Driver *d = st.driver(field[i].second))
            d->f2_pos = static_cast<int>(i + 1);
    if (field.size() >= 3)
        add_news(st, round, "f2",
                 [&](text::Lang l) { return std::string(text::t_f2(l, pick0, true)); },
                 [&](text::Lang l) { return std::string(text::f2_champion(l, pick0, driver_name(st, field[0].second), driver_name(st, field[1].second),
                                   driver_name(st, field[2].second))); }, true);
}

// the technical market: a top designer at a smaller team goes where the money is
void staff_market(State &st, const Settings &s, Rng &r, int round)
{
    st.staff_done = true;
    double p = s.intensity == Intensity::chaos ? 0.9 : s.intensity == Intensity::lively ? 0.7 : 0.5;
    if (!r.chance(p))
        return;
    Team *from = nullptr, *to = nullptr;
    float best = -1e9f;
    for (Team &a : st.teams)
        for (Team &b : st.teams) {
            if (&a == &b || a.td_rating < 74 || b.budget <= a.budget || a.td_rating <= b.td_rating + 3)
                continue;
            float gain = (b.budget - a.budget) + (a.td_rating - b.td_rating) * 1.5f + static_cast<float>(r.normal() * 8);
            if (gain > best) {
                best = gain;
                from = &a;
                to = &b;
            }
        }
    if (!from)
        return;
    std::string star = from->td_name, gone = to->td_name;
    to->td_name = star;
    to->td_rating = from->td_rating;
    std::string nat = names::nationality(r.next());
    std::string letters = std::string(1, "BCDFGHKLMPRSTV"[r.next() % 14]) + "AEIOU"[r.next() % 5] + "LNRST"[r.next() % 5];
    from->td_name = names::first(nat, r.chance(0.15), r.next()) + " " + names::surname(nat, letters, r.next());
    from->td_rating = static_cast<float>(60.0 + r.uniform() * 16.0);
    { int pick0 = r.range(0, 9);
    add_news(st, round, "staff",
                 [&](text::Lang l) { return text::h_staff(l, pick0, star, to->name); },
                 [&](text::Lang l) { return std::string(text::staff_move(l, pick0, star, from->name, to->name) + " " +
                 text::staff_hire(l, pick0, from->td_name, from->name, star)); }, true); }
}

// team-mates of a similar level fall out now and then, and once they have, it easily gets worse
void tell_worst(State &st, const std::string &a, const std::string &b, int round); // HOOK memory: memory.inl
constexpr double kFeudGrows = 8.0; // HOOK memory: how much likelier the next row is than the first one
void feuds_round(State &st, const Settings &s, Rng &r, int round, double progress)
{
    if (progress < 0.2 || progress > 0.85)
        return;
    double p = s.intensity == Intensity::chaos ? 0.035 : s.intensity == Intensity::lively ? 0.02 : 0.012;
    for (Team &t : st.teams) {
        Driver *a = st.driver(t.seats[0]), *b = st.driver(t.seats[1]);
        const int was = a && b ? rivalry_level(st, a->id, b->id) : 0; // HOOK memory
        if (!a || !b || a->id == st.player || b->id == st.player || was >= 3)
            continue;
        if ((was > 0 || std::fabs(value(*a) - value(*b)) < 5.0f) && r.chance(was > 0 ? std::min(0.5, p * kFeudGrows) : p)) {
            const int now = stir(st, a->id, b->id, "mates"); // HOOK memory: it grows in silence, and the worst has its own words
            if (now >= 3)
                tell_worst(st, a->id, b->id, round);
            if (now >= 2)
                return;
            { int pick0 = r.range(0, 9);
            add_news(st, round, "feud",
                 [&](text::Lang l) { return text::h_feud(l, pick0, a->name, b->name); },
                 [&](text::Lang l) { return std::string(text::feud(l, pick0, a->name, b->name, t.name)); }, false); }
            return;
        }
    }
}

const std::string kAskedSigning = "signing|"; // State::recalled: the press has asked him about that driver's signing

// the press asks the player about the market; one question at a time, open for two rounds
void press_round(State &st, const Settings &s, Rng &r, int round, double progress)
{
    if (st.press && round > st.press->asked + 2) {
        const int pick0 = st.press->id;
        add_news(st, round, "press_reply",
                 [&](text::Lang l) { return text::h_press_silence(l, pick0); },
                 [&](text::Lang l) { return std::string(text::r_silence(l, pick0)); }, false);
        st.press.reset();
    }
    if (!s.press || st.press || st.player.empty() || st.player_team.empty() || progress < 0.12 || progress > 0.95)
        return;
    if (!r.chance(0.3))
        return;
    const Team *own = st.team(st.player_team);
    if (!own)
        return;
    const Driver *mate = nullptr;
    for (const std::string &who : own->seats)
        if (who != st.player)
            mate = st.driver(who);
    std::vector<std::string> topics = {"future"};
    const Deal *mate_deal = nullptr;
    if (mate)
        for (const Deal &d : st.deals)
            if (d.driver == mate->id && d.stage != Stage::collapsed && d.stage != Stage::official && d.kind != "renewal")
                mate_deal = &d;
    if (mate_deal)
        topics.push_back("mate");
    if (!st.real && !s.protect_teammate && mate && mate->contract <= st.year && progress >= 0.3)
        topics.push_back("wish");
    // 1.4.0: about each signing once. Only a season with offers: with his future settled little else is left to ask about,
    // and without them the market has to be 1.3's to the last draw
    const bool once = !st.me.offers.empty();
    auto asked_already = [&](const std::string &who) {
        const auto it = st.recalled.find(kAskedSigning + who);
        return once && it != st.recalled.end() && it->second == st.year;
    };
    const Deal *signing = nullptr;
    for (const Deal &d : st.deals)
        if (d.stage == Stage::official && !d.fake && d.kind == "transfer" && d.team != st.player_team && d.driver != st.player &&
            !asked_already(d.driver))
            signing = &d;
    if (signing)
        topics.push_back("signing");
    // 1.1.0 phase 5: deadline day, a rival's bombshell, the player's own renewal, last season's awards
    const Driver *me = st.driver(st.player);
    if (s.deadline && deadline_races_left(st) > 0 && !st.real)
        topics.push_back("deadline");
    const NewsItem *bomb = nullptr;
    for (auto it = st.news.rbegin(); it != st.news.rend(); ++it)
        if (it->year == st.year && it->big && it->to != st.player_team && it->driver != st.player && round - it->round <= 3 && !asked_already(it->driver)) {
            bomb = &*it;
            break;
        }
    if (bomb)
        topics.push_back("rival");
    if (me && me->contract > 0 && me->contract <= st.year && progress >= 0.25 && !st.real)
        topics.push_back("renewal");
    const State::Award *last_award = nullptr;
    if (progress < 0.35)
        for (const State::Award &a : st.awards)
            if (a.year == st.year - 1 && a.key != "constructors" && a.who != st.player && st.driver(a.who))
                last_award = &a;
    if (last_award)
        topics.push_back("awards");
    const Promise *said = promise_to_ask(st); // HOOK memory: one more topic, the same draws
    if (said)
        topics.push_back("promise");
    // 1.4.0: his next season is settled: nobody asks what everybody knows, but whether it is true that he leaves
    const Offer *leaves = st.player_deal();
    if (leaves || std::any_of(st.me.offers.begin(), st.me.offers.end(), [](const Offer &o) { return o.own && (o.state == "accepted" || o.state == "signed"); })) {
        std::erase_if(topics, [&](const std::string &t) {
            return t == "future" || t == "renewal" || t == "promise" || (leaves && (t == "wish" || t == "deadline" || t == "mate"));
        });
        if (const std::string key = "leaving|" + st.player_team; leaves && (!st.recalled.count(key) || st.recalled.at(key) != st.year))
            topics.push_back("leaving");
        if (topics.empty())
            return;
    }
    std::string topic = topics[static_cast<size_t>(r.range(0, static_cast<int>(topics.size()) - 1))];

    State::Press p;
    p.id = st.next_press_id++;
    p.topic = topic;
    p.asked = round;
    // the question and answers in both languages: [0] English, [1] the local language
    p.lang = st.local_lang;
    auto ask = [&](auto question, auto answer) {
        text::Telling telling(st.variants, st.year, true);
        for (int k = 0; k < 2; ++k) {
            text::Lang l = k ? local_of(st) : kEn;
            (k ? p.question_es : p.question_en) = k ? question(l) : in_english(st, question(l));
            for (int i = 0; i < 3; ++i)
                (k ? p.answers_es : p.answers_en).push_back(k ? answer(l, i) : in_english(st, answer(l, i)));
        }
        p.question = shows_local(st, p.lang) ? p.question_es : p.question_en;
        p.answers = shows_local(st, p.lang) ? p.answers_es : p.answers_en;
    };
    if (topic == "promise") { // HOOK memory
        const bool renew = said->kind == "renew";
        p.options = {said->kind, said->team};
        st.recalled["promise|" + said->kind + "|" + said->team] = st.year;
        ask([&](text::Lang l) { return text::q_promise(l, p.id, renew, own->name); },
            [&](text::Lang l, int i) { return text::a_promise(l, i, p.id, renew); });
    } else if (topic == "leaving") {
        st.recalled["leaving|" + st.player_team] = st.year;
        const std::string to = team_name(st, leaves->team);
        p.options = {leaves->team};
        ask([&](text::Lang l) { return text::q_leaving(l, p.id, to, own->name); }, [&](text::Lang l, int i) { return text::a_leaving(l, i, p.id, own->name); });
    } else if (topic == "future") {
        ask([&](text::Lang l) { return text::q_future(l, p.id, own->name); },
            [&](text::Lang l, int i) { return text::a_future(l, i, p.id, own->name); });
    } else if (topic == "mate") {
        p.subject = mate->id;
        ask([&](text::Lang l) { return text::q_mate(l, p.id, mate->name, team_name(st, mate_deal->team)); },
            [&](text::Lang l, int i) { return text::a_mate(l, i, p.id); });
    } else if (topic == "wish") {
        std::vector<const Driver *> pool;
        for (const auto &[id, d] : st.drivers)
            if (eligible(d, st, s) && d.team != own->id && (d.team.empty() || d.contract <= st.year) && d.kind != "legend")
                pool.push_back(&d);
        std::sort(pool.begin(), pool.end(), [](const Driver *a, const Driver *b) { return value(*a) > value(*b); });
        if (pool.size() < 3)
            return;
        ask([&](text::Lang l) { return text::q_wish(l, p.id, own->name); },
            [&](text::Lang, int i) { return "\"" + pool[static_cast<size_t>(i)]->name + "\""; });
        for (int i = 0; i < 3; ++i)
            p.options.push_back(pool[static_cast<size_t>(i)]->id);
    } else if (topic == "deadline") {
        int left = deadline_races_left(st);
        ask([&](text::Lang l) { return text::q_deadline(l, p.id, own->name, left); },
            [&](text::Lang l, int i) { return text::a_deadline(l, i, p.id); });
    } else if (topic == "rival") {
        p.subject = bomb->driver;
        std::string who_name = driver_name(st, bomb->driver), where_name = team_name(st, bomb->to);
        ask([&](text::Lang l) { return text::q_rival(l, p.id, who_name, where_name); },
            [&](text::Lang l, int i) { return text::a_rival(l, i); });
    } else if (topic == "renewal") {
        ask([&](text::Lang l) { return text::q_renewal(l, p.id, own->name); },
            [&](text::Lang l, int i) { return text::a_renewal(l, i, p.id, own->name); });
    } else if (topic == "awards") {
        p.subject = last_award->who;
        std::string who_name = last_award->name, award = last_award->key;
        int year = last_award->year;
        ask([&](text::Lang l) { return text::q_award(l, p.id, who_name, text::award_title(l, award), year); },
            [&](text::Lang l, int i) { return text::a_award(l, i); });
    } else {
        p.subject = signing->driver;
        ask([&](text::Lang l) { return text::q_signing(l, p.id, driver_name(st, signing->driver), team_name(st, signing->team)); },
            [&](text::Lang l, int i) { return text::a_signing(l, i, p.id); });
    }
    if (once && (topic == "signing" || topic == "rival"))
        st.recalled[kAskedSigning + p.subject] = st.year;
    std::string about = p.subject.empty() ? std::string() : driver_name(st, p.subject);
    add_news(st, round, "press", [&](text::Lang l) { return text::h_press(l, p.id, p.topic, about, false); },
             [&](text::Lang l) { return l.table == kEn.table && l.code == kEn.code ? p.question_en : p.question_es; }, true);
    st.press = p;
}

// HOOK growth: growth.inl has them (it is included further down)
bool growth_on(const State &st, const Settings &s);
bool grows_himself(const State &st, const Settings &s, const Driver &d);
bool growth_waits(const State &st, const Driver &d);
void growth_make_room(State &st, std::vector<Driver *> &pool, size_t want);
std::string growth_first_name(const State &st, const Driver &d, const std::string &first, const std::string &last, const std::set<std::string> &used);
void growth_born(State &st, Driver &d, const std::string &was, bool first_of_the_year);

// new talents: fictional reserves the game no longer uses come back as young prospects with new names
void make_talents(State &st, const Settings &s, Rng &r)
{
    st.talents_year = st.year;
    if (!s.talents)
        return;
    int want = st.season_index <= 0 ? 2 : s.intensity == Intensity::chaos ? 4 : s.intensity == Intensity::lively ? 3 : 2;
    std::vector<Driver *> pool;
    for (auto &[id, d] : st.drivers) {
        if (d.name_keys.size() != 2 || !d.team.empty() || d.id == st.player || st.shielded(d.id) || !d.home.empty())
            continue;
        bool busy = std::any_of(st.standins.begin(), st.standins.end(), [&](const State::Standin &sb) { return sb.in == d.id; });
        bool young_talent = d.regen && (growth_on(st, s) ? growth_waits(st, d) : d.age(st.year) < 24); // HOOK growth: he waits longer
        if (!busy && !young_talent && (d.retired || d.contract == 0))
            pool.push_back(&d);
    }
    if (growth_on(st, s)) // HOOK growth: never without places for the new ones
        growth_make_room(st, pool, static_cast<size_t>(want));
    for (size_t i = pool.size(); i > 1; --i)
        std::swap(pool[i - 1], pool[static_cast<size_t>(r.range(0, static_cast<int>(i) - 1))]);
    std::set<std::string> used;
    for (const auto &[id, d] : st.drivers)
        used.insert(d.name);
    static const char *const families[] = {"redbull", "mercedes", "ferrari", "mclaren", "alpine", "williams", "audi", "astonmartin"};
    std::string list;
    int made = 0;
    for (Driver *d : pool) {
        if (made >= want)
            break;
        std::string first, last;
        for (int tries = 0; tries < 6; ++tries) {
            uint64_t pick = r.next();
            first = names::first(d->nat, d->female, pick);
            last = names::surname(d->nat, d->initials, pick >> 7);
            if (!used.count(first + " " + last))
                break;
        }
        if (growth_on(st, s)) // HOOK growth: nobody's first name
            first = growth_first_name(st, *d, first, last, used);
        const std::string was = d->name; // HOOK growth
        used.insert(first + " " + last);
        bool gem = made == 0 && r.chance(0.5);
        forget_person(st, *d); // HOOK memory: before the name changes
        d->alias_first = first;
        d->alias_last = last;
        d->name = first + " " + last;
        d->born = st.year - r.range(17, 19);
        d->pace = static_cast<float>(58 + r.uniform() * 10);
        d->racecraft = static_cast<float>(52 + r.uniform() * 12);
        d->awareness = static_cast<float>(55 + r.uniform() * 10);
        d->experience = static_cast<float>(15 + r.uniform() * 10);
        float peak = static_cast<float>(74 + r.uniform() * 12 + (gem ? 6 : 0));
        d->pace_peak = std::min(95.0f, peak + static_cast<float>(r.normal() * 2));
        d->racecraft_peak = std::min(95.0f, peak + static_cast<float>(r.normal() * 3));
        d->awareness_peak = std::min(95.0f, peak - 2 + static_cast<float>(r.normal() * 3));
        d->experience_peak = 80;
        d->kind = "f2";
        d->regen = true;
        d->retired = d->retiring = d->released = d->wants_out = false;
        d->contract = 0;
        d->form = 0;
        d->seasons = 0;
        d->salary = 0;
        d->clause_rank = 0;
        d->f2_pos = 0;
        d->feuds.clear();
        d->milestones.clear();
        d->arc = 0;
        std::erase_if(st.rivalries, [&](const Rivalry &x) { return x.a == d->id || x.b == d->id; });
        d->reserve_of.clear();
        d->academy = r.chance(0.45) ? families[r.next() % 8] : "";
        d->backing = r.chance(0.3) ? static_cast<float>(r.range(3, 20)) : 0.0f;
        d->ambition = d->loyalty = d->money = -1; // a new person: a new character
        draw_traits(mix(st.seed, static_cast<uint64_t>(st.year)), st.year, *d);
        d->number = 0;
        d->number_tries = 0;
        if (growth_on(st, s)) // HOOK growth: his arc, his ceiling, and nothing of the driver before
            growth_born(st, *d, was, made == 0);
        list += (made ? ", " : "") + d->name + " (" + std::to_string(d->age(st.year)) + ")";
        ++made;
    }
    const int pick = st.year;
    if (made)
        add_news(st, st.round, "talents",
                 [&](text::Lang l) { return std::string(text::t_talents(l, pick, st.year)); },
                 [&](text::Lang l) { return std::string(text::talents(l, pick, list)); }, true);
}

} // namespace

// ---------------------------------------------------------------------------------------------------
// Rounds and seasons

// ---------------------------------------------------------------------------------------------------
// History mode: the real seasons

namespace {

// a real move goes one step further: rumour, talks, official (a retirement is announced at once)
void real_step(State &st, const Settings &s, Rng &r, State::RealMove &m, int at, int to_stage)
{
    Driver *d = st.driver(m.driver);
    if (!d || m.done >= to_stage)
        return;
    if (m.kind == "left") {
        m.done = 3; // told with the final grid
        return;
    }
    if (m.kind == "retirement") {
        if (to_stage < 3)
            return;
        m.done = 3;
        d->retiring = true;
        for (Deal &deal : st.deals)
            if (deal.driver == d->id && deal.stage != Stage::official)
                deal.stage = Stage::collapsed;
        int pick = r.range(0, 9);
        std::string name = d->name;
        int age = d->age(st.year), seasons = std::max(d->seasons, 1);
        add_news(st, at, "retirement", [&](text::Lang l) { return text::h_retirement(l, pick, name); },
                 [&](text::Lang l) { return std::string(text::retirement(l, pick, name, age, seasons)); }, true);
        return;
    }
    std::string from = d->team.empty() ? "" : team_name(st, d->team);
    Deal *deal = nullptr;
    for (Deal &x : st.deals)
        if (x.driver == m.driver && !x.fake && x.team == m.to && x.stage != Stage::collapsed)
            deal = &x;
    if (m.done < 1 && to_stage >= 1) {
        m.done = 1;
        if (!deal) {
            deal = &add_deal(st, {m.driver, m.to, m.kind, st.year + 1, m.until, Stage::rumour, false, at, pick_outlet(st, r, false)});
        }
        if (s.rumours != Rumours::off && to_stage == 1) {
            int pick = r.range(0, 9), source = deal->source;
            std::string name = d->name, to = team_name(st, m.to);
            add_news(st, at, "rumour", [&](text::Lang l) { return text::h_rumour(l, pick, name, to); },
                     [&](text::Lang l) { return text::outlet_label(l, source, outlet_rating(st, source)) + ": " + text::rumour(l, pick, name, to, from); }, false);
        }
    }
    // 1.4.4: his deal is gone though he was already on his way (Roster Recovery closes the open ones, a player who went by his
    // name took it with him): it is made again. Without this the game crashed at every Team HQ (a player's report)
    if (!deal)
        deal = &add_deal(st, {m.driver, m.to, m.kind, st.year + 1, m.until, Stage::rumour, false, at});
    if (m.done < 2 && to_stage >= 2) {
        m.done = 2;
        deal->stage = Stage::talks;
        if (s.rumours != Rumours::off && to_stage == 2) {
            int pick = r.range(0, 9);
            std::string name = d->name, to = team_name(st, m.to);
            add_news(st, at, "talks", [&](text::Lang l) { return text::h_talks(l, pick, name, to); },
                     [&](text::Lang l) { return std::string(text::talks(l, pick, name, to)); }, false);
        }
    }
    if (m.done < 3 && to_stage >= 3) {
        m.done = 3;
        deal->until = m.until;
        announce_official(st, s, r, *deal, at, true);
    }
}

// a story from the tabloids that won't happen, and the old ones falling apart
void real_fakes(State &st, const Settings &s, Rng &r, int at, double progress)
{
    for (Deal &deal : st.deals)
        if (deal.fake && deal.stage == Stage::rumour && at - deal.opened >= 2 && r.chance(0.35)) {
            deal.stage = Stage::collapsed;
            int pick = r.range(0, 9);
            std::string name = driver_name(st, deal.driver), to = team_name(st, deal.team);
            add_news(st, at, "collapse", [&](text::Lang l) { return text::h_collapse(l, pick, name, to, true); },
                     [&](text::Lang l) { return std::string(text::collapse(l, pick, name, to, true)); }, false);
        }
    double chance = s.rumours == Rumours::many ? 0.35 : s.rumours == Rumours::normal ? 0.22 : s.rumours == Rumours::few ? 0.12 : 0;
    if (progress < 0.12 || progress > 0.9 || !r.chance(chance))
        return;
    std::vector<const Driver *> stay;
    for (const Team &t : st.teams)
        for (const std::string &id : t.seats)
            if (const Driver *d = st.driver(id))
                if (d->id != st.player && !d->retiring && !find_deal(st, d->id) &&
                    std::none_of(st.real_moves.begin(), st.real_moves.end(), [&](const State::RealMove &m) { return m.driver == d->id; }))
                    stay.push_back(d);
    if (stay.empty())
        return;
    const Driver *d = stay[static_cast<size_t>(r.range(0, static_cast<int>(stay.size()) - 1))];
    std::vector<const Team *> dest;
    for (const Team &t : st.teams)
        if (t.id != d->team && (!t.seats[0].empty() || !t.seats[1].empty()))
            dest.push_back(&t);
    if (dest.empty())
        return;
    const Team *t = dest[static_cast<size_t>(r.range(0, static_cast<int>(dest.size()) - 1))];
    int source = pick_outlet(st, r, true), pick = r.range(0, 9);
    add_deal(st, {d->id, t->id, "transfer", st.year + 1, 0, Stage::rumour, true, at, source});
    std::string name = d->name, to = t->name;
    add_news(st, at, "rumour", [&](text::Lang l) { return text::h_rumour(l, pick, name, to); },
             [&](text::Lang l) { return text::outlet_label(l, source, outlet_rating(st, source)) + ": " + text::fake_rumour(l, pick, name, to); }, false);
}

void real_round(State &st, const Settings &s, Rng &r, int at, double progress)
{
    for (State::RealMove &m : st.real_moves) {
        if (m.driver == st.player)
            continue; // the player's own career is his to write
        int stage = at >= m.official_at ? 3 : at >= m.talks_at ? 2 : at >= m.rumour_at ? 1 : 0;
        if (stage > m.done) {
            // one step at a time, so each step makes its own news (a missed visit catches up quietly)
            for (int to = m.done + 1; to <= stage; ++to)
                real_step(st, s, r, m, at, to);
        }
    }
    // the real season's stand-ins and swaps, told before their race
    for (State::RealChange &c : st.real_changes) {
        if (c.told || c.round != at + 1)
            continue;
        c.told = true;
        const Team *t = st.team(c.team);
        if (!t)
            continue;
        std::string out = driver_name(st, c.out), in = driver_name(st, c.in), team = t->name;
        int pick = r.range(0, 9), race = c.round;
        // 1.2.2: a permanent replacement of the real season (Ricciardo for de Vries, 2023) is told as one, not as a
        // stand-in for a race
        if (c.kind == "replace") {
            add_move(st, race, c.out, c.team, "", "sacked");
            add_move(st, race, c.in, "", c.team, "replaced");
            add_news(st, at, "sacking", [&](text::Lang l) { return text::h_sacking(l, pick, out, team); },
                     [&](text::Lang l) { return std::string(text::sacking(l, pick, out, team, in)); }, true);
            continue;
        }
        add_news(st, at, "standin", [&](text::Lang l) { return text::h_standin(l, pick, in, out); },
                 [&](text::Lang l) { return std::string(text::standin(l, pick, out, team, in, race)); }, true);
    }
    real_fakes(st, s, r, at, progress);
}

void real_finalise(State &st, const Settings &s, Rng &r)
{
    // whatever wasn't told yet is official now
    for (State::RealMove &m : st.real_moves)
        if (m.driver != st.player)
            for (int to = m.done + 1; to <= 3; ++to)
                real_step(st, s, r, m, st.round, to);
    st.next_grid = st.real_next;
    for (const State::RealMove &m : st.real_moves) {
        // 1.2.2 (players' reports: Piastri in Progressive): the player's real move is his career's to make; the history
        // told it as his signing
        if (m.driver == st.player)
            continue;
        if (m.kind == "left") {
            add_move(st, st.round, m.driver, m.from, "", "left");
            add_news(st, st.round, "official", [&](text::Lang l) { return text::h_left(l, driver_name(st, m.driver), st.next_news_id); },
                     [&](text::Lang l) { return std::string(text::left_grid(l, st.next_news_id, driver_name(st, m.driver))); }, true);
        } else if (m.kind == "retirement") {
            add_move(st, st.round, m.driver, m.from, "", "retirement");
        } else {
            add_move(st, st.round, m.driver, m.from, m.to, m.kind);
        }
    }
    season_review(st, s);
    auto body = [&](text::Lang l) {
        std::string b;
        for (const Team &t : st.teams) {
            auto it = st.next_grid.find(t.id);
            if (it == st.next_grid.end() || (it->second[0].empty() && it->second[1].empty()))
                continue;
            b += t.name + ": " + (it->second[0].empty() ? text::free_seat(l) : driver_name(st, it->second[0])) + " / " +
                 (it->second[1].empty() ? text::free_seat(l) : driver_name(st, it->second[1])) + "\n";
        }
        return b;
    };
    add_news(st, st.round, "grid", [&](text::Lang l) { return std::string(text::t_grid(l, st.year + 1)); }, body, true);
    for (Deal &deal : st.deals)
        if (deal.stage != Stage::official)
            deal.stage = Stage::collapsed;
}

} // namespace

void real_season(State &st, const RealSeason &now, const RealSeason *next, const RealContext &ctx)
{
    st.real = next != nullptr;
    st.year = now.year;
    st.real_moves.clear();
    st.real_changes.clear();
    st.real_next.clear();
    // everyone on this year's grid and next year's exists in the market
    auto ensure = [&](const std::string &id) {
        if (id.empty() || st.driver(id))
            return;
        Driver d;
        d.id = id;
        d.kind = "f1";
        auto it = ctx.people.find(id);
        d.name = it != ctx.people.end() ? it->second.name : id;
        d.nat = it != ctx.people.end() ? it->second.nat : "";
        d.born = it != ctx.people.end() && it->second.born ? it->second.born : now.year - 25;
        st.drivers.emplace(id, d);
    };
    for (const RealSeason *y : {&now, next})
        if (y)
            for (const auto &[team, pair] : y->grid)
                for (const std::string &id : pair)
                    ensure(id);
    // the year's teams: names, codes and car pace (the fastest near 96, each % of gap a few points back)
    for (Team &t : st.teams) {
        if (auto it = now.names.find(t.id); it != now.names.end()) {
            if (!it->second.first.empty())
                t.name = it->second.first;
            if (!it->second.second.empty())
                t.code = it->second.second;
        }
        if (auto it = now.gap.find(t.id); it != now.gap.end())
            t.performance = clampf(96.0f - it->second * 6.0f, 60, 96);
    }
    // the year's ratings
    for (const auto &[id, r4] : now.ratings)
        if (Driver *d = st.driver(id)) {
            d->experience = r4[0];
            d->racecraft = r4[1];
            d->awareness = r4[2];
            d->pace = r4[3];
            d->pace_peak = std::max(d->pace_peak, d->pace);
            d->racecraft_peak = std::max(d->racecraft_peak, d->racecraft);
            d->awareness_peak = std::max(d->awareness_peak, d->awareness);
        }
    // the year's grid (the game's rows confirm it at every Team HQ)
    for (auto &[id, d] : st.drivers) {
        d.team.clear();
        d.seat = -1;
    }
    for (Team &t : st.teams) {
        t.seats = {"", ""};
        auto it = now.grid.find(t.id);
        if (t.optional)
            t.active = it != now.grid.end() && (!it->second[0].empty() || !it->second[1].empty());
        if (it == now.grid.end())
            continue;
        for (int k = 0; k < 2; ++k)
            if (Driver *d = st.driver(it->second[static_cast<size_t>(k)])) {
                t.seats[static_cast<size_t>(k)] = d->id;
                d->team = t.id;
                d->seat = k;
                d->retired = d->retiring = false;
                auto u = ctx.until_now.find(d->id);
                d->contract = u != ctx.until_now.end() ? u->second : now.year + 1;
                if (d->salary <= 0)
                    d->salary = estimate_salary(*d, &t);
            }
    }
    // the real season's mid-season changes, at the same point of this calendar
    int rounds = std::max(1, st.rounds);
    for (const RealSeason::Change &c : now.changes) {
        if (!st.team(c.team) || c.in.empty())
            continue;
        int at = std::clamp(static_cast<int>(std::lround(static_cast<double>(c.round) * rounds / std::max(1, c.rounds))), 2, rounds);
        // 1.2.2: the round the regular driver is back, on this calendar too (F7 shows it)
        int back = c.until > 0 ? std::clamp(static_cast<int>(std::lround(static_cast<double>(c.until) * rounds / std::max(1, c.rounds))),
                                            at + 1, rounds + 1)
                               : 0;
        st.real_changes.push_back({c.team, c.out, c.in, c.kind, c.seat, at, back, false});
    }
    if (!next)
        return;
    // the moves that lead to next year's grid, each with its moment in the season
    std::map<std::string, std::string> team_now, team_next;
    for (const auto &[team, pair] : now.grid)
        for (const std::string &id : pair)
            if (!id.empty())
                team_now[id] = team;
    for (const auto &[team, pair] : next->grid)
        for (const std::string &id : pair)
            if (!id.empty())
                team_next[id] = team;
    for (const Team &t : st.teams)
        if (auto it = next->grid.find(t.id); it != next->grid.end())
            st.real_next[t.id] = it->second;
    auto schedule = [&](State::RealMove &m, double rumour_lo, double rumour_hi, double official_lo, double official_hi) {
        Rng mr(mix(st.seed, hash_str(m.driver) ^ static_cast<uint64_t>(now.year)));
        auto at = [&](double lo, double hi) {
            return std::clamp(static_cast<int>(std::lround(rounds * (lo + mr.uniform() * (hi - lo)))), 1, rounds);
        };
        m.rumour_at = at(rumour_lo, rumour_hi);
        m.official_at = std::max(m.rumour_at + 2, at(official_lo, official_hi));
        m.talks_at = std::clamp(m.rumour_at + 1 + static_cast<int>(mr.uniform() * (m.official_at - m.rumour_at - 1)), m.rumour_at + 1,
                                m.official_at);
        if (m.official_at > rounds)
            m.official_at = rounds;
    };
    for (const auto &[id, team] : team_next) {
        auto was = team_now.find(id);
        if (was != team_now.end() && was->second == team)
            continue; // stays
        State::RealMove m;
        m.driver = id;
        m.from = was != team_now.end() ? was->second : "";
        m.to = team;
        m.kind = was != team_now.end() ? "transfer" : ctx.earlier.count(id) ? "comeback" : "promotion";
        auto u = ctx.until_next.find(id);
        m.until = u != ctx.until_next.end() ? u->second : now.year + 2;
        if (m.kind == "promotion")
            schedule(m, 0.35, 0.65, 0.70, 1.0); // a rookie's seat is settled late
        else
            schedule(m, 0.15, 0.55, 0.50, 0.95);
        st.real_moves.push_back(m);
    }
    for (const auto &[id, team] : team_now) {
        if (team_next.count(id))
            continue;
        State::RealMove m;
        m.driver = id;
        m.from = team;
        // gone for good: a retirement for a veteran, a lost seat for a young driver. A young driver who chose to stop
        // is the exception: Nico Rosberg, champion in 2016 at 31
        static const std::set<std::string> young_retirements = {"sw16_rosberg"};
        const Driver *who = st.driver(id);
        m.kind = ctx.later.count(id) || (who && who->age(now.year) < 33 && !young_retirements.count(id)) ? "left" : "retirement";
        schedule(m, 0.4, 0.6, 0.45, 0.9);
        m.rumour_at = m.talks_at = m.official_at;
        st.real_moves.push_back(m);
    }
}

namespace {

// the season's awards, from the results the game reported (or the simulated races): once a season
void season_awards(State &st)
{
    if (std::any_of(st.awards.begin(), st.awards.end(), [&](const State::Award &a) { return a.year == st.year; }))
        return;
    std::vector<const Driver *> field;
    for (const auto &[id, d] : st.drivers)
        if (d.starts > 0)
            field.push_back(&d);
    if (field.size() < 4)
        return;
    std::sort(field.begin(), field.end(), [](const Driver *a, const Driver *b) {
        return a->points != b->points ? a->points > b->points : a->wins != b->wins ? a->wins > b->wins : a->id < b->id;
    });
    struct Got {
        State::Award award;
        int a = 0, b = 0;
        float c = 0;
    };
    std::vector<Got> got;
    auto add = [&](const char *key, const std::string &who, const std::string &name, int a, int b, float c) {
        got.push_back({{st.year, key, who, name, text::award_detail(kEn, key, a, b, c)}, a, b, c});
    };
    // the champions
    const Driver *champ = field[0];
    add("champion", champ->id, driver_name(st, champ->id), champ->points, champ->wins, 0);
    if (Driver *cd = st.driver(champ->id))
        cd->titles += 1;
    const Team *best_team = nullptr;
    for (const Team &t : st.teams)
        if (t.active && t.points > 0 && (!best_team || t.points > best_team->points))
            best_team = &t;
    // My Team: the player's own team (not in the model) scores what its two drivers scored
    int own_points = -1;
    if (!st.player.empty() && !st.team(st.player_team)) {
        own_points = 0;
        for (const std::string &who : {st.player, st.own_mate})
            if (const Driver *d = st.driver(who))
                own_points += d->points;
    }
    if (own_points > 0 && (!best_team || own_points > best_team->points))
        add("constructors", "#own", "My Team", own_points, 0, 0);
    else if (best_team)
        add("constructors", best_team->id, best_team->name, best_team->points, 0, 0);
    // the rookie of the year: the best of the drivers in their first season
    int min_starts = std::max(3, st.rounds / 3);
    for (const Driver *d : field)
        if (d->seasons == 0 && d->kind != "player" && d->id != st.player && d->starts >= min_starts) {
            add("rookie", d->id, driver_name(st, d->id), d->points, d->podiums, 0);
            break;
        }
    // beat the car: the driver who finished furthest above where his car belongs
    std::vector<const Team *> by_car;
    for (const Team &t : st.teams)
        if (t.active)
            by_car.push_back(&t);
    std::sort(by_car.begin(), by_car.end(), [](const Team *a, const Team *b) { return a->performance > b->performance; });
    const Driver *over = nullptr;
    float over_gap = 2.5f;
    for (size_t i = 0; i < field.size(); ++i) {
        const Driver *d = field[i];
        if (d == champ || d->team.empty() || d->starts < min_starts)
            continue;
        size_t car = 0;
        for (size_t j = 0; j < by_car.size(); ++j)
            if (by_car[j]->id == d->team)
                car = j;
        float gap = static_cast<float>(car * 2 + 1) - static_cast<float>(i);
        if (gap > over_gap) {
            over_gap = gap;
            over = d;
        }
    }
    if (over)
        add("overachiever", over->id, driver_name(st, over->id), over->points, static_cast<int>(std::lround(over_gap)), 0);
    // the most improved: the biggest rise in market value since the season's first race
    const Driver *up = nullptr;
    float rise = 1.0f;
    for (const Driver *d : field)
        if (d->value_start > 0 && d->kind != "player" && value(*d) - d->value_start > rise) {
            rise = value(*d) - d->value_start;
            up = d;
        }
    if (up)
        add("improved", up->id, driver_name(st, up->id), 0, 0, rise);

    for (const Got &g : got)
        st.awards.push_back(g.award);
    if (st.awards.size() > 60)
        st.awards.erase(st.awards.begin(), st.awards.begin() + static_cast<long>(st.awards.size() - 60));
    int year = st.year;
    add_news(st, st.round, "awards", [&](text::Lang l) { return text::h_awards(l, year); },
             [&](text::Lang l) {
                 std::string b;
                 for (const Got &g : got)
                     b += text::award_title(l, g.award.key) + ": " + g.award.name + " (" +
                          text::award_detail(l, g.award.key, g.a, g.b, g.c) + ")\n";
                 return b;
             },
             true);
}

// which outlet got the season right, and which didn't
void media_scorecard(State &st, int round)
{
    int best = -1, worst = -1;
    float best_r = -1, worst_r = 2;
    for (int i = 0; i < static_cast<int>(st.outlets.size()); ++i) {
        const State::Outlet &o = st.outlets[static_cast<size_t>(i)];
        int n = o.season_hits + o.season_misses;
        if (n < 2)
            continue;
        float ratio = static_cast<float>(o.season_hits) / static_cast<float>(n);
        if (ratio > best_r) {
            best_r = ratio;
            best = i;
        }
        if (ratio < worst_r) {
            worst_r = ratio;
            worst = i;
        }
    }
    if (best < 0 || worst < 0 || best == worst)
        return;
    const State::Outlet &b = st.outlets[static_cast<size_t>(best)], &w = st.outlets[static_cast<size_t>(worst)];
    int bh = b.season_hits, bn = b.season_hits + b.season_misses, wh = w.season_hits, wn = w.season_hits + w.season_misses;
    int br = outlet_rating(st, best), wr = outlet_rating(st, worst);
    add_news(st, round, "media", [&](text::Lang l) { return text::h_media(l); },
             [&](text::Lang l) {
                 return text::media_scorecard(l, text::outlet_name(best), bh, bn, br, text::outlet_name(worst), wh, wn, wr);
             },
             true);
}

// My Team: the scout's shortlist for the second seat, twice a season
void scout_news(State &st, const Settings &s, int round, double progress)
{
    if (st.player.empty() || st.team(st.player_team) || st.real)
        return; // only a player in his own team, whom the model doesn't seat
    if (!((st.scout_told == 0 && progress >= 0.35) || (st.scout_told == 1 && progress >= 0.7)))
        return;
    ++st.scout_told;
    std::vector<ScoutPick> picks = scout(st, s, "", 3);
    if (picks.empty())
        return;
    int year = st.year + 1;
    add_news(st, round, "scout", [&](text::Lang l) { return text::h_scout(l, year); },
             [&](text::Lang l) {
                 std::string b = text::scout_intro(l, year) + "\n";
                 for (const ScoutPick &p : picks) {
                     const Driver *d = st.driver(p.driver);
                     if (!d)
                         continue;
                     std::string where = d->team.empty() ? text::scout_status(l, p.status) : team_name(st, d->team);
                     b += "- " + d->name + " (" + where + ", " + std::to_string(d->age(st.year + 1)) + "): " +
                          text::scout_interest(l, p.interest) + "\n";
                 }
                 return b;
             },
             false);
}

} // namespace

// 1.1.0 phase 5
#include "phase5.inl"
// 1.1.0 phase 6
#include "phase6.inl"
// 1.1.0, from player reports: refused seats at the new season, observer careers (My Team)
#include "phase7.inl"
// 1.3.0: what the player has read (the bell)
#include "notices.inl"

// 1.4.0: the player's side of the market and the paddock's memory, each in its own file. The market calls them at these
// points only: every round once the rest is done, when next season's grid is settled, and when the new season starts.
bool player_market(const State &st)
{
    return !st.observer && !st.real && !st.single && !st.player.empty() && st.team(st.player_team) && st.driver(st.player);
}

void trust(State &st, int change, const char *why, const std::string &about)
{
    const Team *t = st.team(st.player_team);
    if (!t)
        return;
    Boss &b = st.me.boss;
    if (b.team != t->id) // his first here
        b = Boss{t->id, t->tp_name};
    if (change < -1 && agent_soothes(st)) // HOOK agent: it puts in a word for him
        change = -(-change * 3 + 2) / 4;
    const float was = b.trust;
    b.trust = clampf(b.trust + static_cast<float>(change), 0, 100);
    b.log.push_back({st.year, st.round, static_cast<int>(std::lround(b.trust - was)), why, about});
    if (b.log.size() > kTrustLog)
        b.log.erase(b.log.begin());
}

int trust_step(const State &st)
{
    const Boss &b = st.me.boss;
    if (b.team.empty() || b.team != st.player_team)
        return 0;
    return b.trust < 25 ? -2 : b.trust < 40 ? -1 : b.trust <= 60 ? 0 : b.trust < 80 ? 1 : 2;
}

float confidence(const State &st, const Settings &s)
{
    if (!boss_on(st, s) || st.me.boss.team.empty()) // HOOK boss: also where he has none, or before they met (a 1.3.x save)
        return 50.0f + 15.0f * static_cast<float>(st.team_comfort);
    return st.me.boss.team == st.player_team && !st.player_team.empty() ? st.me.boss.trust : 50.0f;
}

void promised(State &st, const char *kind, const std::string &team)
{
    for (const Promise &p : st.me.promises)
        if (p.kind == kind && p.team == team && p.state == "open" && p.year == st.year)
            return;
    st.me.promises.push_back({kind, team, "open", st.year, st.round});
    if (st.me.promises.size() > kPromises)
        st.me.promises.erase(st.me.promises.begin());
}

void settle_promises(State &st, const char *kind, const std::string &team, bool kept)
{
    for (Promise &p : st.me.promises)
        if (p.kind == kind && p.team == team && p.state == "open")
            p.state = kept ? "kept" : "broken";
}

void hold_grudge(State &st, const std::string &team)
{
    if (st.team(team))
        st.me.grudges[team] = st.year + 3;
}

void remember(State &st, const std::string &driver, const char *kind, const std::string &team, const std::string &about, int weight)
{
    Driver *d = st.driver(driver);
    if (!d)
        return;
    d->milestones.push_back({kind, team, about, st.year, st.round, std::clamp(weight, 1, 10)});
    if (d->milestones.size() > kMilestones) // the least of them goes, the oldest first
        d->milestones.erase(std::min_element(d->milestones.begin(), d->milestones.end(),
                                             [](const Milestone &a, const Milestone &b) { return a.weight < b.weight; }));
}

namespace {
// a sequence of its own for this season, this round and this use: a draw here never moves the market's shared one
[[maybe_unused]] Rng side_rng(const State &st, uint64_t salt)
{
    return Rng(mix(mix(st.seed, static_cast<uint64_t>(st.year) * 100 + static_cast<uint64_t>(std::max(0, st.round))), salt));
}
#include "boss.inl"
#include "offers.inl"
#include "manual.inl"
#include "renew.inl"
#include "growth.inl"
#include "memory.inl"
#include "agent.inl"
#include "yearbook.inl"

// round: this one; first, last: the rounds this visit takes
void player_round(State &st, const Settings &s, int round, double progress, int first, int last)
{
    if (player_market(st)) {
        if (s.boss)
            boss_round(st, s, round, progress);
        if (s.offers)
            offers_round(st, s, round, progress, first, last);
        agent_round(st, s, round, progress, last); // HOOK agent
    }
    memory_round(st, s, round, progress);
}

// next season's grid is settled
void season_closing(State &st, const Settings &s)
{
    offers_closing(st, s); // 1.4.0: the ones still open are a no
    boss_closing(st, s);   // the goal, and what he asked for
    growth_closing(st, s); // the first title of one of ours
    memory_closing(st, s); // the season's milestones, once everything else is told
    yearbook_closing(st, s); // HOOK yearbook
}

// the new season is on: its year, its grid
void season_turned(State &st, const Settings &s, std::vector<RatingChange> *ratings)
{
    offers_turned(st, s); // 1.4.0: the deal he accepted, before his offers go
    boss_turned(st, s);   // his word, before what he asked for is cleared
    growth_turned(st, s, ratings); // our own drivers' winter
    memory_turned(st, s); // what the winter leaves behind
    agent_turned(st);     // HOOK agent
    yearbook_turned(st);  // HOOK yearbook
    st.me.offers.clear();
    st.me.requests.clear();
    st.me.met.clear();
    st.me.contract_broken = false;
}
} // namespace

void complete_round(State &st, const Settings &s, int round, int rounds)
{
    if (rounds > 0)
        st.rounds = rounds;
    if (round <= st.round || st.finalised)
        return;
    {
    StateRng sr(st);
    Rng &r = sr.r;
    draw_all_traits(st); // drivers the plugin added (the real seasons' people, unknown drivers) get a character too
    const int first = st.round + 1;
    for (int at = first; at <= round && at <= st.rounds; ++at) {
        st.round = at;
        double progress = static_cast<double>(at) / std::max(1, st.rounds);
        // 1.1.3 (15 Nov): the game's results for this round, when they came, go in now, before the round's market
        // decisions (several rounds taken at once each get their own); a round counted once is never counted again
        if (auto it = st.incoming.find(at); it != st.incoming.end()) {
            if (st.counted_as(at) == '-')
                for (const auto &[id, pos] : it->second)
                    record_result(st, id, pos, at);
            st.incoming.erase(it);
        }
        if (st.counted_as(at) == '-')
            simulate_race(st, r);
        end_standins(st, s, at);
        update_stock(st);
        pressure_news(st, s, r, at, progress);
        const int before_his = st.next_news_id; // HOOK offers: with real offers in front of him, the talk about "interest" is old news
        player_news(st, s, r, at, progress);
        if (!st.me.offers.empty() && st.next_news_id > before_his) // HOOK offers (the draws are taken all the same)
            st.news.pop_back();
        const int after_his = st.next_news_id;
        if (st.real) {
            real_round(st, s, r, at, progress);
        } else {
            // an observer career (My Team): only the game changes seats, so the market retires, swaps and sacks nobody
            if (!st.retirements_drawn && progress >= 0.50 && !st.observer) // 1.1.5: told around the summer break
                draw_retirements(st, s, r, at);
            // a team with a sister team swaps drivers with it before it sacks one (Red Bull and Racing Bulls)
            if (s.living && !st.observer)
                sister_swap(st, s, r, at, progress);
            if (s.midseason && !st.midseason_done && progress >= 0.25 && !st.observer) { // 1.1.5: from a quarter in
                midseason(st, s, r, at);
                if (progress >= 0.65)
                    st.midseason_done = true;
            }
            if (s.living) {
                sponsor_round(st, s, r, at, progress);
                principal_round(st, s, r, at, progress);
            }
            academy_round(st, s, r, at, progress);
            ambition_round(st, s, r, at, progress);
            strategy_review(st, s, at, progress);
            manual_round(st, s, at, progress); // HOOK manual
            market_round(st, s, r, at, progress);
            if (s.deadline && deadline_races_left(st) > 0 && !st.deadline_told)
                deadline_news(st, s, at);
            scout_news(st, s, at, progress);
            if (progress >= 0.5 && st.f2_reported == 0)
                f2_update(st, s, r, at, false);
            if (!st.staff_done && progress >= 0.45 && (progress > 0.85 || r.chance(0.35)))
                staff_market(st, s, r, at);
            feuds_round(st, s, r, at, progress);
        }
        if (at == round) { // not while catching up: the race would already be gone
            if (!st.real && !st.observer)
                maybe_standin(st, s, r, at);
            press_round(st, s, r, at, progress);
        }
        const bool waiting = st.me.offers.empty();
        player_round(st, s, at, progress, first, std::min(round, st.rounds));
        if (waiting && !st.me.offers.empty() && after_his > before_his) // the first offer came today: that talk is old already
            std::erase_if(st.news, [&](const NewsItem &n) { return n.id >= before_his && n.id < after_his; });
        score_outlets(st);
    }
    }
    if (st.round >= st.rounds)
        finalise_season(st, s);
}

static void settle_season(State &st, const Settings &s);
void finalise_season(State &st, const Settings &s)
{
    if (st.finalised)
        return;
    settle_season(st, s);
    season_closing(st, s);
}

static void settle_season(State &st, const Settings &s)
{
    {
        StateRng sr(st);
        Rng &r = sr.r;
        if (st.real) {
            real_finalise(st, s, r);
            farewells(st, st.round);
            season_awards(st);
            score_outlets(st);
            st.finalised = true;
            return;
        }
        if (st.observer) {
            // the game makes next season's grid: the market plans none, and its deals wait for the grid to tell
            // whether they came true (observe_grid, then start_new_season)
            f2_update(st, s, r, st.round, true);
            for (Team &t : st.teams)
                st.next_grid[t.id] = t.seats;
            season_review(st, s);
            reserve_market(st, s, r, st.round);
            season_awards(st);
            score_outlets(st);
            media_scorecard(st, st.round);
            st.finalised = true;
            return;
        }
        if (!st.retirements_drawn)
            draw_retirements(st, s, r, st.round);
        top_retirement(st, s, r); // 1.1.5: the champion who stops at the top, told after the last race
        farewells(st, st.round);
        f2_update(st, s, r, st.round, true);
        // exit clauses and feuds free drivers despite their contracts
        for (Team &t : st.teams)
            for (int k = 0; k < 2; ++k) {
                Driver *d = st.driver(t.seats[static_cast<size_t>(k)]);
                if (!d || st.locked(t, k, s) || d->contract <= st.year || d->retiring || tied(st, d->id)) // HOOK renew
                    continue;
                if (d->clause_rank > 0 && team_rank(st, t.id) > d->clause_rank) {
                    d->wants_out = true;
                    const int pick = st.next_news_id;
                    add_news(st, st.round, "clause",
                 [&](text::Lang l) { return text::h_clause(l, pick, d->name); },
                 [&](text::Lang l) { return std::string(text::clause_triggered(l, pick, d->name, t.name, d->clause_rank)); }, true);
                    continue;
                }
                const Driver *mate = st.driver(t.seats[static_cast<size_t>(1 - k)]);
                if (mate && rivalry_level(st, d->id, mate->id) >= 3 /* HOOK memory */ && (value(*d) < value(*mate) || mate->id == st.player)) {
                    d->wants_out = true;
                    const int pick = st.next_news_id;
                    add_news(st, st.round, "feud",
                 [&](text::Lang l) { return text::h_feud_exit(l, pick, d->name, t.name); },
                 [&](text::Lang l) { return std::string(text::feud_exit(l, pick, d->name, t.name)); }, true);
                }
            }
        // 1.1.5: a team ends a contract early when its driver is well short of his team-mate and of the car (Ricciardo
        // at McLaren in 2022): his seat goes on the market, and he may still find another
        for (Team &t : st.teams)
            for (int k = 0; k < 2; ++k) {
                Driver *d = st.driver(t.seats[static_cast<size_t>(k)]);
                const Driver *mate = st.driver(t.seats[static_cast<size_t>(1 - k)]);
                if (!d || !mate || st.locked(t, k, s) || d->contract <= st.year || d->retiring || d->kind == "legend" ||
                    d->id == st.player || kept_by_hand(st, d->id)) // HOOK renew
                    continue;
                if (value(*d) < value(*mate) - 5.0f && value(*d) < team_floor(t) - 4.0f &&
                    r.chance((s.intensity == Intensity::chaos ? 0.55 : s.intensity == Intensity::lively ? 0.45 : 0.35) *
                             (1.0 - t.patience * 0.6)))
                    d->contract = st.year; // out of contract at the season's end: the plan looks at his seat afresh
            }
        manual_settled(st, s); // HOOK manual
        Plan plan = plan_market(st, s, plan_seed(st, true));
        st.next_grid = plan.grid;
        std::string renewals;
        int renewal_count = 0;
        std::vector<const Move *> todo;
        for (const Move &m : plan.moves) {
            if (m.kind == "left" || m.kind == "retirement") {
                // 1.1.5: a driver left without a seat retires, goes racing elsewhere or waits for a chance
                std::string fate = m.kind == "left" ? exit_fate(st, s, r, m.driver, m.from) : std::string();
                add_move(st, st.round, m.driver, m.from, "", fate == "retire" ? "retirement" : m.kind);
                if (m.kind == "left" && fate.empty())
                    add_news(st, st.round, "official",
                 [&](text::Lang l) { return text::h_left(l, driver_name(st, m.driver), st.next_news_id); },
                 [&](text::Lang l) { return std::string(text::left_grid(l, st.next_news_id, driver_name(st, m.driver))); }, true);
                continue;
            }
            todo.push_back(&m);
        }
        // the signings in the order the dominoes fall: a seat's new driver comes once its driver has gone
        auto occupant = [&](const Move &m) -> std::string {
            const Team *t = st.team(m.to);
            if (!t || m.from == m.to)
                return {};
            for (const std::string &who : t->seats)
                if (who.empty())
                    return {}; // a seat is free already
            // the driver leaving that team: his move is told first
            std::string out = leaving(st, plan, m.to, m.driver, false);
            return out.empty() ? leaving(st, plan, m.to, m.driver, true) : out;
        };
        std::set<std::string> done;
        std::map<std::string, int> deal_of; // driver -> his deal's id this winter
        auto waiting = [&](const std::string &who) {
            return !who.empty() && !done.count(who) &&
                   std::any_of(todo.begin(), todo.end(), [&](const Move *x) { return x->driver == who; });
        };
        const int news_before = st.next_news_id;
        bool force = false; // a ring of moves (two drivers swapping seats): one goes first
        while (done.size() < todo.size()) {
            bool moved = false;
            for (const Move *mp : todo) {
                const Move &m = *mp;
                if (done.count(m.driver))
                    continue;
                std::string occ = occupant(m);
                if (waiting(occ) && !force)
                    continue;
                force = false;
                moved = true;
                done.insert(m.driver);
                Deal *deal = find_deal(st, m.driver);
                if (deal && (deal->team != m.to || deal->fake)) {
                    deal->stage = Stage::collapsed;
                    deal = nullptr;
                }
                if (!deal)
                    deal = &add_deal(st, {m.driver, m.to, m.kind, st.year + 1, plan.until[m.driver], Stage::agreed, false, st.round});
                if (deal->chain == 0 && deal_of.count(occ))
                    deal->chain = deal_of[occ];
                deal_of[m.driver] = deal->id;
                if (deal->stage != Stage::official) {
                    if (m.kind == "renewal") {
                        deal->stage = Stage::official;
                        if (!renewals.empty())
                            renewals += ", ";
                        renewals += driver_name(st, m.driver);
                        ++renewal_count;
                    } else {
                        announce_official(st, s, r, *deal, st.round);
                    }
                }
                add_move(st, st.round, m.driver, m.from, m.to, m.kind);
            }
            if (!moved)
                force = true;
        }
        tell_swaps(st, news_before); // HOOK renew
        if (!renewals.empty())
            add_news(st, st.round, "official",
                 [&](text::Lang l) { return text::h_renewals(l, renewal_count); },
                 [&](text::Lang l) { return std::string(text::renewals_summary(l, renewals)); }, true);
        season_review(st, s);
        // the grid in one item
        auto body = [&](text::Lang l) {
            std::string b;
            for (const Team &t : st.teams) {
                if (!t.active)
                    continue;
                auto &g = st.next_grid[t.id];
                b += t.name + ": " + (g[0].empty() ? text::free_seat(l) : driver_name(st, g[0])) + " / " +
                     (g[1].empty() ? text::free_seat(l) : driver_name(st, g[1])) + "\n";
            }
            return b;
        };
        add_news(st, st.round, "grid", [&](text::Lang l) { return std::string(text::t_grid(l, st.year + 1)); }, body, true);
        for (Deal &deal : st.deals)
            if (deal.stage != Stage::official)
                deal.stage = Stage::collapsed;
        reserve_market(st, s, r, st.round); // next season's reserve drivers, now that the race seats are settled
        season_awards(st);
        score_outlets(st);
        media_scorecard(st, st.round);
    }
    st.finalised = true;
}

// The new season's grid was planned with the player where he was, and the game has moved him since (he signed for another
// team in its own menu): the seat he has now is his, his old one goes to the driver planned for it, and nobody is left out.
// Before, the market planned him back into his old seat too, and the write put somebody else's number there.
static void seat_player_where_he_is(State &st)
{
    if (st.player.empty() || st.observer || st.real)
        return;
    const Team *now = nullptr;
    size_t seat = 0;
    for (const Team &t : st.teams)
        for (size_t k = 0; k < 2; ++k)
            if (t.seats[k] == st.player) {
                now = &t;
                seat = k;
            }
    if (!now || !st.next_grid.count(now->id) || st.next_grid[now->id][seat] == st.player)
        return;
    std::string *hole = nullptr, *old_occupant = nullptr;
    for (Team &t : st.teams)
        for (size_t k = 0; k < 2; ++k)
            if (auto it = st.next_grid.find(t.id); it != st.next_grid.end() && it->second[k] == st.player) {
                it->second[k].clear();
                hole = &it->second[k];
                old_occupant = &t.seats[k];
            }
    std::string &his = st.next_grid[now->id][seat];
    const std::string planned = his;
    his = st.player;
    if (!hole)
        return;
    auto placed = [&](const std::string &who) {
        for (const auto &[team, pair] : st.next_grid)
            if (pair[0] == who || pair[1] == who)
                return true;
        return false;
    };
    if (!planned.empty() && !placed(planned))
        *hole = planned;
    else if (!old_occupant->empty() && *old_occupant != st.player && !placed(*old_occupant))
        *hole = *old_occupant; // whom the game put there
}

std::vector<SeatChange> start_new_season(State &st, const Settings &s, std::vector<RatingChange> *ratings)
{
    if (!st.finalised)
        finalise_season(st, s);
    seat_player_where_he_is(st);
    std::vector<SeatChange> changes;
    StateRng sr(st);
    Rng &r = sr.r;
    if (st.observer) {
        // the grid is the game's, as the last read showed it; the deals it didn't bear out fell through
        for (Team &t : st.teams)
            st.next_grid[t.id] = t.seats;
        for (Deal &deal : st.deals)
            if (deal.stage != Stage::official)
                deal.stage = Stage::collapsed;
        score_outlets(st);
    }

    // stand-ins end with the season: the new grid puts everyone in place
    st.standins.clear();
    st.pending.erase(std::remove_if(st.pending.begin(), st.pending.end(),
                                    [](const SeatChange &c) { return c.reason == "standin" || c.reason == "return"; }),
                     st.pending.end());

    // contracts of the deals
    std::map<std::string, int> until, clause;
    for (const Deal &deal : st.deals)
        if (deal.stage == Stage::official && !deal.fake) {
            until[deal.driver] = deal.until;
            clause[deal.driver] = deal.clause;
        }

    // 1.4.0: a player who has just changed teams has a new team-mate, and the plan was made without protecting him
    const bool moved = std::any_of(st.history.begin(), st.history.end(), [&](const Move &m) {
        return m.year == st.year && m.driver == st.player && m.to == st.player_team && m.from != m.to;
    });
    // HOOK offers: nor was he protected when the player had agreed to leave and stayed after all: the plan can have him elsewhere
    auto planned_elsewhere = [&](const Team &t, const std::string &who) {
        return !who.empty() && std::any_of(st.next_grid.begin(), st.next_grid.end(), [&](const auto &x) {
            return x.first != t.id && (x.second[0] == who || x.second[1] == who);
        });
    };
    auto fixed = [&](const Team &t, int k) {
        const std::string &who = t.seats[static_cast<size_t>(k)];
        return who == st.player ? !st.player.empty() : !moved && st.locked(t, k, s) && !planned_elsewhere(t, who); // HOOK offers: elsewhere
    };
    // seat changes against the grid as it is now
    for (Team &t : st.teams)
        for (int k = 0; k < 2; ++k) {
            if (fixed(t, k))
                continue;
            const std::string &target = st.next_grid[t.id][static_cast<size_t>(k)];
            if (target.empty() || target == t.seats[static_cast<size_t>(k)] || target == st.player)
                continue; // the player's seat is the game's: never written
            changes.push_back({t.id, k, target, "season"});
        }

    // 1.1.0 phase 5: the season's numbers into each career, and the prize money by the constructors' order
    bank_season(st);
    season_money(st, s);

    // the model follows: everyone off, then the new grid
    std::map<std::string, std::array<std::string, 2>> keep;
    for (Team &t : st.teams)
        for (int k = 0; k < 2; ++k)
            if (fixed(t, k))
                keep[t.id][static_cast<size_t>(k)] = t.seats[static_cast<size_t>(k)];
    for (auto &[id, d] : st.drivers) {
        bool was_on = !d.team.empty();
        d.team.clear();
        d.seat = -1;
        if (d.retiring) {
            d.retiring = false;
            d.retired = true;
        }
        d.form *= 0.5f;
        d.points = 0;
        d.starts = 0;
        d.wins = 0;
        d.podiums = 0;
        d.value_start = 0;
        d.values_last = std::move(d.values);
        d.values.clear();
        d.released = false;
        d.pressured = false;
        d.trend = 0;
        d.last_value = 0;
        d.wants_out = false;
        d.f2_pos = 0;
        d.s_overtakes = d.s_overtaken = d.s_incidents = d.s_failures = 0;
        d.failed_round = 0;
        d.s_track_rounds = 0;
        if (was_on && d.kind != "player")
            d.seasons += 1;
        if (was_on)
            d.last_raced = st.year; // 1.1.5: the season he last held a race seat
    }
    std::vector<std::string> newcomers;
    for (Team &t : st.teams) {
        std::array<std::string, 2> before = t.seats;
        for (int k = 0; k < 2; ++k) {
            std::string who = keep.count(t.id) && !keep[t.id][static_cast<size_t>(k)].empty()
                                  ? keep[t.id][static_cast<size_t>(k)]
                                  : st.next_grid[t.id][static_cast<size_t>(k)];
            t.seats[static_cast<size_t>(k)].clear();
            if (who.empty())
                continue;
            t.seats[static_cast<size_t>(k)] = who;
            if (Driver *d = st.driver(who)) {
                d->team = t.id;
                d->seat = k;
                d->away.clear(); // 1.1.5: back from another series
                if (until.count(who)) {
                    d->contract = until[who];
                    d->clause_rank = clause[who];
                    d->salary = estimate_salary(*d, &t); // a new deal, a new salary
                }
                if (d->salary <= 0)
                    d->salary = estimate_salary(*d, &t);
                if (d->contract <= st.year)
                    d->contract = st.year + 1;
            }
            if (who != before[0] && who != before[1])
                newcomers.push_back(driver_name(st, who) + " (" + t.name + ")");
        }
    }
    // an observer career's newcomers came with the game's grid over the winter (observe_grid told them)
    if (st.observer)
        for (const Move &m : st.history)
            if (m.year == st.year && m.round >= st.rounds && !m.to.empty() &&
                (m.kind == "transfer" || m.kind == "promotion" || m.kind == "comeback"))
                if (const Team *t = st.team(m.to))
                    newcomers.push_back(driver_name(st, m.driver) + " (" + t->name + ")");
    // 1.1.5: the market keeps a pool of free drivers the game can seat: below it, only the oldest retire quietly
    int free_pool = seatable_free(st);
    for (auto &[id, d] : st.drivers) {
        if (!d.team.empty() || d.retired || st.shielded(d.id))
            continue;
        if (d.contract <= st.year + 1)
            d.contract = 0;
        // a veteran without a seat calls it a day. 1.1.5: not at once any more (he may come back, as Hülkenberg or
        // Ricciardo did), but the market forgets nobody: a veteran a season or more out, anyone who raced and has missed
        // three seasons, a driver two seasons into another series, and every driver from 38 retire quietly
        int age = d.age(st.year + 1);
        int last = last_raced_of(st, d);
        int out = last > 0 ? st.year + 1 - last : 0; // seasons since his last in a race seat
        bool raced = d.kind == "f1" || last > 0;
        double quit = 0;
        if (raced && d.kind != "legend" && d.kind != "player") {
            if (age >= 38)
                quit = 0.85;
            else if (age >= 34 && out >= 2)
                quit = 0.55;
            else if (age >= 34)
                quit = 0.25;
            else if (out >= 4)
                quit = 0.7;
            if (!d.away.empty() && out >= 3)
                quit = std::max(quit, 0.6);
            if (out >= 4 && age < 28)
                quit = 0; // a young driver keeps racing somewhere and may be back
            if (free_pool <= kMinFreePool + 4 && age < 38)
                quit = 0;
            if (free_pool <= kMinFreePool / 2)
                quit = 0;
        }
        if (!st.real && quit > 0 && r.chance(quit)) {
            --free_pool;
            d.retired = true;
            if (d.exit_reason.empty())
                d.exit_reason = "quiet";
            add_move(st, 0, d.id, "", "", "retirement");
        }
        // juniors keep racing (F2, reserve duties) and get better, whatever the ratings option says
        if (age <= 25 && d.kind != "legend") {
            const Driver as_he_was = d; // HOOK growth
            auto grow = [&](float &v, float peak) {
                if (peak > v)
                    v = clampf(v + (peak - v) * 0.30f + static_cast<float>(r.normal() * 0.8), 30, 99);
            };
            grow(d.pace, d.pace_peak);
            grow(d.racecraft, d.racecraft_peak);
            grow(d.awareness, d.awareness_peak);
            d.experience = clampf(d.experience + 4.0f, 0, 99);
            if (grows_himself(st, s, d)) // HOOK growth: growth_turned does it, after the same draws
                d = as_he_was;
        }
    }

    // cars change over a winter: the best teams of this year carry some of it over
    std::vector<Team *> ranked;
    for (Team &t : st.teams)
        ranked.push_back(&t);
    bool scored = std::any_of(st.teams.begin(), st.teams.end(), [](const Team &t) { return t.points > 0; });
    if (scored)
        std::stable_sort(ranked.begin(), ranked.end(), [](const Team *a, const Team *b) { return a->points > b->points; });
    double sigma = s.intensity == Intensity::chaos ? 7.0 : s.intensity == Intensity::lively ? 4.0 : 2.0;
    for (size_t i = 0; i < ranked.size(); ++i) {
        Team &t = *ranked[i];
        float from_points = scored ? 95.0f - static_cast<float>(i) * (40.0f / std::max<size_t>(1, ranked.size() - 1))
                                   : t.performance;
        float design = (t.td_rating - 72.0f) * 0.15f; // the technical director's hand on next year's car
        t.performance =
            clampf(0.65f * t.performance + 0.35f * from_points + design + static_cast<float>(r.normal() * sigma), 45, 98);
        t.td_rating = clampf(t.td_rating + static_cast<float>(r.normal() * 1.5), 55, 97);
        t.points = 0;
    }
    // each team's plan for the new season, from its new car
    for (Team &t : st.teams)
        t.strategy = pick_strategy(st, t);
    // the outlets: a new season's newsrooms (a new editor, a source gone) are a little better or worse
    ensure_outlets(st);
    for (State::Outlet &o : st.outlets) {
        o.accuracy = clampf(o.accuracy + static_cast<float>(r.normal() * 0.06), 0.08f, 0.92f);
        o.season_hits = o.season_misses = 0;
    }

    // drivers grow and fade
    if (s.progression)
        for (auto &[id, d] : st.drivers) {
            if (d.retired || d.kind == "legend" || d.kind == "player" || d.team.empty())
                continue; // drivers off the grid grew above
            int age = d.age(st.year + 1);
            const Driver as_he_was = d; // HOOK growth
            auto grow = [&](float &v, float peak) {
                if (age <= 25 && peak > v)
                    v += (peak - v) * 0.25f + static_cast<float>(r.normal() * 0.8);
                else if (age >= 33)
                    v -= static_cast<float>(0.3 + r.uniform() * 1.5);
                v = clampf(v, 30, 99);
            };
            grow(d.pace, d.pace_peak);
            grow(d.racecraft, d.racecraft_peak);
            grow(d.awareness, d.awareness_peak);
            if (!d.team.empty())
                d.experience = clampf(d.experience + 3.0f, 0, 99);
            if (grows_himself(st, s, d)) { // HOOK growth: growth_turned does it and writes it, after the same draws
                d = as_he_was;
                continue;
            }
            // only our own talents' ratings go into the game: the game develops its drivers itself, the market can't
            // read where it took them, and writing the market's numbers over them swung ratings by 20-30 points
            // after a few seasons (a 1.0.1 report). The market's model still grows and fades everyone.
            if (ratings && !d.team.empty() && d.regen)
                ratings->push_back({d.id, d.experience, d.racecraft, d.awareness, d.pace});
        }

    st.year += 1;
    st.season_index += 1;
    st.round = 0;
    st.round_base = 0;
    st.results_read = 0;
    st.result_keys.clear();
    st.foreign_keys.clear();
    st.track_rounds = 0;
    st.deals.clear();
    st.retirements_drawn = false;
    st.midseason_moves = 0;
    st.midseason_done = false;
    st.finalised = false;
    st.picks.clear(); // HOOK manual
    renewals_turned(st); // HOOK renew
    st.next_grid.clear();
    st.f2_table.clear();
    st.f2_reported = 0;
    st.staff_done = false;
    st.teammate_wish.clear();
    st.press.reset();
    st.refusals_told.clear();
    st.strategy_reviewed = false;
    st.ambition_checked = false;
    st.deadline_told = false;
    st.scout_told = 0;
    st.changes.clear();
    st.push_signing = false;
    st.sponsor_news = 0;
    st.principals_out = 0;
    st.track_told.clear();
    st.team_comfort += st.team_comfort > 0 ? -1 : st.team_comfort < 0 ? 1 : 0; // a new season softens it
    academy_new_season(st);
    for (Team &t : st.teams)
        t.budget_start = t.budget;
    std::string list;
    for (size_t i = 0; i < newcomers.size(); ++i)
        list += (i ? ", " : "") + newcomers[i];
    add_news(st, 0, "summary",
                 [&](text::Lang l) { return std::string(text::t_season(l, st.year)); },
                 [&](text::Lang l) { return std::string(text::season_start(l, st.year, static_cast<int>(newcomers.size()), list)); }, true);
    season_turned(st, s, ratings);
    season_preview(st, s);
    return changes;
}

void report_meeting(State &st, const std::string &team)
{
    const Team *t = st.team(team);
    if (!t)
        return;
    if (player_market(st) && std::find(st.me.met.begin(), st.me.met.end(), team) == st.me.met.end())
        st.me.met.push_back(team); // 1.4.0: they want him more this season (suitor_mood)
    StateRng sr(st);
    int pick = sr.r.range(0, 9);
    std::string name = t->name;
    add_news(st, st.round, "player", [&](text::Lang l) { return text::h_meeting(l, name); },
             [&](text::Lang l) { return text::meeting(l, pick, name); }, false);
}

void cancel_standin(State &st, const std::string &team, int seat, const std::string &in)
{
    size_t before = st.standins.size();
    st.standins.erase(std::remove_if(st.standins.begin(), st.standins.end(),
                                     [&](const State::Standin &sb) { return sb.team == team && sb.seat == seat && sb.in == in; }),
                      st.standins.end());
    if (st.standins.size() == before)
        return;
    st.pending.erase(std::remove_if(st.pending.begin(), st.pending.end(),
                                    [&](const SeatChange &c) { return c.team == team && c.seat == seat && c.reason == "return"; }),
                     st.pending.end());
    for (auto it = st.news.rbegin(); it != st.news.rend(); ++it)
        if (it->kind == "standin") {
            st.news.erase(std::next(it).base());
            break;
        }
}

std::vector<SeatChange> take_pending(State &st)
{
    std::vector<SeatChange> out;
    out.swap(st.pending);
    return out;
}

// without: a team whose seats are looked at as if none had been given by hand ("": the grid as it is)
std::map<std::string, std::array<std::string, 2>> grid_as(const State &st, const Settings &s, const std::string &without)
{
    // only what is settled: locked seats, official and agreed deals, and contracts that run on
    std::map<std::string, std::array<std::string, 2>> g;
    for (const Team &t : st.teams) {
        g[t.id] = {"", ""};
        for (int k = 0; k < 2; ++k) {
            const Driver *d = st.driver(t.seats[static_cast<size_t>(k)]);
            if (st.held(t, k, s) || (d && d->contract > st.year && !d->retiring && !d->released && (t.id == without || !pushed_out(st, d->id, t.id))))
                g[t.id][static_cast<size_t>(k)] = t.seats[static_cast<size_t>(k)];
        }
    }
    if (const Offer *deal = st.player_deal()) {
        for (std::string &who : g[st.player_team])
            if (who == st.player)
                who.clear();
        g[deal->team][static_cast<size_t>(player_deal_seat(st, *st.team(deal->team)))] = st.player;
    }
    for (const Deal &deal : st.deals) {
        // an observer career's agreed deals aren't settled: the game's grid decides them
        if (deal.fake || (deal.stage != Stage::official && (deal.stage != Stage::agreed || st.observer)))
            continue;
        if ((deal.team != without && pushed_out(st, deal.driver, deal.team)) || picked_elsewhere(st, deal.driver, deal.team)) // HOOK manual
            continue;
        for (auto &[team, pair] : g)
            for (auto &who : pair)
                if (who == deal.driver && team != deal.team)
                    who.clear();
        auto &pair = g[deal.team];
        if (pair[0] != deal.driver && pair[1] != deal.driver) {
            if (pair[0].empty())
                pair[0] = deal.driver;
            else if (pair[1].empty())
                pair[1] = deal.driver;
        }
    }
    for (const Pick &p : st.picks) { // HOOK manual
        const Team *to = st.team(p.team);
        if (p.team == without || !to || st.held(*to, p.seat, s) || put_there(st, s, p.driver))
            continue;
        for (auto &[team, pair] : g)
            for (auto &who : pair)
                if (who == p.driver)
                    who.clear();
        std::string &his = g[p.team][static_cast<size_t>(p.seat)], &other = g[p.team][static_cast<size_t>(1 - p.seat)];
        if (!his.empty() && other.empty()) // a deal took this place in the list: it is for the other car
            std::swap(his, other);
        his = p.driver;
    }
    return g;
}

std::map<std::string, std::array<std::string, 2>> projected_grid(const State &st, const Settings &s) { return st.finalised ? st.next_grid : grid_as(st, s, {}); }

// ---------------------------------------------------------------------------------------------------
// Languages

void localize(State &st, const std::string &code)
{
    st.view_lang = code;
    for (NewsItem &n : st.news) {
        bool local = shows_local(st, n.lang);
        n.title = local ? n.title_es : n.title_en;
        n.body = local ? n.body_es : n.body_en;
    }
    if (st.press) {
        bool local = shows_local(st, st.press->lang);
        st.press->question = local ? st.press->question_es : st.press->question_en;
        st.press->answers = local ? st.press->answers_es : st.press->answers_en;
    }
}

GameWords::GameWords(State &st, const Settings &shown) : settings(shown), st_(st)
{
    settings.lang = text::game_code(shown.lang);
    other_ = settings.lang != shown.lang;
    if (!other_)
        return;
    view_ = st.view_lang;
    player_ = st.player_name;
    localize(st, settings.lang);
    st.player_name = text::tr(L(settings), "You");
}

GameWords::~GameWords()
{
    if (!other_)
        return;
    localize(st_, view_);
    st_.player_name = player_;
}

// ---------------------------------------------------------------------------------------------------
// Persistence

// 1.1.3: a float widened to double prints 17 digits (70.12300109863281 for 70.123f). Every number with a fraction in
// the save is a float, so each is written as its float's shortest text, which reads back to the very same float: the
// save is some 7% smaller and nothing is lost (sim_test checks both). A double that is no float keeps its own text.
namespace {
void dump_save_value(std::string &out, const Value &v)
{
    switch (v.type()) {
    case json::Type::floating: {
        double d = v.as_double();
        float f = static_cast<float>(d);
        if (std::isfinite(f) && static_cast<double>(f) == d) {
            char buf[48];
            auto r = std::to_chars(buf, buf + sizeof buf, f);
            std::string_view t(buf, static_cast<size_t>(r.ptr - buf));
            out += t;
            if (t.find_first_of(".eE") == std::string_view::npos)
                out += ".0"; // still a number with a fraction when read back
        } else {
            json::detail::dump_double(out, d);
        }
        break;
    }
    case json::Type::array: {
        out += '[';
        bool first = true;
        for (const Value &x : *v.if_array()) {
            if (!first)
                out += ',';
            first = false;
            dump_save_value(out, x);
        }
        out += ']';
        break;
    }
    case json::Type::object: {
        out += '{';
        bool first = true;
        for (const auto &[key, x] : *v.if_object()) {
            if (!first)
                out += ',';
            first = false;
            json::detail::dump_string(out, key);
            out += ':';
            dump_save_value(out, x);
        }
        out += '}';
        break;
    }
    case json::Type::string:
        json::detail::dump_string(out, *v.if_string());
        break;
    default: // null, a boolean, an integer: as the SDK writes them
        out += json::dump(v);
        break;
    }
}
} // namespace

std::string dump_save(const Value &v)
{
    std::string out;
    out.reserve(256 * 1024);
    dump_save_value(out, v);
    return out;
}

// 1.1.3: a driver's field that loads as zero or empty when the save doesn't have it isn't written while it is zero or
// empty. Most of a career's 180-odd drivers never raced, were never rated by the game and hold no deal, so nine in
// ten of their fields said nothing: the save is about half the size, and built, written and read that much faster.
// The fields whose missing value is something else (seat -1, the characters' -1, the ratings' 70) are always written.
namespace {
void put(Value &o, std::string_view key, bool v)
{
    if (v)
        o[key] = v;
}
void put(Value &o, std::string_view key, int v)
{
    if (v)
        o[key] = v;
}
void put(Value &o, std::string_view key, float v)
{
    if (v != 0.0f || std::signbit(v)) // -0.0 is written: it must come back bit for bit
        o[key] = v;
}
void put(Value &o, std::string_view key, const std::string &v)
{
    if (!v.empty())
        o[key] = v;
}
void put(Value &o, std::string_view key, Value &&v)
{
    if (!(v.is_array() && v.size() == 0))
        o[key] = std::move(v);
}
} // namespace

#include "player_save.inl"

Value to_json(const State &st)
{
    Value v = Value::object();
    v["schema"] = st.schema;
    v["revision"] = static_cast<int64_t>(st.revision);
    v["group"] = st.group;
    v["career"] = st.career;
    v["year"] = st.year;
    v["season_index"] = st.season_index;
    v["round"] = st.round;
    v["rounds"] = st.rounds;
    v["round_base"] = st.round_base;
    v["results_read"] = st.results_read;
    {
        Value rk = Value::array(), fk = Value::array(), sc = Value::array();
        for (uint32_t k : st.result_keys)
            rk.push_back(static_cast<int64_t>(k));
        for (uint32_t k : st.foreign_keys)
            fk.push_back(static_cast<int64_t>(k));
        for (const State::SeatCheck &c : st.seat_checks) {
            Value o = Value::object();
            o["team"] = c.team;
            o["driver"] = c.driver;
            o["seat"] = c.seat;
            o["year"] = c.year;
            o["state"] = c.state;
            if (c.misses)
                o["misses"] = c.misses;
            if (c.have_prev) {
                o["prev_team"] = c.prev_team;
                o["prev_contract"] = c.prev_contract;
                o["prev_salary"] = static_cast<double>(c.prev_salary);
            }
            sc.push_back(std::move(o));
        }
        if (!st.result_keys.empty())
            v["result_keys"] = std::move(rk);
        if (!st.foreign_keys.empty())
            v["foreign_keys"] = std::move(fk);
        v["key_scheme"] = st.key_scheme;
        if (!st.counted.empty()) {
            Value cm = Value::object();
            for (const auto &[season, marks] : st.counted)
                cm[std::to_string(season)] = marks;
            v["counted"] = std::move(cm);
        }
        if (!st.seat_checks.empty())
            v["seat_checks"] = std::move(sc);
        if (!st.winter_grid_before.empty())
            v["winter_grid_before"] = st.winter_grid_before;
        if (!st.winter_moves.empty()) {
            Value moves = Value::array();
            for (const SeatChange &c : st.winter_moves)
                moves.push_back(json::Object{{"team", c.team}, {"seat", c.seat}, {"driver", c.driver}});
            v["winter_moves"] = std::move(moves);
        }
        if (st.track_rounds)
            v["track_rounds"] = st.track_rounds;
    }
    v["last_meeting"] = static_cast<int64_t>(st.last_meeting);
    v["seed"] = std::to_string(st.seed);
    v["rng"] = std::to_string(st.rng);
    v["player"] = st.player;
    v["player_team"] = st.player_team;
    put(v, "slot_team", st.slot_team);
    put(v, "slot_mended", st.slot_mended);
    v["retirements_drawn"] = st.retirements_drawn;
    v["midseason_moves"] = st.midseason_moves;
    v["midseason_done"] = st.midseason_done;
    v["finalised"] = st.finalised;
    Value &drivers = v["drivers"];
    drivers = Value::object();
    drivers.if_object()->reserve(st.drivers.size());
    for (const auto &[id, d] : st.drivers) {
        Value o = Value::object();
        o.if_object()->reserve(32); // most drivers fill 20-30 fields: no growing, which also drops the key index each time
        o["name"] = d.name;
        put(o, "nat", d.nat);
        o["kind"] = d.kind;
        put(o, "academy", d.academy);
        o["born"] = d.born;
        put(o, "stat", d.stat);
        o["pace"] = d.pace;
        o["racecraft"] = d.racecraft;
        o["awareness"] = d.awareness;
        o["experience"] = d.experience;
        o["pace_peak"] = d.pace_peak;
        o["racecraft_peak"] = d.racecraft_peak;
        o["awareness_peak"] = d.awareness_peak;
        o["experience_peak"] = d.experience_peak;
        put(o, "team", d.team);
        o["seat"] = d.seat;
        put(o, "contract", d.contract);
        put(o, "form", d.form);
        put(o, "points", d.points);
        put(o, "starts", d.starts);
        put(o, "seasons", d.seasons);
        put(o, "retiring", d.retiring);
        put(o, "retired", d.retired);
        put(o, "released", d.released);
        put(o, "ratings_seen", d.ratings_seen);
        put(o, "game_overall", d.game_overall);
        put(o, "focus", d.focus);
        put(o, "rating_shift", d.rating_shift);
        put(o, "s_overtakes", d.s_overtakes);
        put(o, "s_overtaken", d.s_overtaken);
        put(o, "s_incidents", d.s_incidents);
        put(o, "s_failures", d.s_failures);
        put(o, "failed_round", d.failed_round);
        put(o, "s_track_rounds", d.s_track_rounds);
        put(o, "pressured", d.pressured);
        put(o, "reserve_of", d.reserve_of);
        put(o, "salary", d.salary);
        put(o, "initials", d.initials);
        put(o, "female", d.female);
        Value keys = Value::array();
        for (const std::string &k : d.name_keys)
            keys.push_back(k);
        put(o, "name_keys", std::move(keys));
        put(o, "alias_first", d.alias_first);
        put(o, "alias_last", d.alias_last);
        put(o, "regen", d.regen);
        put(o, "backing", d.backing);
        put(o, "clause_rank", d.clause_rank);
        put(o, "wants_out", d.wants_out);
        put(o, "f2_pos", d.f2_pos);
        put(o, "last_raced", d.last_raced);
        put(o, "away", d.away);
        put(o, "exit_reason", d.exit_reason);
        Value feuds = Value::array();
        for (const std::string &f : d.feuds)
            feuds.push_back(f);
        for (const Rivalry &x : st.rivalries) // 1.4.0: the worst ones where 1.3 has them, for who goes back to it
            if (x.level >= 3 && (x.a == id || x.b == id))
                feuds.push_back(x.a == id ? x.b : x.a);
        put(o, "feuds", std::move(feuds));
        put(o, "last_value", d.last_value);
        put(o, "trend", d.trend);
        o["ambition"] = d.ambition;
        o["loyalty"] = d.loyalty;
        o["money"] = d.money;
        put(o, "wins", d.wins);
        put(o, "podiums", d.podiums);
        put(o, "value_start", d.value_start);
        put(o, "number", d.number);
        put(o, "number_tries", d.number_tries);
        put(o, "home", d.home);
        auto floats = [](const std::vector<float> &v) {
            Value a = Value::array();
            for (float x : v)
                a.push_back(x);
            return a;
        };
        put(o, "values", floats(d.values));
        put(o, "values_last", floats(d.values_last));
        put(o, "c_starts", d.c_starts);
        put(o, "c_wins", d.c_wins);
        put(o, "c_podiums", d.c_podiums);
        put(o, "c_points", d.c_points);
        put(o, "titles", d.titles);
        Value pos = Value::array(), rteam = Value::array();
        for (int p : d.race_pos)
            pos.push_back(p);
        for (const std::string &t : d.race_team)
            rteam.push_back(t);
        put(o, "race_pos", std::move(pos));
        put(o, "race_team", std::move(rteam));
        save_milestones(d, o);
        drivers[id] = std::move(o);
    }
    Value &teams = v["teams"];
    teams = Value::array();
    for (const Team &t : st.teams)
        teams.push_back(Value::object({{"id", t.id}, {"name", t.name}, {"code", t.code}, {"family", t.family},
                                       {"stat", t.stat}, {"prestige", t.prestige}, {"performance", t.performance},
                                       {"patience", t.patience}, {"junior", t.junior}, {"seat0", t.seats[0]},
                                       {"seat1", t.seats[1]}, {"points", t.points}, {"colour", static_cast<int64_t>(t.colour)},
                                       {"budget", t.budget}, {"td_name", t.td_name}, {"td_rating", t.td_rating},
                                       {"strategy", t.strategy}, {"optional", t.optional}, {"active", t.active},
                                       {"tp_name", t.tp_name}, {"tp_since", t.tp_since}, {"budget_start", t.budget_start},
                                       {"reserve", t.reserve}, {"reserve_until", t.reserve_until}, {"tp_new", t.tp_new}}));
    Value &deals = v["deals"];
    deals = Value::array();
    for (const Deal &d : st.deals)
        deals.push_back(Value::object({{"driver", d.driver}, {"team", d.team}, {"kind", d.kind}, {"year", d.year},
                                       {"until", d.until}, {"stage", stage_name(d.stage)}, {"fake", d.fake},
                                       {"opened", d.opened}, {"source", d.source}, {"clause", d.clause}, {"id", d.id},
                                       {"chain", d.chain}, {"waits", d.waits}, {"scored", d.scored}}));
    Value &standins = v["standins"];
    standins = Value::array();
    for (const State::Standin &sb : st.standins)
        standins.push_back(Value::object(
            {{"out", sb.out}, {"in", sb.in}, {"team", sb.team}, {"seat", sb.seat}, {"race", sb.race}, {"shown", sb.shown}}));
    Value &news = v["news"];
    news = Value::array();
    const bool local = st.view_lang != "en"; // a career played in English keeps no local texts (as before)
    for (const NewsItem &n : st.news) {
        Value item = Value::object({{"id", n.id}, {"year", n.year}, {"round", n.round}, {"kind", n.kind},
                                    {"title", n.title_en}, {"body", n.body_en}, {"title_es", local ? n.title_es : std::string()}});
        // 1.4.0: as with the drivers, what loads as empty when it isn't there isn't written (title_es is: without it a
        // story counts as one from before 1.1)
        if (local)
            put(item, "body_es", n.body_es);
        put(item, "official", n.official);
        put(item, "shown", n.shown);
        put(item, "driver", n.driver);
        put(item, "from", n.from);
        put(item, "to", n.to);
        put(item, "until", n.until);
        put(item, "big", n.big);
        if (n.lang != "es") // 1.2.6: the local texts' language; no tag = Spanish, which 1.2.5 saves are
            item["lang"] = n.lang;
        put(item, "topic", n.topic);
        news.push_back(std::move(item));
    }
    Value &history = v["history"];
    history = Value::array();
    for (const Move &m : st.history)
        history.push_back(Value::object({{"year", m.year}, {"round", m.round}, {"driver", m.driver}, {"from", m.from},
                                         {"to", m.to}, {"kind", m.kind}}));
    Value &pending = v["pending"];
    pending = Value::array();
    for (const SeatChange &c : st.pending)
        pending.push_back(Value::object({{"team", c.team}, {"seat", c.seat}, {"driver", c.driver}, {"reason", c.reason}}));
    Value &next = v["next_grid"];
    next = Value::object();
    for (const auto &[team, pair] : st.next_grid)
        next[team] = Value::array({pair[0], pair[1]});
    v["real"] = st.real;
    if (st.single)
        v["single"] = true;
    Value &real_moves = v["real_moves"];
    real_moves = Value::array();
    for (const State::RealMove &m : st.real_moves)
        real_moves.push_back(Value::object({{"driver", m.driver}, {"from", m.from}, {"to", m.to}, {"kind", m.kind}, {"until", m.until},
                                            {"rumour_at", m.rumour_at}, {"talks_at", m.talks_at}, {"official_at", m.official_at},
                                            {"done", m.done}}));
    Value &real_changes = v["real_changes"];
    real_changes = Value::array();
    for (const State::RealChange &c : st.real_changes)
        real_changes.push_back(Value::object({{"team", c.team}, {"out", c.out}, {"in", c.in}, {"kind", c.kind}, {"seat", c.seat},
                                              {"round", c.round}, {"until", c.until}, {"told", c.told}}));
    Value &real_next = v["real_next"];
    real_next = Value::object();
    for (const auto &[team, pair] : st.real_next)
        real_next[team] = Value::array({pair[0], pair[1]});
    v["next_news_id"] = st.next_news_id;
    // 1.2.6: the wordings told this season (text::Rotation): a character each, '0'..'9', 'a'..'z', from the longest ago
    // to the latest. 1.2.5 leaves the key alone.
    if (!st.variants.used.empty()) {
        Value used = Value::object();
        for (const auto &[list, told] : st.variants.used) {
            std::string s;
            for (int x : told)
                if (x >= 0 && x < 36)
                    s += "0123456789abcdefghijklmnopqrstuvwxyz"[x];
            used[list] = s;
        }
        v["variants"] = Value::object({{"year", st.variants.year}, {"used", std::move(used)}});
    }
    v["seen_news"] = st.seen_news;
    v["banner_news"] = st.banner_news;
    v["preview_year"] = st.preview_year;
    save_notices(st, v);
    auto mail = [](const State::Mail &m) { return Value::object({{"subject", m.subject}, {"body", m.body}}); };
    v["mail_preview"] = mail(st.mail_preview);
    v["mail_radar"] = mail(st.mail_radar);
    v["mail_grid"] = mail(st.mail_grid);
    if (!st.letters.empty()) {
        Value letters = Value::object();
        for (const auto &[team, at] : st.letters)
            letters[team] = at;
        v["letters"] = std::move(letters);
    }
    if (st.press) {
        Value p = Value::object({{"id", st.press->id}, {"topic", st.press->topic}, {"subject", st.press->subject},
                                 {"question", st.press->question_en}, {"question_es", st.press->question_es},
                                 {"asked", st.press->asked}});
        Value answers = Value::array(), answers_es = Value::array(), options = Value::array();
        for (const std::string &a : st.press->answers_en)
            answers.push_back(a);
        for (const std::string &a : st.press->answers_es)
            answers_es.push_back(a);
        p["answers_es"] = std::move(answers_es);
        if (st.press->lang != "es")
            p["lang"] = st.press->lang;
        for (const std::string &o : st.press->options)
            options.push_back(o);
        p["answers"] = std::move(answers);
        p["options"] = std::move(options);
        v["press"] = std::move(p);
    }
    v["next_press_id"] = st.next_press_id;
    v["player_loyalty"] = st.player_loyalty;
    v["teammate_wish"] = st.teammate_wish;
    Value f2 = Value::array();
    for (const std::string &id : st.f2_table)
        f2.push_back(id);
    v["f2_table"] = std::move(f2);
    v["f2_reported"] = st.f2_reported;
    v["talents_year"] = st.talents_year;
    v["staff_done"] = st.staff_done;
    v["next_deal_id"] = st.next_deal_id;
    Value outlets = Value::array();
    for (const State::Outlet &o : st.outlets)
        outlets.push_back(Value::object({{"accuracy", o.accuracy}, {"hits", o.hits}, {"misses", o.misses},
                                         {"season_hits", o.season_hits}, {"season_misses", o.season_misses}}));
    v["outlets"] = std::move(outlets);
    Value awards = Value::array();
    for (const State::Award &a : st.awards)
        awards.push_back(Value::object({{"year", a.year}, {"key", a.key}, {"who", a.who}, {"name", a.name}, {"line", a.line}}));
    v["awards"] = std::move(awards);
    Value refusals = Value::array();
    for (const std::string &k : st.refusals_told)
        refusals.push_back(k);
    v["refusals_told"] = std::move(refusals);
    v["strategy_reviewed"] = st.strategy_reviewed;
    v["ambition_checked"] = st.ambition_checked;
    v["deadline_told"] = st.deadline_told;
    v["scout_told"] = st.scout_told;
    v["reveal_year"] = st.reveal_year;
    v["observer"] = st.observer;
    // 1.2.2: the followed teams and their interest at the last two GPs
    {
        Value followed = Value::array();
        for (const std::string &t : st.followed)
            followed.push_back(t);
        v["followed"] = std::move(followed);
        Value now = Value::object(), prev = Value::object();
        for (const auto &[t, i] : st.interest_now)
            now[t] = i;
        for (const auto &[t, i] : st.interest_prev)
            prev[t] = i;
        v["interest_now"] = std::move(now);
        v["interest_prev"] = std::move(prev);
        v["interest_round"] = st.interest_round;
        v["interest_year"] = st.interest_year;
    }
    v["overtakes_told"] = st.overtakes_told;
    {
        Value told = Value::array();
        for (const std::string &k : st.track_told)
            told.push_back(k);
        v["track_told"] = std::move(told);
    }
    // 1.1.0 phase 5
    Value changes = Value::array();
    for (const State::Change &c : st.changes) {
        Value deals = Value::array();
        for (const auto &[id, stage] : c.deals)
            deals.push_back(Value::array({id, stage}));
        changes.push_back(Value::object({{"kind", c.kind}, {"team", c.team}, {"other", c.other}, {"seat", c.seat},
                                         {"other_seat", c.other_seat}, {"out", c.out}, {"in", c.in},
                                         {"out_contract", c.out_contract}, {"in_contract", c.in_contract}, {"news", c.news},
                                         {"round", c.round}, {"deals", std::move(deals)}}));
    }
    v["changes"] = std::move(changes);
    v["team_comfort"] = st.team_comfort;
    v["push_signing"] = st.push_signing;
    v["sponsor_news"] = st.sponsor_news;
    v["principals_out"] = st.principals_out;
    v["farewells_year"] = st.farewells_year;
    Value outside = Value::array();
    for (const State::Outside &o : st.outside)
        outside.push_back(Value::object({{"driver", o.driver}, {"team", o.team}, {"source", o.source}, {"until", o.until},
                                         {"year", o.year}, {"told", o.told}}));
    v["outside"] = std::move(outside);
    v["academy_year"] = st.academy_year;
    v["reserves_year"] = st.reserves_year;
    v["awards_shown"] = st.awards_shown;
    v["cover_shown"] = st.cover_shown;
    save_player(st, v);
    return v;
}

// A 64-bit number the save keeps as text ("seed", "rng"), read without exceptions: a damaged or hand-edited save
// (letters, an empty string, a number too big) gives the fallback instead of throwing out of the game's thread.
// (16 Nov: std::stoull threw std::invalid_argument here, and nothing above caught it; tools/fuzz.py found it.)
static uint64_t u64_of(const Value &x, uint64_t fallback)
{
    if (x.is_string()) {
        std::string_view s = x.as_string();
        uint64_t out = 0;
        auto [end, ec] = std::from_chars(s.data(), s.data() + s.size(), out);
        return ec == std::errc() && end == s.data() + s.size() && !s.empty() ? out : fallback;
    }
    if (x.is_number()) {
        long long n = x.as_int(0);
        return n > 0 ? static_cast<uint64_t>(n) : fallback;
    }
    return fallback;
}

bool from_json(State &st, const Value &v)
{
    if (!v.is_object() || v["schema"].as_int() != 1)
        return false;
    State out;
    out.group = std::string(v["group"].as_string());
    out.career = std::string(v["career"].as_string());
    out.year = static_cast<int>(v["year"].as_int(2026));
    out.season_index = static_cast<int>(v["season_index"].as_int());
    out.round = static_cast<int>(v["round"].as_int());
    out.rounds = static_cast<int>(v["rounds"].as_int(24));
    out.round_base = static_cast<int>(v["round_base"].as_int(0));
    out.results_read = static_cast<int>(v["results_read"].as_int(0));
    if (const json::Array *a = v["result_keys"].if_array())
        for (const Value &x : *a)
            out.result_keys.push_back(static_cast<uint32_t>(x.as_int()));
    if (const json::Array *a = v["foreign_keys"].if_array())
        for (const Value &x : *a)
            out.foreign_keys.push_back(static_cast<uint32_t>(x.as_int()));
    if (const json::Array *a = v["seat_checks"].if_array())
        for (const Value &x : *a) {
            State::SeatCheck c;
            c.team = std::string(x["team"].as_string());
            c.driver = std::string(x["driver"].as_string());
            c.seat = static_cast<int>(x["seat"].as_int());
            c.year = static_cast<int>(x["year"].as_int());
            c.state = static_cast<int>(x["state"].as_int());
            c.misses = static_cast<int>(x["misses"].as_int(0));
            if (x["prev_team"].is_string() || x["prev_contract"].is_number()) {
                c.have_prev = true;
                c.prev_team = std::string(x["prev_team"].as_string());
                c.prev_contract = static_cast<int>(x["prev_contract"].as_int(0));
                c.prev_salary = static_cast<float>(x["prev_salary"].as_double(0));
            }
            if (!c.team.empty() && !c.driver.empty())
                out.seat_checks.push_back(c);
        }
    out.revision = static_cast<uint64_t>(v["revision"].as_int(0));
    out.key_scheme = static_cast<int>(v["key_scheme"].as_int(1)); // a save from before 15 Nov: the first scheme
    if (const json::Object *cm = v["counted"].if_object()) {
        for (const auto &[season, marks] : *cm)
            out.counted[std::atoi(season.c_str())] = std::string(marks.as_string());
    } else if (out.season_index >= 0 && out.round > 0) {
        // an older save: the rounds it took from the standings, then the ones it simulated
        std::string marks;
        for (int r = 1; r <= out.round && r <= 40; ++r)
            marks += r <= out.results_read ? 't' : r <= out.round_base ? '-' : 's';
        out.counted[out.season_index] = marks;
    }
    out.track_rounds = static_cast<int>(v["track_rounds"].as_int(0));
    out.slot_team = std::string(v["slot_team"].as_string());
    out.slot_mended = v["slot_mended"].as_bool();
    out.last_meeting = static_cast<uint32_t>(v["last_meeting"].as_int(0));
    out.seed = u64_of(v["seed"], 1);
    if (!out.seed)
        out.seed = 1; // as init() does: the market's draws need a seed other than 0
    out.rng = u64_of(v["rng"], mix(out.seed, 0x5eedull));
    out.player = std::string(v["player"].as_string());
    out.player_team = std::string(v["player_team"].as_string());
    out.retirements_drawn = v["retirements_drawn"].as_bool();
    out.midseason_moves = static_cast<int>(v["midseason_moves"].as_int());
    out.midseason_done = v["midseason_done"].as_bool();
    out.finalised = v["finalised"].as_bool();
    if (const json::Object *drivers = v["drivers"].if_object())
        for (const auto &[id, o] : *drivers) {
            Driver d = driver_from(std::string(id), o);
            d.team = std::string(o["team"].as_string());
            d.seat = static_cast<int>(o["seat"].as_int(-1));
            d.contract = static_cast<int>(o["contract"].as_int());
            d.form = static_cast<float>(o["form"].as_double());
            d.points = static_cast<int>(o["points"].as_int());
            d.starts = static_cast<int>(o["starts"].as_int());
            d.seasons = static_cast<int>(o["seasons"].as_int());
            d.retiring = o["retiring"].as_bool();
            d.retired = o["retired"].as_bool();
            d.released = o["released"].as_bool();
            d.ratings_seen = o["ratings_seen"].as_bool();
            d.game_overall = static_cast<float>(o["game_overall"].as_double());
            d.focus = static_cast<float>(o["focus"].as_double());
            d.rating_shift = static_cast<float>(o["rating_shift"].as_double());
            d.s_overtakes = static_cast<float>(o["s_overtakes"].as_double());
            d.s_overtaken = static_cast<float>(o["s_overtaken"].as_double());
            d.s_incidents = static_cast<float>(o["s_incidents"].as_double());
            d.s_failures = static_cast<float>(o["s_failures"].as_double());
            d.failed_round = static_cast<int>(o["failed_round"].as_int());
            d.s_track_rounds = static_cast<int>(o["s_track_rounds"].as_int());
            d.pressured = o["pressured"].as_bool();
            d.reserve_of = std::string(o["reserve_of"].as_string());
            d.salary = static_cast<float>(o["salary"].as_double());
            d.alias_first = std::string(o["alias_first"].as_string());
            d.alias_last = std::string(o["alias_last"].as_string());
            d.regen = o["regen"].as_bool();
            d.backing = static_cast<float>(o["backing"].as_double());
            d.clause_rank = static_cast<int>(o["clause_rank"].as_int());
            d.wants_out = o["wants_out"].as_bool();
            d.f2_pos = static_cast<int>(o["f2_pos"].as_int());
            d.last_raced = static_cast<int>(o["last_raced"].as_int());
            d.away = std::string(o["away"].as_string());
            d.exit_reason = std::string(o["exit_reason"].as_string());
            if (const json::Array *feuds = o["feuds"].if_array())
                for (const Value &f : *feuds)
                    d.feuds.emplace_back(f.as_string());
            d.last_value = static_cast<float>(o["last_value"].as_double());
            d.trend = static_cast<float>(o["trend"].as_double());
            d.ambition = static_cast<float>(o["ambition"].as_double(-1));
            d.loyalty = static_cast<float>(o["loyalty"].as_double(-1));
            d.money = static_cast<float>(o["money"].as_double(-1));
            d.wins = static_cast<int>(o["wins"].as_int());
            d.podiums = static_cast<int>(o["podiums"].as_int());
            d.value_start = static_cast<float>(o["value_start"].as_double());
            d.number = static_cast<int>(o["number"].as_int());
            d.number_tries = static_cast<int>(o["number_tries"].as_int());
            if (const json::Array *a = o["values"].if_array())
                for (const Value &x : *a)
                    d.values.push_back(static_cast<float>(x.as_double()));
            if (const json::Array *a = o["values_last"].if_array())
                for (const Value &x : *a)
                    d.values_last.push_back(static_cast<float>(x.as_double()));
            d.c_starts = static_cast<int>(o["c_starts"].as_int());
            d.c_wins = static_cast<int>(o["c_wins"].as_int());
            d.c_podiums = static_cast<int>(o["c_podiums"].as_int());
            d.c_points = static_cast<int>(o["c_points"].as_int());
            d.titles = static_cast<int>(o["titles"].as_int());
            load_milestones(d, o);
            if (const json::Array *a = o["race_pos"].if_array())
                for (const Value &x : *a)
                    d.race_pos.push_back(static_cast<int>(x.as_int()));
            if (const json::Array *a = o["race_team"].if_array())
                for (const Value &x : *a)
                    d.race_team.emplace_back(x.as_string());
            d.race_team.resize(d.race_pos.size());
            out.drivers.emplace(std::string(id), d);
        }
    if (const json::Array *teams = v["teams"].if_array())
        for (const Value &o : *teams) {
            Team t;
            t.id = std::string(o["id"].as_string());
            t.name = std::string(o["name"].as_string());
            t.code = std::string(o["code"].as_string());
            t.family = std::string(o["family"].as_string());
            t.stat = static_cast<int>(o["stat"].as_int());
            t.prestige = static_cast<float>(o["prestige"].as_double(70));
            t.performance = static_cast<float>(o["performance"].as_double(70));
            t.patience = static_cast<float>(o["patience"].as_double(0.5));
            t.junior = o["junior"].as_bool();
            t.colour = static_cast<uint32_t>(o["colour"].as_int(0x808080));
            t.budget = static_cast<float>(o["budget"].as_double(std::max(50.0f, t.prestige * 1.4f - 20.0f)));
            t.td_name = std::string(o["td_name"].as_string());
            t.td_rating = static_cast<float>(o["td_rating"].as_double(t.performance));
            t.seats = {std::string(o["seat0"].as_string()), std::string(o["seat1"].as_string())};
            t.points = static_cast<int>(o["points"].as_int());
            t.strategy = std::string(o["strategy"].as_string());
            t.optional = o["optional"].as_bool();
            t.active = o["active"].is_bool() ? o["active"].as_bool() : true;
            t.tp_name = std::string(o["tp_name"].as_string());
            t.tp_since = static_cast<int>(o["tp_since"].as_int());
            t.tp_new = o["tp_new"].is_bool() && o["tp_new"].as_bool();
            t.budget_start = static_cast<float>(o["budget_start"].as_double(0));
            t.reserve = std::string(o["reserve"].as_string());
            t.reserve_until = static_cast<int>(o["reserve_until"].as_int());
            out.teams.push_back(t);
        }
    out.winter_grid_before = std::string(v["winter_grid_before"].as_string());
    if (const json::Array *a = v["winter_moves"].if_array())
        for (const Value &x : *a) {
            SeatChange c{std::string(x["team"].as_string()), static_cast<int>(x["seat"].as_int(-1)),
                         std::string(x["driver"].as_string()), "season"};
            if ((c.seat == 0 || c.seat == 1) && out.team(c.team) && out.driver(c.driver))
                out.winter_moves.push_back(std::move(c));
        }
    if (const json::Array *deals = v["deals"].if_array())
        for (const Value &o : *deals) {
            Deal d{std::string(o["driver"].as_string()), std::string(o["team"].as_string()),
                   std::string(o["kind"].as_string()), static_cast<int>(o["year"].as_int()),
                   static_cast<int>(o["until"].as_int()), stage_of(o["stage"].as_string()),
                   o["fake"].as_bool(), static_cast<int>(o["opened"].as_int()),
                   static_cast<int>(o["source"].as_int(-1)), static_cast<int>(o["clause"].as_int())};
            d.id = static_cast<int>(o["id"].as_int());
            d.chain = static_cast<int>(o["chain"].as_int());
            d.waits = std::string(o["waits"].as_string());
            // a deal saved before the outlets kept a record: settled already, so it isn't scored again
            d.scored = o["scored"].is_bool() ? o["scored"].as_bool() : d.stage == Stage::official || d.stage == Stage::collapsed;
            out.deals.push_back(std::move(d));
        }
    if (const json::Array *standins = v["standins"].if_array())
        for (const Value &o : *standins)
            out.standins.push_back({std::string(o["out"].as_string()), std::string(o["in"].as_string()),
                                    std::string(o["team"].as_string()), static_cast<int>(o["seat"].as_int()),
                                    static_cast<int>(o["race"].as_int()),
                                    static_cast<int>(o["shown"].as_int(1))}); // 1.2.2: a save from before was settled at its write
    if (const json::Array *news = v["news"].if_array())
        for (const Value &o : *news) {
            NewsItem n;
            n.id = static_cast<int>(o["id"].as_int());
            n.year = static_cast<int>(o["year"].as_int());
            n.round = static_cast<int>(o["round"].as_int());
            n.kind = std::string(o["kind"].as_string());
            // a save from before the English texts were stored: its items may be written in another
            // language, so they go; the season preview is written again (see legacy_news)
            if (!o["title_es"].is_string()) {
                ++out.legacy_news;
                continue;
            }
            n.title_en = std::string(o["title"].as_string());
            n.body_en = std::string(o["body"].as_string());
            n.title_es = std::string(o["title_es"].as_string());
            n.body_es = std::string(o["body_es"].as_string());
            n.lang = o["lang"].is_string() ? std::string(o["lang"].as_string()) : std::string("es");
            // 1.1.3: a save made while the texts were shown in English keeps no Spanish ones (half of a long career's
            // news): should the language change later, those items read in English
            if (n.title_es.empty())
                n.title_es = n.title_en;
            if (n.body_es.empty())
                n.body_es = n.body_en;
            n.title = n.title_en;
            n.body = n.body_en;
            n.official = o["official"].as_bool();
            n.shown = o["shown"].as_bool();
            n.driver = std::string(o["driver"].as_string());
            n.from = std::string(o["from"].as_string());
            n.to = std::string(o["to"].as_string());
            n.until = static_cast<int>(o["until"].as_int());
            n.big = o["big"].as_bool();
            n.topic = std::string(o["topic"].as_string());
            out.news.push_back(std::move(n));
        }
    if (const json::Array *history = v["history"].if_array())
        for (const Value &o : *history)
            out.history.push_back({static_cast<int>(o["year"].as_int()), static_cast<int>(o["round"].as_int()),
                                   std::string(o["driver"].as_string()), std::string(o["from"].as_string()),
                                   std::string(o["to"].as_string()), std::string(o["kind"].as_string())});
    if (const json::Array *pending = v["pending"].if_array())
        for (const Value &o : *pending)
            out.pending.push_back({std::string(o["team"].as_string()), static_cast<int>(o["seat"].as_int()),
                                   std::string(o["driver"].as_string()), std::string(o["reason"].as_string())});
    if (const json::Object *next = v["next_grid"].if_object())
        for (const auto &[team, pair] : *next)
            out.next_grid[std::string(team)] = {std::string(pair[0].as_string()), std::string(pair[1].as_string())};
    out.real = v["real"].as_bool();
    out.single = v["single"].as_bool();
    if (const json::Array *moves = v["real_moves"].if_array())
        for (const Value &o : *moves)
            out.real_moves.push_back({std::string(o["driver"].as_string()), std::string(o["from"].as_string()),
                                      std::string(o["to"].as_string()), std::string(o["kind"].as_string()),
                                      static_cast<int>(o["until"].as_int()), static_cast<int>(o["rumour_at"].as_int()),
                                      static_cast<int>(o["talks_at"].as_int()), static_cast<int>(o["official_at"].as_int()),
                                      static_cast<int>(o["done"].as_int())});
    if (const json::Array *changes = v["real_changes"].if_array())
        for (const Value &o : *changes)
            out.real_changes.push_back({std::string(o["team"].as_string()), std::string(o["out"].as_string()),
                                        std::string(o["in"].as_string()), std::string(o["kind"].as_string()),
                                        static_cast<int>(o["seat"].as_int()), static_cast<int>(o["round"].as_int()),
                                        static_cast<int>(o["until"].as_int()), o["told"].as_bool()});
    if (const json::Object *next = v["real_next"].if_object())
        for (const auto &[team, pair] : *next)
            out.real_next[std::string(team)] = {std::string(pair[0].as_string()), std::string(pair[1].as_string())};
    out.next_news_id = static_cast<int>(v["next_news_id"].as_int(1));
    // 1.2.6 (a save from before: every wording is fresh). Whatever isn't a wording in a damaged save is left out
    if (const json::Object *used = v["variants"]["used"].if_object()) {
        out.variants.year = static_cast<int>(v["variants"]["year"].as_int());
        for (const auto &[list, told] : *used) {
            std::vector<int> t;
            for (char c : told.as_string()) {
                int x = c >= '0' && c <= '9' ? c - '0' : c >= 'a' && c <= 'z' ? c - 'a' + 10 : -1;
                if (x >= 0 && std::find(t.begin(), t.end(), x) == t.end())
                    t.push_back(x);
            }
            if (!t.empty())
                out.variants.used[std::string(list)] = std::move(t);
        }
    }
    out.seen_news = static_cast<int>(v["seen_news"].as_int());
    out.banner_news = static_cast<int>(v["banner_news"].as_int());
    out.preview_year = static_cast<int>(v["preview_year"].as_int());
    auto mail = [](const Value &m) {
        return State::Mail{std::string(m["subject"].as_string()), std::string(m["body"].as_string())};
    };
    out.mail_preview = mail(v["mail_preview"]);
    out.mail_radar = mail(v["mail_radar"]);
    out.mail_grid = mail(v["mail_grid"]);
    if (const json::Object *o = v["letters"].if_object())
        for (const auto &[team, at] : *o)
            out.letters[std::string(team)] = static_cast<int>(at.as_int());
    // a question from before the English texts were stored is dropped too: the press asks again later
    if (const Value &p = v["press"]; p.is_object() && p["question_es"].is_string()) {
        State::Press press;
        press.id = static_cast<int>(p["id"].as_int());
        press.topic = std::string(p["topic"].as_string());
        press.subject = std::string(p["subject"].as_string());
        press.question_en = std::string(p["question"].as_string());
        press.question_es = p["question_es"].is_string() ? std::string(p["question_es"].as_string()) : press.question_en;
        press.lang = p["lang"].is_string() ? std::string(p["lang"].as_string()) : std::string("es");
        press.asked = static_cast<int>(p["asked"].as_int());
        if (const json::Array *a = p["answers"].if_array())
            for (const Value &x : *a)
                press.answers_en.emplace_back(x.as_string());
        if (const json::Array *a = p["answers_es"].if_array())
            for (const Value &x : *a)
                press.answers_es.emplace_back(x.as_string());
        if (press.answers_es.size() != press.answers_en.size())
            press.answers_es = press.answers_en;
        press.question = press.question_en;
        press.answers = press.answers_en;
        if (const json::Array *a = p["options"].if_array())
            for (const Value &x : *a)
                press.options.emplace_back(x.as_string());
        out.press = std::move(press);
    }
    out.next_press_id = static_cast<int>(v["next_press_id"].as_int(1));
    out.player_loyalty = static_cast<int>(v["player_loyalty"].as_int());
    out.teammate_wish = std::string(v["teammate_wish"].as_string());
    if (const json::Array *f2 = v["f2_table"].if_array())
        for (const Value &x : *f2)
            out.f2_table.emplace_back(x.as_string());
    out.f2_reported = static_cast<int>(v["f2_reported"].as_int());
    out.talents_year = static_cast<int>(v["talents_year"].as_int());
    out.staff_done = v["staff_done"].as_bool();
    out.next_deal_id = static_cast<int>(v["next_deal_id"].as_int(1));
    if (const json::Array *outlets = v["outlets"].if_array())
        for (const Value &o : *outlets)
            out.outlets.push_back({static_cast<float>(o["accuracy"].as_double(0.5)), static_cast<int>(o["hits"].as_int()),
                                   static_cast<int>(o["misses"].as_int()), static_cast<int>(o["season_hits"].as_int()),
                                   static_cast<int>(o["season_misses"].as_int())});
    if (const json::Array *awards = v["awards"].if_array())
        for (const Value &o : *awards)
            out.awards.push_back({static_cast<int>(o["year"].as_int()), std::string(o["key"].as_string()),
                                  std::string(o["who"].as_string()), std::string(o["name"].as_string()),
                                  std::string(o["line"].as_string())});
    if (const json::Array *refusals = v["refusals_told"].if_array())
        for (const Value &k : *refusals)
            out.refusals_told.insert(std::string(k.as_string()));
    out.strategy_reviewed = v["strategy_reviewed"].as_bool();
    out.ambition_checked = v["ambition_checked"].as_bool();
    out.deadline_told = v["deadline_told"].as_bool();
    out.scout_told = static_cast<int>(v["scout_told"].as_int());
    out.reveal_year = static_cast<int>(v["reveal_year"].as_int());
    out.observer = v["observer"].as_bool(); // a save from before: the plugin sets it again from the career's mode
    // 1.2.3: names and stories a save took with the game's text markup in them
    for (Team &t : out.teams)
        t.name = clean_markup(t.name);
    for (auto &[id, d] : out.drivers)
        d.name = clean_markup(d.name);
    for (NewsItem &n : out.news) {
        n.title = clean_markup(n.title);
        n.body = clean_markup(n.body);
    }
    // 1.2.2 (a save from before: nothing followed, no interest kept)
    if (const json::Array *followed = v["followed"].if_array())
        for (const Value &t : *followed)
            if (out.followed.size() < 3 && !t.as_string().empty())
                out.followed.push_back(std::string(t.as_string()));
    for (auto [key, into] : {std::pair{"interest_now", &out.interest_now}, std::pair{"interest_prev", &out.interest_prev}})
        if (const json::Object *o = v[key].if_object())
            for (const auto &[t, i] : *o)
                (*into)[t] = static_cast<int>(i.as_int());
    out.interest_round = static_cast<int>(v["interest_round"].as_int(-1));
    out.interest_year = static_cast<int>(v["interest_year"].as_int());
    out.overtakes_told = static_cast<int>(v["overtakes_told"].as_int());
    if (const json::Array *told = v["track_told"].if_array())
        for (const Value &k : *told)
            out.track_told.insert(std::string(k.as_string()));
    // 1.1.0 phase 5 (a save from before it: no changes to undo, a neutral press record, principals drawn now)
    if (const json::Array *changes = v["changes"].if_array())
        for (const Value &o : *changes) {
            State::Change c;
            c.kind = std::string(o["kind"].as_string());
            c.team = std::string(o["team"].as_string());
            c.other = std::string(o["other"].as_string());
            c.seat = static_cast<int>(o["seat"].as_int());
            c.other_seat = static_cast<int>(o["other_seat"].as_int());
            c.out = std::string(o["out"].as_string());
            c.in = std::string(o["in"].as_string());
            c.out_contract = static_cast<int>(o["out_contract"].as_int());
            c.in_contract = static_cast<int>(o["in_contract"].as_int());
            c.news = static_cast<int>(o["news"].as_int());
            c.round = static_cast<int>(o["round"].as_int());
            if (const json::Array *deals = o["deals"].if_array())
                for (const Value &d : *deals)
                    c.deals.push_back({static_cast<int>(d[0].as_int()), static_cast<int>(d[1].as_int())});
            out.changes.push_back(std::move(c));
        }
    out.team_comfort = std::clamp(static_cast<int>(v["team_comfort"].as_int()), -2, 2);
    out.push_signing = v["push_signing"].as_bool();
    out.sponsor_news = static_cast<int>(v["sponsor_news"].as_int());
    out.principals_out = static_cast<int>(v["principals_out"].as_int());
    out.farewells_year = static_cast<int>(v["farewells_year"].as_int());
    if (const json::Array *outside = v["outside"].if_array())
        for (const Value &o : *outside)
            out.outside.push_back({std::string(o["driver"].as_string()), std::string(o["team"].as_string()),
                                   std::string(o["source"].as_string()), static_cast<int>(o["until"].as_int()),
                                   static_cast<int>(o["year"].as_int()), o["told"].as_bool()});
    out.academy_year = static_cast<int>(v["academy_year"].as_int());
    out.reserves_year = static_cast<int>(v["reserves_year"].as_int());
    out.awards_shown = static_cast<int>(v["awards_shown"].as_int());
    out.cover_shown = static_cast<int>(v["cover_shown"].as_int());
    load_player(out, v);
    take_old_feuds(out); // HOOK memory
    ensure_principals(out);
    // a save from before phase 6 (its teams have no reserve field): the game's own reserves to start with
    bool phase6_save = false;
    if (const json::Array *teams = v["teams"].if_array())
        for (const Value &o : *teams)
            phase6_save = phase6_save || o.contains("reserve");
    if (!phase6_save)
        ensure_reserves(out);
    // a save from before 1.1.0's market: characters, plans, deal ids and the outlets' record start now
    draw_all_traits(out);
    for (Team &t : out.teams)
        if (t.strategy.empty())
            t.strategy = pick_strategy(out, t);
    for (Deal &d : out.deals)
        if (d.id <= 0)
            d.id = out.next_deal_id++;
    out.drop_lost_deals();
    ensure_outlets(out);
    // a state saved before news had ids: number them now
    for (NewsItem &n : out.news)
        if (n.id <= 0)
            n.id = out.next_news_id++;
    load_notices(out, v["notices"]);
    st = std::move(out);
    return true;
}

// ---------------------------------------------------------------------------------------------------
// Reports for the in-game menu

std::vector<NewsItem> take_news(State &st, const Settings &s, size_t max)
{
    std::vector<NewsItem> out;
    for (NewsItem &n : st.news) {
        if (n.shown)
            continue;
        if (s.news == NewsFilter::none || (s.news == NewsFilter::official && !n.official)) {
            n.shown = true;
            continue;
        }
        if (out.size() >= max)
            break;
        n.shown = true;
        out.push_back(n);
    }
    return out;
}

std::string report_rumours(const State &st, const Settings &s)
{
    std::string out = text::h_rumours(L(s)) + "\n";
    int n = 0;
    for (auto it = st.deals.rbegin(); it != st.deals.rend() && n < 10; ++it) {
        if (it->stage == Stage::official || it->stage == Stage::collapsed || it->kind == "renewal")
            continue;
        out += "- " + driver_name(st, it->driver) + " > " + team_name(st, it->team) + " (" +
               text::stage(L(s), stage_name(it->stage == Stage::agreed ? Stage::talks : it->stage)) + ", " +
               text::outlet_name(it->source) + ")\n";
        ++n;
    }
    if (!n)
        out += text::none(L(s));
    return out;
}

std::string report_deals(const State &st, const Settings &s)
{
    std::string out = text::h_deals(L(s), st.year + 1) + "\n";
    int n = 0;
    for (const Deal &d : st.deals) {
        if (d.stage != Stage::official || d.fake)
            continue;
        out += "- " + driver_name(st, d.driver) + " > " + team_name(st, d.team) + " (" + text::kind(L(s), d.kind) +
               ", " + std::to_string(d.until) + ")\n";
        ++n;
    }
    for (const Team &t : st.teams)
        for (const std::string &who : t.seats)
            if (const Driver *d = st.driver(who))
                if (d->retiring) {
                    out += "- " + d->name + ": " + text::kind(L(s), "retirement") + "\n";
                    ++n;
                }
    if (!n)
        out += text::none(L(s));
    return out;
}

std::string report_contracts(const State &st, const Settings &s)
{
    std::string out = text::h_contracts(L(s), st.year) + "\n";
    for (const Team &t : st.teams) {
        if (!t.active)
            continue;
        out += t.name + ": ";
        for (int k = 0; k < 2; ++k) {
            const Driver *d = st.driver(t.seats[static_cast<size_t>(k)]);
            if (k)
                out += ", ";
            if (!d) {
                out += text::free_seat(L(s));
                continue;
            }
            out += driver_name(st, d->id);
            if (d->id == st.player)
                continue;
            out += " (" + (d->retiring ? text::kind(L(s), "retirement") : std::to_string(d->contract)) +
                   (d->salary > 0 ? ", " + text::salary_short(L(s), d->salary) : std::string()) + ")";
        }
        out += "\n";
    }
    return out;
}

std::string report_grid(const State &st, const Settings &s)
{
    auto g = projected_grid(st, s);
    std::string out = text::h_grid(L(s), st.year + 1, st.finalised) + "\n";
    for (const Team &t : st.teams) {
        if (!t.active)
            continue;
        auto &pair = g[t.id];
        out += t.name + ": " + (pair[0].empty() ? text::unknown_seat(L(s)) : driver_name(st, pair[0])) + " / " +
               (pair[1].empty() ? text::unknown_seat(L(s)) : driver_name(st, pair[1])) + "\n";
    }
    return out;
}

std::string report_history(const State &st, const Settings &s)
{
    std::string out = text::h_history(L(s)) + "\n";
    int n = 0;
    for (auto it = st.history.rbegin(); it != st.history.rend() && n < 12; ++it) {
        if (it->kind == "renewal")
            continue;
        if (it->from.empty() && it->to.empty()) {
            out += std::to_string(it->year) + " - " + driver_name(st, it->driver) + " (" + text::kind(L(s), it->kind) + ")\n";
            ++n;
            continue;
        }
        out += std::to_string(it->year) + " - " + driver_name(st, it->driver) + ": " +
               (it->from.empty() ? std::string("-") : team_name(st, it->from)) + " > " +
               (it->to.empty() ? std::string("-") : team_name(st, it->to)) + " (" + text::kind(L(s), it->kind) + ")\n";
        ++n;
    }
    if (!n)
        out += text::none(L(s));
    return out;
}

// 1.1.3 (15 Nov): banner_news is how far the news were looked through; only an item actually handed to the banner is
// marked shown. A breaking item that doesn't fit this time stops the look-through, so it comes next time (it was
// marked as seen before, and a deal taken back later wasn't told as off).
std::vector<NewsItem> take_breaking(State &st, size_t max)
{
    std::vector<NewsItem> out;
    for (NewsItem &n : st.news) {
        if (n.id <= st.banner_news)
            continue;
        bool breaking = n.official && (n.kind == "official" || n.kind == "retirement" || n.kind == "sacking" ||
                                       n.kind == "standin" || n.kind == "staff" || n.kind == "clause" ||
                                       n.kind == "press" || n.kind == "talents" || n.kind == "f2" || n.kind == "deadline" ||
                                       n.kind == "media" || n.kind == "swap" || n.kind == "principal" || n.kind == "farewell");
        breaking = breaking && n.body.find('\n') == std::string::npos;
        if (breaking && out.size() >= max)
            break;
        st.banner_news = n.id;
        if (breaking) {
            n.shown = true;
            out.push_back(n);
        }
    }
    return out;
}

int unread(const State &st)
{
    int n = 0;
    for (const NewsItem &item : st.news)
        if (item.id > st.seen_news)
            ++n;
    return n;
}

void mark_seen(State &st) { st.seen_news = st.next_news_id - 1; }

void season_preview(State &st, const Settings &s)
{
    if (st.talents_year != st.year) {
        Rng tr(mix(st.seed, 0x7a1e47ull ^ static_cast<uint64_t>(st.year))); // its own stream: callers may hold the state's
        make_talents(st, s, tr);
    }
    if (st.preview_year == st.year)
        return;
    st.preview_year = st.year;
    std::vector<std::string> names;
    for (const Team &t : st.teams)
        for (const std::string &who : t.seats)
            if (const Driver *d = st.driver(who))
                if (d->id != st.player && d->contract <= st.year && d->kind != "player")
                    names.push_back(d->name + " (" + t.name + ")");
    std::string list;
    for (size_t i = 0; i < names.size(); ++i)
        list += (i ? ", " : "") + names[i];
    // the teams' plans: who goes for the title, who rebuilds
    std::map<std::string, std::string> plans;
    for (const Team &t : st.teams)
        if (t.active && !st.real && s.strategies)
            plans[t.strategy] += (plans[t.strategy].empty() ? "" : ", ") + t.name;
    add_news(st, st.round, "preseason",
                 [&](text::Lang l) { return std::string(text::t_preseason(l, st.year)); },
                 [&](text::Lang l) {
                     std::string b = text::preseason(l, st.year, static_cast<int>(names.size()), list);
                     for (const char *k : {"title", "contend", "rebuild", "youth", "survival"})
                         if (!plans[k].empty())
                             b += "\n" + text::strategy_name(l, k) + ": " + plans[k];
                     return b;
                 }, true);
}

void refresh_mails(State &st, const Settings &shown)
{
    const GameWords game(st, shown); // the inbox is the game's
    const Settings &s = game.settings;
    text::Lang l = L(s);
    const Driver *me = st.observer || st.real ? nullptr : st.driver(st.player);
    std::string me_name = "[PLAYER_NAME_FIR]";
    {
        std::string subject = text::mail_preview_subject(l, st.round + 1), lead;
        int lead_news = 0;
        if (me && !st.finalised)
            for (const Suitor &x : player_suitors(st, s)) {
                const Team *t = st.team(x.team);
                if (x.status != "keen" || x.interest < 60 || !t || t->tp_name.empty() || x.team == st.player_team)
                    continue;
                int at = st.year * 100 + st.round;
                auto it = st.letters.find(x.team);
                if (it != st.letters.end() && it->second / 100 == st.year && it->second != at)
                    continue;
                st.letters[x.team] = at;
                subject = text::mail_letter_subject(l, t->name);
                lead = text::mail_letter(l, static_cast<int>(hash_str(x.team) % 97) + st.year, me_name, t->name, t->tp_name,
                                         x.seat_open, st.year + 1);
                break;
            }
        if (me && lead.empty())
            for (const NewsItem &item : st.news)
                if (item.year == st.year && item.round == st.round && item.driver == st.player &&
                    (item.kind == "rumour" || item.kind == "talks" || item.kind == "player")) {
                    subject = text::mail_rumour_subject(l);
                    lead = text::h_mail_about_you(l) + "\n" + item.title + "\n" + item.body;
                    lead_news = item.id;
                    break;
                }
        std::string body = lead.empty() ? text::mail_intro(l) + "\n\n" : lead + "\n\n" + text::h_mail_more(l) + "\n\n";
        int n = 0;
        for (const NewsItem &item : st.news)
            if (item.year == st.year && item.round == st.round && item.kind != "grid" && item.id != lead_news &&
                n < (lead.empty() ? 6 : 3)) {
                body += "• " + item.title + "\n" + item.body + "\n\n";
                ++n;
            }
        if (!n)
            body += text::mail_quiet(l) + "\n\n";
        body += text::mail_sign(l);
        st.mail_preview = {subject, body};
    }
    // the radar: talks, the driver stock, pressure, contracts running out
    {
        std::string body;
        int n = 0;
        for (auto it = st.deals.rbegin(); it != st.deals.rend() && n < 5; ++it) {
            if (it->stage == Stage::official || it->stage == Stage::collapsed || it->kind == "renewal")
                continue;
            body += (n ? "" : text::h_negotiations(l) + "\n") + std::string("• ") + driver_name(st, it->driver) + " > " +
                    team_name(st, it->team) + " (" +
                    text::stage(l, stage_name(it->stage == Stage::agreed ? Stage::talks : it->stage)) + ")\n";
            ++n;
        }
        // 1.1.0 phase 5: deadline day and the seats still open, the dominoes
        if (int dl = s.deadline && !st.real && !st.finalised ? deadline_races_left(st) : 0) {
            std::string open;
            for (const auto &[team, pair] : projected_grid(st, s))
                if (const Team *t = st.team(team); t && t->active && (pair[0].empty() || pair[1].empty()))
                    open += (open.empty() ? "" : ", ") + t->name;
            body += (body.empty() ? "" : "\n") + text::h_deadline(l, dl) + "\n" + text::mail_open_seats(l, open) + "\n";
        }
        {
            int shown = 0;
            for (const std::vector<int> &chain : transfer_chains(st)) {
                if (chain.size() < 2 || shown >= 2)
                    continue;
                std::string line;
                for (int id : chain)
                    if (const Deal *d = deal_with_id(st, id))
                        line += (line.empty() ? "" : "  |  ") + driver_name(st, d->driver) + " > " + team_name(st, d->team);
                body += (shown ? "" : (body.empty() ? "" : "\n") + text::h_mail_chains(l) + "\n") + std::string("• ") + line + "\n";
                ++shown;
            }
        }
        std::vector<const Driver *> grid;
        for (const Team &t : st.teams)
            for (const std::string &who : t.seats)
                if (const Driver *d = st.driver(who))
                    if (d->id != st.player)
                        grid.push_back(d);
        std::sort(grid.begin(), grid.end(), [](const Driver *a, const Driver *b) { return a->trend > b->trend; });
        auto movers = [&](bool up) {
            std::string out;
            int k = 0;
            for (size_t i = 0; i < grid.size() && k < 3; ++i) {
                const Driver *d = up ? grid[i] : grid[grid.size() - 1 - i];
                if (up ? d->trend < 0.05f : d->trend > -0.05f)
                    break;
                char delta[32];
                std::snprintf(delta, sizeof delta, " (%+.1f)", d->trend);
                out += (k ? ", " : "") + d->name + delta;
                ++k;
            }
            return out;
        };
        std::string up = movers(true), down = movers(false);
        if (!up.empty() || !down.empty()) {
            body += (body.empty() ? "" : "\n") + text::h_stock(l) + "\n";
            if (!up.empty())
                body += text::h_up(l) + ": " + up + "\n";
            if (!down.empty())
                body += text::h_down(l) + ": " + down + "\n";
        }
        std::string pressured, expiring;
        int expiring_n = 0;
        for (const Driver *d : grid) {
            if (d->pressured)
                pressured += (pressured.empty() ? "" : ", ") + d->name;
            if (d->contract <= st.year && !d->retiring && expiring_n++ < 8)
                expiring += (expiring.empty() ? "" : ", ") + d->name;
        }
        if (!pressured.empty())
            body += "\n" + text::h_pressure(l) + "\n" + pressured + "\n";
        if (!expiring.empty())
            body += "\n" + text::h_expiring(l, st.year) + "\n" + expiring + "\n";
        // the outlet with the best record this season
        {
            int best = -1;
            float ratio = -1;
            for (int i = 0; i < static_cast<int>(st.outlets.size()); ++i) {
                const State::Outlet &o = st.outlets[static_cast<size_t>(i)];
                int seen = o.season_hits + o.season_misses;
                if (seen >= 2 && static_cast<float>(o.season_hits) / static_cast<float>(seen) > ratio) {
                    ratio = static_cast<float>(o.season_hits) / static_cast<float>(seen);
                    best = i;
                }
            }
            if (best >= 0 && ratio >= 0.5f) { // only an outlet that got most of its stories right
                const State::Outlet &o = st.outlets[static_cast<size_t>(best)];
                body += "\n" + text::h_media(l) + "\n" +
                        text::mail_media(l, text::outlet_name(best), o.season_hits, o.season_hits + o.season_misses) + "\n";
            }
        }
        if (body.empty())
            body = text::mail_quiet(l) + "\n";
        std::string own;
        if (me && !st.player_team.empty())
            for (const NewsItem &item : st.news)
                if (item.year == st.year && item.round == st.round && item.kind == "official" && item.driver != st.player &&
                    (item.to == st.player_team || item.from == st.player_team))
                    own += "• " + item.title + "\n" + item.body + "\n";
        if (own.empty())
            st.mail_radar = {text::mail_radar_subject(l), text::mail_intro(l) + "\n\n" + body + "\n" + text::mail_sign(l)};
        else
            st.mail_radar = {text::mail_team_subject(l), text::h_mail_your_team(l) + "\n" + own + "\n" + text::mail_intro(l) +
                                                             "\n\n" + body + "\n" + text::mail_sign(l)};
    }
    // the grid: final once the season is settled, else the projection
    {
        std::string body = report_grid(st, s) + "\n";
        int n = 0;
        for (const Move &m : st.history)
            if (m.year == st.year && m.kind != "renewal" && n < 14) {
                body += (n ? "" : text::h_moves(l, st.year) + "\n") + std::string("• ") + driver_name(st, m.driver) +
                        ": " + (m.from.empty() ? "-" : team_name(st, m.from)) + " > " +
                        (m.to.empty() ? "-" : team_name(st, m.to)) + " (" + text::kind(l, m.kind) + ")\n";
                ++n;
            }
        // the season's awards and farewells, once it's over
        if (st.finalised) {
            std::string awards;
            for (const State::Award &a : st.awards)
                if (a.year == st.year)
                    awards += "• " + text::award_title(l, a.key) + ": " +
                              (a.who == st.player && !text::game_draws(a.name) ? driver_name(st, a.who) : a.name) + "\n";
            if (!awards.empty())
                body += "\n" + text::h_awards(l, st.year) + "\n" + awards;
            std::string bye;
            for (const Move &m : st.history)
                if (m.year == st.year && m.kind == "retirement")
                    if (const Driver *d = st.driver(m.driver)) {
                        CareerTotals c = career_totals(st, *d);
                        bye += (bye.empty() ? "" : ", ") + text::tribute(l, d->name, c.seasons, c.wins);
                    }
            if (!bye.empty())
                body += "\n" + text::h_mail_farewells(l) + "\n" + bye + "\n";
        }
        if (me && me->starts > 0) {
            int place = 1;
            for (const auto &[id, d] : st.drivers)
                if (id != me->id && d.starts > 0 &&
                    (d.points > me->points || (d.points == me->points && d.wins > me->wins)))
                    ++place;
            float from = 0;
            for (float v : me->values)
                if (v > 0) {
                    from = v;
                    break;
                }
            body = text::mail_season(l, place, me->points, me->wins, me->podiums, from, driver_value(*me), me->contract, st.year) +
                   "\n" + body;
            st.mail_grid = {text::mail_season_subject(l, st.year + 1), body + "\n" + text::mail_sign(l)};
        } else {
            st.mail_grid = {text::mail_grid_subject(l, st.year + 1), body + "\n" + text::mail_sign(l)};
        }
    }
}

std::string report_news(const State &st, const Settings &s)
{
    std::string out = text::h_news(L(s)) + "\n";
    int n = 0;
    for (auto it = st.news.rbegin(); it != st.news.rend() && n < 12; ++it, ++n) {
        std::string body = it->body.substr(0, it->body.find('\n'));
        out += std::string(it->id > st.seen_news ? "• " : "  ") + std::to_string(it->year) + " R" +
               std::to_string(it->round) + "  " + it->title + ": " + body + "\n";
    }
    if (!n)
        out += text::none(L(s));
    return out;
}

std::string report_stock(const State &st, const Settings &s)
{
    std::vector<const Driver *> grid;
    for (const Team &t : st.teams)
        for (const std::string &who : t.seats)
            if (const Driver *d = st.driver(who))
                if (d->id != st.player)
                    grid.push_back(d);
    std::sort(grid.begin(), grid.end(), [](const Driver *a, const Driver *b) { return value(*a) > value(*b); });
    std::string out = text::h_stock(L(s)) + "\n";
    for (const Driver *d : grid) {
        char line[160];
        std::snprintf(line, sizeof line, "%s  %.1f  (%+.1f)%s\n", d->name.c_str(), value(*d), d->trend,
                      d->pressured ? "  !" : "");
        out += line;
    }
    return out;
}

// ---------------------------------------------------------------------------------------------------
// 1.1.0 phase 3: personality, strategies, the outlets' record, deadline day, the scout and racing numbers

const char *strategy_label(const std::string &strategy)
{
    if (strategy == "title")
        return "TITLE PUSH";
    if (strategy == "rebuild")
        return "REBUILD";
    if (strategy == "youth")
        return "YOUTH";
    if (strategy == "survival")
        return "SURVIVAL";
    return "CONTENDER";
}

float appeal(const State &st, const Driver &d, const Team &t)
{
    return appeal_with(st, d, t, d.ambition < 0 ? 0.5f : d.ambition, d.loyalty < 0 ? 0.5f : d.loyalty, d.money < 0 ? 0.4f : d.money);
}

namespace {
float appeal_with(const State &st, const Driver &d, const Team &t, float amb, float loy, float mon)
{
    // ambition looks at the car, everyone at the brand, the money-minded at the budget
    const Tuning &k = tuning();
    float wp = k.appeal_car_base + k.appeal_car_ambition * amb, wb = k.appeal_brand, wm = k.appeal_money_base + k.appeal_money_greed * mon;
    float money_level = clampf(t.budget * 0.8f, 40.0f, 100.0f);
    float a = (wp * t.performance + wb * t.prestige + wm * money_level) / (wp + wb + wm);
    if (d.team == t.id)
        a += k.appeal_home * loy; // home
    if (in_academy(t, d))
        a += k.appeal_academy * loy; // the family that raised him (or its partner team)
    if (t.junior && d.age(st.year + 1) > 22)
        a -= k.appeal_junior_step_back * amb; // a second team is a step back for an established driver
    return a;
}
} // namespace

int outlet_rating(const State &st, int outlet)
{
    if (outlet < 0 || outlet >= text::kOutlets)
        return 1;
    int base = text::outlet_reliability(outlet);
    if (outlet >= static_cast<int>(st.outlets.size()))
        return base;
    const State::Outlet &o = st.outlets[static_cast<size_t>(outlet)];
    // the reputation it started with counts as four stories; every story since moves it
    float prior = static_cast<float>(base - 1) / 4.0f;
    float rate = (static_cast<float>(o.hits) + 4.0f * prior) / (static_cast<float>(o.hits + o.misses) + 4.0f);
    return std::clamp(static_cast<int>(std::lround(1.0f + 4.0f * rate)), 1, 5);
}

int deadline_races_left(const State &st)
{
    if (st.real || st.finalised || st.rounds < 8 || st.round < 1)
        return 0;
    int left = st.rounds - st.round;
    return left >= 1 && left <= 2 ? left : 0;
}

std::vector<ScoutPick> scout(const State &st, const Settings &s, const std::string &team, size_t max)
{
    std::vector<ScoutPick> out;
    const std::string id = team.empty() ? st.player_team : team;
    Team own;
    const Team *t = st.team(id);
    std::string mate;
    if (t) {
        for (const std::string &who : t->seats)
            if (!who.empty() && who != st.player)
                mate = who;
    } else {
        // My Team: the player's own team, at the level his results suggest
        own.id = "#own";
        own.name = "My Team";
        own.prestige = 62;
        own.budget = 85;
        float level = 70;
        if (const Driver *me = st.driver(st.player); me && me->starts > 0) {
            int ahead = 0;
            for (const auto &[x, d] : st.drivers)
                if (d.starts > 0 && d.points > me->points)
                    ++ahead;
            level = clampf(92.0f - static_cast<float>(ahead) * 1.6f, 55.0f, 92.0f);
        }
        own.performance = level;
        own.strategy = level >= 85 ? "title" : level < 66 ? "rebuild" : "contend";
        t = &own;
        if (!st.protected_ids.empty())
            mate = *st.protected_ids.begin();
    }
    Rng r(mix(mix(st.seed, hash_str(t->id)), static_cast<uint64_t>(st.year * 100 + st.round)));
    std::set<std::string> top_f2;
    for (size_t i = 0; i < st.f2_table.size() && i < 8; ++i)
        top_f2.insert(st.f2_table[i]);
    for (const auto &[did, d] : st.drivers) {
        if (!eligible(d, st, s) || did == mate || d.team == t->id || d.kind == "legend")
            continue;
        bool free = d.team.empty();
        if (!free && d.contract > st.year && !d.wants_out)
            continue; // under contract next season
        bool f2 = free && d.kind == "f2";
        if (f2 && !top_f2.count(did) && d.potential() < 80)
            continue;
        if (free && !f2 && d.kind != "reserve" && value(d) < 70)
            continue;
        ScoutPick p;
        p.driver = did;
        p.status = !free ? "expiring" : f2 ? "f2" : "free";
        p.fit = seat_score(st, s, *t, d, mate, r);
        bool rookie = d.kind == "f2" || d.kind == "reserve" || d.kind == "pool";
        float iv = interest(st, d, *t, s);
        p.interest = rookie || free ? 2 : iv >= 2.0f ? 2 : iv >= -6.0f ? 1 : 0;
        out.push_back(p);
    }
    std::sort(out.begin(), out.end(), [](const ScoutPick &a, const ScoutPick &b) { return a.fit > b.fit; });
    if (out.size() > max)
        out.resize(max);
    return out;
}

std::vector<NumberWish> talent_numbers(const State &st)
{
    std::set<int> taken;
    for (const auto &[id, d] : st.drivers)
        if (d.number > 0)
            taken.insert(d.number);
    std::vector<NumberWish> out;
    for (const auto &[id, d] : st.drivers) {
        if (!d.regen || d.team.empty() || d.retired || d.number != 0 || d.number_tries >= 6)
            continue;
        // a number of his own: drawn from his name, never 1 (the champion's) or 17 (retired by F1)
        Rng r(mix(st.seed, hash_str(d.id + d.name) ^ 0x4e554dull));
        NumberWish w;
        w.driver = id;
        std::set<int> seen;
        while (w.numbers.size() < 8) {
            int n = r.range(2, 99);
            if (n == 17 || taken.count(n) || !seen.insert(n).second)
                continue;
            w.numbers.push_back(n);
        }
        // the numbers the game already refused go to the back
        std::rotate(w.numbers.begin(), w.numbers.begin() + std::min<size_t>(static_cast<size_t>(d.number_tries), w.numbers.size()),
                    w.numbers.end());
        out.push_back(std::move(w));
    }
    return out;
}

void number_result(State &st, const std::string &driver, int number, bool ok)
{
    Driver *d = st.driver(driver);
    if (!d || d->number != 0)
        return;
    if (!ok) {
        if (++d->number_tries >= 6)
            d->number = -1; // the game keeps his own number
        return;
    }
    d->number = number;
    std::string name = d->name, team = team_name(st, d->team);
    add_news(st, st.round, "number", [&](text::Lang l) { return text::h_number(l, name, number); },
             [&](text::Lang l) { return text::number_line(l, name, team, number); }, false);
}

bool on_the_market(const State &st, const Settings &s, const std::string &id)
{
    const Driver *d = st.driver(id);
    return d && eligible(*d, st, s);
}

static bool sim_racer(std::string_view id)
{
    static const std::set<std::string_view> racers{"brendon_leigh", "david_tonizza", "jarno_opmeer", "lucas_blakeley", "frederik_rasmussen"};
    return racers.count(id) > 0;
}

bool left_out(const Driver &d, const State &st, const Settings &s)
{
    if (d.kind == "legend")
        return !s.legends;
    if (s.esports || !d.team.empty() || !sim_racer(d.id) || d.id == st.player || d.id == st.own_mate || st.shielded(d.id))
        return false;
    return std::none_of(st.deals.begin(), st.deals.end(), [&](const Deal &x) {
        return x.driver == d.id && x.stage == Stage::official && !x.fake && x.year > st.year;
    });
}

int drop_left_out(State &st, const Settings &s)
{
    if (s.esports)
        return 0;
    std::set<std::string> out;
    for (const auto &[id, d] : st.drivers)
        if (sim_racer(id) && !d.retired && left_out(d, st, s))
            out.insert(id);
    int dropped = 0;
    for (Team &t : st.teams)
        if (out.count(t.reserve)) {
            t.reserve.clear();
            ++dropped;
        }
    for (Deal &x : st.deals)
        if (out.count(x.driver) && x.stage != Stage::official && x.stage != Stage::collapsed) {
            x.stage = Stage::collapsed;
            ++dropped;
        }
    return dropped;
}

static bool icon(std::string_view id)
{
    static const std::set<std::string_view> icons{
        "alain_prost", "nigel_mansell", "james_hunt", "ayrton_senna", "micheal_schumacher", "michael_schumacher", "jenson_button",
        "david_coulthard", "felipe_massa", "mark_webber", "mika_hakkinen", "rubens_barrichello", "damon_hill", "jacques_villeneuve",
        "ralf_schumacher", "nico_rosberg", "montoya", "juan_pablo-montoya"};
    return icons.count(id) > 0;
}

bool past_driver(std::string_view id)
{
    // More Driver Models' free agents who last raced in F1 in 2021 or before, or retired for good
    static const std::set<std::string_view> past{
        "kimi_raikkonen", "sebastian_vettel", "kamui_kobayashi", "pastor_maldonado", "esteban_gutierrez", "rio_haryanto",
        "felipe_nasr", "jolyon_palmer", "pascal_wehrlein", "marcus_ericsson", "brendon_hartley", "sergey_sirotkin",
        "stoffel_vandoorne", "robert_kubica", "daniil_kvyat", "romain_grosjean", "antonio_giovinazzi", "nikita_mazepin",
        "roberto_merhi", "jack_aitken", "anthoine_hubert"};
    return icon(id) || past.count(id) > 0;
}

int adopt_game_drivers(State &st, const std::vector<GameDriver> &list)
{
    int added = 0;
    for (const GameDriver &g : list) {
        if (g.id.empty() || g.id == st.player)
            continue;
        if (Driver *d = st.driver(g.id)) {
            // a market saved before he counted as a driver of the past; not one who races or has raced in this career,
            // who is a driver like any other (the player put him there)
            const bool races = !d->team.empty() || st.shielded(g.id) || g.id == st.own_mate;
            if (g.legend && (d->kind == "pool" || d->kind == "reserve") && !races && d->starts == 0 && d->c_starts == 0 && d->last_raced == 0)
                d->kind = "legend";
            else if (races && d->kind == "legend" && g.legend && !icon(g.id))
                d->kind = g.kind;
            // a driver found on the grid before his statistics could be read: the game's ratings now
            if (g.rated && !d->ratings_seen && d->kind == "f1" && d->id.rfind("stat_", 0) != 0 && d->pace == 70 && d->racecraft == 70) {
                d->pace = g.pace;
                d->racecraft = g.racecraft;
                d->awareness = g.awareness;
                d->experience = g.experience;
                d->pace_peak = std::max(g.pace_peak, g.pace);
                d->racecraft_peak = std::max(g.racecraft_peak, g.racecraft);
                d->awareness_peak = std::max(g.awareness_peak, g.awareness);
                d->experience_peak = std::max(g.experience_peak, g.experience);
                d->ratings_seen = true;
            }
            continue;
        }
        Driver d;
        d.id = g.id;
        d.name = g.name.empty() ? g.id : g.name;
        d.nat = g.nat;
        d.initials = g.initials;
        d.stat = g.stat;
        d.kind = g.legend && (icon(g.id) || (!st.shielded(g.id) && g.id != st.own_mate)) ? "legend" : g.kind;
        // the game's placeholder birth year (1900): an age that fits a driver on the market
        Rng r(mix(st.seed, hash_str(g.id) ^ 0xb0a7ull));
        d.born = g.born > 1940 ? g.born : st.year - (g.kind == "f2" ? r.range(19, 23) : r.range(26, 33));
        if (g.rated) {
            d.pace = g.pace;
            d.racecraft = g.racecraft;
            d.awareness = g.awareness;
            d.experience = g.experience;
            d.pace_peak = std::max(g.pace_peak, g.pace);
            d.racecraft_peak = std::max(g.racecraft_peak, g.racecraft);
            d.awareness_peak = std::max(g.awareness_peak, g.awareness);
            d.experience_peak = std::max(g.experience_peak, g.experience);
        } else {
            // nothing to go on: a level below the grid's, like the game's own fillers
            float base = g.kind == "f2" ? 63.0f : 66.0f;
            d.pace = base + static_cast<float>(r.uniform() * 6.0);
            d.racecraft = base + static_cast<float>(r.uniform() * 6.0);
            d.awareness = base + static_cast<float>(r.uniform() * 6.0);
            d.experience = g.kind == "f2" ? 35.0f : 60.0f;
            d.pace_peak = d.pace + 4;
            d.racecraft_peak = d.racecraft + 4;
            d.awareness_peak = d.awareness + 4;
            d.experience_peak = 80;
        }
        d.seasons = g.kind == "f2" ? 0 : 1;
        draw_traits(st.seed, st.year, d);
        st.drivers.emplace(d.id, std::move(d));
        ++added;
    }
    return added;
}

const Deal *deal_with_id(const State &st, int id)
{
    for (const Deal &d : st.deals)
        if (d.id == id)
            return &d;
    return nullptr;
}

std::vector<std::vector<int>> transfer_chains(const State &st)
{
    std::set<int> live;
    for (const Deal &d : st.deals)
        if (!d.fake && d.stage != Stage::collapsed && d.id > 0)
            live.insert(d.id);
    std::map<int, std::vector<int>> next; // a deal -> the deals whose seat it opened
    for (const Deal &d : st.deals)
        if (live.count(d.id) && d.chain > 0 && live.count(d.chain))
            next[d.chain].push_back(d.id);
    std::vector<std::vector<int>> out;
    for (const Deal &d : st.deals) {
        if (!live.count(d.id) || (d.chain > 0 && live.count(d.chain)) || !next.count(d.id))
            continue; // only the first domino of a chain starts one
        std::vector<int> chain{d.id};
        std::set<int> seen{d.id};
        int at = d.id;
        while (next.count(at)) {
            int n = next[at].front();
            if (!seen.insert(n).second)
                break;
            chain.push_back(n);
            at = n;
        }
        out.push_back(std::move(chain));
    }
    return out;
}

float driver_value(const Driver &d) { return value(d); }

int team_rank(const State &st, const std::string &team)
{
    const Team *t = st.team(team);
    return t ? rank_of(st, *t) : static_cast<int>(st.teams.size());
}

const State::Press *press_pending(const State &st) { return st.press ? &*st.press : nullptr; }

bool answer_press(State &st, const Settings &s, int choice)
{
    if (!st.press || choice < 0 || choice >= static_cast<int>(st.press->answers.size()))
        return false;
    State::Press p = *st.press;
    st.press.reset();
    Driver *me = st.driver(st.player);
    Driver *about = st.driver(p.subject);
    if (p.topic == "future") {
        st.player_loyalty = std::clamp(st.player_loyalty + (choice == 0 ? 1 : choice == 1 ? -1 : 0), -2, 2);
        if (choice == 0)
            gave_word(st, s, "stay"); // HOOK boss
    } else if (p.topic == "mate") {
        if (choice == 1 && me && about) {
            stir(st, me->id, about->id, "press"); // HOOK memory
            if (about->contract > st.year && !tied(st, about->id)) // HOOK renew
                about->wants_out = true; // he won't stay after that
        }
    } else if (p.topic == "wish") {
        st.teammate_wish = p.options[static_cast<size_t>(choice)];
        asked_for(st, s, "mate", st.teammate_wish); // HOOK boss
    } else if (p.topic == "deadline") {
        // 0 happy with the line-up, 1 wants reinforcements (his team hunts a proven driver; the bosses notice), 2 no comment
        if (choice == 0)
            press_heard(st, s, 1, "press_happy"); // HOOK boss: 6 of trust; team_comfort as before without a boss
        if (choice == 1) {
            st.push_signing = true;
            press_heard(st, s, -1, "press_push"); // HOOK boss
            asked_for(st, s, "signing", "");      // HOOK boss
        }
    } else if (p.topic == "rival") {
        // 0 bring it on, 1 his team must answer (reinforcements), 2 not his business
        if (choice == 1) {
            st.push_signing = true;
            asked_for(st, s, "signing", ""); // HOOK boss
        }
        if (choice == 0)
            press_heard(st, s, 1, "press_brave"); // HOOK boss
    } else if (p.topic == "renewal") {
        // 0 close to a deal, 1 weighing offers, 2 talking to the team
        if (choice == 0) {
            st.player_loyalty = std::clamp(st.player_loyalty + 1, -2, 2);
            press_heard(st, s, 1, "press_renew"); // HOOK boss
            gave_word(st, s, "renew");            // HOOK boss
        } else if (choice == 1) {
            st.player_loyalty = std::clamp(st.player_loyalty - 1, -2, 2);
            press_heard(st, s, -1, "press_open"); // HOOK boss
        }
    } else if (p.topic == "awards") {
        // 0 well deserved, 1 overrated (a feud), 2 next year is mine
        if (choice == 1 && me && about && about != me)
            stir(st, me->id, about->id, "press"); // HOOK memory
    } else if (p.topic == "promise") { // HOOK memory
        answer_promise(st, s, p, choice);
    } else if (p.topic == "leaving") {
        // 0 yes (his team would rather have heard it from him), 1 no (and one day it will be known), 2 not today
        if (choice == 0) {
            press_heard(st, s, -1, "said_leaving");
            for (const char *kind : {"stay", "renew"}) // he takes back what he had said, to their face: no grudge later
                settle_promises(st, kind, st.player_team, false);
        }
        else if (choice == 1)
            gave_word(st, s, "stay");
    } else if (choice == 1 && me && about) {
        stir(st, me->id, about->id, "press"); // HOOK memory
    }
    std::string about_name = about ? about->name : p.subject;
    auto reply = [&](text::Lang l) {
        if (p.topic == "future")
            return text::r_future(l, choice, p.id, team_name(st, st.player_team));
        if (p.topic == "mate")
            return text::r_mate(l, choice, p.id, about_name);
        if (p.topic == "wish")
            return text::r_wish(l, p.id, driver_name(st, st.teammate_wish));
        if (p.topic == "deadline")
            return text::r_deadline(l, choice, team_name(st, st.player_team));
        if (p.topic == "rival")
            return text::r_rival(l, choice, about_name);
        if (p.topic == "renewal")
            return text::r_renewal(l, choice, p.id, team_name(st, st.player_team));
        if (p.topic == "awards")
            return text::r_award(l, choice, about_name);
        if (p.topic == "promise") // HOOK memory
            return text::r_promise(l, choice, p.id, team_name(st, st.player_team));
        if (p.topic == "leaving")
            return text::r_leaving(l, choice, p.id, p.options.empty() ? std::string() : team_name(st, p.options[0]), team_name(st, st.player_team));
        return text::r_signing(l, choice, p.id, about_name);
    };
    add_news(st, st.round, "press_reply", [&](text::Lang l) { return text::h_press(l, p.id, p.topic, about_name, true); }, reply, false);
    return true;
}

std::vector<std::pair<std::string, std::string>> name_overrides(const State &st)
{
    std::vector<std::pair<std::string, std::string>> out;
    for (const auto &[id, d] : st.drivers)
        if (d.regen && d.name_keys.size() == 2 && !d.alias_first.empty()) {
            out.push_back({d.name_keys[0], d.alias_first});
            out.push_back({d.name_keys[1], d.alias_last});
        }
    return out;
}

std::vector<RatingChange> talent_ratings(const State &st)
{
    std::vector<RatingChange> out;
    // only the talents with an F1 seat: a reserve has no row in the career's statistics table until he races
    for (const auto &[id, d] : st.drivers)
        if (d.regen && !d.retired && !d.team.empty())
            out.push_back({d.id, d.experience, d.racecraft, d.awareness, d.pace});
    return out;
}

std::string report_f2(const State &st, const Settings &s)
{
    std::string out = text::h_f2(L(s), st.year) + "\n";
    if (st.f2_table.empty()) {
        // before half distance: the field by level
        std::vector<const Driver *> field;
        for (const auto &[id, d] : st.drivers)
            if (d.team.empty() && !d.retired && d.kind == "f2" && d.age(st.year) <= 27)
                field.push_back(&d);
        std::sort(field.begin(), field.end(), [](const Driver *a, const Driver *b) { return a->potential() > b->potential(); });
        for (size_t i = 0; i < field.size() && i < 12; ++i) {
            char line[160];
            std::snprintf(line, sizeof line, "- %s (%d)%s  %.0f / %.0f\n", field[i]->name.c_str(), field[i]->age(st.year),
                          field[i]->regen ? " *" : "", field[i]->overall(), field[i]->potential());
            out += line;
        }
        return out;
    }
    for (size_t i = 0; i < st.f2_table.size() && i < 12; ++i)
        if (const Driver *d = st.driver(st.f2_table[i])) {
            char line[160];
            std::snprintf(line, sizeof line, "%zu. %s (%d)%s\n", i + 1, d->name.c_str(), d->age(st.year), d->regen ? " *" : "");
            out += line;
        }
    return out;
}

std::string report_staff(const State &st, const Settings &s)
{
    std::string out = text::h_staff(L(s)) + "\n";
    for (const Team &t : st.teams) {
        char line[200];
        std::snprintf(line, sizeof line, "%s: %s (%.0f)\n", t.name.c_str(), t.td_name.c_str(), t.td_rating);
        out += line;
    }
    return out;
}

std::string trajectory(const State &st, const std::string &driver)
{
    std::vector<std::string> steps;
    for (const Move &m : st.history) {
        if (m.driver != driver || m.to.empty() || m.kind == "renewal" || m.kind == "replaced")
            continue;
        bool now = m.kind == "promoted" || m.kind == "demoted"; // a move made during that season
        steps.push_back(team_name(st, m.to) + " " + std::to_string(now ? m.year : m.year + 1));
    }
    std::string out;
    size_t from = steps.size() > 4 ? steps.size() - 4 : 0;
    for (size_t i = from; i < steps.size(); ++i)
        out += (out.empty() ? "" : ", ") + steps[i];
    return out;
}

std::string report_driver_market(const State &st, const Settings &s)
{
    std::vector<const Driver *> free;
    for (const auto &[id, d] : st.drivers)
        if (d.team.empty() && !d.retired && d.kind != "player" && !st.shielded(id) && !left_out(d, st, s))
            free.push_back(&d);
    std::sort(free.begin(), free.end(), [](const Driver *a, const Driver *b) { return a->potential() > b->potential(); });
    std::string out = text::h_market(L(s)) + "\n";
    for (size_t i = 0; i < free.size() && i < 10; ++i) {
        const Driver *d = free[i];
        char line[160];
        std::snprintf(line, sizeof line, "- %s (%d) %.0f / %.0f\n", d->name.c_str(), d->age(st.year), d->overall(),
                      d->potential());
        out += line;
    }
    return out;
}

// ---------------------------------------------------------------------------------------------------
// Tuning (16 Dec): the defaults the addon always uses, and the lab's way to change them

Tuning &tuning()
{
    static Tuning t;
    return t;
}

namespace {
// Calls f(name, field, note) for every field of the tuning, in order
template <class F> void each_tuning_field(Tuning &t, F &&f)
{
    f("value_form", t.value_form, "a driver's value: overall + this x form (-1..+1)");
    f("retire_from_age", t.retire_from_age, "no age retirement before this age");
    f("retire_by_age", t.retire_by_age, "retirement chance a season from retire_from_age on, one per year (12)");
    f("retire_weak_below", t.retire_weak_below, "an overall under this retires more often");
    f("retire_weak_mult", t.retire_weak_mult, "...by this much");
    f("retire_strong_above", t.retire_strong_above, "an overall above this retires less often");
    f("retire_strong_mult", t.retire_strong_mult, "...by this much");
    f("retire_contracted_mult", t.retire_contracted_mult, "a contract beyond this season: retirement chance times this");
    f("retire_chaos_mult", t.retire_chaos_mult, "Chaos intensity: retirement chance times this");
    f("retire_max", t.retire_max, "the most a retirement chance can be");
    f("retire_no_car", t.retire_no_car, "a veteran out of contract in a car that can't win: added chance");
    f("noise_sigma", t.noise_sigma, "realistic, lively, chaos: noise in a team's choice of driver");
    f("poach_chance", t.poach_chance, "realistic, lively, chaos: chance a rival poaches a target");
    f("midseason_cap", t.midseason_cap, "realistic, lively, chaos: mid-season changes a season at most");
    f("appeal_car_base", t.appeal_car_base, "a team's appeal to a driver: weight of the car");
    f("appeal_car_ambition", t.appeal_car_ambition, "...plus this x his ambition");
    f("appeal_brand", t.appeal_brand, "weight of the brand");
    f("appeal_money_base", t.appeal_money_base, "weight of the money");
    f("appeal_money_greed", t.appeal_money_greed, "...plus this x his love of money");
    f("appeal_home", t.appeal_home, "his own team: + this x his loyalty");
    f("appeal_academy", t.appeal_academy, "the family that raised him: + this x his loyalty");
    f("appeal_junior_step_back", t.appeal_junior_step_back, "a second team, for an established driver: - this x his ambition");
}

template <class T> void set_number(T &field, const Value &v)
{
    if constexpr (std::is_same_v<T, int>)
        field = static_cast<int>(v.as_int(field));
    else
        field = static_cast<T>(v.as_double(static_cast<double>(field)));
}

std::string number_text(double v)
{
    char buf[32];
    std::snprintf(buf, sizeof buf, "%.17g", v);
    return buf;
}
} // namespace

std::vector<std::string> set_tuning(const Value &overrides)
{
    std::vector<std::string> unknown;
    const auto *obj = overrides.if_object();
    if (!obj)
        return {"(not an object)"};
    for (const auto &[key, v] : *obj) {
        if (!key.empty() && key[0] == '_')
            continue;
        bool found = false;
        each_tuning_field(tuning(), [&](const char *name, auto &field, const char *) {
            if (key != name)
                return;
            found = true;
            using T = std::decay_t<decltype(field)>;
            if constexpr (std::is_arithmetic_v<T>) {
                set_number(field, v);
            } else {
                const auto *a = v.if_array();
                if (!a || a->size() != field.size()) {
                    unknown.push_back(key + " (needs " + std::to_string(field.size()) + " numbers)");
                    return;
                }
                for (size_t i = 0; i < field.size(); ++i)
                    set_number(field[i], (*a)[i]);
            }
        });
        if (!found)
            unknown.push_back(key);
    }
    return unknown;
}

std::string tuning_template()
{
    Tuning defaults;
    std::string values, notes;
    each_tuning_field(defaults, [&](const char *name, auto &field, const char *note) {
        using T = std::decay_t<decltype(field)>;
        std::string text;
        if constexpr (std::is_arithmetic_v<T>) {
            text = number_text(static_cast<double>(field));
        } else {
            text = "[";
            for (size_t i = 0; i < field.size(); ++i)
                text += (i ? ", " : "") + number_text(static_cast<double>(field[i]));
            text += "]";
        }
        values += std::string(values.empty() ? "" : ",\n") + " \"" + name + "\": " + text;
        notes += std::string(notes.empty() ? "" : ",\n") + "  \"" + name + "\": \"" + note + "\"";
    });
    return "{\n \"_about\": {\n" + notes + "\n },\n" + values + "\n}\n";
}

} // namespace ss
