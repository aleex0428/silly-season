// What the previews and the bench draw without waiting for the market to move: a front page of each kind, a band, and
// everything that comes on screen by itself, one after another.

namespace {
namespace board {

constexpr int kSamples = 5;
v13::UiFront sample_front(const ss::text::Lang &l, int which)
{
    using Kind = v13::UiFront::Kind;
    auto T = [&](const char *en) { return tr(l, en); };
    constexpr uint32_t kWil = 0x1668E3, kAmr = 0x1F8F6D, kRbr = 0x2F5FC4;
    switch (which) {
    case 1:
        return {Kind::signing, Status::confirmed, "", "SAI", strf(T("Confirmed after Round %d"), 12), home13::words(T("%1 signs for %2"), "Sainz", "Aston Martin"),
                strf(T("%d to %d"), 2026, 2028), home13::words(T("Takes over from %1"), "Alonso"), kWil, kAmr};
    case 2:
        return {Kind::rumour, Status::rumour, "", "HAD", strf(T("Rumour, %d%% likely"), 41), home13::words(T("%1 are looking at %2"), "Red Bull Racing", "Hadjar"),
                "Paddock Confidential", strf(T("Reliability: %d of 5"), 3), 0, kRbr};
    case 3:
        return {Kind::retirement, Status::completed, "", "ALO", T("Leaves at the end of the season"), home13::words(T("%1 says goodbye"), "Alonso"), "Aston Martin",
                strf(T("Races: %d. Wins: %d. Podiums: %d"), 425, 32, 106), kAmr, 0};
    case 4:
        return {Kind::you, Status::confirmed, "", "NOR", "McLaren", strf(T("Under contract until %d"), 2027), "", "", 0, 0xFF8000};
    default:
        return {Kind::none, Status::unavailable, "", "SS", "", T("The market is quiet"), T("The paddock starts talking after the first races"), "", 0, 0};
    }
}

v13::UiBand sample_band(const ss::text::Lang &l)
{
    v13::UiBand b;
    b.letters = "SAI";
    b.kicker = tr(l, status_name(Status::confirmed));
    b.title = home13::words(tr(l, "%1 signs for %2"), "Sainz", "Aston Martin");
    b.text = home13::words(tr(l, "From %1"), "Williams") + ", " + strf(tr(l, "%d to %d"), 2026, 2028) + ". " + home13::words(tr(l, "Takes over from %1"), "Alonso") + ".";
    b.from = 0x1668E3;
    b.to = 0x1F8F6D;
    return b;
}

// everything that comes on screen, in turn, with this career's teams
#pragma optimize("", off) // samples only: the optimiser takes minutes over so many texts
UiShow sample_show()
{
    using v13::ShowKind;
    static int next = 0;
    OverlayData &d = g_ov;
    const ss::text::Lang &l = d.lang;
    auto T = [&](const char *en) { return std::string(tr(l, en)); };
    const UiTeam a = !d.teams.empty() ? d.teams[0] : UiTeam{}, b = d.teams.size() > 1 ? d.teams[1] : a;
    const std::string who = b.seat[0].name.empty() ? "Carlos Sainz" : b.seat[0].name;
    UiShow w;
    w.kind = ShowKind::band;
    ss::NewsItem &n = w.story;
    n.round = 3;
    switch (next++ % 14) {
    case 0: w.band = sample_band(l); break;
    case 1:
        w.band = sample_band(l);
        w.band.letters = "ALO", w.band.status = Status::completed, w.band.to = 0, w.band.from = 0x1F8F6D;
        w.band.kicker = T("Leaves at the end of the season");
        w.band.title = home13::words(tr(l, "%1 says goodbye"), "Alonso");
        w.band.text = strf(tr(l, "Career: races %d, wins %d, podiums %d, titles %d."), 425, 32, 106, 2);
        break;
    case 2:
        w.band = sample_band(l);
        w.band.compact = true, w.band.letters = "BEA", w.band.from = w.band.to = 0xE8002D;
        w.band.kicker = strf(tr(l, "Round %d"), 4);
        w.band.title = home13::words(tr(l, "%1 stands in for %2"), "Bearman", "Leclerc");
        break;
    case 3: w.kind = ShowKind::interest, w.alert = {a.name, a.code, a.col, 84, false}; break;
    case 4: w.kind = ShowKind::interest, w.alert = {b.name, b.code, b.col, 41, true}; break;
    case 5:
        w.kind = ShowKind::press;
        d.press_pending = true, d.press_id = -1;
        d.press_question = ss::text::q_future(l, 0, a.name);
        d.press_answers = {T("Confirmed"), T("Rumour"), T("Rejected")};
        break;
    case 6: w.kind = ShowKind::yours, n.kind = "player", n.to = a.id, n.title = ss::text::upper(home13::words(tr(l, "%1 want you"), a.name)), n.body = strf(tr(l, "Interest: %d%%."), 84); break;
    case 7: w.kind = ShowKind::story, n.kind = "rumour", n.to = a.id, n.title = ss::text::upper(home13::words(tr(l, "%1 are looking at %2"), a.name, home13::surname(who))); break;
    case 8: w.kind = ShowKind::strip, w.strip = {ss::text::upper(T("Deadline day: 2 races left")), "", 2}; break;
    case 9:
        w.kind = ShowKind::report;
        d.report = {-1, 3, d.rounds, 5, 4, 2, 3, 84.3f, 0.8f, {}, 0, "official", ss::text::upper(home13::words(tr(l, "%1 signs for %2"), home13::surname(who), a.name)), ""};
        break;
    case 10:
        w.kind = ShowKind::before;
        d.before = {-1, strf(tr(l, "Before Round %d"), 4), strf(tr(l, "Races until the market closes: %d"), 21),
                    {{true, Status::negotiating, "", 0, home13::words(tr(l, "%1 and you"), a.name), "72%"},
                     {false, Status::pending, b.code, b.col, home13::words(tr(l, "%1 is under pressure"), home13::surname(who)), ""}}};
        break;
    case 11:
        w.kind = ShowKind::awards;
        d.awards_pending = d.year;
        d.awards.erase(std::remove_if(d.awards.begin(), d.awards.end(), [&](const UiAward &x) { return x.year == d.year; }), d.awards.end());
        if (d.drivers.size() > 1)
            d.awards.insert(d.awards.begin(), {{d.year, "rookie", d.drivers[1].name, ""}, {d.year, "constructors", a.name, ""}, {d.year, "champion", d.drivers[0].name, ""}});
        break;
    case 12:
        w.kind = ShowKind::cover;
        d.cover_pending = d.year + 1;
        d.cover_moves.clear();
        for (size_t i = 0; i + 1 < d.teams.size() && i < 7; ++i)
            d.cover_moves.push_back({d.year, 0, d.teams[i].seat[0].name, "", "", d.teams[i].code, d.teams[i + 1].code, "transfer", d.teams[i].col, d.teams[i + 1].col});
        break;
    default:
        w.kind = ShowKind::summary;
        n.title = strf("%s %d", ss::text::upper(T("Market")).c_str(), d.year);
        n.body = strf(tr(l, "Moves this winter: %d"), 7) + "\n" + home13::words(tr(l, "%1 signs for %2"), who, a.name) + "\n" + home13::words(tr(l, "%1 says goodbye"), "Alonso");
        break;
    }
    return w;
}

#pragma optimize("", on)

} // namespace board
} // namespace
