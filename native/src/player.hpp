// 1.4.0: the player's own part of the market (the offers, his boss, what he asked and promised) and what the paddock
// remembers (each driver's milestones, the rivalries). Data only: offers.inl, boss.inl, growth.inl and memory.inl fill it,
// player_save.inl keeps it in the career's save. Design: his seat and his contract's years are always the game's own.
#pragma once
#include <map>
#include <string>
#include <vector>

namespace ss {

// a team's offer for next season
struct Offer {
    int id = 0;
    std::string team;
    std::string role = "equal"; // first, equal, second
    std::string mate;           // who would drive beside him, as the market sees it when it was made (not a promise)
    int goal = 0;               // what they expect in his first year: his place in the drivers' standings (0: nothing)
    int made = 0, until = 0;    // the round it came, and the last round he can answer
    std::string state = "open"; // open, asked, accepted, declined, expired, withdrawn, signed, closed (the season ended)
    std::string ask;            // the improvement he asked for: role, goal (once an offer)
    bool own = false;           // his own team's renewal
    bool used = false;          // he told his team about it
    bool warned = false;        // its last round was told
    bool operator==(const Offer &) const = default;
};

struct TrustChange {
    int year = 0, round = 0, change = 0;
    std::string why, about; // why: a key the texts know; about: a driver, a team, or a number as text
    bool operator==(const TrustChange &) const = default;
};

// his team principal: how much he trusts the player, and what he expects this season
struct Boss {
    std::string team, name; // whose trust this is: another team or another principal starts a new one
    float trust = 50;       // 0-100; 40 to 60 is the ordinary
    int goal_year = 0, goal_place = 0; // the team's place in the constructors' order
    bool goal_mate = false; // and to finish ahead of his team-mate
    int goal_told = 0;      // 1 told, 2 looked at mid-season, 3 judged at the end
    int duel = 0;           // races ahead of his team-mate minus races behind, since it last counted
    std::vector<TrustChange> log; // the latest changes, newest last (kTrustLog)
    bool operator==(const Boss &) const = default;
};
inline constexpr size_t kTrustLog = 6;

// something he asked his team for
struct Request {
    std::string kind, about; // mate (a driver), signing (a proven driver, no name)
    std::string state = "asked"; // asked, trying, no_contract, no_money, no_plan, done, failed
    int year = 0, asked = 0, answered = 0; // rounds
    bool operator==(const Request &) const = default;
};

// something he said he would do
struct Promise {
    std::string kind, team;     // stay, renew, deal (an offer he accepted)
    std::string state = "open"; // open, kept, broken
    int year = 0, round = 0;
    int goal = 0;               // deal: the place in the standings they expect of him in the season after; 0 once judged
    bool operator==(const Promise &) const = default;
};
inline constexpr size_t kPromises = 12;

// 1.4.3: a contract that still ran, made longer by hand (renew.inl). It is in the driver's contract from the first moment
struct Renewal {
    std::string driver, team;
    int until = 0, before = 0;    // its last season now, and the one it had
    int year = 0;                 // the season it was signed in: only then can he change his mind
    int older = 0;                // it goes on from one of an earlier season: that one's year
    int clause = 0;               // the driver's way out, and whether he wanted to leave: gone with the new contract
    bool wanted_out = false, told = false;
    bool operator==(const Renewal &) const = default;
};

// 1.4.2: a seat of next season the player has given by hand (manual.inl)
struct Pick {
    std::string team;
    int seat = 0;                 // 0 or 1, as next season's grid
    std::string driver;
    std::vector<std::string> out; // who has it otherwise (his contract, or a deal coming to it): worked out again each time
    std::vector<std::string> dropped; // who lost it for good: chosen before and told, or let go once the signing was official
    bool sealed = false;          // it is signed: nobody it touched has a contract to go back to
    int round = 0;                // when he chose it
    bool told = false;            // the paddock knows: what it breaks is broken. Until then nothing has happened
    int until = 0;                // 1.4.3: the last season of the contract he gives him; 0: the market says
    std::string swap;             // 1.4.3: the driver he changes places with, whose pick names this one
    std::vector<Renewal> shelved; // 1.4.3: this season's longer contracts that it leaves without effect: they are back with it
    bool operator==(const Pick &) const = default;
};

inline constexpr int kHandYears = 3; // one to three seasons at a time

// 1.4.2: his agent (agent.inl): what he asked for, and what it has brought so far
struct AgentNote {
    std::string kind, team; // times, lunch, call, visit, praise (a team's interest), boss, full, leak, caught
    int round = 0, change = 0;
    bool operator==(const AgentNote &) const = default;
};
struct Agent {
    std::string aim = "listen";      // listen, team (this one), better (any step up), stay
    std::string team;                // the team it works on: his choice, or the agent's when he wants something better
    int since = 0;                   // the round he asked for it (0: before the season)
    std::map<std::string, int> work; // team -> what the agent has added to its interest, kAgentMost at most
    std::vector<AgentNote> log;      // this season's, the newest last (kAgentLog)
    std::string leak_team;           // his team when it came out: its boss is the one who may find out
    int leak_year = 0, leak_round = 0; // the season he had it leaked that he listens to offers
    bool leak_judged = false;        // whether his boss found out is known
    std::vector<std::string> told;   // this season's messages, each once
    bool operator==(const Agent &) const = default;
};
inline constexpr int kAgentMost = 10;
inline constexpr size_t kAgentLog = 6;

// 1.4.2: a season in one page (yearbook.inl)
struct BookMoment {
    std::string kind, who, team; // who: a name; team: an id. kind: podium, win, best, title, first_win, sacked, bomb, torn, stop
    int round = 0, value = 0;
    bool operator==(const BookMoment &) const = default;
};
struct BookRow {
    std::string who, team; // a name, a team id ("#own": his own team in My Team)
    int value = 0;         // points; for a move, his seasons or his age
    bool operator==(const BookRow &) const = default;
};
struct Yearbook {
    int year = 0, season = 0;    // season: the career's, from 1
    std::vector<BookRow> top;    // the first five of the championship
    int wins = 0;                // the champion's
    bool mine = false;           // he raced
    std::string my_team, mate;
    int place = 0, points = 0, podiums = 0, my_wins = 0, ahead = 0, behind = 0;
    BookRow signing, surprise, goodbye, fresh; // who empty: there was none
    std::vector<BookMoment> moments;
    bool operator==(const Yearbook &) const = default;
};
inline constexpr size_t kBooks = 20;

struct PlayerCareer {
    std::vector<Offer> offers; // this season's
    int next_offer = 1;
    Boss boss;
    std::vector<Request> requests; // this season's
    std::vector<Promise> promises; // the latest kPromises
    std::map<std::string, int> grudges; // a team that won't call him -> the last season it lasts
    std::vector<std::string> met;      // the teams the game put a secret meeting with on his calendar this season
    int contract_read = -1;       // the season index the game's own contract was last read in (-1: never)
    bool contract_broken = false; // he broke it in the game: it ends with that season
    std::string signed_team;      // the team he signed for in the game's menu, and when
    int signed_year = 0, signed_round = 0;
    Agent agent; // 1.4.2
    bool operator==(const PlayerCareer &) const = default;
};

// a moment of a driver's career the paddock remembers
struct Milestone {
    std::string kind; // debut, win, title, sacked, left, deal_off, rivalry, farewell
    std::string team, about;
    int year = 0, round = 0;
    int weight = 1; // which ones stay when there are too many
    bool operator==(const Milestone &) const = default;
};
inline constexpr size_t kMilestones = 8;

struct Rivalry {
    std::string a, b;  // driver ids, a < b
    std::string cause; // incident, mates, seat, press; empty: from before 1.4.0
    int level = 1;     // 1-3
    int year = 0;      // the season it last grew
    bool operator==(const Rivalry &) const = default;
};

} // namespace ss
