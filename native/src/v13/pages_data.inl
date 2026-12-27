// 1.3.0: builds what the new panel's pages show (pages_data.hpp). Flow thread, g_lock held; it only reads the market.
// Included by plugin.cpp after home_data.inl.

namespace home13 {
using ::v13::UiDealNow;
using ::v13::UiMoveRow;
using ::v13::UiNextSeat;
using ::v13::UiPages;
using ::v13::UiPastMove;

struct PagesBuilder {
    const HomeBuilder &b;
    const ss::State &st;
    const ss::Settings &s;
    const OverlayData &o;

    void side(const std::string &id, std::string &out_id, std::string &name, std::string &code, uint32_t &col) const
    {
        const ss::Team *t = st.team(id);
        if (!t)
            return;
        out_id = t->id;
        name = b.team(t->id);
        code = t->code;
        col = t->colour;
    }

    // he, or the team, said no: his story of a refusal names that team
    bool refused(const ss::Deal &d) const
    {
        return std::any_of(st.news.begin(), st.news.end(),
                           [&](const ss::NewsItem &n) { return n.kind == "refusal" && n.year == st.year && n.driver == d.driver && n.to == d.team; });
    }

    void deals(UiPages &p) const
    {
        for (const ss::Deal &d : st.deals) {
            const ss::Driver *who = st.driver(d.driver);
            if (!who || !st.team(d.team) || d.year <= st.year || (d.stage == ss::Stage::official && d.fake))
                continue;
            UiMoveRow r;
            const bool closed = d.stage == ss::Stage::collapsed;
            r.group = closed ? UiMoveRow::Group::closed : d.stage == ss::Stage::official ? UiMoveRow::Group::signed_up : UiMoveRow::Group::open;
            r.status = ::v13::status_of(d.stage, false, closed && refused(d));
            r.driver_id = d.driver;
            r.driver = b.name(d.driver);
            side(who->team, r.from_id, r.from, r.from_code, r.from_col);
            side(d.team, r.to_id, r.to, r.to_code, r.to_col);
            // history mode: how long the real deal was isn't known until it is signed
            r.years = d.stage == ss::Stage::rumour || (st.real && d.stage != ss::Stage::official) ? std::to_string(d.year) : years(o.lang, d.year, d.until > 0 ? d.until : d.year);
            r.odds = closed ? -1 : ss::deal_odds(st, s, d);
            r.steps = closed ? 0 : d.stage == ss::Stage::rumour ? 1 : d.stage == ss::Stage::talks ? 2 : d.stage == ss::Stage::agreed ? 3 : 4;
            if (d.source >= 0 && !closed) {
                r.source = ss::text::outlet_name(d.source);
                r.reliability = ss::outlet_rating(st, d.source);
            }
            if (!d.waits.empty() && r.group == UiMoveRow::Group::open)
                r.waits = b.last(d.waits);
            r.you = b.me(d.driver);
            r.renewal = who->team == d.team;
            r.until = d.until;
            if (!closed) {
                UiDealNow &now = p.deals[d.driver];
                if (now.team.empty() || HomeBuilder::closeness(r.status) + (r.status == Status::confirmed ? 9 : 0) >
                                            HomeBuilder::closeness(now.status) + (now.status == Status::confirmed ? 9 : 0))
                    now = {r.status, r.to_id, r.to, r.to_code, r.years, r.to_col};
            }
            p.moves.push_back(std::move(r));
        }
        // 1.4.0: where the player goes, or stays: the market holds it as an offer, not as a deal
        if (const ss::Offer *x = b.settled()) {
            std::erase_if(p.moves, [&](const UiMoveRow &r) { return r.you; });
            UiMoveRow r;
            const bool done = x->state == "signed";
            r.group = done ? UiMoveRow::Group::signed_up : UiMoveRow::Group::open;
            r.status = done ? Status::confirmed : Status::pending;
            r.driver_id = st.player;
            r.driver = b.name(st.player);
            side(st.player_team, r.from_id, r.from, r.from_code, r.from_col);
            side(x->team, r.to_id, r.to, r.to_code, r.to_col);
            r.years = std::to_string(st.year + 1);
            r.steps = done ? 4 : 3;
            r.you = true;
            r.renewal = x->own;
            p.deals[st.player] = {r.status, r.to_id, r.to, r.to_code, r.years, r.to_col};
            p.moves.push_back(std::move(r));
        }
        // who leaves Formula 1 at the season's end
        for (const auto &[id, d] : st.drivers)
            if (d.retiring && !d.retired && !d.team.empty()) {
                UiMoveRow r;
                r.group = UiMoveRow::Group::signed_up;
                r.status = Status::completed;
                r.driver_id = id;
                r.driver = b.name(id);
                side(d.team, r.from_id, r.from, r.from_code, r.from_col);
                r.years = tr(o.lang, "Retires");
                r.you = b.me(id);
                p.deals[id] = {Status::completed, {}, {}, {}, {}, 0};
                p.moves.push_back(std::move(r));
            }
        // the season's stand-ins hand the seat back
        for (const UiStandin &x : o.standins) {
            UiMoveRow r;
            r.group = UiMoveRow::Group::standin;
            r.status = x.pending ? Status::pending : Status::confirmed;
            r.driver_id = x.driver_id;
            r.driver = b.names->whole.count(x.driver) ? b.names->whole.at(x.driver) : x.driver;
            for (const ss::Team &t : st.teams)
                if (t.name == x.team)
                    side(t.id, r.to_id, r.to, r.to_code, r.to_col);
            r.years = x.back > x.race + 1 ? ss::text::strf(tr(o.lang, "Rounds %d to %d"), x.race, x.back - 1) : ss::text::strf(tr(o.lang, "Round %d"), x.race);
            r.note = b.names->whole.count(x.out) ? b.names->whole.at(x.out) : x.out;
            p.moves.push_back(std::move(r));
        }
        auto order = [](const UiMoveRow &r) {
            const int group = r.group == UiMoveRow::Group::closed ? 4 : r.group == UiMoveRow::Group::standin ? 3 : r.group == UiMoveRow::Group::signed_up ? 2 : 1;
            return (r.you && group < 4 ? 0 : group) * 1000 - (r.group == UiMoveRow::Group::open ? r.steps * 100 + r.odds : 0);
        };
        std::stable_sort(p.moves.begin(), p.moves.end(), [&](const UiMoveRow &a, const UiMoveRow &c) { return order(a) < order(c); });
    }

    // the driver closest to a seat of a team, besides those already placed
    const UiMoveRow *closest(const UiPages &p, const std::string &team, const std::set<std::string> &used) const
    {
        const UiMoveRow *best = nullptr;
        for (const UiMoveRow &m : p.moves)
            if ((m.group == UiMoveRow::Group::open || (m.group == UiMoveRow::Group::signed_up && m.steps == 4)) && m.to_id == team && !used.count(m.driver_id) &&
                (!best || m.steps * 1000 + m.odds > best->steps * 1000 + best->odds))
                best = &m;
        return best;
    }

    // history mode: the market knows the real grid to come, and an empty seat in it says who leaves. So: whoever drives
    // there now is expected to stay until the season tells otherwise
    void next_real(UiPages &p) const
    {
        for (const UiTeam &t : o.grid) {
            std::array<UiNextSeat, 2> seats;
            const UiTeam *now = nullptr;
            for (const UiTeam &x : o.teams)
                if (x.id == t.id)
                    now = &x;
            std::set<std::string> used;
            for (size_t k = 0; now && k < 2; ++k)
                used.insert(now->seat[k].id);
            for (size_t k = 0; now && k < 2; ++k) {
                UiNextSeat &q = seats[k];
                const std::string &who = now->seat[k].id;
                if (!who.empty() && !b.leaving(who, t.id)) {
                    q.id = who;
                    q.who = b.name(who);
                    const auto it = p.deals.find(who);
                    q.status = it != p.deals.end() && it->second.team_id == t.id ? it->second.status : Status::projected;
                } else if (const UiMoveRow *m = closest(p, t.id, used)) {
                    q.id = m->driver_id;
                    q.who = m->driver;
                    q.status = m->status;
                    used.insert(m->driver_id);
                }
            }
            p.next.push_back(seats);
        }
    }

    void next(UiPages &p) const
    {
        if (st.real && !st.finalised) {
            next_real(p);
            return;
        }
        for (const UiTeam &t : o.grid) {
            std::array<UiNextSeat, 2> seats;
            std::set<std::string> used{t.seat[0].id, t.seat[1].id};
            for (const ss::Pick &p2 : st.picks) // 1.4.2: he has a seat already, whatever is said of him
                used.insert(p2.driver);
            for (size_t k = 0; k < 2; ++k) {
                const UiSeat &x = t.seat[k];
                UiNextSeat &q = seats[k];
                if (x.id.empty()) {
                    if (const UiMoveRow *m = closest(p, t.id, used)) {
                        q.id = m->driver_id;
                        q.who = m->driver;
                        q.status = m->status;
                        used.insert(m->driver_id);
                    }
                    continue;
                }
                q.id = x.id;
                q.who = b.name(x.id);
                if (x.game == 2) {
                    q.status = Status::completed;
                } else if (x.game >= 0) {
                    q.status = Status::pending; // made: the game still has to show it
                } else if (t.id == "#own") {
                    q.under_contract = true;
                } else if (auto it = p.deals.find(x.id); it != p.deals.end() && it->second.team_id == t.id) {
                    q.status = it->second.status;
                } else if (!st.real && b.signed_up(t.id, x.id)) {
                    q.under_contract = true;
                } else {
                    // in My Team the game makes the grid: the market never knows it
                    q.status = st.finalised && !st.observer ? Status::confirmed : Status::projected;
                }
            }
            p.next.push_back(seats);
        }
    }

    void past(UiPages &p) const
    {
        for (auto it = st.history.rbegin(); it != st.history.rend() && p.history.size() < 500; ++it) {
            UiPastMove m;
            m.year = it->year;
            m.round = it->round;
            m.driver_id = it->driver;
            m.driver = b.name(it->driver);
            m.kind = it->kind;
            std::string id, name;
            side(it->from, id, name, m.from_code, m.from_col);
            side(it->to, id, name, m.to_code, m.to_col);
            p.history.push_back(std::move(m));
        }
        if (!st.real)
            for (const ss::Team &t : st.teams)
                p.open_seats[t.id] = b.free_seats(t.id);
    }

    void season(UiPages &p) const
    {
        p.told.assign(static_cast<size_t>(std::max(1, st.rounds) + 1), 0);
        for (const ss::NewsItem &n : st.news)
            if (n.year == st.year && n.round >= 0 && n.round <= st.rounds && (n.kind == "official" || n.kind == "retirement" || n.kind == "sacking" || n.kind == "swap"))
                ++p.told[static_cast<size_t>(n.round)];
        if (const ss::Driver *me = st.driver(st.player))
            for (size_t i = 0; i < me->race_pos.size(); ++i)
                if (const int pos = me->race_pos[i]; pos > 0 && (!p.best || pos < p.best)) {
                    p.best = pos;
                    p.best_round = static_cast<int>(i) + 1;
                }
        p.hide_contracts = st.real;
    }
};

UiPages build_pages(const ss::State &st, const ss::Settings &s, const OverlayData &o)
{
    const HomeBuilder b{st, s, o, o.lang, tidy_of(st)};
    const PagesBuilder pb{b, st, s, o};
    UiPages p;
    pb.deals(p);
    pb.next(p);
    pb.season(p);
    pb.past(p);
    return p;
}

} // namespace home13
