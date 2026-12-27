// 1.4.0: what the panel and the screen show of the player's own part of the market (his offers, his boss) and of what the
// paddock remembers of each driver, ready to draw (player_data.inl builds it on the flow thread; nothing here decides).
#pragma once
#include "status.hpp"

#include <cstdint>
#include <string>
#include <vector>

namespace v13 {

// one of this season's offers
struct UiOffer {
    int id = 0;
    std::string team_id, team, code;
    uint32_t col = 0;
    bool own = false;     // his own team's renewal
    bool live = false;    // he can still answer it
    bool agreed = false;  // accepted or signed: where he goes
    Status status = Status::unavailable;
    std::string line;        // "Number 1, beside Alex Albon"
    std::string state, left; // where it stands, and what he has left
    std::string lead;        // under the team's name
    struct Fact {
        std::string label, value, note;
    };
    std::vector<Fact> facts;
    std::vector<std::string> next; // agreed: what happens now
    // what he can do with it; a no says why
    bool accept = false, decline = false, better_role = false, easier_goal = false, use = false;
    std::string no_ask, no_role, no_goal, no_use; // no_use empty: there is nothing to use (his own team's)
    std::string after; // when they would answer what he asks
};

// a team that has made none
struct UiAsking {
    std::string team_id, name, code, text;
    uint32_t col = 0;
};

struct UiOffers {
    bool tab = false;  // the option is on: the page is there
    int waiting = 0;   // offers that wait for his answer
    std::vector<UiOffer> list; // the live ones first
    std::vector<UiAsking> asking; // the keenest first
    std::string why, why_text; // the page has nothing: what to say
    std::string own;           // his team's name, for "Use it with..."
    // the deal he has for next season: accepted (pending) or signed (confirmed)
    int deal = 0;
    Status deal_status = Status::unavailable;
    bool deal_own = false;
    std::string deal_team_id, deal_team, deal_line;
    const UiOffer *with(int id) const
    {
        for (const UiOffer &o : list)
            if (o.id == id)
                return &o;
        return nullptr;
    }
};

// his team principal
struct UiBoss {
    bool on = false;
    std::string name;
    int trust = 50;
    struct Reason {
        int change = 0;
        std::string why;
    };
    std::vector<Reason> reasons; // the newest first
    std::string goal, goal_now;  // what is expected, and how it stands
    Status goal_status = Status::unavailable;
    struct Said {
        Status status = Status::unavailable;
        std::string text;
    };
    std::vector<Said> asked, promised; // the newest first
};

// a driver's story: what people remember, and his rivals
struct UiMilestone {
    int year = 0;
    bool bad = false;
    std::string code, title, line;
    uint32_t col = 0;
};
struct UiRival {
    std::string driver_id, name, code, line;
    uint32_t col = 0;
    int level = 0; // 1 to 3
};

// the white panel with somewhere to go: an offer, their answer, his boss's
struct UiCall {
    std::string title, text, button, later;
    uint32_t col = 0;
    int offer = 0; // the one it is about; 0: his page
    int page = 0;  // 1.4.2: 1 his agent's page, 2 next season's grid
    bool on() const { return !title.empty(); }
};

} // namespace v13
