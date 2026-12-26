// Silly Season 1.4.0: how its own drivers turn out. Included by text.cpp inside namespace ss::text, so it shares its
// helpers (fmt, choose, num, who, where).

std::string h_leap(Lang l, int pick, const std::string &driver)
{
    static const char *const en[] = {"FROM PROMISE TO LEADER: %1", "%1 TAKES THE LEAD", "%1 HAS ARRIVED", "THIS IS %1'S TEAM NOW"};
    return fmt(tr(l, choose(en, pick)), who(driver));
}
std::string leap(Lang l, int pick, const std::string &driver, const std::string &team, int age)
{
    static const char *const en[] = {"%1 was the future of %2. At %3, that future has come: the team now looks to this side of the garage first.",
                                     "Nobody at %2 talks about promise any more. After a big winter, %1 (%3) starts the season as the team's reference.",
                                     "%2 always said to wait for %1. The wait is over: at %3, no one in the team is quicker.",
                                     "A year ago %1 was learning. Now, at %3, %2 build their season around this driver."};
    return fmt(tr(l, choose(en, pick)), driver, team, num(age));
}
std::string h_stall(Lang l, int pick, const std::string &driver)
{
    static const char *const en[] = {"%1 STOPS IMPROVING", "WHAT HAS HAPPENED TO %1?", "%1 IS STILL WAITING", "THE DOUBTS ABOUT %1"};
    return fmt(tr(l, choose(en, pick)), who(driver));
}
std::string stall(Lang l, int pick, const std::string &driver, const std::string &team, int age)
{
    static const char *const en[] = {"%1 came to F1 with a big reputation. At %3, the next step isn't coming, and %2 are starting to ask why.",
                                     "Another winter, and %1 (%3) is where we left off last year. %2 say they are patient. For now.",
                                     "The talent is there, %2 insist. But %1 is %3 already, and the results say the same as a year ago.",
                                     "Big things were expected of %1. At %3 there is still time, but at %2 fewer people say it out loud."};
    return fmt(tr(l, choose(en, pick)), driver, team, num(age));
}
std::string h_moves_on(Lang l, int pick, const std::string &driver)
{
    static const char *const en[] = {"%1 WILL LEAVE F1", "%1 LOOKS BEYOND F1", "%1: LAST MONTHS IN F1", "%1 CHOOSES A NEW ROAD"};
    return fmt(tr(l, choose(en, pick)), who(driver));
}
std::string moves_on(Lang l, int pick, const std::string &driver, const std::string &team, int age, int seasons)
{
    static const char *const en[] = {"%1 (%3) will leave Formula 1 at the end of the season to race in another series. %2 have a seat to fill.",
                                     "%4 seasons in F1 are enough for %1. At %3 there is time to win somewhere else, and %2 wish their driver well.",
                                     "%1 has told %2 that this season is the last one. The plan at %3: a car that can win, in another series.",
                                     "The big results never came for %1 (%3) in F1. After this season with %2, it is time to try another category."};
    return fmt(tr(l, choose(en, pick)), driver, team, num(age), num(seasons));
}
std::string h_first_title(Lang l, int pick, const std::string &driver)
{
    static const char *const en[] = {"%1, WORLD CHAMPION", "A NEW NAME ON THE TROPHY: %1", "%1 REACHES THE TOP", "FIRST TITLE FOR %1"};
    return fmt(tr(l, choose(en, pick)), who(driver));
}
std::string first_title(Lang l, int pick, const std::string &driver, const std::string &team, int age, int wins)
{
    static const char *const en[] = {"A few years ago hardly anyone knew the name. Today %1 (%3) is world champion with %2.",
                                     "%1 wins a first world title at %3. %2 celebrate, and a new generation has its champion.",
                                     "From the junior categories to the top of the world: at %3, %1 is champion with %2.",
                                     "They saw it coming at %2. %1, %3, is the new world champion, and the paddock wonders how many will follow."};
    std::string out = fmt(tr(l, choose(en, pick)), driver, team, num(age));
    if (wins > 1)
        out += fmt(tr(l, " The season ends with %1 wins."), num(wins));
    return out;
}
