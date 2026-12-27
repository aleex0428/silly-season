// 1.4.0: builds what player_data.hpp holds: the player's offers and his boss, each driver's story, and what the white panel
// says of them. Flow thread, g_lock held; it only reads the market. Included by plugin.cpp after pages_data.inl.
//
// Teams are "they" and nobody is "he" or "she"; no text needs a plural, which our languages write in several ways.

namespace home13 {
using ::v13::UiAsking;
using ::v13::UiBoss;
using ::v13::UiCall;
using ::v13::UiMilestone;
using ::v13::UiOffer;
using ::v13::UiOffers;
using ::v13::UiRival;

struct PlayerBuilder {
    const HomeBuilder &b;
    const ss::State &st;
    const ss::Settings &s;
    const OverlayData &o;

    const char *T(const char *en) const { return b.T(en); }
    std::string round(const char *en, int n) const { return ss::text::strf(b.T(en), n); }

    const char *role(const ss::Offer &x) const { return x.role == "first" ? T("Number 1") : x.role == "second" ? T("Number 2") : T("Equal status"); }

    // who would be in the other car as things stand now: whoever is signed there, else the one the market had in mind when
    // the offer came, unless he has gone elsewhere since
    std::string mate(const ss::Offer &x) const
    {
        const ss::Team *t = st.team(x.team);
        if (!t)
            return {};
        for (const std::string &who : t->seats)
            if (!who.empty() && !b.me(who) && b.signed_up(x.team, who))
                return who;
        for (const ss::Deal &d : st.deals)
            if (d.team == x.team && !b.me(d.driver) && d.year > st.year && d.stage == ss::Stage::official && !d.fake)
                return d.driver;
        const ss::Driver *d = st.driver(x.mate);
        if (!d || d->retiring || d->retired)
            return {};
        for (const ss::Deal &y : st.deals)
            if (y.driver == x.mate && y.team != x.team && y.year > st.year && y.stage == ss::Stage::official && !y.fake)
                return {};
        return x.mate;
    }
    int signed_until(const std::string &team, const std::string &who) const
    {
        for (const ss::Deal &d : st.deals)
            if (d.driver == who && d.team == team && d.year > st.year && d.stage == ss::Stage::official && !d.fake)
                return d.until;
        const ss::Driver *d = st.driver(who);
        return d && b.signed_up(team, who) && d->contract > st.year ? d->contract : 0;
    }
    std::string goal(int place) const { return place <= 0 ? std::string() : place == 1 ? std::string(T("Win the title")) : round("Finish in the top %d", place); }
    // "Number 1, beside Alex Albon"
    std::string terms(const ss::Offer &x) const
    {
        const std::string who = mate(x);
        return std::string(role(x)) + (who.empty() ? "" : " \xC2\xB7 " + words(T("beside %1"), b.name(who)));
    }
    // his team said there would be none: kept as an offer that was never made
    bool never_made(const ss::Offer &x) const { return x.own && x.state == "withdrawn" && x.team == st.player_team; }
    // signed in the game with no offer of ours behind it: nothing is known of its terms
    bool has_terms(const ss::Offer &x) const { return !never_made(x) && (x.goal > 0 || !x.mate.empty()); }

    UiOffer offer(const ss::Offer &x) const
    {
        UiOffer u;
        const ss::Team *t = st.team(x.team);
        const ss::Offer *deal = b.settled();
        u.id = x.id;
        u.team_id = x.team;
        u.team = b.team(x.team);
        u.code = t->code;
        u.col = t->colour;
        u.own = x.own;
        auto can = [&](ss::OfferAct act) { return ss::can_answer(st, s, x.id, act); };
        u.accept = can(ss::OfferAct::accept);
        u.decline = can(ss::OfferAct::decline);
        u.better_role = can(ss::OfferAct::ask_role);
        u.easier_goal = can(ss::OfferAct::ask_goal);
        u.use = can(ss::OfferAct::use);
        u.live = u.accept || u.decline;
        u.agreed = deal == &x;
        const int before = std::max(x.until, st.round) + 1; // the race his answer has to come before
        u.after = round("They answer after Round %d.", st.round + 1);
        if (has_terms(x)) {
            u.line = terms(x);
            const std::string who = mate(x);
            const int until = who.empty() ? 0 : signed_until(x.team, who);
            // being number one changes the market, not the track, and the panel says so
            u.facts.push_back({T("Your role"), role(x),
                               x.role == "first"    ? T("They sign nobody better. On track nothing changes.")
                               : x.role == "second" ? T("They can sign somebody better.")
                                                    : T("The same chances as your team-mate.")});
            u.facts.push_back({T("Your team-mate"), who.empty() ? std::string(T("To be decided")) : b.name(who),
                               who.empty() ? std::string(T("That seat is still open")) : until > 0 ? round("Under contract until %d", until) : std::string(T("Nothing signed yet"))});
            if (x.goal > 0)
                u.facts.push_back({T("What they expect"), goal(x.goal), x.own ? T("Next season") : T("In your first season")});
        }
        // where it stands
        if (u.live && x.state == "asked") {
            u.status = Status::pending;
            u.state = T("Thinking it over");
            u.left = round("Answer after Round %d", st.round + 1);
            u.lead = x.ask == "role" ? T("They are thinking about a better role for you") : T("They are thinking about an easier goal");
        } else if (u.live) {
            u.status = Status::negotiating;
            u.state = T("Offer");
            u.left = round("Races left: %d", std::max(1, before - st.round));
            u.lead = x.own ? T("want to keep you") : T("want you for next season");
        } else if (x.state == "accepted") {
            u.status = Status::pending;
            u.state = T("Agreed");
            u.left = T("Not signed yet");
            u.lead = x.own ? T("You have agreed to stay") : T("You have agreed to join them");
        } else if (x.state == "signed") {
            u.status = Status::confirmed;
            u.state = T("filter|Signed");
            u.lead = T("You have signed for next season");
        } else if (x.state == "withdrawn") {
            u.status = Status::cancelled;
            u.state = never_made(x) ? T("No new deal") : T("Withdrawn");
            u.lead = never_made(x) ? T("There is no new deal for you now") : x.ask.empty() ? T("They have no seat for you any more") : T("They took their offer back");
        } else if (x.state == "expired") {
            u.status = Status::cancelled;
            u.state = T("No answer");
            u.lead = T("You never answered, and they moved on");
        } else if (x.state == "closed") {
            u.status = Status::cancelled;
            const bool broke = x.own && st.me.contract_broken;
            u.state = broke ? T("No new deal") : T("No answer");
            u.lead = broke ? T("You broke your contract with them") : T("The offers are over for this season");
        } else {
            u.status = Status::rejected;
            u.state = T("Turned down");
            u.lead = deal ? words(T("You said yes to %1"), b.team(deal->team)) : std::string(T("You turned them down"));
        }
        if (u.live)
            u.facts.push_back({T("Answer before"), round("Round %d", before), x.own ? T("After that, the offer is gone") : T("Then they look elsewhere")});
        // what he can't do with it, and why
        if (u.live && !u.better_role && !u.easier_goal)
            u.no_ask = x.state == "asked" ? T("They are thinking about it") : !x.ask.empty() ? T("You have asked them once already")
                       : st.round + 1 >= st.rounds ? T("There is no race left for an answer") : T("There is nothing better to ask for");
        u.no_role = u.better_role ? "" : T("You are number 1 already");
        u.no_goal = u.easier_goal ? "" : T("They can't ask for less");
        if (u.live && !x.own && !u.use) {
            const ss::Offer *mine = nullptr;
            for (const ss::Offer &y : st.me.offers)
                if (y.own && y.team == st.player_team)
                    mine = &y;
            u.no_use = !x.used ? T("You broke your contract with them") : mine && !never_made(*mine) ? T("They know, and you have their answer") : T("They know, and they didn't like it");
        }
        // agreed: the rest is the game's
        if (u.agreed && x.state == "accepted") {
            u.next.push_back(x.own ? T("Sign the new deal in the game when your contract ends.") : T("Sign it in the game when your contract ends."));
            if (!x.own) {
                u.next.push_back(words(T("Your seat at %1 goes to somebody else."), b.team(st.player_team)));
                if (!s.any_team)
                    u.next.push_back(words(T("%1 may not be on the game's list of offers. With Any Team Transfers turned on, every team is."), u.team));
            }
        } else if (u.agreed) {
            u.next.push_back(x.own ? words(T("You carry on at %1."), u.team) : words(T("Next season you drive for %1."), u.team));
        }
        return u;
    }

    // why there is nothing on the page
    void nothing(UiOffers &u) const
    {
        const ss::Driver *me = st.driver(st.player);
        const bool read = st.me.contract_read == st.season_index;
        constexpr double kFrom = 0.35; // offers.inl: kOffersFrom
        const int from = static_cast<int>(std::ceil(kFrom * std::max(1, st.rounds) - 1e-6));
        if (st.real) {
            u.why = T("No offers in history mode");
            u.why_text = T("The season goes as it really went, your seat included.");
        } else if (st.single) {
            u.why = T("No offers in this career");
            u.why_text = T("Every season is the same real year, and only the game moves the drivers.");
        } else if (b.my_team() || (me && !st.team(st.player_team) && st.observer)) {
            u.why = T("No offers in My Team");
            u.why_text = T("The team is yours, and the game's own market moves the drivers.");
        } else if (!ss::player_market(st)) {
            u.why = T("Who are you?");
            u.why_text = T("Your team shows here once the game reports it at Team HQ.");
        } else if (st.finalised || st.round + 1 >= st.rounds) {
            u.why = T("The offers are over for this season");
            u.why_text = T("The next ones come next season, if your contract ends.");
        } else if (!read) {
            u.why = T("Your contract hasn't been read yet");
            u.why_text = T("Silly Season reads it from the game at Team HQ. Offers wait until it knows when it ends.");
        } else if (me && me->contract > st.year && !st.me.contract_broken) {
            u.why = T("No offers this season");
            u.why_text = round("You are under contract until %d. Offers come in its last season.", me->contract);
        } else if (st.round < from) {
            u.why = T("No offers yet");
            u.why_text = round("Your contract ends this season. Teams start calling from Round %d.", from);
        } else {
            u.why = T("No offers yet");
            u.why_text = T("Your contract ends this season. Any race can bring one, and good results help.");
        }
    }

    UiOffers offers() const
    {
        UiOffers u;
        u.tab = s.offers;
        u.own = b.team(st.player_team);
        if (const ss::Offer *x = b.settled()) {
            u.deal = x->id;
            u.deal_status = x->state == "signed" ? Status::confirmed : Status::pending;
            u.deal_own = x->own;
            u.deal_team_id = x->team;
            u.deal_team = b.team(x->team);
            u.deal_line = x->state == "signed" ? words(x->own ? T("You carry on at %1.") : T("Next season you drive for %1."), u.deal_team)
                                               : std::string(x->own ? T("Sign the new deal in the game when your contract ends.") : T("Sign it in the game when your contract ends."));
        }
        if (!s.offers || !ss::player_market(st)) {
            nothing(u);
            return u;
        }
        for (const ss::Offer &x : st.me.offers)
            if (st.team(x.team) && (x.own == (x.team == st.player_team) || b.settled() == &x))
                u.list.push_back(offer(x));
        auto left = [&](const UiOffer &x) {
            for (const ss::Offer &y : st.me.offers)
                if (y.id == x.id)
                    return y.until;
            return 0;
        };
        std::stable_sort(u.list.begin(), u.list.end(), [&](const UiOffer &x, const UiOffer &y) {
            const int kx = x.agreed ? 0 : x.live ? 1 : 2, ky = y.agreed ? 0 : y.live ? 1 : 2;
            return kx != ky ? kx < ky : kx == 1 ? left(x) < left(y) : x.id > y.id;
        });
        if (u.list.size() > 5)
            u.list.resize(5);
        for (const UiOffer &x : u.list)
            u.waiting += x.live && x.status == Status::negotiating;
        if (!u.deal && !st.finalised) // agreed with one: who else asks doesn't matter any more
            for (const UiSuitor &x : o.future.suitors) {
                if (x.status == "own" || x.interest < 10 || u.asking.size() >= 4 || std::any_of(u.list.begin(), u.list.end(), [&](const UiOffer &y) { return y.team_id == x.id; }))
                    continue;
                u.asking.push_back({x.id, b.team(x.id), x.code, std::to_string(x.interest) + "% \xC2\xB7 " + T("no offer yet"), x.col});
            }
        if (u.list.empty())
            nothing(u);
        return u;
    }

    // what a team that wants him says beside its interest, once there is an offer
    std::string beside_interest(const UiSuitor &x, const UiOffers &u) const
    {
        for (const UiOffer &y : u.list)
            if (y.team_id == x.id) {
                if (y.agreed)
                    return y.own ? T("You are staying") : T("You have a deal");
                if (y.live)
                    return y.status == Status::pending ? T("Thinking it over") : T("Has made an offer");
                if (u.deal == 0)
                    return y.state;
            }
        return u.deal && !u.deal_own && x.status == "own" ? T("You are leaving") : std::string();
    }

    UiBoss boss() const
    {
        UiBoss u;
        const ss::Boss &x = st.me.boss;
        if (!ss::boss_on(st, s) || x.team != st.player_team)
            return u;
        const ss::Offer *deal = b.settled();
        u.on = true;
        u.name = x.name;
        u.trust = static_cast<int>(std::lround(std::clamp(x.trust, 0.0f, 100.0f)));
        for (auto it = x.log.rbegin(); it != x.log.rend() && u.reasons.size() < 3; ++it)
            if (std::string why = ss::trust_reason(o.lang, st, *it); !why.empty()) {
                b.names->text(why);
                u.reasons.push_back({it->change, std::move(why)});
            }
        u.goal = ss::boss_goal(o.lang, st);
        b.names->text(u.goal);
        if (!u.goal.empty()) {
            int rank = 0;
            bool scored = false;
            for (const UiTeam &t : o.teams) {
                scored = scored || t.points > 0;
                if (t.id == x.team)
                    rank = t.rank;
            }
            const ss::HeadToHead h = ss::head_to_head(st, *st.driver(st.player));
            const bool place = x.goal_place > 0 && scored && rank > 0, place_ok = rank <= x.goal_place, over = st.finalised;
            const bool duel = x.goal_mate && h.ahead + h.behind > 0, duel_ok = h.ahead >= h.behind;
            if (place && !place_ok) {
                u.goal_now = ss::text::strf(over ? T("Missed: P%d") : T("Not there yet: P%d"), rank);
                u.goal_status = Status::negotiating;
            } else if (duel && !duel_ok) {
                u.goal_now = ss::text::strf(T("Behind your team-mate: %d-%d"), h.ahead, h.behind);
                u.goal_status = Status::negotiating;
            } else if (place || duel) {
                u.goal_now = over ? T("goal|Met") : T("On course");
                u.goal_status = Status::confirmed;
            }
        }
        for (auto it = st.me.requests.rbegin(); it != st.me.requests.rend(); ++it) {
            if (it->year != st.year || (it->state == "failed" && deal && !deal->own)) // he leaves: nobody failed him
                continue;
            const Status as = it->state == "asked" ? Status::pending : it->state == "trying" ? Status::negotiating : it->state == "done" ? Status::confirmed : Status::rejected;
            u.asked.push_back({as, ss::request_line(o.lang, st, *it)});
            b.names->text(u.asked.back().text);
        }
        for (auto it = st.me.promises.rbegin(); it != st.me.promises.rend(); ++it)
            if (it->state == "open" && it->year == st.year) {
                // the deal he agreed with his own team isn't a new team to join
                u.promised.push_back({Status::pending, it->kind == "deal" && it->team == st.player_team ? words(T("You have agreed to stay at %1."), b.team(it->team)) : ss::promise_line(o.lang, st, *it)});
                b.names->text(u.promised.back().text);
            }
        if (std::string goal = ss::agreed_goal(o.lang, st); !goal.empty())
            u.promised.push_back({Status::pending, std::move(goal)});
        return u;
    }

    // what the white panel says of a story; off when it isn't one of those
    UiCall call(const ss::NewsItem &n) const
    {
        UiCall c;
        const std::string &t = n.topic;
        const bool deals = t.rfind("deal_", 0) == 0, boss = t.rfind("boss_", 0) == 0;
        const std::string about = deals && n.to == st.player_team && !n.from.empty() ? n.from : n.to, who = b.team(about);
        const ss::Offer *x = nullptr;
        for (const ss::Offer &y : st.me.offers)
            if (y.team == about)
                x = &y;
        c.text = n.body;
        if (t == "offer" && x) {
            c.title = words(x->own ? T("%1 offer you a new deal") : T("%1 make you an offer"), who);
            c.text = terms(*x) + ". " + round("Answer before Round %d.", std::max(x->until, st.round) + 1);
        } else if (t == "offer_yes") {
            c.title = words(T("%1 say yes"), who);
        } else if (t == "offer_no") {
            c.title = words(T("%1 say no"), who);
        } else if (t == "offer_out") {
            c.title = words(T("%1 withdraw their offer"), who);
        } else if (t == "offer_gone") {
            c.title = words(T("%1 have no seat for you"), who);
        } else if (t == "offer_last") {
            c.title = words(T("Last race to answer %1"), who);
        } else if (t == "no_renewal") {
            c.title = words(T("No new deal from %1"), who);
        } else if (t == "deal_kept") {
            c.title = words(T("You kept your word to %1"), who);
        } else if (t == "agent_close") { // 1.4.2
            c.title = words(T("%1 are close"), who);
            c.page = 1;
        } else if (t == "agent_warn") {
            c.title = T("Your seat is in danger");
            c.page = 1;
        } else if (t == "agent_caught") {
            c.title = T("Your boss found out");
        } else if (t == "pick_off") {
            c.title = words(T("Your plan for %1 falls through"), who);
            c.page = 2;
        } else if (deals) {
            c.title = words(T("The deal with %1 is off"), who);
        } else if (boss) {
            c.title = t == "boss_trying" ? T("Your boss will try") : t == "boss_no" ? T("Your boss says no") : t == "boss_done" ? T("You got what you asked for") : t == "boss_failed" ? T("It won't happen") : "";
        }
        if (!c.on())
            return c;
        b.names->text(c.text);
        c.col = b.colour(about);
        const bool answers = x && ss::can_answer(st, s, x->id, ss::OfferAct::accept);
        c.offer = !boss && !deals && !c.page && t != "agent_caught" && x && s.offers ? x->id : 0;
        c.button = answers && c.offer ? T("See the offer") : c.page == 1 ? T("Your agent") : c.page == 2 ? T("Next season") : T("Your future");
        c.later = answers && c.offer && t != "offer_last" ? T("Later") : T("Close");
        return c;
    }
};

// each driver's story, on his card
void put_stories(const ss::State &st, const ss::Settings &s, OverlayData &o)
{
    const HomeBuilder b{st, s, o, o.lang, tidy_of(st)};
    for (UiDriverCard &c : o.cards) {
        const ss::Driver *d = st.driver(c.id);
        if (!d)
            continue;
        for (auto m = d->milestones.rbegin(); m != d->milestones.rend(); ++m) {
            UiMilestone u;
            u.year = m->year;
            u.bad = m->kind == "sacked" || m->kind == "deal_off";
            u.title = ss::milestone_title(o.lang, st, *d, *m);
            u.line = ss::milestone_line(o.lang, st, *d, *m);
            if (u.title.empty())
                continue;
            b.names->text(u.title);
            b.names->text(u.line);
            if (const ss::Team *t = st.team(m->team)) {
                u.code = t->code;
                u.col = t->colour;
            }
            c.story.push_back(std::move(u));
        }
        for (const ss::Rivalry *x : ss::rivalries_of(st, c.id)) {
            const std::string &other = x->a == c.id ? x->b : x->a;
            const ss::Driver *r = st.driver(other);
            if (!r || r->retired)
                continue;
            UiRival u;
            u.driver_id = other;
            u.name = b.name(other);
            u.level = std::clamp(x->level, 1, 3);
            u.line = ss::rivalry_line(o.lang, st, *x);
            b.names->text(u.line);
            if (const ss::Team *t = st.team(r->team)) {
                u.code = t->code;
                u.col = t->colour;
            }
            c.rivals.push_back(std::move(u));
        }
    }
}

// his offers and his boss, before the rest of the panel's data that speaks of them
void put_player(const ss::State &st, const ss::Settings &s, OverlayData &o)
{
    const HomeBuilder b{st, s, o, o.lang, tidy_of(st)};
    const PlayerBuilder p{b, st, s, o};
    o.offers = p.offers();
    o.boss = p.boss();
    for (UiSuitor &x : o.future.suitors)
        x.note = p.beside_interest(x, o.offers);
}

} // namespace home13
