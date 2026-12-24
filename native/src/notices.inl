// 1.3.0: the bell: which stories the player has read, kept with the career. Nothing of the market reads it. Included by
// market.cpp after phase7.inl.

namespace {
constexpr size_t kOwnNotices = 60;

// the exceptions of news the market no longer keeps say nothing
void tidy_notices(State &st)
{
    const int first = st.news.empty() ? st.next_news_id : st.news.front().id;
    st.notices.flipped.erase(st.notices.flipped.begin(), st.notices.flipped.lower_bound(first));
}

void save_notices(const State &st, Value &v)
{
    const State::Notices &n = st.notices;
    if (n.read_to < 0)
        return; // never used: the save stays as 1.2 wrote it
    Value flipped = Value::array(), own = Value::array();
    for (int id : n.flipped)
        flipped.push_back(id);
    for (const State::Notices::Own &o : n.own)
        own.push_back(Value::object({{"id", o.id}, {"year", o.year}, {"round", o.round}, {"kind", o.kind}, {"team", o.team},
                                     {"value", o.value}, {"read", o.read}}));
    v["notices"] = Value::object({{"read_to", n.read_to}, {"flipped", std::move(flipped)}, {"own", std::move(own)}, {"next", n.next_own}, {"before", n.before}});
}

void load_notices(State &st, const Value &v)
{
    State::Notices n;
    if (v.is_object())
        n.read_to = std::clamp(static_cast<int>(v["read_to"].as_int(-1)), -1, std::max(0, st.next_news_id - 1));
    if (n.read_to < 0) {
        st.notices = {};
        return;
    }
    if (const json::Array *a = v["flipped"].if_array())
        for (const Value &x : *a)
            if (const int id = static_cast<int>(x.as_int()); id > 0 && id < st.next_news_id)
                n.flipped.insert(id);
    int lowest = 0;
    if (const json::Array *a = v["own"].if_array())
        for (const Value &x : *a) {
            State::Notices::Own o{static_cast<int>(x["id"].as_int()), static_cast<int>(x["year"].as_int()), static_cast<int>(x["round"].as_int()),
                                  std::string(x["kind"].as_string()), std::string(x["team"].as_string()), static_cast<int>(x["value"].as_int()),
                                  x["read"].as_bool()};
            if (o.id >= 0 || (o.kind != "keen" && o.kind != "cooled") || n.own.size() >= kOwnNotices)
                continue;
            lowest = std::min(lowest, o.id);
            n.own.push_back(std::move(o));
        }
    n.before = static_cast<int>(v["before"].as_int());
    n.next_own = std::max({1, static_cast<int>(v["next"].as_int(1)), 1 - lowest});
    st.notices = std::move(n);
}
} // namespace

void notices_start(State &st)
{
    if (st.notices.read_to < 0)
        st.notices.read_to = std::max(0, st.seen_news);
}

bool notice_unread(const State &st, int id)
{
    const State::Notices &n = st.notices;
    if (id < 0) {
        for (const State::Notices::Own &o : n.own)
            if (o.id == id)
                return !o.read;
        return false;
    }
    if (n.read_to < 0)
        return id > st.seen_news;
    return (id > n.read_to) != (n.flipped.count(id) > 0);
}

void notice_mark(State &st, int id, bool read)
{
    notices_start(st);
    State::Notices &n = st.notices;
    if (id < 0) {
        for (State::Notices::Own &o : n.own)
            if (o.id == id)
                o.read = read;
        return;
    }
    if (std::none_of(st.news.begin(), st.news.end(), [&](const NewsItem &x) { return x.id == id; }))
        return; // the market dropped it meanwhile
    if ((id > n.read_to) == read)
        n.flipped.insert(id);
    else
        n.flipped.erase(id);
    tidy_notices(st);
}

void notices_read_all(State &st)
{
    st.notices.read_to = st.next_news_id - 1;
    st.notices.flipped.clear();
    for (State::Notices::Own &o : st.notices.own)
        o.read = true;
}

int add_own_notice(State &st, const std::string &kind, const std::string &team, int value)
{
    notices_start(st);
    State::Notices &n = st.notices;
    for (const State::Notices::Own &o : n.own)
        if (o.year == st.year && o.round == st.round && o.team == team && o.kind == kind)
            return 0;
    const int id = -n.next_own++;
    n.own.push_back({id, st.year, st.round, kind, team, value, false});
    if (n.own.size() > kOwnNotices)
        n.own.erase(n.own.begin(), n.own.end() - static_cast<long>(kOwnNotices));
    return id;
}
