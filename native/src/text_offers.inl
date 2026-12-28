// 1.4.0: the stories of the player's offers. Included at the end of text.cpp inside namespace ss::text, so it shares its
// helpers (fmt, choose, num, where). Never the years or the money: the game decides them when he signs.

// "top 6": where they want him in the standings; 0 says nothing
static std::string offer_goal(Lang l, int goal)
{
    if (goal <= 0)
        return {};
    if (goal == 1)
        return std::string(" ") + tr(l, "They expect you to win the title.");
    return " " + fmt(tr(l, "They expect you in the top %1 of the standings."), num(goal));
}

static std::string offer_role(Lang l, const std::string &role, const std::string &mate)
{
    const bool alone = mate.empty();
    if (role == "first")
        return alone ? tr(l, "You would be their number one.")
                     : fmt(tr(l, "You would be their number one, with %1 in the other car as things stand."), mate);
    if (role == "second")
        return alone ? tr(l, "You would be their second driver.") : fmt(tr(l, "You would be their second driver, behind %1 as things stand."), mate);
    return alone ? tr(l, "Both of their drivers would start as equals.") : fmt(tr(l, "You and %1 would start as equals, as things stand."), mate);
}

static std::string offer_deadline(Lang l, int races)
{
    return races <= 1 ? tr(l, "They want your answer before the next race.") : fmt(tr(l, "You have %1 races to answer."), num(races));
}

std::string h_offer(Lang l, int pick, const std::string &team, bool own)
{
    static const char *const en[] = {"%1 WANT YOU", "AN OFFER FROM %1", "%1 MAKE THEIR MOVE FOR YOU"};
    static const char *const en_own[] = {"%1 OFFER YOU A NEW DEAL", "%1 WANT YOU TO STAY", "A NEW DEAL FROM %1"};
    return fmt(tr(l, own ? choose(en_own, pick) : choose(en, pick)), where(team));
}
std::string offer(Lang l, int pick, const std::string &team, const std::string &role, const std::string &mate, int goal, int races, bool own)
{
    static const char *const en[] = {"%1 want you in their car next season.", "%1 have made you an offer for next season.",
                                     "The talk is over: %1 have put a real offer in front of you.",
                                     "%1 have a seat to fill next season, and they want you in it."};
    static const char *const en_own[] = {"%1 want to keep you next season.", "%1 have offered you a new deal.",
                                         "%1 have seen enough: they want you in their car next season too."};
    return fmt(tr(l, own ? choose(en_own, pick) : choose(en, pick)), team) + " " + offer_role(l, role, mate) + offer_goal(l, goal) + " " +
           offer_deadline(l, races);
}

std::string h_offer_answer(Lang l, int pick, const std::string &team, const std::string &result)
{
    static const char *const en_yes[] = {"%1 SAY YES", "%1 GIVE YOU WHAT YOU ASKED FOR", "%1 IMPROVE THEIR OFFER"};
    static const char *const en_no[] = {"%1 SAY NO", "%1 WON'T GO ANY FURTHER", "NO CHANGE FROM %1"};
    static const char *const en_out[] = {"%1 WITHDRAW THEIR OFFER", "%1 WALK AWAY", "YOU ASKED %1 FOR TOO MUCH"};
    return fmt(tr(l, result == "yes" ? choose(en_yes, pick) : result == "no" ? choose(en_no, pick) : choose(en_out, pick)), where(team));
}
std::string offer_answer(Lang l, int pick, const std::string &team, const std::string &result, const std::string &ask, const std::string &role,
                         int goal, int races)
{
    if (result == "withdrawn") {
        static const char *const en[] = {"You asked for more, and %1 have taken their offer back. They will look for somebody else.",
                                         "%1 didn't like being asked for more. Their offer is gone.",
                                         "%1 thought their first offer was a good one. There won't be a second."};
        return fmt(tr(l, choose(en, pick)), team);
    }
    std::string body;
    if (result == "no") {
        static const char *const en_role[] = {"%1 won't promise you a better place in the team, but their offer still stands.",
                                              "Your place in the team stays as it was: %1 have said no. The offer is still yours to take.",
                                              "%1 have thought about your role and won't change it. The rest of the offer still stands."};
        static const char *const en_goal[] = {"%1 won't lower what they expect from you, but their offer still stands.",
                                              "%1 still want the same results from you. The offer is yours to take.",
                                              "%1 believe their target is a fair one. The offer still stands."};
        body = fmt(tr(l, ask == "role" ? choose(en_role, pick) : choose(en_goal, pick)), team);
    } else if (ask == "role") {
        static const char *const en_first[] = {"%1 agree: you would be their number one.", "You asked to lead the team, and %1 have said yes.",
                                               "%1 have accepted: the team would be built around you."};
        static const char *const en_equal[] = {"%1 agree: both drivers would start as equals.", "No second driver at %1: you would start level with your team-mate.",
                                               "%1 have accepted: you would get the same chances as your team-mate."};
        body = fmt(tr(l, role == "first" ? choose(en_first, pick) : choose(en_equal, pick)), team);
    } else {
        static const char *const en[] = {"%1 agree: the top %2 of the standings would be enough.", "%1 have lowered the bar: they would be happy with the top %2.",
                                         "%1 have listened. A place in the top %2 is all they ask."};
        body = fmt(tr(l, choose(en, pick)), team, num(goal));
    }
    return body + " " + offer_deadline(l, races);
}

std::string h_offer_last(Lang l, int pick, const std::string &team)
{
    static const char *const en[] = {"%1 WANT AN ANSWER", "LAST CHANCE TO ANSWER %1", "%1 WON'T WAIT ANY LONGER"};
    return fmt(tr(l, choose(en, pick)), where(team));
}
std::string offer_last(Lang l, int pick, const std::string &team)
{
    static const char *const en[] = {"%1 need to know before the next race. After that, their offer is gone.",
                                     "Time is running out: the offer from %1 ends with the next race.",
                                     "The next race is the limit. If %1 haven't heard from you by then, they will move on."};
    return fmt(tr(l, choose(en, pick)), team);
}

std::string h_offer_accepted(Lang l, int pick, const std::string &team, bool own)
{
    static const char *const en[] = {"YOU SAY YES TO %1", "AGREED WITH %1", "YOU AND %1 HAVE A DEAL"};
    static const char *const en_own[] = {"YOU ARE STAYING AT %1", "AGREED: MORE OF YOU AND %1", "YOU SAY YES TO %1 AGAIN"};
    return fmt(tr(l, own ? choose(en_own, pick) : choose(en, pick)), where(team));
}
std::string offer_accepted(Lang l, int pick, const std::string &team, bool own, bool listed)
{
    static const char *const en[] = {"You have agreed to drive for %1 next season. They are keeping the seat for you.",
                                     "You have given %1 your word. Your seat there is waiting, and your current one is on the market.",
                                     "The deal with %1 is done, except for the signature."};
    static const char *const en_own[] = {"You and %1 have agreed to carry on together.", "You have told %1 that you want to stay, and they are delighted.",
                                         "Your place at %1 is settled, except for the signature."};
    std::string body = fmt(tr(l, own ? choose(en_own, pick) : choose(en, pick)), team) + " " + tr(l, "Sign it in the game when your contract ends.");
    if (!own && !listed)
        body += " " + fmt(tr(l, "%1 may not be on the game's list of offers. With Any Team Transfers turned on, every team is."), team);
    return body;
}

std::string h_offer_declined(Lang l, int pick, const std::string &team)
{
    static const char *const en[] = {"YOU SAY NO TO %1", "YOU TURN %1 DOWN", "NOT FOR YOU: NO DEAL WITH %1"};
    return fmt(tr(l, choose(en, pick)), where(team));
}
std::string offer_declined(Lang l, int pick, const std::string &team, bool own)
{
    static const char *const en[] = {"You have turned down %1. They are already looking at other names.", "Thanks, but no: %1 will have to find somebody else.",
                                     "%1 took your no well. Their search goes on."};
    static const char *const en_own[] = {"You have turned down a new deal with %1. Your future is open.", "You won't sign again with %1 for now.",
                                         "%1 wanted you to stay, and you have said no."};
    return fmt(tr(l, own ? choose(en_own, pick) : choose(en, pick)), team);
}

std::string h_offer_expired(Lang l, int pick, const std::string &team)
{
    static const char *const en[] = {"%1 STOP WAITING", "THE OFFER FROM %1 IS GONE", "%1 NEVER HEARD FROM YOU"};
    return fmt(tr(l, choose(en, pick)), where(team));
}
std::string offer_expired(Lang l, int pick, const std::string &team, bool own)
{
    static const char *const en_own[] = {"You never answered %1, and their new deal is off the table.",
                                         "%1 waited for your answer about the new deal, and it never came."};
    if (own)
        return fmt(tr(l, choose(en_own, pick)), team);
    static const char *const en[] = {"You never answered %1, and their offer has run out. They are less keen on you now.",
                                     "%1 waited for your answer and it never came. They are looking elsewhere.",
                                     "No answer is an answer too: %1 have moved on, and not in the best mood."};
    return fmt(tr(l, choose(en, pick)), team);
}

// no seat left there: agreed, he had said yes already
std::string h_offer_gone(Lang l, int pick, const std::string &team)
{
    static const char *const en[] = {"NO SEAT LEFT AT %1", "%1 CAN'T TAKE YOU", "THE DOOR CLOSES AT %1"};
    return fmt(tr(l, choose(en, pick)), where(team));
}
std::string offer_gone(Lang l, int pick, const std::string &team, bool agreed)
{
    static const char *const en[] = {"%1 have no seat for you next season any more, so their offer is off.", "The seat %1 offered you is taken. Their offer is off.",
                                     "Things have changed at %1 and there is no room for you. The offer is off."};
    static const char *const en_agreed[] = {"%1 have no seat for you next season any more, and they are the ones who break the deal. There are no hard feelings.",
                                            "You had a deal with %1, but the seat is gone. They have said sorry, and you are free to talk to others.",
                                            "%1 can't keep their word: there is no car for you there. You owe them nothing."};
    return fmt(tr(l, agreed ? choose(en_agreed, pick) : choose(en, pick)), team);
}

std::string h_no_renewal(Lang l, int pick, const std::string &team)
{
    static const char *const en[] = {"NO NEW DEAL FROM %1", "%1 KEEP QUIET ABOUT YOUR FUTURE", "%1 WON'T RENEW YOU FOR NOW"};
    return fmt(tr(l, choose(en, pick)), where(team));
}
std::string no_renewal(Lang l, int pick, const std::string &team)
{
    static const char *const en[] = {"Your contract is running out and %1 haven't offered you a new one. It may be time to listen to others.",
                                     "%1 have let it be known: there is no new deal on the table for you.",
                                     "The season is well past half way, and %1 still have nothing to say about your next contract."};
    return fmt(tr(l, choose(en, pick)), team);
}

// his team heard of another team's offer. fresh: they had made none yet
std::string h_offer_used(Lang l, int pick, const std::string &team, bool good)
{
    static const char *const en[] = {"%1 FIGHT TO KEEP YOU", "%1 REACT", "%1 DON'T WANT TO LOSE YOU"};
    static const char *const en_bad[] = {"%1 DON'T LIKE YOUR GAME", "IT BACKFIRES AT %1", "%1 LOSE PATIENCE WITH YOU"};
    return fmt(tr(l, good ? choose(en, pick) : choose(en_bad, pick)), where(team));
}
std::string offer_used(Lang l, int pick, const std::string &own, const std::string &rival, bool fresh, bool same, const std::string &role,
                       const std::string &mate, int goal, int races)
{
    static const char *const en[] = {"%1 have heard about the offer from %2, and they have put a new deal in front of you.",
                                     "The offer from %2 has woken up %1: now they want you to stay.",
                                     "%1 won't let %2 take you without a fight. They have made you an offer."};
    static const char *const en_more[] = {"%1 have heard about the offer from %2, and they have improved theirs.",
                                          "The offer from %2 has worked: %1 are offering you more.",
                                          "%1 won't let %2 take you without a fight. Their offer is better now."};
    static const char *const en_same[] = {"%1 know about the offer from %2, but theirs was already the best they could make.",
                                          "%1 want you as much as %2 do, and they can't offer you more than they already have."};
    return fmt(tr(l, fresh ? choose(en, pick) : same ? choose(en_same, pick) : choose(en_more, pick)), own, rival) + " " + offer_role(l, role, mate) + offer_goal(l, goal) + " " +
           offer_deadline(l, races);
}
std::string offer_used_badly(Lang l, int pick, const std::string &own, const std::string &rival)
{
    static const char *const en[] = {"You told %1 about the offer from %2, and they didn't take it well. They won't bid for you.",
                                     "%1 don't like being played against %2. They trust you a little less now.",
                                     "\"If %2 want you so much, talk to them.\" That was the answer you got from %1."};
    return fmt(tr(l, choose(en, pick)), own, rival);
}

std::string h_offer_signed(Lang l, int pick, const std::string &team)
{
    static const char *const en[] = {"SIGNED: YOU AND %1", "YOUR SIGNATURE IS ON THE %1 CONTRACT", "IT'S DONE WITH %1"};
    return fmt(tr(l, choose(en, pick)), where(team));
}
std::string offer_signed(Lang l, int pick, const std::string &team, bool own)
{
    static const char *const en[] = {"You have signed for %1. Next season you will be in their car.", "It's on paper: your next team is %1.",
                                     "No more talks: you have signed for %1, and everybody else can stop calling."};
    static const char *const en_own[] = {"You have signed again with %1. You are staying.", "It's on paper: you carry on at %1.",
                                         "No more talks: you have signed again with %1, and everybody else can stop calling."};
    return fmt(tr(l, own ? choose(en_own, pick) : choose(en, pick)), team);
}
// he had said yes to `waiting` and signed for `team`
std::string h_offer_elsewhere(Lang l, int pick, const std::string &waiting)
{
    static const char *const en[] = {"%1 WERE COUNTING ON YOU", "WHAT ABOUT %1?", "%1 ARE LEFT WAITING"};
    return fmt(tr(l, choose(en, pick)), where(waiting));
}
std::string offer_elsewhere(Lang l, int pick, const std::string &waiting, const std::string &team)
{
    static const char *const en[] = {"You had a deal with %1, and you have signed for %2. %1 want an explanation.",
                                     "%1 were keeping a seat for you, but your signature is on a contract with %2.",
                                     "You gave %1 your word and signed for %2. The paddock is talking about it."};
    return fmt(tr(l, choose(en, pick)), waiting, team);
}

// the new season: what became of the deal he accepted
std::string h_deal_kept(Lang l, int pick, const std::string &team)
{
    static const char *const en[] = {"YOU KEPT YOUR WORD TO %1", "A DEAL IS A DEAL: YOU AND %1", "%1 GET THE DRIVER THEY WANTED"};
    return fmt(tr(l, choose(en, pick)), where(team));
}
std::string deal_kept(Lang l, int pick, const std::string &team, bool own, int goal)
{
    static const char *const en[] = {"You said yes to %1 last season, and here you are.", "%1 kept a seat for you, and you have come to take it.",
                                     "What you agreed with %1 has been done. Now it's time to race."};
    static const char *const en_own[] = {"You said you would carry on at %1, and here you are.", "Another season with %1, as you agreed.",
                                         "%1 wanted you to stay, and you have stayed. Now it's time to race."};
    return fmt(tr(l, own ? choose(en_own, pick) : choose(en, pick)), team) + offer_goal(l, goal);
}
std::string h_deal_not_closed(Lang l, int pick, const std::string &team, bool blamed)
{
    static const char *const en[] = {"NO MOVE TO %1", "THE DEAL WITH %1 WASN'T CLOSED", "%1 WILL HAVE TO WAIT"};
    static const char *const en_blamed[] = {"%1 FEEL LET DOWN", "YOU LEFT %1 WAITING", "%1 WON'T FORGET THIS"};
    return fmt(tr(l, blamed ? choose(en_blamed, pick) : choose(en, pick)), where(team));
}
std::string deal_not_closed(Lang l, int pick, const std::string &team, const std::string &own, bool blamed)
{
    static const char *const en[] = {"The deal with %1 could not be closed, and you are still at %2. Nobody is to blame.",
                                     "You had agreed to join %1, but the move could not be done. You carry on at %2.",
                                     "%1 and you wanted it, but it could not be done. Another season at %2, then."};
    static const char *const en_blamed[] = {"You said yes to %1 and then signed again with %2. %1 won't call you for three seasons.",
                                            "%1 kept a seat for you while you signed again with %2. Don't expect a call from them for three seasons.",
                                            "You are still at %2, by your own choice. %1 won't deal with you for three seasons."};
    return fmt(tr(l, blamed ? choose(en_blamed, pick) : choose(en, pick)), team, own);
}
std::string h_deal_surprise(Lang l, int pick, const std::string &now)
{
    static const char *const en[] = {"NOBODY SAW IT COMING: YOU AND %1", "THE SURPRISE OF THE WINTER: YOU ARE AT %1", "YOU TURN UP AT %1"};
    return fmt(tr(l, choose(en, pick)), where(now));
}
std::string deal_surprise(Lang l, int pick, const std::string &waiting, const std::string &now, bool blamed)
{
    static const char *const en[] = {"You had a deal with %1, and you start the season in a %2 car.", "%1 had your word. %2 have you.",
                                     "Everybody expected you at %1, and you have joined %2."};
    std::string body = fmt(tr(l, choose(en, pick)), waiting, now);
    if (blamed)
        body += " " + fmt(tr(l, "%1 won't call you for three seasons."), waiting);
    else // 1.4.3
        body += " " + fmt(tr(l, "The move could not be done, and %1 understand: they may call you again."), waiting);
    return body;
}

// he has agreed with another team, and the paddock talks
std::string h_leaving(Lang l, int pick, bool reply)
{
    static const char *const en[] = {"ARE YOU LEAVING? THE PRESS ASK", "THE QUESTION EVERYBODY HAD", "THE PRESS WANT IT FROM YOU"};
    static const char *const en_reply[] = {"LEAVING OR NOT? YOUR ANSWER", "YOU ANSWER ON YOUR NEXT TEAM", "YOU ON THE RUMOUR"};
    return tr(l, reply ? choose(en_reply, pick) : choose(en, pick));
}
std::string q_leaving(Lang l, int pick, const std::string &to, const std::string &team)
{
    static const char *const en[] = {"\"Everybody says you'll be at %1 next season. Is it true?\"",
                                     "\"Have you told %2 that you're going to %1?\"",
                                     "\"We hear you have an agreement with %1. Can you confirm it?\""};
    return fmt(tr(l, choose(en, pick)), to, team);
}
std::string a_leaving(Lang l, int i, int pick, const std::string &team)
{
    static const char *const en_yes[] = {"\"Yes. It's time for something new.\"", "\"It's true. I wanted to say it myself.\""};
    static const char *const en_no[] = {"\"That's not true. I'm staying at %1.\"", "\"People talk. I'm not leaving %1.\""};
    static const char *const en_later[] = {"\"You'll know when there is something to say.\"", "\"I have races to think about.\""};
    return fmt(tr(l, i % 3 == 0 ? choose(en_yes, pick) : i % 3 == 1 ? choose(en_no, pick) : choose(en_later, pick)), team);
}
std::string r_leaving(Lang l, int i, int pick, const std::string &to, const std::string &team)
{
    static const char *const en_yes[] = {"You said it out loud: next season you will be at %1. %2 would rather have heard it in private.",
                                         "No more rumours. You are going to %1, and %2 know it from you."};
    static const char *const en_no[] = {"You denied it. If you do end up at %1, those words will come back.",
                                        "At %2 they want to believe you. At %1 they are smiling."};
    static const char *const en_later[] = {"You didn't confirm it, and you didn't deny it either. %1 say nothing.",
                                           "You left it there. At %2 they drew their own conclusions."};
    return fmt(tr(l, i % 3 == 0 ? choose(en_yes, pick) : i % 3 == 1 ? choose(en_no, pick) : choose(en_later, pick)), to, team);
}
