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
