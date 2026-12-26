// 1.3.0: what the Home page and the band show, ready to draw: the flow thread writes the texts, in the language in use
// (home_data.inl), and the paint thread only draws them.
#pragma once
#include "status.hpp"

#include <cstdint>
#include <string>
#include <vector>

namespace v13 {

// the front page: the big letters, the headline and its two teams (a colour of 0: no team on that side)
struct UiFront {
    enum class Kind { none, signing, retirement, rumour, you };
    Kind kind = Kind::none;
    Status status = Status::unavailable;
    std::string driver_id, letters, kicker, title, note, note2;
    uint32_t from = 0, to = 0;
};

// the white panel: what waits for the player
struct UiYou {
    enum class Go { none, press, future, offers };
    Go go = Go::none; // where its button leads
    Status status = Status::unavailable;
    std::string kicker, title, text, button;
    int offer = 0; // Go::offers: which one
};

// a seat of next season that nobody has signed for, and who is closest to it
struct UiOpenSeat {
    std::string team_id, code, who;
    uint32_t col = 0;
    Status status = Status::unavailable;
    bool you = false;
};

// a contract that ends this season
struct UiEnding {
    std::string driver_id, name, code;
    uint32_t col = 0;
    Status status = Status::unavailable;
    float value = 0;
};

struct UiHome {
    UiFront front;
    UiYou you;
    std::vector<UiOpenSeat> seats; // the closest to closing first, six at most
    int open_seats = 0;            // all of them
    bool seats_moving = false;     // somebody is after one of them: they show instead of the contracts
    std::vector<UiEnding> endings; // the most valuable driver first, four at most
};

// a story told on screen as a band
struct UiBand {
    int id = 0; // the news item it tells
    Status status = Status::confirmed;
    std::string letters, kicker, title, text;
    uint32_t from = 0, to = 0;
    bool compact = false; // a stand-in: a line
};

// what is at stake before the next race
struct UiBefore {
    int id = 0; // season * 100 + round; 0: nothing to say
    std::string title, foot;
    struct Line {
        bool marked = false;
        Status status = Status::unavailable;
        std::string code; // a team's letters instead of the mark
        uint32_t col = 0;
        std::string what, value;
    };
    std::vector<Line> lines;
};

} // namespace v13
