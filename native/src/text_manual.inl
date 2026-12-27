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
