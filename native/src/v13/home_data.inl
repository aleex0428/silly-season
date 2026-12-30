// 1.3.0: builds what the Home page and the band show (home_data.hpp) from the market and the panel's data. Flow thread,
// g_lock held. It only reads the market. Included by plugin.cpp before update_overlay.
//
// The words here never need a plural or the driver's gender, which our languages would each write in several ways.

namespace home13 {
using ::v13::Status;
using ::v13::status_name;
using ::v13::status_of;
using ::v13::UiBand;
using ::v13::UiEnding;
using ::v13::UiFront;
using ::v13::UiHome;
using ::v13::UiOpenSeat;
using ::v13::UiYou;

// %1 and %2 in a translated text
std::string words(const char *text, const std::string &a = {}, const std::string &b = {})
{
    std::string out;
    for (const char *p = text; *p; ++p) {
        if (*p == '%' && (p[1] == '1' || p[1] == '2'))
            out += *++p == '1' ? a : b;
        else
            out += *p;
    }
    return out;
}

// "Carlos Sainz Jr." -> "Sainz", "Nyck de Vries" -> "de Vries", "Andrea Kimi Antonelli" -> "Antonelli"
std::string surname(const std::string &name)
{
    std::vector<std::string> parts;
    std::istringstream in(name);
    for (std::string w; in >> w;)
        parts.push_back(w);
    if (parts.empty())
        return name;
    static const std::set<std::string> suffix = {"Jr", "Jr.", "Sr", "Sr.", "II", "III", "IV"};
    while (parts.size() > 2 && suffix.count(parts.back()))
        parts.pop_back();
    size_t at = parts.size() - 1;
    while (at > 1 && parts[at - 1][0] >= 'a' && parts[at - 1][0] <= 'z')
        --at;
    std::string out = parts[at];
    for (size_t i = at + 1; i < parts.size(); ++i)
        out += " " + parts[i];
    return out;
}

// up to three capitals of a word, whole letters whatever the alphabet
std::string first_three(const std::string &word)
{
    std::string out;
    int n = 0;
    for (size_t i = 0; i < word.size() && n < 3;) {
        const unsigned char c = static_cast<unsigned char>(word[i]);
        const size_t len = c < 0x80 ? 1 : c < 0xE0 ? 2 : c < 0xF0 ? 3 : 4;
        if (len > 1 || std::isalpha(c)) {
            out += ss::text::upper(word.substr(i, len));
            ++n;
        }
        i += len;
    }
    return out;
}

// the three letters of the timing screens; a driver the game gives none: the first of his surname
std::string letters_of(const ss::State &st, const std::string &id)
{
    const ss::Driver *d = st.driver(id);
    // a talent the market made up drives with the letters of whoever's place he took: his own, when they say another name
    if (d && d->initials.size() >= 2 && (!d->regen || ss::text::upper(surname(d->name)).rfind(ss::text::upper(d->initials), 0) == 0))
        return ss::text::upper(d->initials);
    const std::string name = d ? d->name : std::string();
    if (id == st.player && !id.empty() && (!d || name.empty() || name == id || name == st.player_name || d->kind == "player"))
        return ss::text::upper(st.player_name); // a created driver: the market only knows him as "player"
    if (name.empty())
        return "SS";
    const std::string last = surname(name);
    const size_t sp = last.rfind(' '); // "de Vries": VRI
    std::string three = first_three(sp == std::string::npos ? last : last.substr(sp + 1));
    return three.empty() ? std::string("SS") : three;
}

std::string years(const ss::text::Lang &l, int from, int until)
{
    if (until <= 0)
        return {};
    return until <= from ? std::to_string(until) : ss::text::strf(tr(l, "%d to %d"), from, until);
}

struct HomeBuilder {
    const ss::State &st;
    const ss::Settings &s;
    const OverlayData &o;
    const ss::text::Lang &l;
    std::shared_ptr<const Tidy> names;

    const char *T(const char *en) const { return tr(l, en); }
    bool me(const std::string &id) const { return !st.player.empty() && id == st.player; }
    std::string name(const std::string &id) const
    {
        if (me(id))
            return st.player_name;
        const ss::Driver *d = st.driver(id);
        std::string s = d ? d->name : id;
        names->name(s);
        return s;
    }
    std::string last(const std::string &id) const { return me(id) ? st.player_name : surname(name(id)); }
    std::string team(const std::string &id) const
    {
        const ss::Team *t = st.team(id);
        std::string s = t ? t->name : id;
        names->name(s);
        return s;
    }
    uint32_t colour(const std::string &id) const
    {
        const ss::Team *t = st.team(id);
        return t ? t->colour : 0;
    }
    static bool open(const ss::Deal &d) { return d.stage != ss::Stage::official && d.stage != ss::Stage::collapsed; }
    static int closeness(Status x) { return x == Status::pending ? 3 : x == Status::negotiating ? 2 : x == Status::rumour ? 1 : 0; }

    // the driver a story is about: the market doesn't tag most retirements, whose text names him in full
    std::string about(const ss::NewsItem &n) const
    {
        if (!n.driver.empty() || n.kind != "retirement")
            return n.driver;
        const ss::Driver *found = nullptr;
        for (const auto &[id, d] : st.drivers)
            if ((d.retiring || d.retired) && !d.name.empty() && n.body_en.find(d.name) != std::string::npos && (!found || d.name.size() > found->name.size()))
                found = &d;
        return found ? found->id : std::string();
    }
    // his own team's name in My Team, or the team he drives for
    std::string player_team() const
    {
        std::string s = o.player_team;
        names->name(s);
        return s;
    }
    bool my_team() const { return o.has_player && !st.team(st.player_team); }
    // 1.4.0: where he goes next season, his own team included: the offer he accepted or signed. nullptr: not settled
    const ss::Offer *settled() const
    {
        if (ss::player_market(st))
            for (const ss::Offer &x : st.me.offers)
                if ((x.state == "accepted" || x.state == "signed") && x.own == (x.team == st.player_team) && st.team(x.team))
                    return &x;
        return nullptr;
    }
    // in one of the team's two cars now
    bool races_for(const std::string &id, const std::string &team_id) const
    {
        for (const UiTeam &t : o.teams)
            if (t.id == team_id && (t.seat[0].id == id || t.seat[1].id == id))
                return true;
        return false;
    }
    // everybody knows he goes: he retires, his team let him go, or his next team is official
    bool leaving(const std::string &id, const std::string &team_id) const
    {
        const ss::Driver *d = st.driver(id);
        if (!d)
            return false;
        if (const ss::Offer *x = me(id) ? settled() : nullptr)
            return x->team != team_id;
        for (const ss::Deal &x : st.deals)
            if (x.driver == id && x.stage == ss::Stage::official && !x.fake && x.year > st.year)
                return x.team != team_id;
        return d->retiring || d->released;
    }

    // the first season of a signing the news tells
    int first_season(const ss::NewsItem &n) const
    {
        for (const ss::Deal &d : st.deals)
            if (d.driver == n.driver && d.team == n.to && d.stage == ss::Stage::official && d.until == n.until && d.year > 0)
                return d.year;
        // no deal of the market's: a driver put in the car during the season, or before its first race
        return n.year == st.year && n.from != n.to && races_for(n.driver, n.to) ? n.year : n.year + 1;
    }
    // who leaves the seat somebody signs for: only when his exit is known and it can't be anyone else. A newcomer who is
    // in the team already took a seat nobody here remembers
    std::string replaced(const std::string &team_id, const std::string &comes) const
    {
        if (races_for(comes, team_id))
            return {};
        std::string out;
        int gone = 0;
        for (const UiTeam &now : o.teams)
            if (now.id == team_id)
                for (const UiSeat &x : now.seat)
                    if (!x.id.empty() && leaving(x.id, team_id)) {
                        out = x.id;
                        ++gone;
                    }
        return gone == 1 ? last(out) : std::string();
    }
    std::string signs(const ss::NewsItem &n) const
    {
        const bool stays = n.from == n.to;
        if (me(n.driver))
            return words(stays ? T("You stay at %1") : T("You sign for %1"), team(n.to));
        return words(stays ? T("%1 stays at %2") : T("%1 signs for %2"), last(n.driver), team(n.to));
    }

    UiFront signing(const ss::NewsItem &n) const
    {
        UiFront f;
        f.kind = UiFront::Kind::signing;
        f.status = Status::confirmed;
        f.driver_id = n.driver;
        f.letters = letters_of(st, n.driver);
        f.kicker = n.round > 0 ? ss::text::strf(T("Confirmed after Round %d"), n.round) : std::string(T("Confirmed before the first race"));
        f.title = signs(n);
        f.note = years(l, first_season(n), n.until);
        if (std::string who = replaced(n.to, n.driver); !who.empty())
            f.note2 = words(T("Takes over from %1"), who);
        f.from = colour(n.from);
        f.to = colour(n.to);
        return f;
    }

    UiFront retirement(const ss::NewsItem &n) const
    {
        const std::string id = about(n);
        UiFront f;
        f.kind = UiFront::Kind::retirement;
        f.status = Status::completed;
        f.driver_id = id;
        f.letters = letters_of(st, id);
        f.kicker = T("Leaves at the end of the season");
        f.title = me(id) ? T("Your last season") : words(T("%1 says goodbye"), last(id));
        const ss::Driver *d = st.driver(id);
        const std::string from = d && !d->team.empty() ? d->team : n.from;
        f.from = colour(from);
        if (st.team(from))
            f.note = team(from);
        if (d) {
            const ss::CareerTotals c = ss::career_totals(st, *d);
            if (c.starts > 0)
                f.note2 = ss::text::strf(T("Races: %d. Wins: %d. Podiums: %d"), c.starts, c.wins, c.podiums);
        }
        return f;
    }

    UiFront rumour(const ss::Deal &d, int odds) const
    {
        UiFront f;
        f.kind = UiFront::Kind::rumour;
        f.status = status_of(d.stage);
        f.driver_id = d.driver;
        f.letters = letters_of(st, d.driver);
        const bool you = me(d.driver);
        const std::string to = team(d.team), who = last(d.driver);
        if (d.stage == ss::Stage::rumour) {
            f.kicker = ss::text::strf(T("Rumour, %d%% likely"), odds);
            f.title = you ? words(T("%1 are looking at you"), to) : words(T("%1 are looking at %2"), to, who);
        } else if (d.stage == ss::Stage::talks) {
            f.kicker = ss::text::strf(T("Negotiating, %d%% likely"), odds);
            f.title = you ? words(T("%1 in talks with you"), to) : words(T("%1 in talks with %2"), to, who);
        } else {
            f.kicker = ss::text::strf(T("Pending, %d%% likely"), odds);
            f.title = you ? words(T("You are close to %1"), to) : words(T("%1 is close to %2"), who, to);
        }
        if (d.source >= 0) {
            f.note = ss::text::outlet_name(d.source);
            f.note2 = ss::text::strf(T("Reliability: %d of 5"), ss::outlet_rating(st, d.source));
        }
        f.to = colour(d.team);
        return f;
    }

    // the deal he has for next season, in a few words
    std::string agreed() const
    {
        const v13::UiOffers &u = o.offers;
        if (u.deal_own)
            return words(T("You stay at %1"), u.deal_team);
        return words(u.deal_status == Status::confirmed ? T("You sign for %1") : T("You go to %1"), u.deal_team);
    }
    // how long he is signed for; nothing in history mode, where the years to come are the real ones, nor in My Team
    std::string contract() const
    {
        if (st.real || my_team())
            return {};
        if (o.offers.deal) // where he goes says more than when his contract ends
            return agreed();
        const int until = o.player_contract;
        return until <= 0 ? std::string() : until <= st.year ? std::string(T("Your contract ends this year")) : ss::text::strf(T("Under contract until %d"), until);
    }

    // 1.4.5: he hasn't changed his mind since
    bool stopping(const ss::NewsItem &n) const
    {
        const ss::Driver *d = st.driver(about(n));
        return d && (d->retiring || d->retired);
    }

    UiFront front() const
    {
        // a signing or a retirement of the last two rounds: the player's own first, then a bombshell, then the newest
        const ss::NewsItem *lead = nullptr;
        auto weight = [&](const ss::NewsItem &n) { return (me(about(n)) ? 4 : 0) + (n.big ? 2 : 0) + (n.kind == "official" ? 1 : 0); };
        for (const ss::NewsItem &n : st.news) {
            const bool signs = n.kind == "official" && !n.to.empty() && n.to != n.from && st.team(n.to), leaves = n.kind == "retirement" && stopping(n), goes_on = n.topic == "goes_on"; // 1.4.5
            if (n.year != st.year || n.round < st.round - 1 || !(signs || leaves || goes_on) || !st.driver(about(n)))
                continue;
            if (!lead || weight(n) >= weight(*lead))
                lead = &n;
        }
        if (lead)
            return lead->kind == "official" ? signing(*lead) : retirement(*lead);
        // the story the paddock believes most, the newest of equals
        const ss::Deal *best = nullptr;
        int odds = 0;
        for (const ss::Deal &d : st.deals)
            if (open(d) && d.kind != "renewal" && st.driver(d.driver) && st.team(d.team))
                if (int x = ss::deal_odds(st, s, d); !best || x >= odds) {
                    best = &d;
                    odds = x;
                }
        if (best)
            return rumour(*best, odds);
        UiFront f;
        if (o.has_player) {
            f.kind = UiFront::Kind::you;
            f.status = Status::confirmed;
            f.driver_id = st.player;
            f.letters = letters_of(st, st.player);
            f.title = contract();
            f.kicker = f.title.empty() ? std::string(T("Your team")) : player_team();
            if (f.title.empty())
                f.title = player_team();
            f.to = o.player_col;
            if (o.offers.deal) { // from his team to the next one
                f.status = o.offers.deal_status;
                f.kicker = std::string(T("Next season")) + ", " + std::to_string(st.year + 1);
                f.from = o.offers.deal_own ? 0 : o.player_col;
                f.to = colour(o.offers.deal_team_id);
            }
            return f;
        }
        f.letters = "SS";
        f.title = T("The market is quiet");
        f.note = T("The paddock starts talking after the first races");
        return f;
    }

    UiYou you() const
    {
        UiYou y;
        // 1.4.0: an offer that waits for him comes before anything else
        const v13::UiOffer *first = nullptr;
        int open = 0;
        for (const v13::UiOffer &x : o.offers.list)
            if (x.live && x.status == Status::negotiating) {
                first = first ? first : &x; // the one that ends first
                ++open;
            }
        if (first) {
            y = {UiYou::Go::offers, Status::negotiating, open > 1 ? std::string(ss::text::strf(T("Offers waiting for you: %d"), open)) : std::string(T("Your future")),
                 words(first->own ? T("%1 offer you a new deal") : T("%1 make you an offer"), first->team), first->line + ". " + first->left + ".", T("See the offer"), first->id};
            return y;
        }
        if (o.press_pending) {
            y = {UiYou::Go::press, Status::pending, T("Press conference"), T("The press is waiting"), o.press_question, T("Answer")};
            return y;
        }
        if (!o.has_player) {
            y.title = T("Who are you?");
            y.text = T("Your team shows here once the game reports it at Team HQ.");
            return y;
        }
        y.go = UiYou::Go::future;
        y.button = T("See the details");
        y.kicker = T("Your future");
        if (o.offers.deal) {
            y.status = o.offers.deal_status;
            y.title = agreed();
            y.text = o.offers.deal_line;
            if (o.offers.tab)
                y.go = UiYou::Go::offers, y.offer = o.offers.deal;
            return y;
        }
        for (const v13::UiOffer &x : o.offers.list)
            if (x.live) { // they are thinking about what he asked
                y = {UiYou::Go::offers, x.status, T("Your future"), words(T("%1 are thinking it over"), x.team), x.line + ". " + x.left + ".", T("See the offer"), x.id};
                return y;
            }
        // his own deals: signed, then the furthest on
        const ss::Deal *mine = nullptr;
        for (const ss::Deal &d : st.deals)
            if (me(d.driver) && d.stage != ss::Stage::collapsed && d.year > st.year && st.team(d.team) && !(d.stage == ss::Stage::official && d.fake))
                if (!mine || static_cast<int>(d.stage) > static_cast<int>(mine->stage))
                    mine = &d;
        if (mine && mine->stage == ss::Stage::official) {
            y.status = Status::confirmed;
            y.title = words(mine->team == st.player_team ? T("You stay at %1") : T("You sign for %1"), team(mine->team));
            y.text = years(l, mine->year, mine->until);
            return y;
        }
        const UiSuitor *keen = nullptr;
        for (const UiSuitor &x : o.future.suitors)
            if (x.status == "keen" && (!keen || x.interest > keen->interest))
                keen = &x;
        const std::string nobody = T("No team is asking about you now.");
        if (mine) {
            y.status = status_of(mine->stage);
            y.title = words(mine->stage == ss::Stage::rumour ? T("%1 are looking at you") : mine->stage == ss::Stage::talks ? T("%1 in talks with you") : T("You are close to %1"),
                            team(mine->team));
            y.text = ss::text::strf(T("Chances: %d%%"), ss::deal_odds(st, s, *mine));
        } else if (keen) {
            y.status = Status::negotiating;
            y.kicker = T("Interest in you");
            y.title = words(T("%1 want you"), keen->name);
            y.text = ss::text::strf(T("Interest: %d%%."), keen->interest) + " " + (free_seats(keen->id) > 0 ? T("They have a seat open for next season.") : T("They have no seat open yet."));
        } else if (my_team()) {
            y.status = Status::confirmed;
            y.kicker = T("Your team");
            y.title = player_team();
            for (const UiTeam &t : o.teams)
                if (t.id == "#own" && t.rank > 0 && st.round > 0)
                    y.text = ss::text::strf(T("Constructors: P%d, points: %d"), t.rank, t.points);
        } else {
            y.status = st.real || o.player_contract > st.year ? Status::confirmed : Status::pending;
            y.title = contract();
            y.text = st.real ? std::string(T("It follows the real season")) + "." : nobody;
            if (y.title.empty()) {
                y.kicker = T("Your team");
                y.title = player_team();
            }
        }
        return y;
    }

    // signed for next season: his contract goes on, or his deal is official
    bool signed_up(const std::string &team_id, const std::string &who) const
    {
        const ss::Driver *d = st.driver(who);
        if (!d)
            return false;
        if (const ss::Offer *x = me(who) ? settled() : nullptr)
            return x->team == team_id;
        if (const ss::Pick *p = ss::pick_for(st, who)) // 1.4.2: given by hand
            return p->team == team_id;
        for (const ss::Deal &x : st.deals)
            if (x.driver == who && x.stage == ss::Stage::official && !x.fake && x.year > st.year)
                return x.team == team_id;
        return d->team == team_id && (d->contract > st.year || st.protected_ids.count(who)) && !d->retiring && !d->released;
    }
    // a team's seats of next season nobody has signed for
    int free_seats(const std::string &team_id) const
    {
        int n = 0;
        if (!st.finalised && !st.observer)
            for (const UiTeam &t : o.grid)
                if (t.id == team_id)
                    n = !signed_up(team_id, t.seat[0].id) + !signed_up(team_id, t.seat[1].id);
        return n;
    }

    void seats(UiHome &h) const
    {
        if (st.finalised || st.observer || st.real)
            return; // the grid is made, or the game makes it, or it is the real one and saying who has no seat tells it early
        for (const UiTeam &t : o.grid) {
            if (!st.team(t.id))
                continue; // the player's own team in My Team
            std::vector<const ss::Deal *> after; // who is after a seat there, the closest first
            for (const ss::Deal &d : st.deals)
                if (d.team == t.id && open(d) && d.year > st.year && st.driver(d.driver))
                    after.push_back(&d);
            std::stable_sort(after.begin(), after.end(), [&](const ss::Deal *a, const ss::Deal *b) {
                return a->stage != b->stage ? static_cast<int>(a->stage) > static_cast<int>(b->stage) : ss::deal_odds(st, s, *a) > ss::deal_odds(st, s, *b);
            });
            for (int k = 0; k < 2; ++k) {
                const std::string &who = t.seat[k].id, &other = t.seat[1 - k].id;
                if (signed_up(t.id, who))
                    continue;
                ++h.open_seats;
                UiOpenSeat u{t.id, t.code, {}, t.col, Status::unavailable, false};
                std::string id = who;
                auto pick = std::find_if(after.begin(), after.end(), [&](const ss::Deal *d) { return d->driver == who; });
                if (pick == after.end())
                    pick = std::find_if(after.begin(), after.end(), [&](const ss::Deal *d) { return d->driver != other; });
                if (pick != after.end()) {
                    id = (*pick)->driver;
                    u.status = status_of((*pick)->stage);
                    h.seats_moving = true;
                    after.erase(pick);
                } else if (!who.empty()) {
                    u.status = Status::projected;
                }
                u.you = me(id);
                u.who = id.empty() ? std::string(T("to be decided")) : last(id);
                h.seats.push_back(std::move(u));
            }
        }
        std::stable_sort(h.seats.begin(), h.seats.end(), [](const UiOpenSeat &a, const UiOpenSeat &b) {
            return a.you != b.you ? a.you : closeness(a.status) > closeness(b.status);
        });
        if (h.seats.size() > 6)
            h.seats.resize(6);
    }

    void endings(UiHome &h) const
    {
        for (const UiTeam &t : o.teams)
            for (const UiSeat &x : t.seat) {
                const ss::Driver *d = st.driver(x.id);
                if (!d || !st.team(t.id) || d->contract > st.year || d->contract <= 0)
                    continue;
                UiEnding e{d->id, name(d->id), t.code, t.col, Status::unavailable, ss::driver_value(*d)};
                for (const UiTeam &n : o.grid)
                    if (n.seat[0].id == d->id || n.seat[1].id == d->id)
                        e.status = Status::projected;
                const ss::Deal *best = nullptr;
                for (const ss::Deal &deal : st.deals)
                    if (deal.driver == d->id && deal.stage != ss::Stage::collapsed && !(deal.stage == ss::Stage::official && deal.fake) && deal.year > st.year &&
                        (!best || static_cast<int>(deal.stage) > static_cast<int>(best->stage)))
                        best = &deal;
                if (best)
                    e.status = status_of(best->stage);
                if (me(d->id) && o.offers.deal)
                    e.status = o.offers.deal_status;
                if (d->retiring)
                    e.status = Status::completed;
                else if (st.real && !best)
                    continue; // history mode: only what has been told already
                h.endings.push_back(std::move(e));
            }
        std::stable_sort(h.endings.begin(), h.endings.end(), [](const UiEnding &a, const UiEnding &b) { return a.value > b.value; });
        if (h.endings.size() > 4)
            h.endings.resize(4);
    }
};

UiHome build_home(const ss::State &st, const ss::Settings &s, const OverlayData &o)
{
    const HomeBuilder b{st, s, o, o.lang, tidy_of(st)};
    UiHome h;
    h.front = b.front();
    h.you = b.you();
    b.seats(h);
    b.endings(h);
    return h;
}

// a driver who leaves, or who stands in for another, as a band; false when the story is something else
bool other_band(const ss::State &st, const ss::Settings &s, const OverlayData &o, const ss::NewsItem &n, UiBand &out)
{
    const HomeBuilder b{st, s, o, o.lang, tidy_of(st)};
    const std::string id = b.about(n);
    const ss::Driver *d = st.driver(id);
    if (!d)
        return false;
    out = {};
    out.id = n.id;
    out.letters = letters_of(st, id);
    out.status = Status::completed;
    const std::string team = !n.from.empty() && st.team(n.from) ? n.from : !d->team.empty() ? d->team : n.to;
    out.from = b.colour(team);
    auto career = [&] {
        const ss::CareerTotals c = ss::career_totals(st, *d);
        return c.starts > 0 ? ss::text::strf(b.T("Career: races %d, wins %d, podiums %d, titles %d."), c.starts, c.wins, c.podiums, c.titles) : std::string();
    };
    if (n.kind == "retirement" || n.kind == "farewell") {
        out.kicker = n.kind == "farewell" ? b.T("Farewell") : b.T("Leaves at the end of the season");
        out.title = b.me(id) ? std::string(b.T("Your last season")) : words(n.kind == "farewell" ? b.T("Thank you, %1") : b.T("%1 says goodbye"), b.last(id));
        out.text = career();
        if (out.text.empty() && st.team(team))
            out.text = b.team(team);
        return true;
    }
    if (n.kind == "sacking" && st.team(team)) {
        out.kicker = b.T("Out of the team");
        out.title = words(b.T("%1 and %2 part ways"), b.last(id), b.team(team));
        out.text = ss::text::first_sentence(n.body);
        b.names->text(out.text);
        return true;
    }
    if (n.kind == "standin")
        for (const ss::State::Standin &x : st.standins)
            if (x.in == id && st.driver(x.out) && st.team(x.team)) {
                out.compact = true;
                out.status = Status::confirmed;
                out.kicker = ss::text::strf(b.T("Round %d"), x.race);
                out.title = words(b.T("%1 stands in for %2"), b.last(id), b.last(x.out));
                out.from = out.to = b.colour(x.team);
                return true;
            }
    return false;
}

// what is at stake before the next race: his own future first, then the hottest of the rest
::v13::UiBefore build_before(const ss::State &st, const ss::Settings &s, const OverlayData &o)
{
    ::v13::UiBefore u;
    if (st.season_index < 0 || st.finalised || st.round >= st.rounds)
        return u;
    const HomeBuilder b{st, s, o, o.lang, tidy_of(st)};
    using Line = ::v13::UiBefore::Line;
    auto percent = [](int x) { return std::to_string(x) + "%"; };
    const ss::Deal *mine = nullptr, *other = nullptr;
    int odds = 0;
    for (const ss::Deal &d : st.deals) {
        if (!HomeBuilder::open(d) || d.year <= st.year || !st.team(d.team) || !st.driver(d.driver))
            continue;
        const int x = ss::deal_odds(st, s, d);
        if (b.me(d.driver)) {
            if (!mine || static_cast<int>(d.stage) > static_cast<int>(mine->stage))
                mine = &d;
        } else if (d.kind != "renewal" && (!other || x > odds)) {
            other = &d;
            odds = x;
        }
    }
    const v13::UiOffer *waits = nullptr; // the offer that ends first
    for (const v13::UiOffer &x : o.offers.list)
        if (!waits && x.live)
            waits = &x;
    if (o.offers.deal) {
        u.lines.push_back({true, o.offers.deal_status, "", 0, b.agreed(), std::to_string(st.year + 1)});
    } else if (waits) {
        u.lines.push_back({false, waits->status, waits->code, waits->col, waits->own ? b.T("Your team's offer") : b.T("Their offer to you"), waits->left});
    } else if (mine) {
        u.lines.push_back({true, status_of(mine->stage), "", 0, words(b.T("%1 and you"), b.team(mine->team)), percent(ss::deal_odds(st, s, *mine))});
    } else {
        const UiSuitor *keen = nullptr;
        for (const UiSuitor &x : o.future.suitors)
            if (x.status == "keen" && (!keen || x.interest > keen->interest))
                keen = &x;
        if (keen)
            u.lines.push_back({false, Status::negotiating, keen->code, keen->col, b.T("Interest in you"), percent(keen->interest)});
    }
    if (other)
        u.lines.push_back({true, status_of(other->stage), "", 0, b.rumour(*other, odds).title, percent(odds)});
    const ss::Driver *hot = nullptr;
    for (const ss::Team &t : st.teams)
        for (const std::string &id : t.seats)
            if (const ss::Driver *d = st.driver(id); d && d->pressured && !b.me(id) && (!hot || d->form < hot->form))
                hot = d;
    if (hot)
        if (const ss::Team *t = st.team(hot->team))
            u.lines.push_back(Line{false, Status::pending, t->code, t->colour, words(b.T("%1 is under pressure"), b.last(hot->id)), ""});
    if (!st.real && o.home.open_seats > 0)
        u.lines.push_back({true, Status::projected, "", 0, ss::text::strf(b.T("Open seats for %d"), st.year + 1), std::to_string(o.home.open_seats)});
    if (u.lines.empty())
        return u;
    u.id = st.year * 100 + st.round + 1;
    u.title = st.round > 0 ? ss::text::strf(b.T("Before Round %d"), st.round + 1) : std::string(b.T("Before the first race"));
    u.foot = st.real ? std::string(b.T("It follows the real season")) + "." : ss::text::strf(b.T("Races until the market closes: %d"), st.rounds - st.round);
    return u;
}

// a signing or a renewal, as a band; false when the story is something else (he leaves F1, a list of renewals)
bool band_of(const ss::State &st, const ss::Settings &s, const OverlayData &o, const ss::NewsItem &n, UiBand &out)
{
    if (n.kind != "official" || n.driver.empty() || n.to.empty() || !st.driver(n.driver) || !st.team(n.to))
        return false;
    const HomeBuilder b{st, s, o, o.lang, tidy_of(st)};
    out = {};
    out.id = n.id;
    out.letters = letters_of(st, n.driver);
    out.kicker = b.T(status_name(out.status));
    out.title = b.signs(n);
    const bool stays = n.from == n.to;
    const std::string when = years(o.lang, b.first_season(n), n.until);
    std::string first = !stays && st.team(n.from) ? words(b.T("From %1"), b.team(n.from)) : std::string();
    if (!when.empty())
        first += (first.empty() ? "" : ", ") + when;
    if (!first.empty())
        out.text = first + ".";
    if (std::string who = stays ? std::string() : b.replaced(n.to, n.driver); !who.empty())
        out.text += (out.text.empty() ? "" : " ") + words(b.T("Takes over from %1"), who) + ".";
    out.from = b.colour(n.from);
    out.to = b.colour(n.to);
    return true;
}

} // namespace home13
