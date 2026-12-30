// 1.4.2: the stories of the signings by hand (manual.inl). Included at the end of text.cpp inside namespace ss::text. They never
// say that it was the player's doing: only he knows.

std::string h_torn_up(Lang l, int pick, const std::string &driver, const std::string &team, bool by_team)
{
    static const char *const en[] = {"%1 TURNS HIS BACK ON %2", "U-TURN: %1 WON'T JOIN %2", "%1 BREAKS HIS DEAL WITH %2"};
    static const char *const en_team[] = {"%2 TEAR UP THE %1 DEAL", "U-TURN: %2 DROP %1", "%2 BREAK THEIR DEAL WITH %1"};
    return fmt(tr(l, by_team ? choose(en_team, pick) : choose(en, pick)), who(driver), where(team));
}
std::string torn_up(Lang l, int pick, const std::string &driver, const std::string &team, bool by_team, bool stayed)
{
    if (stayed)
        return fmt(by_team ? tr(l, "It was official that %1 would stay at %2, and now it won't happen: the team has changed its mind.")
                           : tr(l, "It was official that %1 would stay at %2, and now it won't happen. The team has to look for somebody else."),
                   driver, team);
    static const char *const en[] = {"It had been announced, and now it won't happen: %1 is not going to %2. The team has to look for somebody else.",
                                     "Nobody in the paddock saw this coming. %1 had signed for %2 and has walked away from the deal.",
                                     "The contract was signed, but %1 will not race for %2 next season. Their seat is on the market again."};
    static const char *const en_team[] = {"It had been announced, and now it won't happen: %2 have changed their minds and %1 needs another seat.",
                                          "Nobody in the paddock saw this coming. %2 had signed %1 and have broken the deal.",
                                          "The contract was signed, but %2 no longer want %1 in their car next season."};
    return fmt(tr(l, by_team ? choose(en_team, pick) : choose(en, pick)), driver, team);
}

std::string h_shown_out(Lang l, int pick, const std::string &driver, const std::string &team)
{
    static const char *const en[] = {"%2 LET %1 GO", "%1 LOSES HIS SEAT AT %2", "%2 AND %1 PART WAYS"};
    return fmt(tr(l, choose(en, pick)), who(driver), where(team));
}
std::string shown_out(Lang l, int pick, const std::string &driver, const std::string &team)
{
    static const char *const en[] = {"%2 end their contract with %1 early. He finishes the season and looks for a seat for the next one.",
                                     "%1 still had a contract with %2, but his seat has gone to somebody else. He is on the market.",
                                     "This season is the last one for %1 at %2. The contract had more years in it, and now he is free to talk to anybody."};
    return fmt(tr(l, choose(en, pick)), driver, team);
}

std::string h_pick_off(Lang l, const std::string &team) { return fmt(tr(l, "YOUR PLAN FOR %1 FALLS THROUGH"), where(team)); }
std::string pick_off(Lang l, int, const std::string &driver, const std::string &team)
{
    return fmt(tr(l, "%1 can't take the seat you had chosen for him at %2. The market decides it again, unless you choose somebody else."), driver, team);
}

// 1.4.3: driver joins team, and other goes to back
std::string h_trade(Lang l, int pick, const std::string &driver, const std::string &other)
{
    static const char *const en[] = {"SWAP: %1 AND %2 CHANGE PLACES", "%1 FOR %2: IT'S A SWAP", "%1 AND %2 TRADE SEATS"};
    return fmt(tr(l, choose(en, pick)), who(driver), who(other));
}
std::string trade(Lang l, int pick, const std::string &driver, const std::string &team, const std::string &other, const std::string &back)
{
    static const char *const en[] = {"It is official on both sides: %1 joins %2 and %3 goes to %4 next season.",
                                     "Two teams, two drivers and one deal: %1 will race for %2, and %3 for %4.",
                                     "%2 and %4 have agreed to exchange drivers. %1 leaves for one, %3 for the other."};
    return fmt(tr(l, choose(en, pick)), driver, team, other, back);
}
std::string h_trade_talk(Lang l, int pick, const std::string &driver, const std::string &other)
{
    static const char *const en[] = {"A SWAP? %1 AND %2 IN THE MIDDLE", "%1 AND %2 COULD CHANGE PLACES", "TALK OF AN EXCHANGE: %1 FOR %2"};
    return fmt(tr(l, choose(en, pick)), who(driver), who(other));
}
std::string trade_talk(Lang l, int pick, const std::string &driver, const std::string &team, const std::string &other, const std::string &back)
{
    static const char *const en[] = {"The paddock talks of an exchange: %1 to %2 and %3 to %4.",
                                     "%2 and %4 are said to be discussing a swap, with %1 and %3 changing places.",
                                     "It would be a rare move: %1 at %2 next season, and %3 at %4 instead."};
    return fmt(tr(l, choose(en, pick)), driver, team, other, back);
}

std::string h_renewal_off(Lang l, const std::string &driver, const std::string &team) { return fmt(tr(l, "NO LONGER CONTRACT FOR %1 AT %2"), who(driver), where(team)); }
std::string renewal_off(Lang l, int, const std::string &driver, const std::string &team, int until)
{
    return fmt(tr(l, "The longer contract of %1 with %2 won't go ahead. The one he had still runs until %3."), driver, team, num(until));
}

// 1.4.5: he had said that he stopped, and goes on; and he stops after all
std::string h_goes_on(Lang l, int pick, const std::string &driver)
{
    static const char *const en[] = {"%1 CHANGES HIS MIND", "%1 ISN'T LEAVING AFTER ALL", "NOT YET: %1 GOES ON"};
    return fmt(tr(l, choose(en, pick)), who(driver));
}
std::string goes_on(Lang l, int pick, const std::string &driver, const std::string &team, int until)
{
    static const char *const en[] = {"%1 had announced his retirement, and now he goes on: he stays at %2 until %3.",
                                     "The farewell will have to wait. %1 has thought again and races for %2 until %3.",
                                     "%2 have talked %1 out of stopping. The new plan runs until %3."};
    return fmt(tr(l, choose(en, pick)), driver, team, num(until));
}
std::string wants_on(Lang l, const std::string &driver) { return fmt(tr(l, "%1 had announced his retirement, and now he wants to go on. Where he will race next season is still open."), driver); }
std::string h_stops_after_all(Lang l, int pick, const std::string &driver)
{
    static const char *const en[] = {"%1 WILL STOP AFTER ALL", "%1: THIS TIME IT IS GOODBYE"};
    return fmt(tr(l, choose(en, pick)), who(driver));
}
std::string stops_after_all(Lang l, int pick, const std::string &driver)
{
    static const char *const en[] = {"%1 had decided to go on for another season, but he has gone back to his first idea: this is his last one.",
                                     "There won't be one more year for %1. He leaves Formula 1 when the season ends, as he had said."};
    return fmt(tr(l, choose(en, pick)), driver);
}
