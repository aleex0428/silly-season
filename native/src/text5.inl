// Silly Season 1.1.0 phase 5 texts. Included by text.cpp inside namespace ss::text, so it shares its helpers
// (fmt, choose, num, who, where).

// --- the press: new topics -------------------------------------------------------------------------------

std::string q_deadline(Lang l, int pick, const std::string &team, int left)
{
    static const char *const en_last[] = {"\"One race before the grid is set. Do %1 need one more signing?\"",
                                          "\"One race to go. Are you happy with the %1 line-up for next year?\""};
    static const char *const en[] = {"\"Deadline day is here. Do %1 need to make a move?\"",
                                     "\"The market closes soon. Are %1 missing someone?\""};
    return fmt(tr(l, left <= 1 ? choose(en_last, pick) : choose(en, pick)), team);
}
std::string a_deadline(Lang l, int i, int pick)
{
    static const char *const en_first[] = {"\"I'm happy with what we have.\"",
                                           "\"The team doesn't need anyone else.\""};
    static const char *const en_second[] = {"\"We need reinforcements, and now.\"",
                                            "\"One more strong signing would change everything.\""};
    static const char *const en_third[] = {"\"That's for the team to decide, not me.\"",
                                           "\"I drive. The bosses do the signing.\""};
    const char *text_en = i % 3 == 0   ? choose(en_first, pick)
                          : i % 3 == 1 ? choose(en_second, pick)
                                       : choose(en_third, pick);
    return tr(l, text_en);
}
std::string r_deadline(Lang l, int i, const std::string &team)
{
    static const char *const en[] = {"Trust in the project: %1's driver asks for nothing, and the factory noticed.",
                                     "A message to the bosses: %1's driver asks for reinforcements on deadline day. The team is hunting a big name.",
                                     "%1's driver leaves the market to the team."};
    return fmt(tr(l, en[i % 3]), team);
}

std::string q_rival(Lang l, int pick, const std::string &driver, const std::string &team)
{
    static const char *const en[] = {"\"%1 is off to %2. Does a rival like that worry you for next year?\"",
                                     "\"%2 have signed %1. Are they the team to beat next year?\""};
    return fmt(tr(l, choose(en, pick)), driver, team);
}
std::string a_rival(Lang l, int i)
{
    static const char *const en[] = {"\"Bring it on. I like beating the best.\"", "\"My team has to respond.\"",
                                     "\"It's not my business.\""};
    return tr(l, en[i % 3]);
}
std::string r_rival(Lang l, int i, const std::string &driver)
{
    static const char *const en[] = {"No fear: \"I like beating the best\", on %1's move. His team loved it.",
                                     "Pressure on his own team after %1's move: \"we have to respond\". Reinforcements are wanted.",
                                     "Not a word more than needed about %1's move."};
    return fmt(tr(l, en[i % 3]), driver);
}

std::string q_renewal(Lang l, int pick, const std::string &team)
{
    // the game doesn't tell the player's own contract: the question asks, it doesn't claim
    static const char *const en[] = {"\"There's talk about your next deal with %1. Are you close to an agreement?\"",
                                     "\"Is a new deal with %1 close?\"",
                                     "\"Have you talked to %1 about your contract?\"",
                                     "\"Do you expect to sign again with %1?\""};
    return fmt(tr(l, choose(en, pick)), team);
}
std::string a_renewal(Lang l, int i, int pick, const std::string &team)
{
    static const char *const en_first[] = {"\"Yes, we're very close. I want to stay at %1.\"",
                                           "\"We're nearly there. %1 is where I want to be.\""};
    static const char *const en_third[] = {"\"We're talking to the team; there's no rush.\"",
                                           "\"There's time. We keep talking to the team.\""};
    const char *text_en = i % 3 == 0   ? choose(en_first, pick)
                          : i % 3 == 1 ? "\"I'm weighing every option.\""
                                       : choose(en_third, pick);
    return fmt(tr(l, text_en), team);
}
std::string r_renewal(Lang l, int i, int pick, const std::string &team)
{
    static const char *const en_first[] = {"A new deal on track: %1's driver wants to stay, and the team is happy.",
                                           "%1's driver is close to a new deal, and he isn't hiding it.",
                                           "Good news at %1: their driver wants to sign again."};
    static const char *const en_second[] = {"%1's driver plays hard to get: \"I'm weighing every option\". The team didn't like it.",
                                            "\"I'm weighing every option\": %1 will have to wait for their driver."};
    static const char *const en_third[] = {"No rush: %1's driver is still talking to the team.",
                                           "The talks go on: %1's driver asks for calm."};
    const char *text_en = i % 3 == 0   ? choose(en_first, pick)
                          : i % 3 == 1 ? choose(en_second, pick)
                                       : choose(en_third, pick);
    return fmt(tr(l, text_en), team);
}

std::string q_award(Lang l, int pick, const std::string &driver, const std::string &award, int year)
{
    static const char *const en[] = {"\"%1 was named '%2' for %3. Did he deserve it?\"",
                                     "\"%1 took the '%2' award for %3. Do you agree?\"",
                                     "\"The '%2' award for %3 went to %1. Is that fair?\""};
    return fmt(tr(l, choose(en, pick)), driver, award, num(year));
}
std::string a_award(Lang l, int i)
{
    static const char *const en[] = {"\"No doubt. He earned it.\"", "\"He's overrated.\"", "\"This year it's mine.\""};
    return tr(l, en[i % 3]);
}
std::string r_award(Lang l, int i, const std::string &driver)
{
    static const char *const en[] = {"Respect for %1: \"he earned it\".", "r_award|Controversy: he calls %1 \"overrated\", and %1 hit back.",
                                     "Ambition: \"this year it's mine\", he warns %1."};
    return fmt(tr(l, en[i % 3]), driver);
}

// --- sister-team swaps ----------------------------------------------------------------------------------------

std::string h_swap(Lang l, const std::string &up, const std::string &senior)
{
    return fmt(tr(l, "%1 PROMOTED TO %2"), who(up), where(senior));
}
std::string swap(Lang l, int pick, const std::string &up, const std::string &down, const std::string &senior,
                 const std::string &junior)
{
    static const char *const en[] = {
        "A driver swap between %3 and %4 with immediate effect: %1 steps up to the senior team and %2 goes back to %4.",
        "%3 won't wait any longer: %2 drops to %4 and %1 takes his seat from the next race.",
    };
    return fmt(tr(l, choose(en, pick)), up, down, senior, junior);
}

// --- money ----------------------------------------------------------------------------------------------------

const char *sponsor_brand(int pick)
{
    static const char *const brands[] = {"Valtora Energy", "Nordvik Bank",   "Helix Telecom",  "Corvan Watches", "Aurea Air",
                                         "Brightwave",     "Kestrel Cloud",  "Monza Coffee",   "Pellion Tyres",  "Sora Mobility",
                                         "Tidewater Tech", "Quanta Freight", "Lumen Drinks",   "Rakuda Games",   "Orvel Insurance"};
    return choose(brands, pick);
}
std::string h_sponsor(Lang l, int pick, const std::string &team, bool in)
{
    static const char *const en_in[] = {"NEW MONEY FOR %1", "%1 LAND A NEW SPONSOR", "FRESH FUNDS FOR %1"};
    static const char *const en_out[] = {"A SPONSOR LEAVES %1", "%1 LOSE A SPONSOR", "LESS MONEY FOR %1"};
    return fmt(tr(l, in ? choose(en_in, pick) : choose(en_out, pick)), where(team));
}
std::string sponsor(Lang l, int pick, const std::string &team, const std::string &brand, int millions, bool in)
{
    static const char *const en_in[] = {"%2 joins %1, worth about %3 million a season. The results convinced the brand.",
                                        "%1 strike a deal with %2: %3 million more for the budget, and for the salaries.",
                                        "%2 puts its name on the %1 car: some %3 million a season.",
                                        "A boost for %1: %2 comes on board with about %3 million."};
    static const char *const en_out[] = {"%2 won't renew with %1: about %3 million is gone. The season is taking its toll.",
                                         "A blow for %1: %2 walks away, and %3 million of the budget with it.",
                                         "%1 and %2 go their separate ways, and the team's budget drops by %3 million.",
                                         "%2 is off the %1 car. The team has to find %3 million elsewhere."};
    const char *f = in ? tr(l, choose(en_in, pick)) : tr(l, choose(en_out, pick));
    return fmt(f, team, brand, num(millions));
}

// --- team principals ------------------------------------------------------------------------------------------

std::string h_principal(Lang l, int pick, const std::string &team)
{
    static const char *const en[] = {"%1 SACK THEIR TEAM PRINCIPAL", "%1 CHANGE TEAM PRINCIPAL", "NEW BOSS AT %1"};
    return fmt(tr(l, choose(en, pick)), where(team));
}
std::string principal_out(Lang l, int pick, const std::string &old, const std::string &team, const std::string &fresh,
                          const std::string &plan)
{
    static const char *const en[] = {"%2 part ways with %1: the team is well below what the car promises. %3 takes charge.",
                                     "Patience has run out at %2: %1 steps down and %3 arrives as the new team principal.",
                                     "%1 pays for the results at %2. The new team principal is %3."};
    std::string out = fmt(tr(l, choose(en, pick)), old, team, fresh);
    if (!plan.empty())
        out += fmt(tr(l, " His plan: %1."), plan);
    return out;
}

// --- farewells --------------------------------------------------------------------------------------------------

std::string h_farewell(Lang l, int pick, const std::string &driver)
{
    static const char *const en[] = {"%1'S LAST RACE", "%1 SAYS GOODBYE", "THANK YOU, %1", "ONE LAST TIME: %1"};
    return fmt(tr(l, choose(en, pick)), who(driver));
}
std::string farewell(Lang l, int pick, const std::string &driver, int seasons, int starts, int wins, int podiums, int titles)
{
    std::string out = fmt(tr(l, "%1 says goodbye to F1 after %2 seasons."), driver,
                          num(seasons < 1 ? 1 : seasons));
    if (starts > 0)
        out += fmt(tr(l, " In this career: %1 starts, %2 wins and %3 podiums."),
                   num(starts), num(wins), num(podiums));
    if (titles > 0)
        out += fmt(tr(l, " World champion %1 %2."), num(titles), titles == 1 ? tr(l, "time") : tr(l, "times"));
    static const char *const en_end[] = {" The paddock gives him a standing ovation.",
                                         " His rivals line up to shake his hand.",
                                         " The garage applauds him one last time.",
                                         " The grid won't be the same without him.",
                                         " The whole pit lane wishes him well."};
    out += tr(l, choose(en_end, pick));
    return out;
}
std::string tribute(Lang l, const std::string &driver, int seasons, int wins)
{
    std::string out = driver + " (" + num(seasons < 1 ? 1 : seasons) + (seasons <= 1 ? tr(l, " season") : tr(l, " seasons"));
    if (wins > 0)
        out += ", " + num(wins) + (wins == 1 ? tr(l, " win") : tr(l, " wins"));
    return out + ")";
}

// --- the inbox mails --------------------------------------------------------------------------------------------

std::string mail_open_seats(Lang l, const std::string &teams)
{
    if (teams.empty())
        return tr(l, "Every seat looks settled, but the last day always brings a surprise.");
    return fmt(tr(l, "Seats still to fill: %1."), teams);
}
std::string h_mail_chains(Lang l) { return tr(l, "THE DOMINOES"); }
std::string mail_media(Lang l, const std::string &outlet, int hits, int stories)
{
    return fmt(tr(l, "%1 is the year's most reliable outlet: %2 of %3 stories came true."),
               outlet, num(hits), num(stories));
}
std::string h_mail_farewells(Lang l) { return tr(l, "FAREWELLS"); }

// --- academies and reserves (phase 6) ----------------------------------------------------------------------------

std::string h_academy(Lang l, const std::string &driver, const std::string &team, int pick)
{
    // 1.2.5: "%2 FICHA A %1 PARA SU ACADEMIA" went past the panel's 44 characters in Spanish only
    static const char *const en[] = {"%1 TO %2'S ACADEMY", "%1 JOINS %2'S ACADEMY", "%2 ACADEMY ADDS %1",
                                     "%2 SIGN YOUNGSTER %1"};
    return fmt(tr(l, choose(en, pick)), who(driver), where(team));
}
std::string academy(Lang l, int pick, const std::string &driver, const std::string &team, int age)
{
    static const char *const en[] = {"%2 add %1 (%3) to their young driver programme. The aim: have him ready for F1.",
                                     "%1, %3, joins the %2 academy. The team sees an F1 future in him.",
                                     "%2 have a new junior: %1 (%3) joins their academy.",
                                     "%1 (%3) is the latest name in the %2 academy.",
                                     "%2 back %1 (%3): he will grow in their academy."};
    return fmt(tr(l, choose(en, pick)), driver, team, num(age));
}
std::string h_reserves(Lang l, int year)
{
    return fmt(tr(l, "THE %1 RESERVE DRIVERS"), num(year));
}
std::string reserve_line(Lang l, const std::string &team, const std::string &driver, bool renewed)
{
    return fmt(renewed ? tr(l, "%1: %2 (stays on)") : tr(l, "%1: %2 (new)"), team, driver);
}

// --- a promotion from F2 another addon made ------------------------------------------------------------------

std::string h_f2_promotion(Lang l, const std::string &driver, const std::string &team)
{
    return fmt(tr(l, "FROM F2 TO %2: %1"), who(driver), where(team));
}
std::string f2_promotion(Lang l, const std::string &driver, const std::string &team, int until, const std::string &source)
{
    (void)source;
    return fmt(tr(l, "%1 steps up to F1 with %2 after his F2 season, on a deal until %3."),
               driver, team, num(until));
}

// --- 1.1.0, from player reports ------------------------------------------------------------------------------

std::string h_deal_off(Lang l, const std::string &driver, const std::string &team)
{
    return fmt(tr(l, "DEAL OFF: %1 WON'T JOIN %2"), who(driver), where(team));
}
std::string deal_off(Lang l, const std::string &driver, const std::string &team, const std::string &now_team)
{
    std::string out = fmt(tr(l, "%1's move to %2 has fallen through at the last moment."),
                          driver, team);
    out += now_team.empty() ? fmt(tr(l, " %1 starts the season without a race seat."), driver)
                            : fmt(tr(l, " %1 stays at %2."), driver, now_team);
    return out;
}
std::string h_observer(Lang l)
{
    return tr(l, "MY TEAM: THE TEAMS MAKE THE MOVES");
}
std::string observer(Lang l)
{
    return tr(l, "In My Team the teams close their own deals. Silly Season follows the rumours and the talks, and "
                  "reports each move as official once the driver turns up in his new car.");
}

// --- 1.1.3: what the game's telemetry saw on track --------------------------------------------------------------

std::string h_incidents(Lang l, int pick, const std::string &driver, int n)
{
    static const char *const en[] = {"%1: %2 INCIDENTS THIS YEAR", "%1 IN THE WARS: %2 INCIDENTS",
                                     "%2 INCIDENTS ALREADY FOR %1", "TROUBLE FINDS %1: %2 INCIDENTS",
                                     "%1 UP TO %2 INCIDENTS", "%2 INCIDENTS: EYES ON %1",
                                     "MORE CONTACT FOR %1: %2 SO FAR", "%1 CAN'T AVOID CONTACT: %2 CLASHES",
                                     "INCIDENT COUNT: %1 ON %2", "%1 AGAIN: %2 INCIDENTS THIS SEASON",
                                     "ROUGH YEAR FOR %1: %2 INCIDENTS"};
    return fmt(tr(l, choose(en, pick)), who(driver), num(n));
}
std::string incidents(Lang l, int pick, const std::string &driver, const std::string &team, int n)
{
    static const char *const en_many[] = {"%1 has been involved in %3 incidents this season. Patience is running out at %2, and the top teams are taking note.",
                                          "%1 is up to %3 incidents this season. %2 want answers, and soon.",
                                          "%3 incidents: the season is getting long for %1 and for %2.",
                                          "At %2 they've stopped calling it bad luck: %1 has %3 incidents this season.",
                                          "%1 can't keep out of trouble: %3 incidents this season. %2 expect a change.",
                                          "With %3 incidents this season, %1's name comes up in every meeting at %2.",
                                          "%1's %3 incidents this season are weighing on %2, and rivals have noticed.",
                                          "%2 are paying for %1's %3 incidents: the repair bill keeps growing."};
    static const char *const en[] = {"A third incident of the season for %1. %2 want him to calm down.",
                                     "%3 incidents already this season for %1. At %2 they'd like a quiet weekend.",
                                     "%1 keeps finding trouble: %3 incidents this season. %2 have had a word with him.",
                                     "%1's count goes up to %3 incidents. The mechanics at %2 have plenty to fix.",
                                     "Contact again: %1 has %3 incidents this season, and %2 are counting the spare parts.",
                                     "%3 incidents this season: %1 needs a clean race, and so do %2.",
                                     "%2 have seen enough contact: %1 is on %3 incidents this season.",
                                     "The paddock is starting to talk about %1: %3 incidents this season in the %2."};
    return fmt(tr(l, n >= 5 ? choose(en_many, pick) : choose(en, pick)), driver, team, num(n));
}
std::string h_reliability(Lang l, int pick, const std::string &team)
{
    static const char *const en[] = {"RELIABILITY WOES AT %1", "%1 SUFFER ANOTHER FAILURE", "%1 LET DOWN BY THE CAR",
                                     "RELIABILITY HURTS %1", "BREAKDOWNS PILE UP AT %1", "%1 STOPPED IN THEIR TRACKS"};
    return fmt(tr(l, choose(en, pick)), where(team));
}
std::string reliability(Lang l, int pick, const std::string &team, int n)
{
    static const char *const en[] = {"%2 mechanical retirements this season for %1. Its drivers are starting to question the project.",
                                     "%1 have now stopped %2 times with mechanical trouble this season.",
                                     "The car keeps letting %1 down: %2 retirements through breakdowns this season.",
                                     "%2 breakdowns this season: at the %1 factory they are looking for answers.",
                                     "Too many races end early for %1: %2 retirements with a broken car this season.",
                                     "%2 times this season, a driver from %1 has had to park a broken car."};
    return fmt(tr(l, choose(en, pick)), team, num(n));
}
std::string h_overtake_king(Lang l, int pick, const std::string &driver)
{
    static const char *const en[] = {"OVERTAKE KING: %1", "%1 PASSES THEM ALL", "NOBODY OVERTAKES LIKE %1"};
    return fmt(tr(l, choose(en, pick)), who(driver));
}
std::string overtake_king(Lang l, int pick, const std::string &driver, const std::string &team, int n)
{
    static const char *const en[] = {"%1 (%2) has made %3 overtakes this season, more than anyone. The paddock has noticed.",
                                     "Nobody has overtaken more than %1 (%2) this season: %3 passes.",
                                     "%3 overtakes put %1 (%2) top of the season's list."};
    return fmt(tr(l, choose(en, pick)), driver, team, num(n));
}
