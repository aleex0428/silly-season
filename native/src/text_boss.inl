// Silly Season 1.4.0 texts: the player's team principal (boss.inl). Included by text.cpp inside namespace ss::text, so it
// shares its helpers (fmt, choose, num, who, where). `boss` is the principal's name, `mate` and `driver` drivers' names.

// --- the season's goal ----------------------------------------------------------------------------------------

std::string h_boss_goal(Lang l, int pick, const std::string &team)
{
    static const char *const en[] = {"YOUR GOAL FOR THE SEASON", "WHAT %1 WANT FROM YOU", "%1 SET THE BAR"};
    return fmt(tr(l, choose(en, pick)), where(team));
}

std::string boss_goal_set(Lang l, int pick, const std::string &boss, const std::string &team, int place, const std::string &mate, bool late)
{
    static const char *const en_place[] = {
        "%1 has told you what this season is about: %2 should finish P%3 or better in the constructors' standings.",
        "The target at %2 is P%3 or better in the constructors' standings. %1 expects you to do your share.",
        "%1 wants P%3 or better for %2 in the constructors' standings, and is counting on you to get there.",
    };
    static const char *const en_title[] = {
        "%1 wants one thing from this season: %2 as constructors' champions.",
        "At %2 only the constructors' championship counts. %1 made that clear to you.",
        "%1 expects %2 to win the constructors' championship, and you to do your share.",
    };
    static const char *const en_late[] = {
        "%1 has set a target for what's left of the season: P%3 or better for %2 in the constructors' standings.",
        "From here to the last race, %1 wants one thing: %2 in P%3 or better in the constructors' standings.",
        "The season isn't over, and %1 wants to see %2 end it in P%3 or better in the constructors' standings.",
    };
    static const char *const en_late_title[] = {
        "%1 has set a target for what's left of the season: the constructors' championship for %2.",
        "From here to the last race, %1 wants one thing: %2 as constructors' champions.",
        "The season isn't over, and %1 wants to see %2 end it as constructors' champions.",
    };
    static const char *const en_also[] = {
        "There's a second part: beat %1.",
        "You're also expected to beat %1, your team-mate.",
        "And of the two cars, yours should finish ahead of %1's more often than not.",
    };
    static const char *const en_mate[] = {
        "%1 knows what the car can do, so your goal is a personal one: beat %3, your team-mate.",
        "Nobody at %2 expects miracles from the car. %1 does expect you to beat %3.",
        "%1 has one request for the season: finish ahead of %3 more often than not.",
    };
    if (place <= 0)
        return fmt(tr(l, choose(en_mate, pick)), boss, team, mate);
    std::string s = place == 1 ? fmt(tr(l, late ? choose(en_late_title, pick) : choose(en_title, pick)), boss, team)
                               : fmt(tr(l, late ? choose(en_late, pick) : choose(en_place, pick)), boss, team, num(place));
    if (!mate.empty())
        s += " " + fmt(tr(l, choose(en_also, pick)), mate);
    return s;
}

std::string h_boss_half(Lang l, int pick)
{
    static const char *const en[] = {"HALF-WAY REPORT", "HOW YOU'RE DOING", "YOUR SEASON SO FAR"};
    return tr(l, choose(en, pick));
}
std::string boss_half(Lang l, int pick, const std::string &boss, bool on_track)
{
    static const char *const en_on[] = {
        "Half the season is gone and %1 is happy: the goal is within reach.",
        "%1 likes what the first half of the season has brought, and wants more of the same.",
        "You're on target at the half-way point. %1 has nothing to complain about.",
    };
    static const char *const en_off[] = {
        "Half the season is gone and the goal is slipping away. %1 wants more.",
        "%1 isn't satisfied with the first half of the season. There's work to do.",
        "You're behind target at the half-way point. %1 says there's still time.",
    };
    return fmt(tr(l, on_track ? choose(en_on, pick) : choose(en_off, pick)), boss);
}
// where the goal stands: the team's place against the one asked, and the races against his team-mate
std::string boss_standing(Lang l, const std::string &team, int now, int goal, bool over)
{
    const char *en = goal == 1 ? (over ? "%1 finished P%2, and the goal was the championship." : "%1 are P%2, and the goal is the championship.")
                               : (over ? "%1 finished P%2, and the goal was P%3 or better." : "%1 are P%2, and the goal is P%3 or better.");
    return fmt(tr(l, en), team, num(now), num(goal));
}
std::string boss_duel(Lang l, const std::string &mate, int ahead, int behind, bool over)
{
    const char *en = over ? "You ended the season %2-%3 in races against %1." : "You're %2-%3 in races against %1.";
    return fmt(tr(l, en), mate, num(ahead), num(behind));
}

std::string h_boss_verdict(Lang l, int pick, const std::string &team, int met)
{
    static const char *const en_met[] = {"GOAL MET", "YOU DELIVERED", "%1 GOT WHAT THEY WANTED"};
    static const char *const en_part[] = {"ONE OUT OF TWO", "HALF A GOAL", "GOOD, BUT NOT ENOUGH"};
    static const char *const en_missed[] = {"GOAL MISSED", "SHORT OF THE TARGET", "NOT WHAT %1 WANTED"};
    static const char *const en_other[] = {"GOAL MET, WITHOUT YOU", "THE OTHER CAR DID THE WORK", "%1 EXPECTED MORE FROM YOU"};
    static const char *const en_share[] = {"GOAL MISSED, BUT NOT BY YOU", "YOU DID YOUR SHARE", "NO BLAME FOR YOU"};
    return fmt(tr(l, met == 2   ? choose(en_met, pick)
                     : met == 1 ? choose(en_part, pick)
                     : met == 3 ? choose(en_other, pick)
                     : met == 4 ? choose(en_share, pick)
                                : choose(en_missed, pick)),
               where(team));
}
std::string boss_verdict(Lang l, int pick, const std::string &boss, const std::string &team, int met, bool leaving)
{
    static const char *const en_met[] = {
        "The season is over and %1 got what was asked for. It won't be forgotten.",
        "%1 asked and you delivered. Your word counts for more at %2 now.",
        "%1 thanks you in front of the whole garage: the season's goal is met.",
    };
    static const char *const en_part[] = {
        "%1 got half of what was asked for this season.",
        "One part of the goal is done and the other isn't. %1 leaves it there.",
        "%1 sees a season with two sides: one goal met, one missed.",
    };
    static const char *const en_missed[] = {
        "The season ends below what %1 asked for. You start the next one with less credit.",
        "%1 expected more from this season, and told you so.",
        "The season's goal was missed. %1 will be watching you more closely at %2.",
    };
    static const char *const en_other[] = {
        "%2 met the goal, and %1 knows that most of it came from the other car.",
        "The goal is met, but not thanks to you. %1 has seen the same results as everybody.",
        "%1 is happy with the season. With your part in it, less so.",
    };
    static const char *const en_share[] = {
        "%2 missed the goal, and %1 doesn't blame you: you did your share.",
        "The goal was missed, but not because of you. %1 said so in front of the whole team.",
        "%1 wanted more from the season, but not from you.",
    };
    // nothing about a next season there when he won't be in it
    const char *en_left = met == 2 ? (pick % 2 ? en_met[0] : en_met[2]) : en_missed[1];
    if (leaving && (met == 2 || met == 0))
        return fmt(tr(l, en_left), boss, team);
    return fmt(tr(l, met == 2   ? choose(en_met, pick)
                     : met == 1 ? choose(en_part, pick)
                     : met == 3 ? choose(en_other, pick)
                     : met == 4 ? choose(en_share, pick)
                                : choose(en_missed, pick)),
               boss, team);
}

// --- what they expected of him when he said yes to their offer: his place in the drivers' standings ---------------

std::string h_first_year(Lang l, int pick, const std::string &team, int met)
{
    static const char *const en_met[] = {"AS GOOD AS YOUR WORD", "%1 CHOSE WELL", "THE DEAL PAYS OFF FOR %1"};
    static const char *const en_near[] = {"SO CLOSE TO WHAT %1 ASKED", "NOT FAR OFF", "%1 CAN LIVE WITH THAT"};
    static const char *const en_missed[] = {"%1 HOPED FOR MORE", "A LONG WAY FROM WHAT YOU AGREED", "THE DEAL HASN'T PAID OFF YET"};
    return fmt(tr(l, met == 2 ? choose(en_met, pick) : met == 1 ? choose(en_near, pick) : choose(en_missed, pick)), where(team));
}
std::string first_year(Lang l, int pick, const std::string &team, int goal, int now, int met)
{
    static const char *const en_met[] = {"They got the driver they paid for.", "Nobody there doubts that deal now.", "It was a good deal for both sides."};
    static const char *const en_near[] = {"Close enough: nobody there is complaining.", "It isn't quite what you agreed, but they've seen enough to be happy.",
                                          "A little short, and nobody is making a drama of it."};
    static const char *const en_missed[] = {"They won't say it in public, but they expected more.", "Next season you start with something to prove.",
                                            "It will come up when you next talk about your future."};
    const char *en_title = met == 2 ? "When you said yes to %1, they expected the title from you, and you won it."
                                    : "When you said yes to %1, they expected the title from you. You finished P%2.";
    const std::string said = goal == 1 ? fmt(tr(l, en_title), team, num(now))
                                       : fmt(tr(l, "When you said yes to %1, they expected you in the top %2 of the standings. You finished P%3."), team, num(goal), num(now));
    return said + " " + tr(l, met == 2 ? choose(en_met, pick) : met == 1 ? choose(en_near, pick) : choose(en_missed, pick));
}
// the panel's line, all season long
std::string agreed_goal(Lang l, int goal)
{
    return goal == 1 ? std::string(tr(l, "You agreed to go for the title this season.")) : fmt(tr(l, "You agreed to a top %1 in the standings this season."), num(goal));
}

// --- a new principal in his team --------------------------------------------------------------------------------

std::string h_new_boss(Lang l, int pick, const std::string &boss)
{
    static const char *const en[] = {"A NEW BOSS FOR YOU", "NEW BOSS, NEW START", "%1 IS YOUR BOSS NOW"};
    return fmt(tr(l, choose(en, pick)), who(boss));
}
// before: what he had with the last one, 1 good, 0 ordinary, -1 bad
std::string new_boss(Lang l, int pick, const std::string &boss, const std::string &team, int before)
{
    static const char *const en_good[] = {
        "%1 takes over at %2. You had the last boss on your side, and part of that is gone.",
        "%2 have a new boss. Some of the trust you'd earned stays with you, but %1 wants to see it for real.",
        "%1 is in charge at %2 now, and you have someone new to win over.",
    };
    static const char *const en_bad[] = {
        "%1 takes over at %2. For you it's a second chance: the new boss wasn't here for the bad days.",
        "A change of boss at %2 could suit you. %1 starts with a better opinion of you than the last one had.",
        "%1 is in charge at %2 now, and part of what went wrong before is forgotten.",
    };
    static const char *const en[] = {
        "%1 is your new boss at %2. You start level: nothing won, nothing lost.",
        "%2 have a new team principal, %1, and you have someone new to convince.",
        "%1 takes charge at %2. What you do from here is what counts.",
    };
    return fmt(tr(l, before > 0 ? choose(en_good, pick) : before < 0 ? choose(en_bad, pick) : choose(en, pick)), boss, team);
}

// --- what he asked for ------------------------------------------------------------------------------------------
// state: trying, no_contract, no_money, no_plan, done, failed. signing: a proven driver, whoever it is; then `driver` is his
// team-mate (no_contract) or the one who came (done)

std::string h_request(Lang l, int pick, const std::string &team, const std::string &state)
{
    static const char *const en_trying[] = {"YOUR TEAM IS LISTENING", "%1 WILL TRY", "YOUR REQUEST IS ON THE TABLE"};
    static const char *const en_no[] = {"YOUR TEAM SAYS NO", "NOT THIS TIME", "%1 TURN YOU DOWN"};
    static const char *const en_done[] = {"YOU GOT WHAT YOU ASKED FOR", "%1 LISTENED TO YOU", "YOUR WISH COMES TRUE"};
    static const char *const en_failed[] = {"IT WON'T HAPPEN", "NO LUCK FOR %1", "YOUR REQUEST COMES TO NOTHING"};
    return fmt(tr(l, state == "trying"   ? choose(en_trying, pick)
                     : state == "done"   ? choose(en_done, pick)
                     : state == "failed" ? choose(en_failed, pick)
                                         : choose(en_no, pick)),
               where(team));
}

std::string request_answer(Lang l, int pick, bool signing, const std::string &state, const std::string &boss, const std::string &team,
                           const std::string &driver)
{
    static const char *const en_m_trying[] = {
        "%1 has heard you: %2 will try to sign %3 for next season.",
        "You asked for %3, and %1 likes the idea. The talks are up to %2 now.",
        "%1 says yes to trying for %3. No promises, but %2 are on it.",
    };
    static const char *const en_m_contract[] = {
        "%1 would take %3 tomorrow, but there's already a contract for next season.",
        "You asked for %3. The answer is no: there's a contract for next season in the way.",
        "%3 isn't free for next season, so %1 won't go down that road.",
    };
    static const char *const en_m_money[] = {
        "%3 costs more than %2 can pay. %1 was honest with you about it.",
        "%1 looked at the numbers for %3 and put them away again: too expensive for %2.",
        "You asked for %3, but %2's budget doesn't reach that far. %1 won't pretend it does.",
    };
    static const char *const en_m_plan[] = {
        "%1 doesn't see %3 in %2's plans for next season.",
        "You asked for %3. %1 wants something else for that seat.",
        "%2 are building in another direction, and for %1 that rules out %3.",
    };
    static const char *const en_m_done[] = {
        "%3 will race beside you next season. You asked, and %1 delivered.",
        "You wanted %3 at %2, and that's who is coming. %1 kept at it until it was done.",
        "%1 listened: %3 joins %2 next season, as you asked.",
    };
    static const char *const en_m_failed[] = {
        "%3 won't be at %2 next season. %1 tried, and it wasn't enough.",
        "You asked for %3, but it won't happen. %1 has told you before the papers do.",
        "%1 couldn't bring %3 to %2. That door is closed for next season.",
    };
    static const char *const en_s_trying[] = {
        "%1 agrees with you: %2 need a proven driver beside you, and they're looking for one.",
        "You asked for reinforcements, and %1 has put %2 to work on it.",
        "%2 are looking for a stronger line-up, as you asked. %1 makes no promises.",
    };
    static const char *const en_s_contract[] = {
        "You asked for reinforcements, but %3 has a contract for next season. %1 won't touch that seat.",
        "The seat beside you is taken: %3 is signed for next season, and %1 is happy with that.",
        "%1 won't pay %3 to leave, so there's no room for anyone else at %2.",
    };
    static const char *const en_s_money[] = {
        "The drivers you'd like beside you cost more than %2 can pay. %1 won't promise what the budget can't hold.",
        "%1 wants reinforcements as much as you do. %2's budget says no.",
        "You asked for a big name. %2 can't afford one, says %1.",
    };
    static const char *const en_s_plan[] = {
        "%1 likes where %2 are going, and won't go shopping for a big name.",
        "You asked for reinforcements. %1 has other plans for the seat beside you.",
        "%2 won't chase a proven driver for next season. %1 is sticking to the plan.",
    };
    static const char *const en_s_done[] = {
        "You asked for reinforcements and %1 found one: %3 joins %2 next season.",
        "%3 is the answer to what you asked for. %1 has a stronger line-up for %2.",
        "%1 went looking for a proven driver, and %3 is the one.",
    };
    static const char *const en_s_failed[] = {
        "No reinforcements for %2: %1 couldn't land the driver you asked for.",
        "Next season's line-up is set, and there's no big name in it. %1 owes you an explanation.",
        "%1 looked for a proven driver for %2 and came back with nothing.",
    };
    const char *en = state == "trying"        ? (signing ? choose(en_s_trying, pick) : choose(en_m_trying, pick))
                     : state == "no_contract" ? (signing ? choose(en_s_contract, pick) : choose(en_m_contract, pick))
                     : state == "no_money"    ? (signing ? choose(en_s_money, pick) : choose(en_m_money, pick))
                     : state == "no_plan"     ? (signing ? choose(en_s_plan, pick) : choose(en_m_plan, pick))
                     : state == "done"        ? (signing ? choose(en_s_done, pick) : choose(en_m_done, pick))
                                              : (signing ? choose(en_s_failed, pick) : choose(en_m_failed, pick));
    return fmt(tr(l, en), boss, team, driver);
}

// --- what he promised -------------------------------------------------------------------------------------------

std::string h_promise(Lang l, int pick, const std::string &team, bool kept)
{
    static const char *const en_kept[] = {"YOU KEPT YOUR WORD", "A PROMISE KEPT", "STILL AT %1, AS YOU SAID"};
    static const char *const en_broken[] = {"A BROKEN PROMISE", "%1 WON'T FORGET THIS", "%1 FEEL LET DOWN"};
    return fmt(tr(l, kept ? choose(en_kept, pick) : choose(en_broken, pick)), where(team));
}
std::string promise_kept(Lang l, int pick, const std::string &boss, const std::string &team)
{
    static const char *const en[] = {
        "You said you'd be at %2, and here you are. %1 values that.",
        "Another season at %2, just as you told everyone. %1 has noticed.",
        "%1 remembers what you said about staying at %2, and that you meant it.",
    };
    return fmt(tr(l, choose(en, pick)), boss, team);
}
// renew: he had said a new deal was close; else that he was staying. round: when he said it, for the press's line
std::string promise_broken(Lang l, int pick, bool renew, const std::string &from, const std::string &to, int round)
{
    static const char *const en_stay[] = {
        "You told the press you were staying at %1. You drive for %2 now, and %1 won't be calling you for a while.",
        "%1 believed you when you said you were staying. They're in no mood to forgive.",
        "You gave %1 your word and left for %2. The people you worked with won't forget it soon.",
    };
    static const char *const en_renew[] = {
        "You said a new deal with %1 was close. You drive for %2 now, and %1 won't be calling you for a while.",
        "%1 thought the new deal was nearly done, because you said so. They're in no mood to forgive.",
        "You told everyone you'd sign again with %1, and left for %2. It won't be forgotten soon.",
    };
    static const char *const en_press[] = {
        "The papers print what you said after round %1 next to a photo of you in %2 colours.",
        "A reporter reads your words from round %1 back to you.",
        "What you said after round %1 is all over the paddock today.",
    };
    std::string s = fmt(tr(l, renew ? choose(en_renew, pick) : choose(en_stay, pick)), from, to);
    if (round > 0)
        s += " " + fmt(tr(l, choose(en_press, pick)), num(round), to);
    return s;
}

// --- the panel's short lines ------------------------------------------------------------------------------------

// what moved the trust; `about` already as shown (a name), n: the races it adds up. Empty: a reason it doesn't know
std::string trust_line(Lang l, const std::string &why, const std::string &about, int n)
{
    if (why == "race_up")
        return n > 1 ? fmt(tr(l, "You did better than the car in %1 races."), num(n)) : std::string(tr(l, "You did better than the car."));
    if (why == "race_down")
        return n > 1 ? fmt(tr(l, "You did less than the car can in %1 races."), num(n)) : std::string(tr(l, "You did less than the car can."));
    if (why == "duel_up")
        return fmt(tr(l, "You've been beating %1."), about);
    if (why == "duel_down")
        return fmt(tr(l, "%1 has been beating you."), about);
    struct Plain {
        const char *why, *en;
    };
    static const Plain plain[] = {
        {"agent", "Your agent put in a good word for you."}, // 1.4.2
        {"leak", "They read in the press that you may leave."},
        {"press_happy", "You backed the team in the press."},
        {"press_push", "You asked for reinforcements in the press."},
        {"press_brave", "You told the press you fear nobody."},
        {"press_renew", "You said you were close to a new deal."},
        {"press_open", "You said you were weighing every option."},
        {"goal_met", "You met the season's goal."},
        {"goal_missed", "You missed the season's goal."},
        {"asked_met", "You did what you were signed for."},
        {"asked_missed", "You fell short of what you were signed for."},
        {"promise_kept", "You stayed, as you said you would."},
        {"said_leaving", "You told the press you are leaving."},
        {"word_kept", "You stood by your word."},
        {"word_back", "You took back your word."},
        {"word_silent", "You dodged a question about your word."},
    };
    if (why == "used_offer")
        return fmt(tr(l, "You used the offer from %1 to push your own team."), about);
    if (why == "new_boss")
        return fmt(tr(l, "%1 is new, and is still making up their mind about you."), about);
    for (const Plain &x : plain)
        if (why == x.why)
            return tr(l, x.en);
    return {};
}

std::string goal_line(Lang l, int place, const std::string &mate)
{
    if (place <= 0)
        return mate.empty() ? std::string() : fmt(tr(l, "Beat %1."), mate);
    if (place == 1)
        return mate.empty() ? std::string(tr(l, "Win the constructors' championship."))
                            : fmt(tr(l, "Win the constructors' championship and beat %1."), mate);
    return mate.empty() ? fmt(tr(l, "Finish P%1 or better in the constructors' standings."), num(place))
                        : fmt(tr(l, "Finish P%1 or better in the constructors' standings and beat %2."), num(place), mate);
}

std::string request_line(Lang l, bool signing, const std::string &state, const std::string &driver)
{
    const char *en = state == "asked"         ? (signing ? "You asked for reinforcements. No answer yet." : "You asked for %1. No answer yet.")
                     : state == "trying"      ? (signing ? "Your team is looking for a proven driver." : "Your team is trying to sign %1.")
                     : state == "no_contract" ? (signing ? "No reinforcements: the seat beside you is taken." : "%1 has a contract for next season.")
                     : state == "no_money"    ? (signing ? "Your team can't afford a big name." : "%1 costs more than your team can pay.")
                     : state == "no_plan"     ? (signing ? "Your team won't chase a big name." : "%1 doesn't fit your team's plan.")
                     : state == "done"        ? (driver.empty() ? "Your team has signed a proven driver." : "%1 is coming, as you asked.")
                                              : (signing ? "Your team found no proven driver." : "Your team couldn't get %1.");
    return fmt(tr(l, en), driver);
}

std::string promise_line(Lang l, const std::string &kind, const std::string &state, const std::string &team)
{
    const bool kept = state == "kept", broken = state == "broken";
    const char *en = kind == "stay"    ? (kept     ? "You said you'd stay at %1, and you did."
                                          : broken ? "You said you'd stay at %1, and you left."
                                                   : "You said you'd stay at %1.")
                     : kind == "renew" ? (kept     ? "You said you'd sign again with %1, and you stayed."
                                          : broken ? "You said you'd sign again with %1, and you left."
                                                   : "You said you'd sign again with %1.")
                                       : (kept     ? "You agreed to join %1, and you did."
                                          : broken ? "You agreed to join %1, and you didn't."
                                                   : "You agreed to join %1.");
    return fmt(tr(l, en), team);
}
