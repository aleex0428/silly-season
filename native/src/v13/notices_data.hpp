// 1.3.0: the bell: every story the market keeps and every team that starts or stops wanting the player, ready to draw
// (notices_data.inl builds it on the flow thread).
#pragma once
#include "status.hpp"

#include <algorithm>
#include <string>
#include <vector>

namespace v13 {

// what a notification is about: one can be in several
enum NoticeGroup : unsigned { kAboutYou = 1, kSignings = 2, kContracts = 4, kRumours = 8, kRaces = 16 };

struct UiNotice {
    int id = 0;           // its newest story
    std::vector<int> ids; // all of them, the newest first
    int year = 0, round = 0;
    std::string kind, topic, title, body; // topic: ss::NewsItem's
    std::vector<std::string> older; // the titles of the ones before it
    std::string driver_id, driver, team_id, team;
    unsigned groups = 0;
    int priority = 2; // 0 high, 1 medium, 2 low
    bool unread = false;
    bool offer = false;   // about an offer that waits for him: the count of offers has it already
    bool holds(int x) const { return std::find(ids.begin(), ids.end(), x) != ids.end(); }
};

struct UiNotices {
    std::vector<UiNotice> list; // the newest round first, the most important of a round first
    int unread = 0, unread_you = 0, unread_offers = 0; // always counted from the list
    void count()
    {
        unread = unread_you = unread_offers = 0;
        for (const UiNotice &n : list)
            if (n.unread) {
                ++unread;
                unread_you += (n.groups & kAboutYou) != 0;
                unread_offers += n.offer;
            }
    }
    UiNotice *with(int id)
    {
        for (UiNotice &n : list)
            if (n.holds(id))
                return &n;
        return nullptr;
    }
};

} // namespace v13
