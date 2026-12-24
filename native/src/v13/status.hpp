// 1.3.0: the nine states a move can be in, the same on every page and overlay, each with its colour. Nothing here decides
// anything of the market: it only names what the market and the game already say.
#pragma once
#include "../market.hpp"

#include <cstdint>

namespace v13 {

enum class Status { confirmed, completed, pending, negotiating, projected, rumour, rejected, cancelled, unavailable };
constexpr int kStatusCount = 9;

// a deal's state. in_game: the game already shows him in that seat; refused: he (or the team) said no
constexpr Status status_of(ss::Stage stage, bool in_game = false, bool refused = false)
{
    switch (stage) {
    case ss::Stage::rumour: return Status::rumour;
    case ss::Stage::talks: return Status::negotiating;
    case ss::Stage::agreed: return Status::pending;
    case ss::Stage::official: return in_game ? Status::completed : Status::confirmed;
    case ss::Stage::collapsed: return refused ? Status::rejected : Status::cancelled;
    }
    return Status::unavailable;
}

// its name in English, the key of its translations
constexpr const char *status_name(Status s)
{
    constexpr const char *state_en[kStatusCount] = {"Confirmed", "Completed", "Pending", "Negotiating", "Projected", "Rumour", "Rejected", "Cancelled", "Unavailable"};
    return state_en[static_cast<int>(s)];
}

// RGBA, for a dark ground
constexpr uint32_t status_colour(Status s)
{
    constexpr uint32_t cols[kStatusCount] = {0x2FE07EFF, 0x2FE07EFF, 0xFFFFFFFF, 0xFFC21AFF, 0x4FCBFFFF, 0xC08BFFFF, 0xFF5A4AFF, 0x8C8F94FF, 0x8C8F94FF};
    return cols[static_cast<int>(s)];
}

// the style's rule: what is certain is told in solid letters, what isn't in outline
constexpr bool status_solid(Status s) { return s == Status::confirmed || s == Status::completed || s == Status::pending; }

} // namespace v13
