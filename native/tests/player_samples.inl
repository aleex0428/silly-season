// 1.4.0: a career with offers, a boss and memories, for the previews and the bench: put into the market the engine played,
// and shown through the panel's own builders (player_data.inl). Included by overlay_preview.cpp after samples.inl.

namespace {
namespace player_samples {

constexpr const char *kLongName = "Wilhelmina van der Garde-H\xC3\xBClkenberg";

ss::Settings settings_in(const std::string &lang)
{
    ss::Settings s;
    s.lang = lang;
    s.rumours = ss::Rumours::many;
    s.intensity = ss::Intensity::lively;
    s.any_team = true;
    return s;
}

enum class Offers { three, asked_once, used, agreed, signed_up, staying, closed, none };

// his contract ends this season; three teams call, his own one of them
void put(ss::State &st, Offers which)
{
    ss::PlayerCareer &me = st.me;
    ss::Driver &d = *st.driver(st.player);
    d.contract = st.year;
    me = {};
    me.contract_read = st.season_index;
    me.next_offer = 10;
    auto offer = [&](int id, const char *team, const char *role, int goal, int until, const char *state, bool own = false) -> ss::Offer & {
        const ss::Team *t = st.team(team);
        ss::Offer o;
        o.id = id, o.team = team, o.role = role, o.goal = goal, o.made = st.round, o.until = until, o.state = state, o.own = own;
        o.mate = t->seats[0] == st.player ? t->seats[1] : t->seats[0];
        me.offers.push_back(o);
        return me.offers.back();
    };
    offer(1, "forceindia", "first", 8, st.round + 2, "open");
    offer(2, "renault", "equal", 10, st.round + 3, "asked").ask = "role";
    offer(3, "williams", "equal", 9, st.round + 4, "open", true);
    // his principal: what moved his trust, what he asks, what he was asked
    const ss::Team *own = st.team(st.player_team);
    me.boss = {own->id, own->tp_name, 64.0f, st.year, 4, true, 1, 0, {}};
    const std::string mate = own->seats[0] == st.player ? own->seats[1] : own->seats[0];
    me.boss.log = {{st.year, st.round - 3, 3, "duel_up", mate}, {st.year, st.round - 1, -6, "press_open", ""}, {st.year, st.round, 4, "race_up", "2"}};
    me.requests = {{"signing", "", "no_money", st.year, 4, 6}, {"mate", "carlos_sainz-jr", "trying", st.year, st.round - 1, st.round}};
    me.promises = {{"deal", own->id, "kept", st.year - 1, 20, 10}, {"stay", own->id, "open", st.year, 5}};
    switch (which) {
    case Offers::three: break;
    case Offers::asked_once:
        me.offers[0].ask = "goal";
        me.offers[0].until = st.round;
        break;
    case Offers::used: me.offers[0].used = true; break;
    case Offers::agreed:
    case Offers::signed_up:
        me.offers[0].state = which == Offers::agreed ? "accepted" : "signed";
        me.offers[1].state = me.offers[2].state = "declined";
        me.promises.push_back({"deal", "forceindia", "open", st.year, st.round});
        break;
    case Offers::staying:
        me.offers[2].state = "accepted";
        me.offers[0].state = me.offers[1].state = "declined";
        break;
    case Offers::closed:
        me.offers[0].state = "expired";
        me.offers[1].state = "withdrawn";
        me.offers[2].state = "withdrawn";
        offer(4, "haas", "second", 0, st.round, "declined");
        break;
    case Offers::none: me.offers.clear(); break;
    }
}

// what people remember of a driver, and his rivals
void put_story(ss::State &st, const std::string &id, bool full)
{
    ss::Driver &d = *st.driver(id);
    const int y = st.year;
    d.milestones = {{"debut", "williams", "", y - 7, 1, 2}, {"win", "williams", "", y - 6, 9, 3}, {"sacked", "renault", "", y - 4, 14, 4}, {"title", "mclaren", "", y - 2, 24, 5},
                    {"rivalry", "", "oliver_bearman", y - 1, 11, 3}};
    if (full) {
        d.milestones.push_back({"left", "mclaren", "", y - 1, 24, 2});
        d.milestones.push_back({"deal_off", "ferrari", "", y, 1, 5});
        d.milestones.push_back({"farewell", d.team, "", y, 24, 5});
    }
    auto rival = [&](const char *other, const char *cause, int level) {
        if (id != other && st.driver(other))
            st.rivalries.push_back({std::min(id, std::string(other)), std::max(id, std::string(other)), cause, level, y - 1});
    };
    rival("oliver_bearman", "incident", 3);
    rival("gabriel_bortoleto", "seat", 1);
    if (full)
        rival("lando_norris", "mates", 2), rival("alexander_albon", "press", 2);
}

// a story of his, as the engine tells it
ss::NewsItem story(const ss::State &st, const char *topic, const char *team, const std::string &body)
{
    ss::NewsItem n;
    n.id = 98000, n.year = st.year, n.round = st.round, n.kind = "player", n.topic = topic;
    n.driver = st.player, n.to = team;
    n.from = n.to == st.player_team ? std::string() : st.player_team;
    n.body = body;
    return n;
}

} // namespace player_samples
} // namespace
