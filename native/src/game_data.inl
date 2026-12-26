namespace game_data {

using rd::count;
using rd::i32;
using rd::ptr;
using rd::u32;
using rd::u8;

struct Finish {
    uint32_t stat = 0; // the driver's stat id
    int position = 0;  // 1.., 0 when not classified
    uint32_t status = 0; // 1.1.3: the record's last word (+0xc): logged per round, its meaning still to be seen in game
    // 1.2.9: which of the game's driver tables the stat id is of (SWOFTY_STANDINGS_KIND_*: 1 its database, above that a
    // created driver); 0 when the launcher doesn't say (before 1.13.12)
    uint8_t kind = SWOFTY_STANDINGS_KIND_UNKNOWN;
};
using Round = std::vector<Finish>;

// 1.2.9: the kind of each driver of career::standings(), which gives only his number: a created driver can have a stock
// driver's. The championship snapshot tells it (launcher 1.13.12) and lists the same drivers in the same order; one
// that doesn't match line by line (it is up to a second old) says nothing.
std::vector<uint8_t> driver_kinds(const career::Standings &s)
{
    namespace sd = swofty::standings;
    std::vector<uint8_t> out(s.drivers.size(), uint8_t(SWOFTY_STANDINGS_KIND_UNKNOWN));
    if (!sd::available())
        return out;
    const auto season = sd::season();
    const std::vector<sd::Row> rows = sd::drivers();
    if (!season || season->season_index != s.season_index || rows.size() != s.drivers.size())
        return out;
    for (size_t i = 0; i < rows.size(); ++i)
        if (rows[i].driver != s.drivers[i].driver_stat || rows[i].points != s.drivers[i].points)
            return out;
    for (size_t i = 0; i < rows.size(); ++i)
        out[i] = rows[i].driver_kind;
    return out;
}

int read_results_api(std::vector<Round> &rounds, std::string &why)
{
    rounds.clear();
    std::optional<career::Standings> s = career::standings();
    if (!s)
        return 0;
    const std::vector<uint8_t> kinds = driver_kinds(*s);
    for (int r = 0; r < s->rounds; ++r) {
        // the round's results sessions in the order the drivers list them, and each one's finishes
        std::vector<uint32_t> order;
        std::map<uint32_t, Round> by_session;
        for (size_t i = 0; i < s->drivers.size(); ++i) {
            const career::StandingsDriver &d = s->drivers[i];
            if (r >= int(d.rounds.size()))
                continue;
            for (const career::StandingsFinish &f : d.rounds[size_t(r)].finishes) {
                if (!by_session.count(f.session))
                    order.push_back(f.session);
                by_session[f.session].push_back({d.driver_stat, f.position, f.status, kinds[i]});
            }
        }
        const Round *best = nullptr;
        uint32_t best_session = 0;
        bool have_race_id = false;
        for (uint32_t session : order) {
            const Round &result = by_session.at(session);
            const bool race_id = session >= 15 && session <= 17;
            const bool preferred = race_id ? !have_race_id || session > best_session
                                           : !have_race_id && (!best || result.size() >= best->size());
            if (preferred) {
                best = &result;
                best_session = session;
                have_race_id = race_id;
            }
        }
        // 1.1.52: each round's results sessions once in the log (number x cars): a sprint weekend's tell which
        // number the sprint has, for sprints to count in a later version
        static std::set<std::string> said;
        if (order.size() > 1) {
            std::string line = "season " + std::to_string(s->season_index) + " round " + std::to_string(r + 1) + ":";
            for (uint32_t session : order)
                line += " " + std::to_string(session) + "x" + std::to_string(by_session[session].size());
            if (said.insert(line).second)
                swofty::log("[silly-season] results: %s; the race taken: session %u", line.c_str(), best_session);
        }
        if (!best || best->empty())
            break; // the first round not run yet: the season so far ends here
        if (best->size() < 10 || best->size() > 30) {
            why = "round " + std::to_string(r + 1) + ": " + std::to_string(best->size()) + " classified cars";
            rounds.clear();
            return -1;
        }
        std::set<int> seen;
        Round round;
        for (const Finish &f : *best) {
            if (f.position == 0)
                continue;
            if (f.position < 1 || f.position > 30 || !seen.insert(f.position).second) {
                why = "round " + std::to_string(r + 1) + ": positions that don't add up";
                rounds.clear();
                return -1;
            }
            round.push_back(f);
        }
        if (round.empty())
            break;
        std::sort(round.begin(), round.end(), [](const Finish &a, const Finish &b) { return a.position < b.position; });
        rounds.push_back(std::move(round));
    }
    return 1;
}

inline const char *g_results_route = "none"; // which way the last read went, for the log

bool read_results(std::vector<Round> &rounds, std::string &why)
{
    int api = read_results_api(rounds, why);
    g_results_route = "the launcher's standings";
    if (api == 0) {
        why = "the launcher doesn't serve the standings here (an older launcher, or an unproven game build)";
        return false;
    }
    return api > 0;
}

struct Meeting {
    uint32_t id = 0, team = 0, reason = 0; // team: the stat id
};

void *contracts_manager()
{
    void *c = career::component("DriverCareerContractsManagerComponent");
    return c ? c : career::component("k_Career_DriverCareerContractsManagerComponentDesc");
}

// 1.2.7: a driver's running contract in the game (Driver Career only): the SDK's DriverCareerContractsManagerComponent
// (contract_owner), DriverCareerContractOwner (its slots of {?, DriverContract *}) and DriverContract, whose record
// says the seasons signed (+0x20) and the season index it ends in (+0x24, as Career_Build_DriverContract fills it).
struct Contract {
    uint32_t team = 0; // the stat id
    int seasons = 0, end_season = 0;
    bool broken = false; // 1.4.0: he broke it in the contract hub (the removed reason, +0x12, is 10): it ends this season
};
bool read_contract(uint32_t driver_key, Contract &out)
{
    void *c = contracts_manager();
    uintptr_t owner = c ? ptr(reinterpret_cast<uintptr_t>(c) + 0x350) : 0;
    if (!owner)
        return false;
    uintptr_t b = ptr(owner + 0x298), e = ptr(owner + 0x2a0);
    size_t n = count(b, e, 0x10, 4096);
    for (size_t i = 0; i < n; ++i) {
        uintptr_t k = ptr(b + i * 0x10 + 8);
        if (!k || !u8(k + 0x2c) || u32(k + 0x50) != driver_key)
            continue;
        out = {u32(k) >> 16, i32(k + 0x20), i32(k + 0x24), u8(k + 0x12) == 10};
        return true;
    }
    return false;
}

// the player's current secret meeting with another team, when the game has one on his calendar
bool read_meeting(uint32_t player_stat, Meeting &out)
{
    void *c = contracts_manager();
    if (!c)
        return false;
    uintptr_t comp = reinterpret_cast<uintptr_t>(c);
    uintptr_t mb = ptr(comp + 0x3a8), me = ptr(comp + 0x3b0);
    size_t m = count(mb, me, 0x10, 64);
    for (size_t i = 0; i < m; ++i) {
        uintptr_t dm = ptr(mb + i * 0x10 + 8); // DriverSecretMeetings
        if (!dm || (u32(dm + 0x40) >> 16) != player_stat)
            continue;
        uintptr_t cur = ptr(dm + 0x18); // SecretMeeting {id, reason +0x14, team +0x20}
        if (!cur)
            return false;
        uint32_t team = u32(cur + 0x20);
        out = {u32(cur), team >= 0x10000 ? team >> 16 : team, u8(cur + 0x14)};
        if (!out.team || out.team >= 0x3fff)
            return false;
        // the game's meeting ids can be 0 (seen in game, 9 Nov): the meeting is told apart by its team,
        // its reason and the two words before the team (+0x18, +0x1c), never 0
        out.id = (out.team << 20) ^ (out.reason << 16) ^ (u32(cur + 0x18) << 4) ^ u32(cur + 0x1c) ^ u32(cur) ^ 0x5e5e0001u;
        return true;
    }
    return false;
}

} // namespace game_data
