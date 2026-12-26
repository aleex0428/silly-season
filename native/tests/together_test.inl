// 1.4.0: the four pieces together: what one tells must not contradict what another knows
static void together_tests()
{
    using namespace ss;
    std::printf("the pieces together: a player who has said yes to another team\n");
    int deals = 0, wrong = 0, asked = 0, twice = 0, broken = 0, denied = 0, still_looking = 0, double_news = 0, frank = 0;
    for (uint64_t seed = 1; seed <= 40; ++seed) {
        State st = career(seed, seed % 2 ? "williams_26" : "haas_26", 84.0f + static_cast<float>(seed % 5));
        Settings s;
        s.any_team = true;
        std::string deal;
        int here = 0;
        bool deny = false;
        for (int r = 1; r <= 24; ++r) {
            complete_round(st, s, r, 24);
            if (st.press) {
                const std::string topic = st.press->topic;
                if (!deal.empty()) {
                    wrong += topic == "future" || topic == "renewal" || topic == "wish" || topic == "deadline" || topic == "promise" || topic == "mate";
                    here += topic == "leaving";
                }
                deny = deny || (topic == "leaving" && seed % 3 == 1);
                answer_press(st, s, topic == "leaving" ? static_cast<int>(seed % 3) : topic == "wish" || (topic == "future" && deal.empty()) ? 0 : 2);
            }
            if (!deal.empty())
                for (const Request &q : st.me.requests)
                    still_looking += q.state == "asked" || q.state == "trying";
            for (const Offer &o : std::vector<Offer>(st.me.offers))
                if (deal.empty() && !o.own && o.state == "open" && answer_offer(st, s, o.id, OfferAct::accept)) {
                    deal = o.team;
                    break;
                }
        }
        if (deal.empty())
            continue;
        ++deals;
        asked += here > 0;
        twice += here > 1;
        // he signs and the game moves him
        st.me.signed_team = deal;
        st.me.signed_year = st.year;
        st.me.signed_round = 24;
        player_signed(st, deal);
        const std::string old_team = st.player_team, out = st.team(deal)->seats[0];
        std::vector<GridCar> cars;
        for (const Team &t : st.teams)
            for (int k = 0; k < 2; ++k) {
                std::string who = t.seats[static_cast<size_t>(k)];
                who = who == st.player ? out : who == out ? st.player : who;
                if (!who.empty())
                    cars.push_back({who, t.id, who == st.player, k});
            }
        const int from = st.next_news_id;
        sync_grid(st, cars);
        start_new_season(st, s, nullptr);
        int arrivals = 0;
        for (const NewsItem &n : st.news)
            arrivals += n.id >= from && n.kind == "player" && (n.title_en.rfind("YOU JOIN", 0) == 0 || n.title_en.rfind("YOUR NEW TEAM", 0) == 0);
        double_news += arrivals != 0; // the deal's own story says it
        denied += deny;
        broken += deny && st.me.grudges.count(old_team) > 0;
        frank += here > 0 && seed % 3 == 0 && st.me.grudges.count(old_team) > 0;
    }
    std::printf("  (%d deals; the press asks about the move in %d, twice in %d; denied %d, held against him %d)\n", deals, asked, twice, denied, broken);
    check(deals >= 25 && wrong == 0, "the press asks nothing about a future he has settled");
    check(asked >= deals / 3 && twice == 0, "it asks whether he is leaving, once");
    check(denied > 0 && broken == denied, "saying no to that and leaving is a broken promise");
    check(frank == 0, "saying yes takes back what he had promised: no grudge");
    check(still_looking == 0, "his team stops looking for the team-mate he asked for");
    check(double_news == 0, "his arrival is told once");

    int again = 0, questions = 0, old_talk = 0, came = 0;
    for (uint64_t seed = 1; seed <= 40; ++seed) {
        State st = career(seed, seed % 2 ? "williams_26" : "mclaren_26", 84.0f + static_cast<float>(seed % 5));
        const Settings s;
        std::set<std::string> asked_about;
        for (int r = 1; r <= 24; ++r) {
            const int from = st.next_news_id;
            complete_round(st, s, r, 24);
            bool offered = false, talk = false;
            for (const NewsItem &n : st.news)
                if (n.id >= from && n.kind == "player") {
                    offered = offered || n.topic == "offer";
                    talk = talk || (n.topic.empty() && n.driver.empty());
                }
            came += offered;
            old_talk += offered && talk;
            if (st.press && st.press->asked == r && (st.press->topic == "signing" || st.press->topic == "rival")) {
                ++questions;
                again += !asked_about.insert(st.press->subject).second;
            }
            if (st.press)
                answer_press(st, s, 2);
            for (const Offer &o : std::vector<Offer>(st.me.offers))
                if (!o.own && o.state == "open" && answer_offer(st, s, o.id, OfferAct::accept))
                    break;
        }
    }
    std::printf("  (%d questions about a signing, %d of them again; %d rounds with an offer, %d also with the old talk)\n", questions, again, came, old_talk);
    check(questions > 10 && again == 0, "the press asks about a signing once");
    check(came > 20 && old_talk == 0, "the day an offer comes, nobody writes that a team may be interested");
}
