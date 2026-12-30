// 1.4.2: what the panel shows of the signings by hand, the player's agent and the yearbook, ready to draw (next_data.inl builds
// it on the flow thread; nothing here decides).
#pragma once
#include "status.hpp"

#include <array>
#include <cstdint>
#include <string>
#include <unordered_map>
#include <utility>
#include <vector>

namespace v13 {

// ----- signings by hand -----------------------------------------------------------------------------------------------

// somebody a seat can be given to, or why he can't have one
struct UiHandDriver {
    std::string id, name, code; // code empty: no team
    std::string state;          // ss::PickView::state
    std::string where, where_id; // the team it speaks of: his own, or the one he has signed for or talks to
    std::string given_id, given; // the team he has a seat of by hand ("": none)
    int given_seat = 0;
    std::string line, note;     // what he is now, and what choosing him does
    uint32_t col = 0;
    int age = 0, group = 0; // group: 0 races now, 1 free, 2 Formula 2
    float value = 0;
    bool ok = false;
    // 1.4.3
    std::string runs_at, signed_at; // the team his contract goes on with, and the one that has announced him ("": none)
    std::string home;               // the team he drives for now
    std::string seat_team;          // next season's seat he sits in as things stand
    int seat_k = 0;
    int years = 1, until = 0;       // the contract the market would give him; in a swap, how long his runs
};
struct UiHandSeat {
    bool can = false;      // he can give it
    bool yours = false;    // he has
    bool official = false; // and it is announced
    bool costs = false;    // giving it takes back that team's offer to him
    std::string sits;      // 1.4.3: who sits in it as things stand
    int until = 0;         // yours: the last season of the contract; 0: not said
};
// 1.4.3: a contract that can be made longer, or why not
struct UiRenew {
    std::string name, team, where, state; // ss::RenewView; where: the team the state speaks of
    int from = 0, until = 0, most = 0, age = 0;
    bool breaks = false, costs = false; // costs: his team takes back its offer to the player
    uint32_t col = 0;
    float value = 0;
    bool can_stop = false, stops = false, loses = false, hand = false; // 1.4.5: ss::RenewView
    bool leaves() const { return stops || state == "stop" || state == "no_way"; }
};
struct UiAcademy {
    std::string team_id, name, code;
    uint32_t col = 0;
};
struct UiHand {
    bool on = false;
    std::string why; // the option is on, and this career can't: said on next season's grid
    int picks = 0;
    bool few = false;    // 1.4.5: hardly anybody left for the seats: nobody else can be told to stop
    bool shared = false; // the game's own market is on too
    std::vector<UiHandDriver> drivers; // the best first
    std::unordered_map<std::string, std::array<UiHandSeat, 2>> seats; // by team
    std::vector<UiAcademy> academies;
    std::unordered_map<std::string, UiRenew> renew; // 1.4.3: by driver
    std::unordered_map<std::string, std::string> young; // a driver who can join one -> the team whose academy he is in ("": none)
    UiHandSeat seat(const std::string &team, size_t k) const
    {
        const auto it = seats.find(team);
        return it == seats.end() ? UiHandSeat{} : it->second[k];
    }
};

// ----- 1.4.5: the guide -----------------------------------------------------------------------------------------------

// what this career has of what the guide tells: "": it is there; else why it isn't
struct UiGuide {
    std::string seats, contracts, offers;
    bool agent = false, academies = false, books = false;
};

// ----- his agent ------------------------------------------------------------------------------------------------------

struct UiAgentTeam {
    std::string id, name, code, line;
    uint32_t col = 0;
    int interest = 0;
    bool ok = false;
};
struct UiAgent {
    bool tab = false; // the page is there
    bool on = false;  // he has one in this career
    std::string why, why_text; // when he hasn't
    std::string name, lead;    // lead: what it is doing
    std::string aim, team_id, team, own; // own: his team's name
    uint32_t col = 0;
    int interest = -1, work = 0;
    struct Fact {
        std::string label, value, note;
    };
    std::vector<Fact> facts;
    struct Done {
        std::string when, title, what;
        int change = 0;
    };
    std::vector<Done> done; // the newest first
    struct Heard {
        std::string text;
        bool smoke = false;
    };
    std::vector<Heard> heard;
    std::vector<UiAgentTeam> teams; // the keenest first
    bool leak = false;      // he can have it leaked
    std::string leak_note;  // under the button, or why it isn't there
    bool settled = false;   // his future is decided: nothing to ask for
};

// ----- the yearbook ---------------------------------------------------------------------------------------------------

struct UiBook {
    int year = 0;
    uint32_t col = 0;
    std::string letters, season, champion, line; // line: under his name
    std::vector<std::pair<std::string, std::string>> rest;  // the second to the fifth, and their points
    std::vector<std::pair<std::string, std::string>> mine;  // a figure, and what it is
    struct Row {
        std::string label, text, code;
        uint32_t col = 0;
    };
    std::vector<Row> market;
    std::vector<std::pair<std::string, std::string>> moments; // when, and what
};

} // namespace v13
