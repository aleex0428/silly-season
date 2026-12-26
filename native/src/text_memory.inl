// Silly Season 1.4.0: what the paddock remembers. Included at the end of text.cpp inside namespace ss::text, so it
// shares its helpers (fmt, choose, num, who, where). Nothing here says he or she of a driver.

// --- the stories that remember ---------------------------------------------------------------------------

std::string h_back_again(Lang l, int pick, const std::string &driver, const std::string &team)
{
    static const char *const en[] = {"%1 AND %2, TAKE TWO", "%2 GIVE %1 ANOTHER GO", "%1 IS BACK WHERE IT WENT WRONG",
                                     "SECOND CHANCE FOR %1 AT %2"};
    return fmt(tr(l, choose(en, pick)), who(driver), where(team));
}
std::string back_again(Lang l, int pick, const std::string &driver, const std::string &team, int year, bool sacked)
{
    if (sacked) {
        static const char *const en[] = {
            "%2 sacked %1 in %3. This season they share a garage again, and nobody at the factory brings up that year.",
            "In %3 %2 showed %1 the door halfway through the season. The same door has opened again.",
            "Few drivers go back to a team that sacked them. %1 has done it: %2 changed drivers in %3, and have changed their minds since."};
        return fmt(tr(l, choose(en, pick)), driver, team, num(year));
    }
    static const char *const en[] = {
        "%2 let %1 go at the end of %3. This season they are working together again.",
        "At the end of %3 there was no seat for %1 at %2. Now there is one.",
        "%1 was out at %2 when %3 ended. The two of them have started again."};
    return fmt(tr(l, choose(en, pick)), driver, team, num(year));
}

std::string h_beats_old(Lang l, int pick, const std::string &driver, const std::string &old_team, bool win, bool you)
{
    if (you && win) {
        static const char *const en[] = {"YOU WIN, AND %1 WATCH", "YOUR WIN, %1'S BAD DAY", "%1 SEE YOU WIN WITHOUT THEM"};
        return fmt(tr(l, choose(en, pick)), where(old_team));
    }
    if (you) {
        static const char *const en[] = {"YOU BEAT YOUR OLD TEAM", "%1, BEHIND YOU", "ONE OVER %1 FOR YOU"};
        return fmt(tr(l, choose(en, pick)), where(old_team));
    }
    if (win) {
        static const char *const en[] = {"%1 WINS, AND %2 WATCH", "%1'S WIN, %2'S BAD DAY", "%2 SEE %1 WIN WITHOUT THEM"};
        return fmt(tr(l, choose(en, pick)), who(driver), where(old_team));
    }
    static const char *const en[] = {"%1 BEATS OLD TEAM %2", "%1 GETS ONE OVER %2", "%1 AHEAD OF BOTH %2 CARS",
                                     "%2 FINISH BEHIND %1"};
    return fmt(tr(l, choose(en, pick)), who(driver), where(old_team));
}
std::string beats_old(Lang l, int pick, const std::string &driver, const std::string &old_team, const std::string &team, bool win,
                      bool you)
{
    if (you && win) {
        static const char *const en[] = {
            "You won for %2 with both %1 cars behind you. It is the first time you finish ahead of them since you left.",
            "First time ahead of both %1 cars since you changed teams, and you did it from the top step.",
            "%1 had to clap for a driver who used to be theirs: you win with %2, and both of their cars finish behind."};
        return fmt(tr(l, choose(en, pick)), old_team, team);
    }
    if (you) {
        static const char *const en[] = {
            "You finished ahead of both %1 cars. It hadn't happened since you left them.",
            "Both %1 cars finished behind you, for the first time since you moved to %2.",
            "%1 watched you cross the line ahead of their two drivers. It is a first since you changed teams."};
        return fmt(tr(l, choose(en, pick)), old_team, team);
    }
    if (win) {
        static const char *const en[] = {
            "%1 has won for %3 with both %2 cars behind. It is the first time ahead of the two of them since leaving.",
            "The winner used to drive for %2. Today %1 beat both of their cars for the first time since the move to %3.",
            "%2 clapped politely. %1 won for %3, and for the first time since the split both of their cars were behind."};
        return fmt(tr(l, choose(en, pick)), driver, old_team, team);
    }
    static const char *const en[] = {
        "%1 finished ahead of both %2 cars, for the first time since leaving them for %3.",
        "Both %2 cars finished behind %1 of %3. It hadn't happened since they went their separate ways.",
        "%2 watched %1 cross the line ahead of their two drivers. It is a first since the move to %3.",
        "At %3 they noticed who was behind %1 today: both cars of %2, the old team. It is the first time."};
    return fmt(tr(l, choose(en, pick)), driver, old_team, team);
}

std::string h_rivals_mates(Lang l, int pick, const std::string &a, const std::string &b, const std::string &team, bool you)
{
    if (you) {
        static const char *const en[] = {"YOU AND %1, SAME GARAGE", "YOUR RIVAL %1 IS YOUR TEAM-MATE", "%2 PUT YOU NEXT TO %1"};
        return fmt(tr(l, choose(en, pick)), who(b), where(team));
    }
    static const char *const en[] = {"%1 AND %2, SAME GARAGE", "%3 PUT %1 NEXT TO %2", "RIVALS AND TEAM-MATES: %1 AND %2"};
    return fmt(tr(l, choose(en, pick)), who(a), who(b), where(team));
}
std::string rivals_mates(Lang l, int pick, const std::string &a, const std::string &b, const std::string &team, bool again, bool you)
{
    if (you && again) {
        static const char *const en[] = {
            "You and %1 couldn't get on as team-mates. %2 have put you together again.",
            "You and %1 have shared a garage before, and it ended badly. This season you try again at %2.",
            "%2 know what happened last time you and %1 were team-mates. They have done it anyway."};
        return fmt(tr(l, choose(en, pick)), b, team);
    }
    if (you) {
        static const char *const en[] = {"You and %1 have history, and this season you share a garage at %2.",
                                         "The rivalry between you and %1 moves indoors: you both drive for %2 this season.",
                                         "%2 have two drivers who don't get on. One is %1, the other is you."};
        return fmt(tr(l, choose(en, pick)), b, team);
    }
    if (again) {
        static const char *const en[] = {
            "%1 and %2 couldn't get on as team-mates. %3 have put them together again.",
            "%1 and %2 have shared a garage before, and it ended badly. This season they try again at %3.",
            "%3 know what happened last time %1 and %2 were team-mates. They have done it anyway."};
        return fmt(tr(l, choose(en, pick)), a, b, team);
    }
    static const char *const en[] = {"%1 and %2 have history, and this season they share a garage at %3.",
                                     "The rivalry between %1 and %2 moves indoors: both drive for %3 this season.",
                                     "%3 have two drivers who don't get on: %1 and %2."};
    return fmt(tr(l, choose(en, pick)), a, b, team);
}

std::string h_year_after(Lang l, int pick, const std::string &driver, const std::string &team)
{
    static const char *const en[] = {"A YEAR SINCE %2 SACKED %1", "%1, ONE YEAR ON", "ONE YEAR LATER: %1 AND %2"};
    return fmt(tr(l, choose(en, pick)), who(driver), where(team));
}
std::string year_after(Lang l, int pick, const std::string &driver, const std::string &team, const std::string &now)
{
    if (now.empty()) {
        static const char *const en[] = {
            "A year ago %2 sacked %1 in the middle of the season. There has been no other race seat since.",
            "It is a year since %1 lost the seat at %2, and the wait for another one goes on.",
            "This time last year %2 changed drivers in mid-season. The grid has carried on without %1."};
        return fmt(tr(l, choose(en, pick)), driver, team);
    }
    static const char *const en[] = {
        "%1 drives for %3 today. A year ago %2 had just sacked that same driver in the middle of the season.",
        "It is a year since %1 lost the seat at %2. There was life after that: the next one came from %3.",
        "This time last year %2 were showing %1 the door. %3 opened theirs."};
    return fmt(tr(l, choose(en, pick)), driver, team, now);
}

std::string h_unwanted(Lang l, int pick, const std::string &driver, const std::string &team)
{
    static const char *const en[] = {"%1: FROM UNWANTED TO CHAMPION", "THE CHAMPION NOBODY WANTED", "%2 LET THE CHAMPION GO"};
    return fmt(tr(l, choose(en, pick)), who(driver), where(team));
}
std::string unwanted(Lang l, int pick, const std::string &driver, const std::string &team, int year, const std::string &now)
{
    static const char *const en[] = {
        "%2 let %1 go in %3. %4 made room, and now the world champion is theirs.",
        "In %3 there was no place for %1 at %2. At %4 there was, and a world title with it.",
        "Nobody at %2 will enjoy this one: the driver they let go in %3 has won the title with %4. Congratulations, %1."};
    return fmt(tr(l, choose(en, pick)), driver, team, num(year), now);
}

std::string h_first_title(Lang l, int pick, const std::string &driver, bool you)
{
    if (you) {
        static const char *const en[] = {"YOUR FIRST TITLE, A YEAR ON", "LIFE AS CHAMPION: YOU", "A YEAR AFTER YOUR TITLE"};
        return tr(l, choose(en, pick));
    }
    static const char *const en[] = {"%1'S FIRST TITLE, A YEAR ON", "LIFE AS CHAMPION: %1", "A YEAR AFTER THE TITLE: %1"};
    return fmt(tr(l, choose(en, pick)), who(driver));
}
std::string first_title(Lang l, int pick, const std::string &driver, int place, bool you)
{
    if (you && place == 1) {
        static const char *const en[] = {"You won your first world title last season, and you lead the championship again.",
                                         "A year after your first title you are on top of the standings once more.",
                                         "Your first title came last season. The second one is in your hands."};
        return tr(l, choose(en, pick));
    }
    if (you) {
        static const char *const en[] = {"You won your first world title last season. This year you are P%1 in the standings.",
                                         "A year after your first title the standings have you P%1.",
                                         "Your first title came last season. This one is another story: P%1 so far."};
        return fmt(tr(l, choose(en, pick)), num(place));
    }
    if (place == 1) {
        static const char *const en[] = {"%1 won a first world title last season, and leads the championship again.",
                                         "A year after the first title, %1 is on top of the standings once more.",
                                         "The first title came last season. The second one is in %1's hands."};
        return fmt(tr(l, choose(en, pick)), driver);
    }
    static const char *const en[] = {"%1 won a first world title last season. This year it is P%2 in the standings.",
                                     "A year after the first title, the standings have %1 in P%2.",
                                     "Last season ended with %1's first title. This one is another story: P%2 so far."};
    return fmt(tr(l, choose(en, pick)), driver, num(place));
}

std::string h_missing(Lang l, int pick, const std::string &driver)
{
    static const char *const en[] = {"WHERE IS %1 NOW?", "A SEASON WITHOUT %1", "THE GRID MOVES ON WITHOUT %1"};
    return fmt(tr(l, choose(en, pick)), who(driver));
}
std::string missing(Lang l, int pick, const std::string &driver, const std::string &team, bool elsewhere)
{
    if (elsewhere) {
        static const char *const en[] = {
            "Last season %1 was racing for %2. This year it is another series, far from this paddock.",
            "%1 lost the seat at %2 when last season ended. There is racing outside F1 too, and that is where to look.",
            "No F1 this year for %1, who raced for %2 until last season. Another series made room."};
        return fmt(tr(l, choose(en, pick)), driver, team);
    }
    static const char *const en[] = {
        "Last season %1 was racing for %2. This year the races are on television.",
        "%1 lost the seat at %2 when last season ended, and is still looking for a way back.",
        "A year ago %1 had a car at %2. Now it is a pass for the paddock and a lot of phone calls."};
    return fmt(tr(l, choose(en, pick)), driver, team);
}

// --- the milestones, for a driver's Story ------------------------------------------------------------------

std::string milestone_title(Lang l, const std::string &kind, const std::string &team, const std::string &other, bool other_you)
{
    if (kind == "debut")
        return tr(l, "First race");
    if (kind == "win")
        return tr(l, "First win");
    if (kind == "title")
        return tr(l, "World champion");
    if (kind == "sacked")
        return team.empty() ? std::string(tr(l, "Sacked")) : fmt(tr(l, "Sacked by %1"), team);
    if (kind == "left")
        return team.empty() ? std::string(tr(l, "Left without a seat")) : fmt(tr(l, "Out at %1"), team);
    if (kind == "deal_off")
        return team.empty() ? std::string(tr(l, "The deal that fell through")) : fmt(tr(l, "The %1 deal that fell through"), team);
    if (kind == "rivalry")
        return other_you       ? std::string(tr(l, "Rivalry with you"))
               : other.empty() ? std::string(tr(l, "A rivalry"))
                               : fmt(tr(l, "Rivalry with %1"), other);
    if (kind == "farewell")
        return tr(l, "Farewell");
    return {};
}
std::string milestone_line(Lang l, const std::string &kind, const std::string &team, int round, bool standin)
{
    if (kind == "debut" && standin && !team.empty())
        return fmt(tr(l, "Standing in at %1, in round %2."), team, num(round));
    if (kind == "debut" || kind == "win")
        return team.empty() ? fmt(tr(l, "In round %1."), num(round)) : fmt(tr(l, "With %1, in round %2."), team, num(round));
    if (kind == "title")
        return team.empty() ? std::string(tr(l, "On top of the world at the end of the season.")) : fmt(tr(l, "Driving for %1."), team);
    if (kind == "sacked")
        return fmt(tr(l, "In mid-season, after round %1."), num(round));
    if (kind == "left")
        return tr(l, "The season ended and there was no seat for the next one.");
    if (kind == "deal_off")
        return tr(l, "It was agreed, and it never happened.");
    if (kind == "rivalry")
        return tr(l, "What was between them turned into a proper feud.");
    if (kind == "farewell")
        return team.empty() ? std::string(tr(l, "The last race of a career.")) : fmt(tr(l, "The last race of a career, with %1."), team);
    return {};
}

// --- the rivalries ---------------------------------------------------------------------------------------

std::string h_clash(Lang l, int pick, const std::string &a, const std::string &b, bool you)
{
    if (you) {
        static const char *const en[] = {"YOU AND %1 KEEP MEETING", "YOU AND %1, CONTACT AGAIN", "BAD BLOOD: YOU AND %1"};
        return fmt(tr(l, choose(en, pick)), who(b));
    }
    static const char *const en[] = {"%1 AND %2 KEEP MEETING", "%1 AND %2, CONTACT AGAIN", "BAD BLOOD: %1 AND %2"};
    return fmt(tr(l, choose(en, pick)), who(a), who(b));
}
std::string clash(Lang l, int pick, const std::string &a, const std::string &b, bool you)
{
    if (you) {
        static const char *const en[] = {
            "Contact again between you and %1. It isn't the first time this season, and it is getting personal.",
            "You and %1 have hit each other more than once this season, and %1 has stopped being polite about it.",
            "Another touch between you and %1. The stewards can close the case. The paddock won't."};
        return fmt(tr(l, choose(en, pick)), b);
    }
    static const char *const en[] = {
        "Contact again between %1 and %2. It isn't the first time this season, and it is getting personal.",
        "%1 and %2 have hit each other more than once this season, and they have stopped being polite about it.",
        "Another touch between %1 and %2. The stewards can close the case. The two of them won't."};
    return fmt(tr(l, choose(en, pick)), a, b);
}

std::string h_seat_taken(Lang l, int pick, const std::string &out, const std::string &in, const std::string &team, bool you)
{
    if (you) {
        static const char *const en[] = {"YOU TAKE %1'S SEAT, AND IT HURTS", "%1 WON'T FORGET WHO GOT THE SEAT", "ONE %2 SEAT: YOU OR %1"};
        return fmt(tr(l, choose(en, pick)), who(out), where(team));
    }
    static const char *const en[] = {"%2 TAKES %1'S SEAT, AND IT HURTS", "%1 WON'T FORGET %2", "ONE %3 SEAT: %2 IN, %1 OUT"};
    return fmt(tr(l, choose(en, pick)), who(out), who(in), where(team));
}
std::string seat_taken(Lang l, int pick, const std::string &out, const std::string &in, const std::string &team, bool you)
{
    if (you) {
        static const char *const en[] = {"%1 loses the %2 seat to you, and hasn't taken it well.",
                                         "%2 chose you over %1. Don't expect a friendly word the next time you meet.",
                                         "The %2 seat goes from %1 to you. There were no congratulations."};
        return fmt(tr(l, choose(en, pick)), out, team);
    }
    static const char *const en[] = {"%1 loses the %3 seat to %2, and hasn't taken it well.",
                                     "%3 chose %2 over %1. Don't expect a friendly word the next time they meet.",
                                     "The %3 seat goes from %1 to %2. There were no congratulations."};
    return fmt(tr(l, choose(en, pick)), out, in, team);
}

std::string h_no_way_back(Lang l, int pick, const std::string &a, const std::string &b, bool you)
{
    if (you) {
        static const char *const en[] = {"YOU AND %1: NO WAY BACK", "YOU AND %1 CAN'T SHARE A ROOM", "IT GETS WORSE WITH %1"};
        return fmt(tr(l, choose(en, pick)), who(b));
    }
    static const char *const en[] = {"%1 AND %2: NO WAY BACK", "%1 AND %2 CAN'T SHARE A ROOM", "IT GETS WORSE: %1 AND %2"};
    return fmt(tr(l, choose(en, pick)), who(a), who(b));
}
std::string no_way_back(Lang l, int pick, const std::string &a, const std::string &b, bool you)
{
    if (you) {
        static const char *const en[] = {"What started small between you and %1 is now a proper feud, and everybody around you can feel it.",
                                         "You and %1 don't even nod at each other any more. It has gone past the point of an apology.",
                                         "The paddock has stopped seating you and %1 at the same table. It is that bad."};
        return fmt(tr(l, choose(en, pick)), b);
    }
    static const char *const en[] = {"What started small between %1 and %2 is now a proper feud, and everybody around them can feel it.",
                                     "%1 and %2 don't even nod at each other any more. It has gone past the point of an apology.",
                                     "The paddock has stopped seating %1 and %2 at the same table. It is that bad."};
    return fmt(tr(l, choose(en, pick)), a, b);
}

std::string h_peace(Lang l, int pick, const std::string &a, const std::string &b, bool you)
{
    if (you) {
        static const char *const en[] = {"YOU AND %1 MAKE PEACE", "YOU AND %1 SHAKE HANDS", "RIVALS NO MORE: YOU AND %1"};
        return fmt(tr(l, choose(en, pick)), who(b));
    }
    static const char *const en[] = {"%1 AND %2 MAKE PEACE", "%1 AND %2 SHAKE HANDS", "RIVALS NO MORE: %1 AND %2"};
    return fmt(tr(l, choose(en, pick)), who(a), who(b));
}
std::string peace(Lang l, int pick, const std::string &a, const std::string &b, bool you)
{
    if (you) {
        static const char *const en[] = {"You and %1 have gone a whole season without a cross word. The rivalry is over.",
                                         "Whatever there was between you and %1, it is in the past. You were seen talking, and laughing.",
                                         "Time did what the press officers couldn't: you and %1 are fine again."};
        return fmt(tr(l, choose(en, pick)), b);
    }
    static const char *const en[] = {"%1 and %2 have gone a whole season without a cross word. The rivalry is over.",
                                     "Whatever there was between %1 and %2, it is in the past. They were seen talking, and laughing.",
                                     "Time did what the press officers couldn't: %1 and %2 are fine again."};
    return fmt(tr(l, choose(en, pick)), a, b);
}

std::string rivalry_line(Lang l, const std::string &a, const std::string &b, const std::string &cause, int level, bool you)
{
    std::string why;
    if (you)
        why = cause == "incident" ? fmt(tr(l, "You and %1 have hit each other on track too often."), b)
              : cause == "mates"  ? fmt(tr(l, "You and %1 couldn't get on as team-mates."), b)
              : cause == "seat"   ? fmt(tr(l, "One seat came between you and %1."), b)
              : cause == "press"  ? fmt(tr(l, "What you said to the press about %1 is not forgotten."), b)
                                  : fmt(tr(l, "You and %1 go back a long way, and not as friends."), b);
    else
        why = cause == "incident" ? fmt(tr(l, "%1 and %2 have hit each other on track too often."), a, b)
              : cause == "mates"  ? fmt(tr(l, "%1 and %2 couldn't get on as team-mates."), a, b)
              : cause == "seat"   ? fmt(tr(l, "One seat came between %1 and %2."), a, b)
              : cause == "press"  ? fmt(tr(l, "What was said to the press between %1 and %2 is not forgotten."), a, b)
                                  : fmt(tr(l, "%1 and %2 go back a long way, and not as friends."), a, b);
    return why + " " + (level >= 3   ? tr(l, "It is as bad as it gets.")
                        : level == 2 ? tr(l, "It is serious by now.")
                                     : tr(l, "It could still blow over."));
}

// --- the press: what the player said he would do ------------------------------------------------------------

std::string h_promise(Lang l, int pick, bool reply)
{
    static const char *const en_reply[] = {"YOU ON THE WORD YOU GAVE", "YOUR WORD, ONE MORE TIME", "YOU ANSWER ON YOUR PROMISE"};
    static const char *const en[] = {"THE PRESS REMEMBER WHAT YOU SAID", "YOU SAID IT: THE PRESS ASK AGAIN", "DOES YOUR WORD STILL STAND?"};
    return tr(l, reply ? choose(en_reply, pick) : choose(en, pick));
}
std::string q_promise(Lang l, int pick, bool renew, const std::string &team)
{
    if (renew) {
        static const char *const en[] = {"\"You said a new deal with %1 was close. Is that still true?\"",
                                         "\"A while ago you told us you and %1 were nearly there. Are you still?\"",
                                         "\"You were close to signing again with %1, you said. What has changed since?\""};
        return fmt(tr(l, choose(en, pick)), team);
    }
    static const char *const en[] = {"\"You said you were staying at %1. Is that still true?\"",
                                     "\"Earlier this season you told us you weren't leaving %1. Would you say it again?\"",
                                     "\"You gave %1 your word that you'd stay. Does it still stand?\""};
    return fmt(tr(l, choose(en, pick)), team);
}
std::string a_promise(Lang l, int i, int pick, bool renew)
{
    static const char *const en_stay[] = {"\"I said it, and I meant it.\"", "\"Nothing has changed. I'm staying.\""};
    static const char *const en_renew[] = {"\"I said it, and I meant it.\"", "\"Nothing has changed. It's a matter of time.\""};
    static const char *const en_second[] = {"\"Things have changed. I'm listening to other teams.\"",
                                            "\"I can't promise that any more.\""};
    static const char *const en_third[] = {"\"I'd rather not talk about that today.\"", "\"Next question, please.\""};
    return tr(l, i % 3 == 1   ? choose(en_second, pick)
                 : i % 3 == 2 ? choose(en_third, pick)
                 : renew      ? choose(en_renew, pick)
                              : choose(en_stay, pick));
}
std::string r_promise(Lang l, int i, int pick, const std::string &team)
{
    static const char *const en_first[] = {"You stand by your word, and %1 were listening.", "Your word still stands. At %1 they breathe easier today.",
                                           "You said it again, this time without blinking. %1 liked that."};
    static const char *const en_second[] = {"You take back what you said. At %1 it went down badly, but at least they heard it from you.",
                                            "Your word to %1 doesn't stand any more, and you said so out loud. Other teams took note.",
                                            "You are free of what you said to %1. It costs you some goodwill in the garage."};
    static const char *const en_third[] = {"You wouldn't repeat what you said about %1. Everybody noticed.",
                                           "No answer is an answer too: at %1 they are starting to wonder.",
                                           "You leave the question hanging, and %1 with it."};
    return fmt(tr(l, i % 3 == 0 ? choose(en_first, pick) : i % 3 == 1 ? choose(en_second, pick) : choose(en_third, pick)), team);
}
