// Silly Season 1.1.0, from player reports (2026-11-10): a seat of the new grid the game refuses is taken back, and
// careers whose seats only the game can change (My Team) get an observer market. Included by market.cpp after
// phase6.inl.

namespace {

// the player has seen this item: in a popup, the banner or the panel. 1.1.3 (15 Nov): the banner marks the items it
// shows (NewsItem::shown); how far it looked through the news (banner_news) says nothing of the ones it left out.
bool news_seen(const State &st, const NewsItem &n)
{
    return n.shown || n.id <= st.seen_news;
}

// the grid item of the last winter, told again from the seats the market holds now (the game's), while unseen
void refresh_grid_news(State &st)
{
    for (auto it = st.news.rbegin(); it != st.news.rend(); ++it) {
        if (it->kind != "grid")
            continue;
        if (news_seen(st, *it) || it->year < st.year - 1)
            return;
        auto body = [&](text::Lang l) {
            std::string b;
            for (const Team &t : st.teams) {
                if (!t.active)
                    continue;
                b += t.name + ": " + (t.seats[0].empty() ? text::free_seat(l) : driver_name(st, t.seats[0])) + " / " +
                     (t.seats[1].empty() ? text::free_seat(l) : driver_name(st, t.seats[1])) + "\n";
            }
            return b;
        };
        it->body_en = in_english(st, body(kEn));
        it->body_es = body(text::lang_of(it->lang)); // in the language the item was written in
        it->body = shows_local(st, it->lang) ? it->body_es : it->body_en;
        return;
    }
}

// the new season's opening item, its newcomers told again from the winter's moves that the game bore out, while unseen
void refresh_season_summary(State &st)
{
    for (auto it = st.news.rbegin(); it != st.news.rend(); ++it) {
        if (it->kind != "summary" || it->year != st.year || it->round != 0 || it->title_en != text::t_season(kEn, st.year))
            continue;
        if (news_seen(st, *it))
            return;
        std::vector<std::string> list;
        for (const Move &m : st.history)
            if (m.year == st.year - 1 && !m.to.empty() && (m.kind == "transfer" || m.kind == "promotion" || m.kind == "comeback"))
                if (const Driver *d = st.driver(m.driver); d && d->team == m.to)
                    list.push_back(driver_name(st, m.driver) + " (" + team_name(st, m.to) + ")");
        std::string joined;
        for (size_t i = 0; i < list.size(); ++i)
            joined += (i ? ", " : "") + list[i];
        it->body_en = in_english(st, text::season_start(kEn, st.year, static_cast<int>(list.size()), joined));
        it->body_es = text::season_start(text::lang_of(it->lang), st.year, static_cast<int>(list.size()), joined);
        it->body = shows_local(st, it->lang) ? it->body_es : it->body_en;
        return;
    }
}

} // namespace

bool season_change_refused(State &st, const std::string &team, const std::string &driver, bool in_game)
{
    // 1.1.3: what a read of the game's rows says, never the market's own grid (which may still hold the plan when the
    // rows couldn't be read again)
    if (in_game)
        return false; // the game has him in that car after all
    const Driver *d = st.driver(driver);
    bool told = false;
    for (auto it = st.news.end(); it != st.news.begin();) {
        --it;
        if (it->kind != "official" || it->driver != driver || it->to != team || it->year < st.year - 1)
            continue;
        told = true;
        if (!news_seen(st, *it)) {
            st.news.erase(it); // never read: as if it was never told
        } else {
            std::string dn = driver_name(st, driver), tn = team_name(st, team);
            std::string now = d && !d->team.empty() ? team_name(st, d->team) : std::string();
            add_news(st, st.round, "collapse", [&](text::Lang l) { return text::h_deal_off(l, dn, tn); },
                     [&](text::Lang l) { return text::deal_off(l, dn, tn, now); }, true);
            tag_news(st, driver, team, d ? d->team : std::string());
        }
        break;
    }
    st.history.erase(std::remove_if(st.history.begin(), st.history.end(),
                                    [&](const Move &m) {
                                        return m.driver == driver && m.to == team && m.year >= st.year - 1 &&
                                               (m.kind == "transfer" || m.kind == "promotion" || m.kind == "comeback");
                                    }),
                     st.history.end());
    unwrite_signing(st, driver, team); // 1.4.2
    refresh_grid_news(st);
    refresh_season_summary(st);
    return told;
}

void become_observer(State &st)
{
    if (st.observer)
        return;
    st.observer = true;
    st.pending.clear();  // nothing the market planned goes to the game from now on
    st.standins.clear();
    add_news(st, st.round, "summary", [](text::Lang l) { return text::h_observer(l); },
             [](text::Lang l) { return text::observer(l); }, true);
}

int observe_grid(State &st, const Settings &s, const std::map<std::string, std::string> &before, bool winter)
{
    if (!st.observer || st.real || st.season_index < 0 || before.empty())
        return 0;
    // a read that misses cars says nothing about who moved
    size_t seats = 0, seated = 0;
    for (const Team &t : st.teams)
        if (t.active)
            for (const std::string &who : t.seats) {
                ++seats;
                seated += who.empty() ? 0 : 1;
            }
    if (seated + 2 < seats)
        return 0;
    struct Seen {
        std::string driver, from, to;
    };
    std::vector<Seen> moves;
    for (const Team &t : st.teams)
        for (const std::string &who : t.seats) {
            if (who.empty() || who == st.player || who == st.own_mate)
                continue;
            auto it = before.find(who);
            std::string from = it == before.end() ? std::string() : it->second;
            if (from != t.id)
                moves.push_back({who, from, t.id});
        }
    // more than half the grid at once: another career's market, not a winter's moves. The market just follows.
    if (moves.empty() || moves.size() > seats / 2)
        return 0;
    StateRng sr(st);
    Rng &r = sr.r;
    int year = st.year + (winter ? 1 : 0); // the season the move is for
    int round = winter ? std::max(st.round, st.rounds) : st.round;
    for (const Seen &m : moves) {
        Driver *d = st.driver(m.driver);
        if (!d)
            continue;
        // the story that had it right comes true; his stories of other teams didn't
        Deal *deal = nullptr;
        for (Deal &x : st.deals) {
            if (x.driver != m.driver || x.stage == Stage::collapsed)
                continue;
            if (!deal && x.team == m.to && !x.fake && x.kind != "renewal")
                deal = &x;
            else
                x.stage = Stage::collapsed;
        }
        if (!deal) {
            std::string kind = !m.from.empty() ? "transfer" : d->seasons == 0 && d->c_starts == 0 ? "promotion" : "comeback";
            Rng lr(mix(st.seed, hash_str(m.driver) ^ static_cast<uint64_t>(year)));
            int until = year - 1 + contract_length(lr, *d, year, s.personality);
            deal = &add_deal(st, {m.driver, m.to, kind, year, until, Stage::agreed, false, st.round});
        }
        if (deal->until < year)
            deal->until = year;
        // the signing's story names the team he leaves: the read already moved him, so for the story he is where he was
        std::string now_team = d->team;
        int now_seat = d->seat;
        d->team = m.from;
        announce_official(st, s, r, *deal, round, true);
        d->team = now_team;
        d->seat = now_seat;
        d->contract = std::max(d->contract, deal->until);
        d->released = false;
        add_move(st, round, m.driver, m.from, m.to, deal->kind);
    }
    score_outlets(st);
    return static_cast<int>(moves.size());
}

void rename_ahead(State &st, const std::string &from, const std::string &to)
{
    auto rename = [&](std::string &who) {
        if (who == from)
            who = to;
    };
    for (auto &[team, pair] : st.next_grid)
        for (std::string &who : pair)
            rename(who);
    for (SeatChange &c : st.pending)
        rename(c.driver);
    for (SeatChange &c : st.winter_moves)
        rename(c.driver);
    for (State::SeatCheck &k : st.seat_checks)
        rename(k.driver);
}

void hand_over(State &st, const std::string &from, const std::string &to)
{
    if (from == to || !st.driver(from))
        return;
    if (!st.driver(to)) {
        Driver d;
        d.id = d.name = to;
        d.kind = "player";
        draw_traits(st.seed, st.year, d);
        st.drivers.emplace(to, d);
    }
    Driver &a = *st.driver(from), &b = *st.driver(to);
    auto give = [](auto &x, auto &y) { // y takes x's, x goes back to nothing
        y = std::move(x);
        x = {};
    };
    give(a.contract, b.contract);
    give(a.salary, b.salary);
    give(a.form, b.form);
    give(a.points, b.points);
    give(a.starts, b.starts);
    give(a.wins, b.wins);
    give(a.podiums, b.podiums);
    give(a.last_value, b.last_value);
    give(a.trend, b.trend);
    give(a.value_start, b.value_start);
    give(a.values, b.values);
    give(a.values_last, b.values_last);
    give(a.race_pos, b.race_pos);
    give(a.race_team, b.race_team);
    give(a.c_starts, b.c_starts);
    give(a.c_wins, b.c_wins);
    give(a.c_podiums, b.c_podiums);
    give(a.c_points, b.c_points);
    give(a.titles, b.titles);
    give(a.s_overtakes, b.s_overtakes);
    give(a.s_overtaken, b.s_overtaken);
    give(a.s_incidents, b.s_incidents);
    give(a.s_failures, b.s_failures);
    give(a.failed_round, b.failed_round);
    give(a.s_track_rounds, b.s_track_rounds);
    // his ratings until the game's are read (the same visit); a ceiling that was the other's isn't his
    b.game_overall = a.game_overall;
    b.pace = b.pace_peak = a.pace;
    b.racecraft = b.racecraft_peak = a.racecraft;
    b.awareness = b.awareness_peak = a.awareness;
    b.experience = b.experience_peak = a.experience;
    for (Deal &d : st.deals)
        if (d.driver == from && std::none_of(st.real_moves.begin(), st.real_moves.end(), [&](const State::RealMove &m) { return m.driver == from && m.to == d.team; }))
            d.driver = to; // 1.4.4: the real season's signing is the real driver's
    for (Move &m : st.history)
        if (m.driver == from)
            m.driver = to;
    for (State::Award &w : st.awards)
        if (w.who == from)
            w.who = to;
    give(a.milestones, b.milestones);
    for (Rivalry &x : st.rivalries) {
        for (std::string *who : {&x.a, &x.b})
            if (*who == from)
                *who = to;
        if (x.b < x.a)
            std::swap(x.a, x.b);
    }
    follow_person(st, from, to); // HOOK memory
    rename_ahead(st, from, to);
}

bool observe_game_ratings(State &st, const std::string &driver, float overall, float experience, float racecraft, float focus,
                          float awareness, float pace)
{
    Driver *d = st.driver(driver);
    if (!d || d->regen)
        return false;
    auto ok = [](float v) { return std::isfinite(v) && v > 0 && v <= 100; };
    if (!ok(overall) || !ok(experience) || !ok(racecraft) || !ok(awareness) || !ok(pace))
        return false;
    d->game_overall = overall;
    d->experience = experience;
    d->racecraft = racecraft;
    d->awareness = awareness;
    d->pace = pace;
    d->focus = ok(focus) ? focus : 0;
    // the peaks are the market's guess at his ceiling: never below what he already shows
    d->experience_peak = std::max(d->experience_peak, experience);
    d->racecraft_peak = std::max(d->racecraft_peak, racecraft);
    d->awareness_peak = std::max(d->awareness_peak, awareness);
    d->pace_peak = std::max(d->pace_peak, pace);
    d->ratings_seen = true;
    return true;
}

void apply_track_events(State &st, const Settings &s, const std::vector<TrackEvent> &events, int round)
{
    if (!s.on_track || events.empty() || round <= 0)
        return;
    // 1.1.3: this race came with the game's telemetry: every driver who raced it has data now (a card tells "0
    // incidents" from "no data yet")
    st.track_rounds += 1;
    for (const Team &t : st.teams)
        for (const std::string &who : t.seats)
            if (Driver *d = st.driver(who))
                d->s_track_rounds += 1;
    if (!st.player.empty())
        if (Driver *p = st.driver(st.player); p && p->team.empty())
            p->s_track_rounds += 1; // the player in his own My Team team
    std::map<std::string, float> form; // this race's nudge per driver, kept small
    for (const TrackEvent &e : events) {
        Driver *a = st.driver(e.a), *b = st.driver(e.b);
        if (e.kind == "overtake" && a && b) {
            a->s_overtakes += 1;
            b->s_overtaken += 1;
            form[a->id] += 0.01f;
        } else if (e.kind == "collision") {
            for (Driver *d : {a, b})
                if (d) {
                    d->s_incidents += 1;
                    form[d->id] -= 0.03f;
                }
            if (a && b && a != b)
                clashed(st, a->id, b->id, round); // HOOK memory
        } else if (e.kind == "retirement" && a && e.reason == 8) {
            a->s_failures += 1;
            a->failed_round = round;
            if (Team *t = st.team(a->team)) {
                int failures = 0;
                for (const std::string &who : t->seats)
                    if (const Driver *x = st.driver(who))
                        failures += static_cast<int>(x->s_failures);
                std::string key = "reliability|" + t->id + "|" + std::to_string(failures >= 5 ? 5 : 3);
                if (failures >= 3 && !st.track_told.count(key)) {
                    st.track_told.insert(key);
                    std::string tn = t->name;
                    const int pick = st.next_news_id; // no draw: the market's rng stays as it was
                    add_news(st, round, "reliability", [&](text::Lang l) { return text::h_reliability(l, pick, tn); },
                             [&](text::Lang l) { return text::reliability(l, pick, tn, failures); }, false);
                    tag_news(st, "", t->id);
                }
            }
        }
    }
    for (const auto &[id, f] : form)
        if (Driver *d = st.driver(id))
            d->form = clampf(d->form + clampf(f, -0.08f, 0.05f), -1, 1);
    // incident-prone: a story at the third and the fifth incident of the season (not the player's own)
    for (auto &[id, d] : st.drivers) {
        if (id == st.player || d.team.empty())
            continue;
        for (int at : {5, 3}) {
            std::string key = "incidents|" + id + "|" + std::to_string(at);
            if (d.s_incidents >= static_cast<float>(at) && !st.track_told.count(key)) {
                st.track_told.insert(key);
                std::string dn = d.name, tn = team_name(st, d.team);
                int n = static_cast<int>(d.s_incidents);
                const int pick = st.next_news_id;
                add_news(st, round, "incidents", [&](text::Lang l) { return text::h_incidents(l, pick, dn, n); },
                         [&](text::Lang l) { return text::incidents(l, pick, dn, tn, n); }, false);
                tag_news(st, id, d.team);
                break;
            }
        }
    }
    // past half distance, once a season: the best overtaker so far (nothing while that is the player: the texts speak of
    // another driver)
    if (st.overtakes_told != st.year && st.rounds > 0 && round * 2 >= st.rounds) {
        const Driver *best = nullptr;
        for (const auto &[id, d] : st.drivers)
            if (!d.team.empty() && (!best || d.s_overtakes > best->s_overtakes))
                best = &d;
        if (best && best->id != st.player && best->s_overtakes >= 8) {
            st.overtakes_told = st.year;
            std::string dn = driver_name(st, best->id), tn = team_name(st, best->team);
            int n = static_cast<int>(best->s_overtakes);
            const int pick = st.next_news_id;
            add_news(st, round, "overtakes", [&](text::Lang l) { return text::h_overtake_king(l, pick, dn); },
                     [&](text::Lang l) { return text::overtake_king(l, pick, dn, tn, n); }, false);
            tag_news(st, best->id, best->team);
        }
    }
}

float calibrate_ratings(State &st)
{
    double gap = 0;
    int n = 0;
    for (const auto &[id, d] : st.drivers)
        if (d.game_overall > 0 && !d.regen) {
            gap += d.game_overall - model_overall(d);
            ++n;
        }
    float shift = n >= 8 ? clampf(static_cast<float>(gap / n), -6.0f, 8.0f) : 0.0f;
    for (auto &[id, d] : st.drivers)
        d.rating_shift = d.game_overall > 0 ? 0.0f : shift;
    return shift;
}
