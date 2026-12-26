// Whether the session on screen is a playback (the highlights, a saved replay) and not one to drive. The game ends the
// race's session as a restart and plays it back in a new one. The same rule as SWITCHBOARD's (its game.hpp, 0.1.4): a normal
// session also passes through a replay state for a few hundredths of a second while it loads, so only one that lasts counts,
// and only before anybody drives: a flashback's replay is part of the race. Driving always ends it.
#pragma once

#include <algorithm>

namespace ss {

class Playback {
public:
    static constexpr double kLasts = 0.5, kFrame = 0.1; // a long loading frame counts as a short one
    void reset() { *this = Playback{}; }
    // One frame: the race HUD shows (driving or spectating), a replay is on the screen.
    void step(double dt, bool driving, bool replay)
    {
        time_ = replay ? time_ + std::min(dt, kFrame) : 0;
        if (driving)
            drove_ = true, on_ = false;
        else if (!drove_ && time_ >= kLasts)
            on_ = true;
    }
    bool on() const { return on_; }
    bool drove() const { return drove_; }

private:
    double time_ = 0;
    bool on_ = false, drove_ = false;
};

} // namespace ss
