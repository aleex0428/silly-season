// 1.4.2: what the player's agent says (agent.inl), and the lines of the yearbook. Included at the end of text.cpp inside namespace
// ss::text.

std::string h_agent_close(Lang l, int pick, const std::string &team)
{
    static const char *const en[] = {"YOUR AGENT: %1 ARE CLOSE", "%1 ARE THINKING ABOUT YOU", "YOUR AGENT HAS NEWS FROM %1"};
    return fmt(tr(l, choose(en, pick)), where(team));
}
std::string agent_close(Lang l, int pick, const std::string &agent, const std::string &team)
{
    static const char *const en[] = {"%1 has spoken to %2, and they really want you. An offer can come any day now.",
                                     "%1 says that %2 have your name at the top of their list. Keep the results coming.",
                                     "%1 has done the talking with %2. Now they have to decide, and a good race would help."};
    return fmt(tr(l, choose(en, pick)), agent, team);
}

std::string h_agent_warn(Lang l, int pick, const std::string &team)
{
    static const char *const en[] = {"YOUR AGENT: YOUR SEAT IS IN DANGER", "YOUR AGENT WARNS YOU ABOUT %1", "%1 ARE LOOKING AT OTHER DRIVERS"};
    return fmt(tr(l, choose(en, pick)), where(team));
}
std::string agent_warn(Lang l, int pick, const std::string &agent, const std::string &team)
{
    static const char *const en[] = {"%1 has heard that %2 aren't sure about you for next season. Better results would change that, and so would another team.",
                                     "%1 calls with bad news: nobody at %2 is talking about a new deal for you. It is time to look around.",
                                     "\"They aren't going to say it to your face,\" says %1, \"but %2 have doubts about next season.\""};
    return fmt(tr(l, choose(en, pick)), agent, team);
}

std::string h_agent_leak(Lang l, int pick, const std::string &team)
{
    static const char *const en[] = {"YOU COULD LEAVE %1", "YOUR FUTURE AT %1 IS OPEN", "WHO WANTS YOU? YOU MAY LEAVE %1"};
    return fmt(tr(l, choose(en, pick)), where(team));
}
std::string agent_leak(Lang l, int pick, const std::string &team)
{
    static const char *const en[] = {"Sources close to you say that you are listening to offers for next season. Nobody at %1 has commented.",
                                     "The paddock woke up to the news: you are open to leaving %1. More than one team has picked up the phone.",
                                     "A well-informed source says that your future may not be at %1. The other teams have taken note."};
    return fmt(tr(l, choose(en, pick)), team);
}

std::string h_agent_caught(Lang l, int pick, const std::string &team)
{
    static const char *const en[] = {"%1 KNOW WHERE THE LEAK CAME FROM", "%1 AREN'T AMUSED", "%1 FIND OUT ABOUT THE LEAK"};
    return fmt(tr(l, choose(en, pick)), where(team));
}
std::string agent_caught(Lang l, int pick, const std::string &team)
{
    static const char *const en[] = {"Your boss at %1 has found out that the story in the press came from your side, and trusts you less.",
                                     "It didn't take long: %1 know that your agent spoke to the press. Your boss would have preferred to hear it from you.",
                                     "Somebody talked, and your boss at %1 isn't happy about reading your plans in the papers."};
    return fmt(tr(l, choose(en, pick)), team);
}

// a line of what the agent has done: the title and what came of it
std::pair<std::string, std::string> agent_line(Lang l, const std::string &kind, const std::string &team)
{
    struct Line {
        const char *kind, *title_en, *what_en;
    };
    static const Line lines[] = {{"call", "A call with %1", "Your name is on the table"},
                                 {"lunch", "Lunch with the boss of %1", "They like you more than they did"},
                                 {"visit", "A visit to the %1 factory", "It is good to know people there"},
                                 {"times", "%1 asked for your lap times", "A good weekend helps"},
                                 {"praise", "%1 saw your last race", "A good weekend helps"},
                                 {"boss", "A word with your boss at %1", "Patience, and a little more trust"},
                                 {"full", "%1 have no seat for next season", "There is nothing to do there"},
                                 {"leak", "A story in the press about your future", "Every team has read it"},
                                 {"caught", "%1 know who talked to the press", "Your boss trusts you less"}};
    for (const Line &x : lines)
        if (kind == x.kind)
            return {fmt(tr(l, x.title_en), team), tr(l, x.what_en)};
    return {};
}

// the yearbook's moments
std::string book_moment(Lang l, const std::string &kind, const std::string &who, const std::string &team, int value)
{
    if (kind == "win")
        return tr(l, "Your first win");
    if (kind == "podium")
        return tr(l, "Your first podium");
    if (kind == "best")
        return value == 1 ? fmt(tr(l, "You win for %1"), team) : fmt(tr(l, "Your best result of the year: P%1"), num(value));
    if (kind == "my_title")
        return value > 0 ? fmt(tr(l, "You are world champion, %1 points ahead"), num(value)) : tr(l, "You are world champion");
    if (kind == "title")
        return value > 0 ? fmt(tr(l, "%1 takes the title by %2 points"), who, num(value)) : fmt(tr(l, "%1 takes the title on the tie-break"), who);
    if (kind == "first_win")
        return fmt(tr(l, "The first win for %1"), who);
    if (kind == "sacked")
        return fmt(tr(l, "%2 sack %1 in mid-season"), who, team);
    if (kind == "torn")
        return fmt(tr(l, "The deal between %1 and %2 breaks"), who, team);
    if (kind == "bomb")
        return fmt(tr(l, "The bombshell: %1 signs for %2"), who, team);
    return {};
}
