// 1.3.0: builds the bell's list (notices_data.hpp) and decides which stories go on screen and before which (queue.hpp).
// Flow thread, g_lock held. Included by plugin.cpp after pages_data.inl.

namespace home13 {
using ::v13::ShowKind;
using ::v13::UiNotice;
using ::v13::UiNotices;

// 1.4.0: what a story of the player's own part tells (ss::NewsItem::topic): the state it shows, and whether it comes on
// screen, 1 the most urgent (0: on the bell only)
struct Topic {
    const char *name;
    Status status;
    int call;
};
constexpr Topic kTopics[] = {
    {"offer_last", Status::pending, 1},
    {"offer", Status::negotiating, 2},
    {"offer_yes", Status::confirmed, 3},      {"offer_no", Status::rejected, 3},       {"offer_out", Status::cancelled, 3},
    {"offer_gone", Status::cancelled, 3},     {"no_renewal", Status::rejected, 4},     {"deal_kept", Status::completed, 4},
    {"deal_off", Status::cancelled, 4},       {"deal_broken", Status::cancelled, 4},   {"boss_trying", Status::negotiating, 4},
    {"boss_no", Status::rejected, 4},         {"boss_done", Status::confirmed, 4},     {"boss_failed", Status::rejected, 4},
    {"agent_warn", Status::rejected, 2},      {"agent_close", Status::negotiating, 3},  {"agent_caught", Status::rejected, 4}, // 1.4.2
    {"pick_off", Status::cancelled, 3},
    // what he has just done himself, and what can wait
    {"agent_leak", Status::negotiating, 0},
    {"offer_accepted", Status::pending, 0},   {"offer_declined", Status::rejected, 0}, {"offer_expired", Status::cancelled, 0},
    {"offer_used", Status::negotiating, 0},   {"offer_refused", Status::rejected, 0},  {"offer_signed", Status::confirmed, 0},
    {"offer_elsewhere", Status::cancelled, 0}, {"word_kept", Status::completed, 0},    {"word_broken", Status::rejected, 0},
};
const Topic *topic_of(const std::string &name)
{
    for (const Topic &t : kTopics)
        if (name == t.name)
            return &t;
    return nullptr;
}
bool about_offers(const std::string &topic) { return topic.rfind("offer", 0) == 0 || topic.rfind("deal_", 0) == 0 || topic == "no_renewal"; }

// the stories of one driver and one team in a season are one notification, as on the News page. 1.4.0: an offer has its own,
// from the first call to the end; what his boss says, what the paddock remembers and how a talent grows stand alone
std::string story_key(const ss::NewsItem &n)
{
    if (n.driver.empty() || n.kind == "memory" || n.kind == "growth" || (!n.topic.empty() && !about_offers(n.topic)))
        return {};
    return (n.topic.empty() ? "" : "offers|") + n.driver + "|" + n.to + "|" + std::to_string(n.year);
}

// how many notifications have something unread: the bell's number, for the game's own menus
int unread_notices(const ss::State &st)
{
    std::set<std::string> told;
    int n = 0;
    for (const ss::NewsItem &x : st.news)
        if (ss::notice_unread(st, x.id))
            if (const std::string key = story_key(x); key.empty() || told.insert(key).second)
                ++n;
    for (const ss::State::Notices::Own &o : st.notices.own)
        n += !o.read && st.team(o.team);
    return n;
}

// which of the overlays the player asked for: 0 only what is about him, 1 what matters, 2 all of it
int screen_level() // -1: nothing, all of it on the bell
{
    const std::string_view want = on_screen;
    return want == "all" ? 2 : want == "minimum" ? 0 : want == "none" ? -1 : 1;
}

struct NoticeBuilder {
    const HomeBuilder &b;
    const ss::State &st;

    struct Route {
        int priority = 7; // on screen, 1 first
        int level = 2;    // shown from this screen_level() on
        bool yours = false;
    };
    static bool one_of(const std::string &k, std::initializer_list<const char *> all)
    {
        return std::any_of(all.begin(), all.end(), [&](const char *x) { return k == x; });
    }
    bool yours(const ss::NewsItem &n) const { return one_of(n.kind, {"player", "press", "press_reply"}) || b.me(b.about(n)); }

    Route route(const ss::NewsItem &n) const
    {
        const std::string &k = n.kind;
        if (k == "press_reply") // what he just answered
            return {7, 2, true};
        if (k == "press")
            return {2, press_popup ? 3 : 0, true}; // the question itself comes on screen
        if (k == "review") // the season's summary, when the market closes
            return {4, 1};
        if (!n.topic.empty() && k == "player") {
            const Topic *t = topic_of(n.topic);
            return {2, t && t->call ? 0 : 3, true};
        }
        if (yours(n))
            return {k == "official" ? 1 : 2, 0, true};
        if (k == "standin") return {1, 1};
        if (one_of(k, {"official", "retirement", "farewell", "sacking", "swap", "deadline"})) return {3, 1};
        if (one_of(k, {"standin_return", "reserve"})) return {4, 2};
        if (one_of(k, {"collapse", "refusal", "wants_out", "talks"})) return {5, 2};
        if (one_of(k, {"rumour", "domino"})) return {6, 2};
        // what a team or a driver is up to: only of the teams he follows
        auto followed = [&](const std::string &team) { return !team.empty() && std::find(st.followed.begin(), st.followed.end(), team) != st.followed.end(); };
        const ss::Driver *d = st.driver(n.driver);
        const bool any = n.driver.empty() && n.to.empty() && n.from.empty();
        return {7, any || followed(n.to) || followed(n.from) || (d && followed(d->team)) ? 2 : 3};
    }

    unsigned groups(const ss::NewsItem &n) const
    {
        const std::string &k = n.kind;
        unsigned g = yours(n) ? ::v13::kAboutYou : 0;
        const bool renewal = k == "official" && !n.to.empty() && n.to == n.from && n.topic != "goes_on";
        if ((k == "official" && !renewal) || one_of(k, {"swap", "domino", "retirement", "farewell", "sacking", "grid", "reserve", "talents"}))
            g |= ::v13::kSignings;
        if (renewal || one_of(k, {"collapse", "refusal", "clause", "wants_out"}) || about_offers(n.topic))
            g |= ::v13::kContracts;
        if (one_of(k, {"rumour", "talks"}))
            g |= ::v13::kRumours;
        if (one_of(k, {"standin", "standin_return", "overtakes", "incidents", "reliability", "pressure", "feud", "deadline", "memory", "growth"}))
            g |= ::v13::kRaces;
        return g;
    }
    int priority(const ss::NewsItem &n) const
    {
        const std::string &k = n.kind;
        const bool renewal = k == "official" && n.to == n.from && n.topic != "goes_on";
        if (yours(n) ? k != "press_reply" : (k == "official" && !renewal) || one_of(k, {"retirement", "sacking", "standin"}) || n.topic == "first_title")
            return 0;
        return renewal || one_of(k, {"memory", "talks", "collapse", "refusal", "swap", "farewell", "deadline", "grid", "standin_return", "wants_out", "clause"}) ? 1 : 2;
    }

    // a story with the names as people say them. It hardly ever changes, and there are 200: kept by its number
    void tidy(const ss::NewsItem &n, std::string &title, std::string &body) const
    {
        struct Kept {
            std::string raw_title, raw_body, title, body;
        };
        static std::unordered_map<int, Kept> kept; // flow thread
        static size_t names_were = 0;
        if (b.names->mark != names_were || kept.size() > 600) {
            kept.clear();
            names_were = b.names->mark;
        }
        Kept &k = kept[n.id];
        if (k.raw_title != n.title || k.raw_body != n.body) {
            k = {n.title, n.body, n.title, n.body};
            b.names->text(k.title);
            b.names->text(k.body);
        }
        title = k.title;
        body = k.body;
    }

    void who(UiNotice &u, const std::string &driver, const std::string &team) const
    {
        if (st.driver(driver)) {
            u.driver_id = driver;
            u.driver = b.name(driver);
        }
        if (st.team(team)) {
            u.team_id = team;
            u.team = b.team(team);
        }
    }

    UiNotices all() const
    {
        UiNotices o;
        std::unordered_map<std::string, size_t> story;
        o.list.reserve(st.news.size() + st.notices.own.size());
        for (auto it = st.news.rbegin(); it != st.news.rend(); ++it) {
            const bool unread = ss::notice_unread(st, it->id);
            const std::string key = story_key(*it);
            if (!key.empty())
                if (auto f = story.find(key); f != story.end()) {
                    UiNotice &top = o.list[f->second];
                    top.ids.push_back(it->id);
                    top.unread = top.unread || unread;
                    if (std::string title, body; top.older.size() < 4) {
                        tidy(*it, title, body);
                        top.older.push_back(std::move(title));
                    }
                    continue;
                }
            if (!key.empty())
                story[key] = o.list.size();
            UiNotice u;
            u.id = it->id;
            u.ids = {it->id};
            u.year = it->year;
            u.round = it->round;
            u.kind = it->kind;
            u.topic = it->topic;
            tidy(*it, u.title, u.body);
            who(u, b.about(*it), !it->to.empty() ? it->to : it->from);
            u.groups = groups(*it);
            u.priority = priority(*it);
            u.unread = unread;
            if (about_offers(u.topic) && u.year == st.year)
                for (const ::v13::UiOffer &x : b.o.offers.list)
                    u.offer = u.offer || (x.live && x.status == Status::negotiating && x.team_id == it->to);
            o.list.push_back(std::move(u));
        }
        for (const ss::State::Notices::Own &n : st.notices.own) {
            if (!st.team(n.team))
                continue;
            UiNotice u;
            u.id = n.id;
            u.ids = {n.id};
            u.year = n.year;
            u.round = n.round;
            u.kind = n.kind;
            who(u, {}, n.team);
            u.title = ss::text::upper(words(n.kind == "keen" ? b.T("%1 want you") : b.T("%1 have cooled on you"), u.team)); // as the headlines around it
            u.body = ss::text::strf(b.T("Interest: %d%%."), n.value);
            u.groups = ::v13::kAboutYou;
            u.priority = 0;
            u.unread = !n.read;
            o.list.push_back(std::move(u));
        }
        std::stable_sort(o.list.begin(), o.list.end(), [](const UiNotice &x, const UiNotice &y) {
            return x.year != y.year ? x.year > y.year : x.round != y.round ? x.round > y.round : x.priority < y.priority;
        });
        o.count();
        return o;
    }
};

UiNotices build_notices(const ss::State &st, const ss::Settings &s, const OverlayData &o)
{
    const HomeBuilder b{st, s, o, o.lang, tidy_of(st)};
    return NoticeBuilder{b, st}.all();
}

// the stories told since the last time, for the screen: what isn't chosen for it is on the bell
std::vector<UiShow> new_shows(ss::State &st, const ss::Settings &s, const OverlayData &o, const ::v13::Stamp &now)
{
    std::vector<UiShow> out;
    const HomeBuilder b{st, s, o, o.lang, tidy_of(st)};
    const NoticeBuilder notices{b, st};
    const int level = screen_level();
    for (ss::NewsItem &n : st.news) {
        if (n.id <= st.banner_news)
            continue;
        st.banner_news = n.id;
        const NoticeBuilder::Route r = notices.route(n);
        const bool review = n.kind == "review";
        if (r.level > level || n.shown || (n.body.find('\n') != std::string::npos) != review)
            continue;
        UiShow w;
        w.id = n.id;
        w.priority = r.priority;
        w.yours = r.yours;
        w.counts = !review;
        w.at = now;
        if (const Topic *t = topic_of(n.topic); t && t->call && r.yours) { // his offers and his boss: with somewhere to go
            w.kind = ShowKind::yours;
            w.call = t->call;
            w.told = PlayerBuilder{b, st, s, o}.call(n);
            w.story = n;
            b.names->text(w.story.title);
            b.names->text(w.story.body);
        } else if (other_band(st, s, o, n, w.band)) {
            w.kind = ShowKind::band;
        } else if (n.kind == "deadline") {
            w.kind = ShowKind::strip;
            w.strip = {n.title, n.body, ss::deadline_races_left(st)};
        } else if (band_of(st, s, o, n, w.band)) {
            w.kind = ShowKind::band;
        } else {
            w.kind = review ? ShowKind::summary : r.yours ? ShowKind::yours : ShowKind::story;
            w.story = n;
            b.names->text(w.story.title);
            b.names->text(w.story.body);
        }
        if (s.news != ss::NewsFilter::none)
            n.shown = true; // the pop-ups are on: they leave it to the screen
        out.push_back(std::move(w));
    }
    return out;
}

// the teams that want him. One that did still does until its interest falls well below what made it ask: around the line
// it would come and go every race
constexpr int kStillKeen = 55;
std::set<std::string> keen_teams(const OverlayData &o, const std::set<std::string> &before)
{
    std::set<std::string> now;
    for (const UiSuitor &x : o.future.suitors)
        if (x.status == "keen" || (x.status != "own" && before.count(x.id) && x.interest >= kStillKeen))
            now.insert(x.id);
    return now;
}
// the ones the bell last said wanted him this season: a career loaded again goes on from there
std::set<std::string> told_keen(const ss::State &st)
{
    std::set<std::string> keen;
    for (const ss::State::Notices::Own &n : st.notices.own)
        if (n.year == st.year)
            n.kind == "keen" ? void(keen.insert(n.team)) : void(keen.erase(n.team));
    return keen;
}

// a team that starts or stops wanting him: a notification; of several at once, the two keenest on screen
void interest_changes(ss::State &st, const OverlayData &o, const std::set<std::string> &before, const std::set<std::string> &after, const ::v13::Stamp &now, std::deque<UiShow> &out)
{
    // a team that stops asking because he signed, or because the market closed, didn't cool on him
    const bool settled = st.finalised || o.offers.deal || std::any_of(st.deals.begin(), st.deals.end(), [&](const ss::Deal &d) {
                             return d.driver == st.player && d.year > st.year && d.stage == ss::Stage::official && !d.fake;
                         });
    const std::shared_ptr<const Tidy> names = tidy_of(st);
    std::vector<const UiSuitor *> teams;
    for (const UiSuitor &x : o.future.suitors)
        teams.push_back(&x);
    std::stable_sort(teams.begin(), teams.end(), [](const UiSuitor *x, const UiSuitor *y) { return x->interest > y->interest; });
    int on = 0;
    for (const UiSuitor *team : teams) {
        const UiSuitor &x = *team;
        const bool was = before.count(x.id) > 0, is = after.count(x.id) > 0;
        if (was == is || (was && settled) || x.status == "own")
            continue;
        // 1.4.0: agreed with one, who else asks leads nowhere; and a team with an offer has said it already
        if (is && (o.offers.deal || std::any_of(o.offers.list.begin(), o.offers.list.end(), [&](const ::v13::UiOffer &y) { return y.team_id == x.id; })))
            continue;
        const int id = ss::add_own_notice(st, is ? "keen" : "cooled", x.id, x.interest);
        if (!id || ++on > 2)
            continue;
        UiShow w;
        w.id = id;
        w.kind = ShowKind::interest;
        w.priority = 2;
        w.yours = w.counts = true;
        w.at = now;
        w.alert = {x.name, x.code, x.col, x.interest, !is};
        names->name(w.alert.team);
        out.push_back(std::move(w));
    }
}

} // namespace home13
