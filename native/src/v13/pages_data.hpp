// 1.3.0: what the new panel's pages show beyond what the old one already had, ready to draw (pages_data.inl builds it on
// the flow thread).
#pragma once
#include "status.hpp"

#include <array>
#include <cstdint>
#include <string>
#include <unordered_map>
#include <vector>

namespace v13 {

// one line of Market > Moves: a deal at any stage, a driver who leaves, or a stand-in
struct UiMoveRow {
    enum class Group { open, signed_up, closed, standin };
    Group group = Group::open;
    Status status = Status::rumour;
    std::string driver_id, driver;
    std::string from_id, from, from_code, to_id, to, to_code; // empty: no team on that side
    uint32_t from_col = 0, to_col = 0;
    std::string years;  // "2026 to 2028", or the rounds of a stand-in
    int odds = -1;      // %, -1: nothing to guess
    int steps = 0;      // how far a deal is: 1 rumour .. 4 official; 0: not a deal
    std::string source; // who tells it
    int reliability = 0; // 1..5, 0: not known
    std::string waits;  // whose exit it waits for
    std::string note;   // a stand-in: whom he replaces
    bool you = false, renewal = false;
    int until = 0;
};

// a driver's furthest deal for next season
struct UiDealNow {
    Status status = Status::unavailable;
    std::string team_id, team, code, years;
    uint32_t col = 0;
};

// a seat of next season's grid
struct UiNextSeat {
    bool under_contract = false; // he stays, his contract goes on
    Status status = Status::unavailable;
    std::string id, who; // who is expected there, or the driver closest to it when nobody is; empty: to be decided
};

// a move of the career's history
struct UiPastMove {
    int year = 0, round = 0;
    std::string driver_id, driver, from_code, to_code, kind;
    uint32_t from_col = 0, to_col = 0;
};

struct UiPages {
    std::vector<UiMoveRow> moves;                      // the closest to done first
    std::unordered_map<std::string, UiDealNow> deals;  // by driver id
    std::vector<std::array<UiNextSeat, 2>> next;       // as OverlayData::grid
    std::vector<UiPastMove> history;                   // every season's, the newest first
    std::unordered_map<std::string, int> open_seats;   // by team: next season's seats nobody has signed for
    std::vector<int> told;                             // moves told each round of this season, [0] the winter's
    int best = 0, best_round = 0;                      // the player's best result this season
    bool hide_contracts = false;                       // history mode: the years to come are the real ones
};

} // namespace v13
