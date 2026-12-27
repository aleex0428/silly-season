// 1.3.0: what waits to be shown on screen, and which goes next. Nothing here draws or reads the market: overlays.inl
// asks, plugin.cpp fills it, and the tests try it on its own.
#pragma once
#include <algorithm>
#include <cstddef>
#include <deque>

namespace v13 {

enum class ShowKind { band, strip, story, yours, interest, press, report, before, awards, book, cover, reveal, summary };

// the career (g_ov_generation), season and round something belongs to
struct Stamp {
    int career = -1, year = 0, round = 0;
    bool operator==(const Stamp &o) const { return career == o.career && year == o.year && round == o.round; }
    bool operator!=(const Stamp &o) const { return !(*this == o); }
};

struct Waiting {
    int id = 0; // the notification it tells, 0: none
    ShowKind kind = ShowKind::story;
    int priority = 7;    // 1 goes first
    bool yours = false;  // about the player
    bool counts = false; // one of the kMostTold stories of a visit, unless it is about him
    Stamp at;
    int call = 0; // 1.4.0: about his offers or his boss, 1 the most urgent: one of these a visit; 0: it isn't
};

constexpr int kMostTold = 3;
constexpr std::size_t kMostWaiting = 40;

// a stay at Team HQ: going in and out of its menus goes on with the same one; another career, a round or a session on
// track starts the next
struct Visit {
    Stamp at;
    int sessions = -1, told = 0;
    bool reported = false; // the report of the last race: the one before the next waits for another visit
    bool called = false;   // a story about his offers or his boss was on screen: the rest are on the bell
    void arrive(const Stamp &now, int sessions_now)
    {
        if (at != now || sessions != sessions_now)
            *this = {now, sessions_now};
    }
    bool full() const { return told >= kMostTold; }
};

// what can't be shown any more goes: of another career, season or round, or past what a visit tells (the bell has it)
template <class T> void settle(std::deque<T> &waiting, const Stamp &now, const Visit &visit)
{
    waiting.erase(std::remove_if(waiting.begin(), waiting.end(), [&](const Waiting &w) { return w.at != now || (w.counts && !w.yours && visit.full()) || (w.call && visit.called); }), waiting.end());
}

// the most important, the oldest of equals (his offers and his boss: the most urgent); -1: nothing waits
template <class T> int first_of(const std::deque<T> &waiting)
{
    int best = -1;
    for (std::size_t i = 0; i < waiting.size(); ++i) {
        if (best < 0) {
            best = static_cast<int>(i);
            continue;
        }
        const Waiting &a = waiting[i], &b = waiting[static_cast<std::size_t>(best)];
        if (a.priority < b.priority || (a.priority == b.priority && a.call && b.call && a.call < b.call))
            best = static_cast<int>(i);
    }
    return best;
}

// never more than kMostWaiting: the least important go, the newest of equals first
template <class T> void trim(std::deque<T> &waiting)
{
    while (waiting.size() > kMostWaiting) {
        std::size_t worst = 0;
        for (std::size_t i = 1; i < waiting.size(); ++i)
            if (waiting[i].priority >= waiting[worst].priority)
                worst = i;
        waiting.erase(waiting.begin() + static_cast<std::ptrdiff_t>(worst));
    }
}

} // namespace v13
