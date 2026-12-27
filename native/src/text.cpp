#include "text.hpp"

#include <algorithm>
#include <cctype>
#include <cstdarg>
#include <cstdint>
#include <cstdio>
#include <map>
#include <mutex>
#include <unordered_set>

#include <swofty/json.hpp>

namespace ss::text {

namespace {

// "ctx|English" -> "English" (a context is letters, digits, '_' and '.' before the first '|'); else the text itself.
const char *text_of_key(const char *k)
{
    const char *p = k;
    while (*p && (std::isalnum(static_cast<unsigned char>(*p)) || *p == '_' || *p == '.'))
        ++p;
    return (p != k && *p == '|') ? p + 1 : k;
}

std::string fmt(const char *f, const std::string &a = {}, const std::string &b = {}, const std::string &c = {},
                const std::string &d = {})
{
    // %1 %2 %3 %4 placeholders
    std::string out;
    for (const char *p = f; *p; ++p) {
        if (*p == '%' && p[1] >= '1' && p[1] <= '4') {
            const std::string *arg = p[1] == '1' ? &a : p[1] == '2' ? &b : p[1] == '3' ? &c : &d;
            out += *arg;
            ++p;
        } else {
            out += *p;
        }
    }
    return out;
}

std::string num(int n) { return std::to_string(n); }

thread_local Telling *g_telling = nullptr;

// a list of variants in the rotation (and in the save): a hash of its first two texts, so adding variants at its end
// keeps its place
std::string list_id(const char *a, const char *b)
{
    uint32_t h = 2166136261u;
    for (const char *s : {a, b}) {
        for (; *s; ++s)
            h = (h ^ static_cast<unsigned char>(*s)) * 16777619u;
        h = (h ^ 0xFFu) * 16777619u;
    }
    char buf[12];
    std::snprintf(buf, sizeof buf, "%08x", h);
    return buf;
}

// one of a text's variants: the one `pick` says; inside a Telling, the next one its story's kind hasn't used
template <size_t N> const char *choose(const char *const (&list)[N], int pick)
{
    int v = static_cast<int>((pick < 0 ? 0u - static_cast<unsigned>(pick) : static_cast<unsigned>(pick)) % N);
    if constexpr (N > 1)
        if (g_telling)
            v = g_telling->take(list_id(list[0], list[1]), static_cast<int>(N), v);
    return list[static_cast<size_t>(v)];
}

// how many bytes the letter that starts at s[i] takes (a broken one: 1)
size_t letter_size(std::string_view s, size_t i)
{
    unsigned char c = static_cast<unsigned char>(s[i]);
    size_t n = c >= 0xF0 ? 4 : c >= 0xE0 ? 3 : c >= 0xC2 ? 2 : 1;
    if (i + n > s.size())
        return 1;
    for (size_t k = 1; k < n; ++k)
        if ((static_cast<unsigned char>(s[i + k]) & 0xC0) != 0x80)
            return 1;
    return n;
}

// the capital of a two-byte letter (U+0080 to U+07FF); itself when it has none
unsigned capital(unsigned c)
{
    if (c >= 0xE0 && c <= 0xFE && c != 0xF7)
        return c - 0x20; // Latin-1
    if (c == 0xFF)
        return 0x178;
    // Latin Extended-A: pairs, the capital first; the odd ones out are dotless i, long s, and two with no capital
    if (c == 0x131)
        return 'I';
    if (c == 0x17F)
        return 'S';
    if ((c >= 0x100 && c <= 0x137) || (c >= 0x14A && c <= 0x177))
        return c & ~1u;
    if ((c >= 0x139 && c <= 0x148) || (c >= 0x179 && c <= 0x17E))
        return c % 2 ? c : c - 1;
    // Cyrillic
    if (c >= 0x430 && c <= 0x44F)
        return c - 0x20;
    if (c >= 0x450 && c <= 0x45F)
        return c - 0x50;
    if ((c >= 0x460 && c <= 0x481) || (c >= 0x48A && c <= 0x4BF) || (c >= 0x4D0 && c <= 0x52F))
        return c & ~1u;
    if (c >= 0x4C1 && c <= 0x4CE)
        return c % 2 ? c : c - 1;
    if (c == 0x4CF)
        return 0x4C0;
    return c;
}

// a driver in a headline: his surname, in capitals
std::string who(const std::string &name)
{
    size_t sp = name.find_last_of(' ');
    if (sp == std::string::npos)
        return upper(name);
    // 1.3.0: "di Resta" and "van der Garde", not "Resta" and "Garde": the small words before it are his surname too
    for (size_t at; sp > 0 && (at = name.find_last_of(' ', sp - 1)) != std::string::npos && name[at + 1] >= 'a' && name[at + 1] <= 'z';)
        sp = at;
    return upper(name.substr(sp + 1));
}

std::string where(const std::string &team) { return upper(team); }

} // namespace

std::string upper(std::string_view s)
{
    std::string out;
    out.reserve(s.size());
    for (size_t i = 0; i < s.size();) {
        size_t n = letter_size(s, i);
        unsigned char c = static_cast<unsigned char>(s[i]);
        if (n == 1) {
            out += static_cast<char>(c >= 'a' && c <= 'z' ? c - 32 : c);
        } else if (n == 2) {
            unsigned cp = capital((c & 0x1Fu) << 6 | (static_cast<unsigned char>(s[i + 1]) & 0x3Fu));
            if (cp >= 0x80)
                out += static_cast<char>(0xC0 | cp >> 6);
            out += static_cast<char>(cp >= 0x80 ? 0x80 | (cp & 0x3F) : cp);
        } else {
            out.append(s.substr(i, n));
        }
        i += n;
    }
    return out;
}

std::string first_letter(std::string_view s) { return s.empty() ? std::string() : upper(s.substr(0, letter_size(s, 0))); }

std::string clip(std::string_view s, size_t limit)
{
    size_t i = 0, used = 0;
    while (i < s.size()) {
        size_t n = letter_size(s, i);
        unsigned char c = static_cast<unsigned char>(s[i]);
        used += n == 2 && c >= 0xC4 ? 1 : n;
        if (used > limit)
            break;
        i += n;
    }
    return std::string(s.substr(0, i));
}

std::string first_sentence(std::string_view s)
{
    for (size_t at = s.find(". "); at != std::string_view::npos; at = s.find(". ", at + 1)) {
        std::string_view next = s.substr(at + 2);
        if (next.empty() || first_letter(next) == next.substr(0, letter_size(next, 0)))
            return std::string(s.substr(0, at + 1));
    }
    return std::string(s);
}

std::string strf(const char *format, ...)
{
    va_list a, b;
    va_start(a, format);
    va_copy(b, a);
    int n = std::vsnprintf(nullptr, 0, format, a);
    va_end(a);
    std::string out(n > 0 ? static_cast<size_t>(n) : 0, '\0');
    if (n > 0)
        std::vsnprintf(out.data(), out.size() + 1, format, b);
    va_end(b);
    return out;
}

std::string h_rumour(Lang l, int pick, const std::string &driver, const std::string &team)
{
    static const char *const en[] = {"%1 TO %2?", "%2 EYE %1", "%1 LINKED WITH %2", "%2 MOVE FOR %1?",
                                     "%2 CHASE %1", "%1 ON %2'S RADAR", "WHISPERS: %1 TO %2", "COULD %1 JOIN %2?",
                                     "%2 KEEP TABS ON %1", "%1 ON %2'S SHORTLIST", "PADDOCK TALK: %1 TO %2",
                                     "%2 WANT %1?"};
    return fmt(tr(l, choose(en, pick)), who(driver), where(team));
}

std::string h_talks(Lang l, int pick, const std::string &driver, const std::string &team)
{
    static const char *const en[] = {"%1 IN TALKS WITH %2", "%2 AND %1 TALKING", "%1-%2 TALKS MOVE ON",
                                     "%1 AND %2 AT THE TABLE", "%1 CLOSER TO %2", "%2 OPEN TALKS WITH %1",
                                     "%2 STEP UP %1 TALKS"};
    return fmt(tr(l, choose(en, pick)), who(driver), where(team));
}

std::string h_signing(Lang l, int pick, const std::string &driver, const std::string &team, bool bombshell)
{
    if (bombshell) {
        static const char *const en[] = {"BOMBSHELL: %1 TO %2", "BOMBSHELL: %2 SIGN %1", "BOMBSHELL: %2 LAND %1"};
        return fmt(tr(l, choose(en, pick)), who(driver), where(team));
    }
    static const char *const en[] = {"OFFICIAL: %1 JOINS %2", "%2 SIGN %1", "IT'S DONE: %1 TO %2", "%1 SIGNS FOR %2",
                                     "%2 CONFIRM %1", "%1 WILL RACE FOR %2", "DEAL SIGNED: %1 TO %2",
                                     "%2 SEAL %1 DEAL", "%1'S NEXT TEAM: %2", "%2 BRING IN %1"};
    return fmt(tr(l, choose(en, pick)), who(driver), where(team));
}

std::string h_renewal(Lang l, int pick, const std::string &driver, const std::string &team)
{
    static const char *const en[] = {"%1 STAYS AT %2", "%2 RENEW %1", "%1 COMMITS TO %2", "%1 EXTENDS WITH %2",
                                     "%2 KEEP %1", "NEW %2 DEAL FOR %1"};
    return fmt(tr(l, choose(en, pick)), who(driver), where(team));
}

std::string h_renewals(Lang l, int count)
{
    if (count == 1)
        return tr(l, "A LATE RENEWAL");
    return fmt(tr(l, "%1 LATE RENEWALS"), num(count));
}

std::string h_collapse(Lang l, int pick, const std::string &driver, const std::string &team, bool fake)
{
    static const char *const en_fake[] = {"%1 TO %2? NOT SO FAST", "%2 DENY %1 STORY", "NOTHING IN %1-%2 STORY",
                                          "%2 LAUGH OFF %1 TALK", "%1 TO %2 IS JUST TALK", "%2 PLAY DOWN %1 LINK",
                                          "NO %1 MOVE TO %2", "%1-%2 RUMOUR FADES"};
    static const char *const en[] = {"%1-%2 TALKS COOL OFF", "%1 DEAL WITH %2 IS OFF", "%1 AND %2: NO DEAL",
                                     "%2 WALK AWAY FROM %1", "%2 DROP %1 PURSUIT", "%1 MOVE TO %2 STALLS",
                                     "NO WAY FORWARD: %1-%2", "%2 LOOK BEYOND %1"};
    const char *f = fake ? tr(l, choose(en_fake, pick)) : tr(l, choose(en, pick));
    return fmt(f, who(driver), where(team));
}

std::string h_left(Lang l, const std::string &driver, int pick)
{
    static const char *const en[] = {"%1 OFF THE GRID", "NO SEAT FOR %1", "%1 LEFT WITHOUT A DRIVE",
                                     "%1 MISSES OUT ON A SEAT", "NO F1 DRIVE FOR %1", "THE MUSIC STOPS FOR %1",
                                     "%1 DROPS OFF THE GRID", "%1 LOSES OUT IN THE MARKET"};
    return fmt(tr(l, choose(en, pick)), who(driver));
}

std::string h_retirement(Lang l, int pick, const std::string &driver)
{
    static const char *const en[] = {"%1 TO RETIRE", "%1 CALLS IT A DAY", "%1 ANNOUNCES RETIREMENT",
                                     "%1 TO HANG UP HIS HELMET", "FINAL SEASON FOR %1"};
    return fmt(tr(l, choose(en, pick)), who(driver));
}

std::string h_sacking(Lang l, int pick, const std::string &driver, const std::string &team)
{
    static const char *const en[] = {"%2 SACK %1", "%1 OUT AT %2", "%2 PART WAYS WITH %1", "%1 LOSES %2 SEAT"};
    return fmt(tr(l, choose(en, pick)), who(driver), where(team));
}

std::string h_pressure(Lang l, int pick, const std::string &driver)
{
    static const char *const en[] = {"%1 UNDER PRESSURE", "HOT SEAT FOR %1", "TIME RUNNING OUT FOR %1",
                                     "%1 HAS TO RESPOND", "QUESTIONS OVER %1"};
    return fmt(tr(l, choose(en, pick)), who(driver));
}

std::string h_player_interest(Lang l, int pick, const std::string &team)
{
    static const char *const en[] = {"%1 WATCHING YOU", "%1 ASK ABOUT YOU", "%1 HAVE THEIR EYE ON YOU",
                                     "YOU'RE ON %1'S LIST", "%1 LIKE WHAT THEY SEE"};
    return fmt(tr(l, choose(en, pick)), where(team));
}

std::string h_player_renewal(Lang l, int pick, const std::string &team)
{
    static const char *const en[] = {"%1 WANT TO KEEP YOU", "NEW DEAL TALK AT %1", "%1 DON'T WANT TO LOSE YOU",
                                     "MORE YEARS AT %1?"};
    return fmt(tr(l, choose(en, pick)), where(team));
}

std::string h_standin(Lang l, int pick, const std::string &in, const std::string &out)
{
    static const char *const en[] = {"%1 STANDS IN FOR %2", "%1 IN, %2 OUT", "%1 COVERS FOR %2", "%2 OUT: %1 STEPS IN",
                                     "LATE CALL: %1 FOR %2"};
    return fmt(tr(l, choose(en, pick)), who(in), who(out));
}

std::string h_standin_return(Lang l, int pick, const std::string &driver, const std::string &team)
{
    static const char *const en[] = {"%1 BACK AT %2", "%1 RETURNS TO %2", "%2 HAVE %1 BACK", "%1 BACK IN THE %2 CAR"};
    return fmt(tr(l, choose(en, pick)), who(driver), where(team));
}

std::string h_staff(Lang l, int pick, const std::string &director, const std::string &team)
{
    static const char *const en[] = {"%1 MOVES TO %2", "%2 HIRE %1", "%2 LURE %1 AWAY"};
    return fmt(tr(l, choose(en, pick)), who(director), where(team));
}

std::string h_feud(Lang l, int pick, const std::string &a, const std::string &b)
{
    static const char *const en[] = {"%1 VS %2", "%1 AND %2 AT ODDS", "%1-%2: TENSION RISES", "%1 AND %2 FALL OUT"};
    return fmt(tr(l, choose(en, pick)), who(a), who(b));
}

std::string h_feud_exit(Lang l, int pick, const std::string &driver, const std::string &team)
{
    return h_wants_out(l, pick, driver, team);
}

std::string h_clause(Lang l, int pick, const std::string &driver)
{
    static const char *const en[] = {"%1'S EXIT CLAUSE KICKS IN", "%1 CAN WALK AWAY", "%1 FREE TO LEAVE",
                                     "WAY OUT FOR %1"};
    return fmt(tr(l, choose(en, pick)), who(driver));
}

std::string h_press(Lang l, int pick, const std::string &topic, const std::string &about, bool reply)
{
    if (topic == "leaving")
        return h_leaving(l, pick, reply);
    if (topic == "promise") // HOOK memory
        return h_promise(l, pick, reply);
    if (topic == "future") {
        static const char *const en_reply[] = {"YOU ON YOUR FUTURE", "YOUR FUTURE IN YOUR OWN WORDS",
                                               "YOUR ANSWER ABOUT THE FUTURE", "YOU ANSWER ON YOUR PLANS"};
        static const char *const en[] = {"THE PRESS ASK ABOUT YOUR FUTURE", "WHAT NEXT FOR YOU? THE PRESS ASK",
                                         "YOUR FUTURE IN THE SPOTLIGHT", "THE MEDIA WANT TO KNOW YOUR PLANS"};
        return tr(l, reply ? choose(en_reply, pick) : choose(en, pick));
    }
    if (topic == "wish") {
        static const char *const en_reply[] = {"YOU NAME YOUR TEAM-MATE", "YOUR PICK FOR TEAM-MATE",
                                               "YOU WANT HIM NEXT TO YOU"};
        static const char *const en[] = {"WHO NEXT TO YOU? THE PRESS ASK", "YOUR IDEAL TEAM-MATE? THE PRESS ASK",
                                         "THE PRESS WANT A NAME FROM YOU"};
        return tr(l, reply ? choose(en_reply, pick) : choose(en, pick));
    }
    if (topic == "deadline")
        return reply ? tr(l, "YOU ON DEADLINE DAY")
                     : tr(l, "DEADLINE DAY: THE PRESS ASK YOU");
    if (topic == "renewal") {
        static const char *const en_reply[] = {"YOU ON YOUR NEW DEAL", "YOUR CONTRACT IN YOUR OWN WORDS",
                                               "YOU ANSWER ON YOUR CONTRACT", "A NEW DEAL? YOUR ANSWER"};
        static const char *const en[] = {"NEW DEAL? THE PRESS ASK", "YOUR CONTRACT: THE PRESS ASK",
                                         "STAYING PUT? THE PRESS ASK", "THE PRESS ASK ABOUT YOUR CONTRACT"};
        return tr(l, reply ? choose(en_reply, pick) : choose(en, pick));
    }
    static const char *const en_reply[] = {"YOU ON %1", "YOUR TAKE ON %1", "YOU ANSWER ABOUT %1"};
    static const char *const en[] = {"THE PRESS ASK ABOUT %1", "A QUESTION ABOUT %1", "THE MEDIA BRING UP %1"};
    return fmt(tr(l, reply ? choose(en_reply, pick) : choose(en, pick)), who(about));
}

std::string h_meeting(Lang l, const std::string &team)
{
    return fmt(tr(l, "SECRET MEETING WITH %1?"), where(team));
}

std::string meeting(Lang l, int pick, const std::string &team)
{
    static const char *const en[] = {
        "Your camp was seen with %1 people away from the paddock. Nobody wants to talk yet.",
        "%1 and your manager have met in secret, several sources say. Your team won't comment.",
        "A quiet dinner with %1's top brass has the paddock talking. Are you looking for a way out?",
    };
    return fmt(tr(l, choose(en, pick)), team);
}

std::string h_press_silence(Lang l, int pick)
{
    static const char *const en[] = {"NO COMMENT", "NO ANSWER FOR THE PRESS", "YOU KEEP QUIET"};
    return tr(l, choose(en, pick));
}

std::string t_rumour(Lang l) { return tr(l, "MARKET RUMOUR"); }
std::string t_talks(Lang l) { return tr(l, "TALKS UNDER WAY"); }
std::string t_official(Lang l) { return tr(l, "t_official|OFFICIAL"); }
std::string t_retirement(Lang l) { return tr(l, "RETIREMENT ANNOUNCED"); }
std::string t_sacking(Lang l) { return tr(l, "MID-SEASON CHANGE"); }
std::string t_collapse(Lang l) { return tr(l, "MARKET"); }
std::string t_bombshell(Lang l) { return tr(l, "PADDOCK BOMBSHELL"); }
std::string t_grid(Lang l, int year) { return tr(l, "GRID ") + num(year); }
std::string t_season(Lang l, int year) { return tr(l, "SEASON ") + num(year); }
std::string t_paddock(Lang l, size_t count)
{
    return tr(l, "SILLY SEASON - NEWS (") + std::to_string(count) + ")";
}

std::string rumour(Lang l, int pick, const std::string &driver, const std::string &team, const std::string &from)
{
    static const char *const en[] = {
        "Paddock sources say %1 has held talks with %2 about next season.",
        "%2 have %1 at the top of their list for next year, according to several reports.",
        "%1's camp rules nothing out: %2 is mentioned as a destination for next season.",
        "%1's manager was seen in the %2 motorhome. The paddock is already talking about a move.",
        "%2 are watching %1 closely ahead of next season.",
        "%2 are looking at their options for next season, and %1's name keeps coming up.",
        "%1 to %2 makes sense to plenty of people in the paddock.",
        "%1 is weighing up his next step, and %2 could be it.",
        "Keep an eye on %1 and %2: the two have been talking about next year.",
    };
    std::string s = fmt(tr(l, choose(en, pick)), driver, team);
    if (!from.empty()) {
        static const char *const en_from[] = {" His future at %1 is now in doubt.", " %1 may need a replacement.",
                                              " At %1, nobody is taking his stay for granted.",
                                              " His time at %1 could be coming to an end.",
                                              " If he goes, %1 would have a seat to fill.", " A move would leave a gap at %1."};
        s += fmt(tr(l, choose(en_from, pick)), from);
    }
    return s;
}

std::string fake_rumour(Lang l, int pick, const std::string &driver, const std::string &team)
{
    static const char *const en[] = {
        "A tabloid places %1 at %2 next season. Nobody has confirmed it.",
        "Unconfirmed rumour: %2 are said to be sounding out %1.",
        "Social media is buzzing about an alleged meeting between %1 and %2. Neither side comments.",
        "Word in the paddock links %1 with %2, though nothing is confirmed.",
        "%2 are rumoured to want %1. The team keeps quiet.",
        "One report has %1 driving for %2 next year, but it names no sources.",
        "The gossip columns have %1 on his way to %2.",
        "%1 at %2? The story is doing the rounds, with little behind it so far.",
        "Some in the paddock already see %1 at %2. Others don't buy it.",
        "%2 and %1, the rumour of the week: no one will put their name to it.",
    };
    return fmt(tr(l, choose(en, pick)), driver, team);
}

std::string talks(Lang l, int pick, const std::string &driver, const std::string &team)
{
    static const char *const en[] = {
        "Talks between %1 and %2 are moving forward: length and clauses are on the table.",
        "%2 and %1 are said to be close to an agreement. Only the signature is missing.",
        "According to the paddock, %1 has already visited the %2 factory. A deal looks on track.",
        "%1 and %2 have moved on to the details of a contract.",
        "Negotiations between %2 and %1 continue behind closed doors.",
        "%1 and %2 have sat down to talk, and both sides like what they hear.",
        "%2 have put an offer to %1. The answer could come soon.",
        "The lawyers are now involved in the talks between %2 and %1.",
        "%1 is getting closer to %2, but nothing is signed yet.",
    };
    return fmt(tr(l, choose(en, pick)), driver, team);
}

std::string collapse(Lang l, int pick, const std::string &driver, const std::string &team, bool fake)
{
    if (fake) {
        static const char *const en[] = {"%2 deny any contact with %1.",
                                         "%1 laughs off the rumour: \"There is nothing with %2\".",
                                         "%2 have other plans: %1 isn't part of them.",
                                         "There was nothing behind the story: %1 and %2 haven't even talked.",
                                         "From %1's side the message is clear: there is no move to %2.",
                                         "The %1 to %2 story has run out of steam."};
        return fmt(tr(l, choose(en, pick)), driver, team);
    }
    static const char *const en[] = {"Talks between %1 and %2 have cooled off.",
                                     "%2 change their plans and move away from %1.",
                                     "The numbers don't add up: %1 and %2 break off talks.",
                                     "%1 and %2 can't agree on terms, and the talks stop here.",
                                     "%2 have decided to look at other names. %1 is no longer a target.",
                                     "What looked possible no longer does: %1 and %2 are further apart.",
                                     "The line between %1 and %2 has gone quiet."};
    return fmt(tr(l, choose(en, pick)), driver, team);
}

std::string signing(Lang l, int pick, const std::string &driver, const std::string &team, const std::string &from,
                    int until, const std::string &kind)
{
    std::string years = num(until);
    if (kind == "promotion") {
        static const char *const en[] = {"%2 confirm %1's promotion to Formula 1. Contract until %3.",
                                         "Rookie alert! %1 will race for %2 on a deal until %3.",
                                         "%1 steps up to Formula 1 with %2, signed until %3.",
                                         "%2 turn to %1: he has a Formula 1 seat until %3.",
                                         "%2 give %1 a Formula 1 seat, with a contract until %3.",
                                         "%2 bet on %1: a Formula 1 drive until %3."};
        return fmt(tr(l, choose(en, pick)), driver, team, years);
    }
    if (kind == "comeback" || from.empty()) {
        static const char *const en[] = {"He's back! %1 returns to the grid with %2 until %3.",
                                         "%1 is back in Formula 1: %2 sign him until %3.",
                                         "%1 gets the call from %2: he will race in Formula 1 until %3.",
                                         "%2 have chosen %1, on a deal until %3."};
        return fmt(tr(l, choose(en, pick)), driver, team, years);
    }
    static const char *const en[] = {"%1 signs for %2 until %3. He leaves %4 at the end of the season.",
                                     "It's official: %1 will drive for %2 until %3, after his time at %4.",
                                     "%2 announce the signing of %1 (from %4) until %3.",
                                     "%1 swaps %4 for %2, on a contract until %3.",
                                     "%2 take %1 from %4, on a deal until %3.",
                                     "New colours for %1: he leaves %4 for %2, with a contract until %3."};
    return fmt(tr(l, choose(en, pick)), driver, team, years, from);
}

std::string renewal(Lang l, int pick, const std::string &driver, const std::string &team, int until)
{
    static const char *const en[] = {"%1 extends with %2 until %3.", "%2 lock in %1: contract extended until %3.",
                                     "%1 and %2 stay together until %3.", "%1 isn't going anywhere: %2 have him until %3.",
                                     "%2 keep faith with %1 and renew him until %3."};
    return fmt(tr(l, choose(en, pick)), driver, team, num(until));
}

std::string renewals_summary(Lang l, const std::string &list)
{
    return tr(l, "Also staying put: ") + list + ".";
}

std::string retirement(Lang l, int pick, const std::string &driver, int age, int seasons)
{
    static const char *const en[] = {
        "%1 (%2) announces he will retire from Formula 1 at the end of the season.",
        "End of an era: %1 will hang up his helmet after this season, after %3 seasons in F1.",
        "%1 (%2) has decided: this will be his last season in Formula 1.",
        "%1 (%2) will leave the Formula 1 grid when the season ends.",
    };
    return fmt(tr(l, choose(en, pick)), driver, num(age), num(seasons));
}

std::string sacking(Lang l, int pick, const std::string &driver, const std::string &team, const std::string &in)
{
    static const char *const en[] = {
        "%2 part ways with %1 with immediate effect. %3 takes the seat from the next race.",
        "No patience at %2: %1 loses his seat and %3 steps in straight away.",
        "%1 is out at %2 with the season still running. From the next race, %3 is in the car.",
        "%2 have run out of patience with %1. The seat goes to %3, starting at the next race.",
    };
    return fmt(tr(l, choose(en, pick)), driver, team, in);
}

std::string season_start(Lang l, int year, int newcomers, const std::string &list)
{
    if (newcomers == 0)
        return fmt(tr(l, "Season %1 starts with an unchanged grid."),
                   num(year));
    return fmt(tr(l, "Season %1 starts with %2 changes on the grid: %3."),
               num(year), num(newcomers), list);
}

std::string left_grid(Lang l, int pick, const std::string &driver)
{
    static const char *const en[] = {"%1 is left without a seat for next season.",
                                     "The doors have closed for now: %1 won't be on next season's grid.",
                                     "The grid fills up without %1, who has no drive for next season.",
                                     "No team has called %1 in time: next season starts without him."};
    return fmt(tr(l, choose(en, pick)), driver);
}

std::string retirement_reason(Lang l, int pick, const std::string &reason, const std::string &driver,
                              const std::string &team)
{
    if (reason == "top") {
        static const char *const en[] = {"He goes out at the very top, with nothing left to prove.",
                                         "Nobody saw it coming: he walks away from Formula 1 at his peak."};
        return fmt(tr(l, choose(en, pick)), driver, team);
    }
    if (reason == "no_car") {
        static const char *const en[] = {"With no winning car in sight, he would rather stop here.",
                                         "Tired of fighting far from the wins at %2, he calls time."};
        return fmt(tr(l, choose(en, pick)), driver, team);
    }
    if (reason == "no_seat") {
        static const char *const en[] = {"Without a seat for next year, he decides not to look any further.",
                                         "Left without a drive, he chooses to say goodbye rather than wait for a chance."};
        return fmt(tr(l, choose(en, pick)), driver, team);
    }
    return {}; // age: the story says it already
}

std::string h_shock_retirement(Lang l, const std::string &driver)
{
    return fmt(tr(l, "SHOCK: %1 RETIRES"), who(driver));
}

std::string series_name(Lang l, const std::string &series)
{
    if (series == "wec")
        return tr(l, "the World Endurance Championship");
    if (series == "indycar")
        return "IndyCar";
    if (series == "formula_e")
        return tr(l, "Formula E");
    return tr(l, "another series");
}

std::string series_code(Lang l, const std::string &series)
{
    if (series == "wec")
        return "WEC";
    if (series == "indycar")
        return "INDYCAR";
    if (series == "formula_e")
        return tr(l, "FORMULA E");
    return {};
}

std::string nationality(Lang l, const std::string &id)
{
    // the ids of the game's drivers, of Progressive Career's and of the ones the market makes up, as they read in English
    static const char *const en[] = {"Argentina",    "Australia",   "Austria",    "Bahrain",  "Barbados",       "Belgium",   "Brazil",
                                     "Britain",      "Bulgaria",    "Canada",     "Chile",    "China",          "Colombia",  "Columbia",
                                     "Czech Republic", "Denmark",   "Estonia",    "Finland",  "France",         "Germany",   "Iceland",
                                     "India",        "Indonesia",   "Ireland",    "Italy",    "Japan",          "Liechtenstein", "Mexico",
                                     "Monaco",       "Netherlands", "New Zealand", "Norway",  "Paraguay",       "Peru",      "Poland",
                                     "Portugal",     "Russia",      "San Marino", "Scotland", "Spain",          "Sweden",    "Switzerland",
                                     "Thailand",     "UAE",         "Uruguay",    "USA",      "Venezuela"};
    std::string word = id == "switzerland_fr" ? "switzerland" : id == "usa" ? "USA" : id == "uae" ? "UAE" : id;
    std::replace(word.begin(), word.end(), '_', ' ');
    for (size_t i = 0; i < word.size(); ++i)
        if ((i == 0 || word[i - 1] == ' ') && word[i] >= 'a' && word[i] <= 'z')
            word[i] = static_cast<char>(word[i] - 32);
    for (const char *k : en)
        if (word == k)
            return tr(l, k);
    return word;
}

std::string h_away(Lang l, int pick, const std::string &driver, const std::string &series)
{
    std::string short_name = series_code(l, series);
    if (short_name.empty())
        short_name = tr(l, "ANOTHER SERIES");
    static const char *const en[] = {"%1 HEADS TO %2", "%1 SWAPS F1 FOR %2", "NEW CHALLENGE FOR %1: %2",
                                     "%1 FINDS A HOME IN %2"};
    return fmt(tr(l, choose(en, pick)), who(driver), short_name);
}

std::string away(Lang l, int pick, const std::string &driver, const std::string &series, const std::string &team)
{
    static const char *const en[] = {
        "With no Formula 1 seat, %1 leaves %3 to race in %2. He isn't ruling out a return.",
        "%1 keeps racing, just not in F1: after his time at %3, his next challenge is %2.",
    };
    return fmt(tr(l, choose(en, pick)), driver, series_name(l, series), team);
}

const char *outlet_name(int i)
{
    static const char *const names[kOutlets] = {"Grid Gossip", "Box Box Daily", "Full Throttle", "Paddock Confidential",
                                                "The Pit Wall"};
    return names[(i % kOutlets + kOutlets) % kOutlets];
}

int outlet_reliability(int i) { return (i % kOutlets + kOutlets) % kOutlets + 1; }

std::string outlet_label(Lang l, int i, int r)
{
    const char *level = (r >= 4 ? tr(l, "high reliability") : r == 3 ? tr(l, "medium reliability") : tr(l, "low reliability"));
    return std::string(outlet_name(i)) + " (" + level + ")";
}

std::string boss_quote(Lang l, int pick, const std::string &driver, const std::string &team, const std::string &kind)
{
    if (kind == "sacking") {
        static const char *const en[] = {"\"It wasn't an easy decision, but we need results now\", say %2's management.",
                                         "\"We thank %1 for his work and wish him the best\", reads %2's statement."};
        return fmt(tr(l, choose(en, pick)), driver, team);
    }
    if (kind == "promotion") {
        static const char *const en[] = {"\"%1 has earned this chance. It's time for the step up\", say %2.",
                                         "\"We've followed %1 for a long time and we believe in his talent\", says %2's team principal."};
        return fmt(tr(l, choose(en, pick)), driver, team);
    }
    static const char *const en[] = {"\"We're delighted to welcome %1. He fits our project\", says %2's team principal.",
                                     "\"His experience will help us grow\", say %2.",
                                     "\"This signing says a lot about where %2 is heading\", says the team's management."};
    return fmt(tr(l, choose(en, pick)), driver, team);
}

std::string salary_line(Lang l, int pick, float millions)
{
    char buf[16];
    std::snprintf(buf, sizeof buf, "%.0f", millions);
    static const char *const en[] = {"The salary is said to be around %1 million a season.",
                                     "The deal is worth some %1 million a season, by paddock estimates.",
                                     "Paddock talk puts the pay at about %1 million a season."};
    return fmt(tr(l, choose(en, pick)), buf);
}

std::string salary_short(Lang l, float millions)
{
    char buf[24];
    std::snprintf(buf, sizeof buf, millions < 1.5f ? "%.1f M" : "%.0f M", millions);
    return std::string(buf) + tr(l, "€");
}

std::string t_standin(Lang l) { return tr(l, "LATE WITHDRAWAL"); }

std::string standin(Lang l, int pick, const std::string &out, const std::string &team, const std::string &in, int race)
{
    static const char *const en_reason[] = {"food poisoning", "appendicitis", "a wrist injury", "a heavy crash in the simulator",
                                            "flu"};
    std::string reason = tr(l, choose(en_reason, pick));
    static const char *const en_out[] = {"%1 will miss round %4 with %3. ", "%1 is out of round %4 because of %3. ",
                                         "%1 is ruled out of round %4: %3. ",
                                         "Round %4 will go on without %1 (%3). "};
    static const char *const en_in[] = {"%1 hand the car to %2.", "%2 gets the call from %1.",
                                        "%2 steps in at %1.", "%1 turn to %2."};
    return fmt(tr(l, choose(en_out, pick)), out, team, reason, num(race)) + fmt(tr(l, choose(en_in, pick)), team, in);
}

std::string standin_return(Lang l, int pick, const std::string &out, const std::string &team)
{
    static const char *const en[] = {"%1 has recovered and is back in his %2.",
                                     "%1 is fit again and takes his %2 seat back.",
                                     "Good news for %2: %1 is ready to race again.",
                                     "%1's absence is over: he drives the %2 again from the next race."};
    return fmt(tr(l, choose(en, pick)), out, team);
}

std::string t_review(Lang l, int year) { return tr(l, "MARKET REVIEW ") + num(year); }

std::string review(Lang l, const std::string &signing, const std::string &revelation, const std::string &leap,
                   const std::string &retired, int moves, int rookies)
{
    std::string out = num(moves) + (moves == 1 ? tr(l, " seat change and ") : tr(l, " seat changes and ")) + num(rookies) +
                                 (rookies == 1 ? tr(l, " rookie.") : tr(l, " rookies."));
    if (!signing.empty())
        out += "\n" + std::string(tr(l, "Signing of the year: ")) + signing;
    if (!leap.empty())
        out += "\n" + std::string(tr(l, "Biggest step up: ")) + leap;
    if (!revelation.empty())
        out += "\n" + std::string(tr(l, "One for the future: ")) + revelation;
    if (!retired.empty())
        out += "\n" + std::string(tr(l, "Farewells: ")) + retired;
    return out;
}

// the F2 season at half distance, or decided (final)
std::string t_f2(Lang l, int pick, bool final)
{
    static const char *const en_final[] = {"FORMULA 2", "F2 HAS A CHAMPION", "THE F2 TITLE IS DECIDED"};
    static const char *const en[] = {"FORMULA 2", "F2 AT HALF DISTANCE", "HALFWAY IN F2"};
    return tr(l, final ? choose(en_final, pick) : choose(en, pick));
}
std::string f2_leader(Lang l, int pick, const std::string &driver, int age)
{
    static const char *const en[] = {"%1 (%2) leads F2 at half distance. Several F1 teams are already asking about him.",
                                     "Halfway through the F2 season, %1 (%2) is the driver to beat. The F1 paddock is watching.",
                                     "%1 (%2) is top of F2 at the halfway point, and F1 teams are taking notes."};
    return fmt(tr(l, choose(en, pick)), driver, num(age));
}
std::string f2_champion(Lang l, int pick, const std::string &champion, const std::string &second, const std::string &third)
{
    static const char *const en[] = {"%1 is F2 champion, ahead of %2 and %3. The superlicence is in the bag.",
                                     "The F2 title goes to %1, with %2 and %3 behind him. The door to F1 is open.",
                                     "%1 wins the F2 championship and the points for a superlicence. %2 is second and %3 third."};
    return fmt(tr(l, choose(en, pick)), champion, second, third);
}
std::string h_f2(Lang l, int year) { return tr(l, "F2 CHAMPIONSHIP ") + num(year); }
std::string t_staff(Lang l) { return tr(l, "TECHNICAL SIGNING"); }
std::string staff_move(Lang l, int pick, const std::string &name, const std::string &from, const std::string &to)
{
    static const char *const en[] = {"%1, %2's technical director, is off to %3. Next year's car will carry his signature.",
                                     "Boardroom coup: %3 lure %1, %2's technical mastermind.",
                                     "%3 have a new technical chief: %1 leaves %2 for the job."};
    return fmt(tr(l, choose(en, pick)), name, from, to);
}
std::string staff_hire(Lang l, int pick, const std::string &name, const std::string &team, const std::string &gone)
{
    static const char *const en[] = {"%2 appoint %1 as technical director after %3's departure.",
                                     "With %3 gone, %2 turn to %1 to lead the technical team."};
    return fmt(tr(l, choose(en, pick)), name, team, gone);
}
std::string h_staff(Lang l) { return tr(l, "TECHNICAL DIRECTORS"); }
std::string backing_line(Lang l, int pick, float millions)
{
    char buf[16];
    std::snprintf(buf, sizeof buf, "%.0f", millions);
    static const char *const en[] = {"He brings personal sponsors worth %1 million.",
                                     "The signing brings sponsors too: some %1 million.",
                                     "The team also gets about %1 million from the driver's sponsors."};
    return fmt(tr(l, choose(en, pick)), buf);
}
std::string clause_line(Lang l, int pick, int rank)
{
    static const char *const en[] = {"The contract has an exit clause if the team finishes outside the top %1.",
                                     "There is a way out in the contract: a finish outside the top %1.",
                                     "If the team doesn't make the top %1, the driver can leave early."};
    return fmt(tr(l, choose(en, pick)), num(rank));
}
std::string t_clause(Lang l) { return tr(l, "EXIT CLAUSE"); }
std::string clause_triggered(Lang l, int pick, const std::string &driver, const std::string &team, int rank)
{
    static const char *const en[] = {"%2 won't finish in the top %3: %1 can trigger his exit clause and walk away.",
                                     "Outside the top %3, %2 can't hold %1: his exit clause is live.",
                                     "%1's contract asked for a top %3 finish from %2, and it won't happen. He is free to go."};
    return fmt(tr(l, choose(en, pick)), driver, team, num(rank));
}
std::string t_feud(Lang l) { return tr(l, "GARAGE TENSION"); }
std::string feud(Lang l, int pick, const std::string &a, const std::string &b, const std::string &team)
{
    static const char *const en[] = {"The air is thick at %3: %1 and %2 aren't talking after their last on-track clash.",
                                     "%1 accuses %2 of ignoring team orders. %3 try to calm things down.",
                                     "The relationship between %1 and %2 has broken down. %3 fear it will hurt results.",
                                     "%1 and %2 both want to be number one at %3, and it shows.",
                                     "%3 have had to sit %1 and %2 down together. The air hasn't cleared."};
    return fmt(tr(l, choose(en, pick)), a, b, team);
}
std::string feud_exit(Lang l, int pick, const std::string &driver, const std::string &team)
{
    static const char *const en[] = {"%1 asks to leave %2 at the end of the season: the partnership is over.",
                                     "%1 has had enough: he wants to leave %2 when the season ends.",
                                     "The garage is too small for two: %1 asks %2 to let him go."};
    return fmt(tr(l, choose(en, pick)), driver, team);
}
std::string t_talents(Lang l, int pick, int year)
{
    static const char *const en[] = {"NEW TALENTS ", "F2 CLASS OF ", "F2'S NEW FACES "};
    return tr(l, choose(en, pick)) + num(year);
}
std::string talents(Lang l, int pick, const std::string &list)
{
    static const char *const en[] = {"The youngsters everyone will talk about join F2: ",
                                     "New names for the F2 grid, and for the F1 teams' notebooks: ",
                                     "Remember these names, new to F2 this year: "};
    return tr(l, choose(en, pick)) + list + ".";
}

std::string t_press(Lang l) { return tr(l, "PRESS CONFERENCE"); }
std::string q_future(Lang l, int pick, const std::string &team)
{
    static const char *const en[] = {"\"Do you see yourself at %1 next season?\"",
                                     "\"Will we see you at %1 again next year?\"",
                                     "\"Is %1 the right team for your next step?\"",
                                     "\"Are you happy enough at %1 to stay for another season?\"",
                                     "\"Can you rule out leaving %1 at the end of the year?\""};
    return fmt(tr(l, choose(en, pick)), team);
}
std::string q_mate(Lang l, int pick, const std::string &mate, const std::string &team)
{
    static const char *const en[] = {"\"Word is your team-mate %1 is talking to %2. What do you make of it?\"",
                                     "\"%1 could leave you for %2. Are you worried about losing your team-mate?\"",
                                     "\"Your team-mate %1 is linked with %2. Would you like him to stay?\""};
    return fmt(tr(l, choose(en, pick)), mate, team);
}
std::string q_wish(Lang l, int pick, const std::string &team)
{
    static const char *const en[] = {"\"If a seat opened at %1, who would you want as a team-mate?\"",
                                     "\"Who would you like on the other side of the garage at %1?\"",
                                     "\"If %1 let you choose your next team-mate, who would it be?\""};
    return fmt(tr(l, choose(en, pick)), team);
}
std::string q_signing(Lang l, int pick, const std::string &driver, const std::string &team)
{
    static const char *const en[] = {"\"What do you think of %1 signing for %2?\"",
                                     "\"%2 have signed %1. Good move or bad move?\"",
                                     "\"%1 to %2: what do you make of that signing?\""};
    return fmt(tr(l, choose(en, pick)), driver, team);
}
std::string a_future(Lang l, int i, int pick, const std::string &team)
{
    static const char *const en_first[] = {"\"I'm one hundred percent committed to %1.\"",
                                           "\"%1 is my team. I'm not going anywhere.\"",
                                           "\"I'm happy at %1 and I want to stay.\""};
    static const char *const en_third[] = {"\"Right now I'm only thinking about the next race.\"",
                                           "\"There's a race to think about. The rest can wait.\"",
                                           "\"I don't talk about my future during the season.\""};
    const char *text_en = i % 3 == 0   ? choose(en_first, pick)
                          : i % 3 == 1 ? "\"I'll listen to every offer. I want to win.\""
                                       : choose(en_third, pick);
    return fmt(tr(l, text_en), team);
}
std::string a_mate(Lang l, int i, int pick)
{
    static const char *const en_first[] = {"\"I wish him the best, whatever he decides.\"",
                                           "\"He's a good team-mate. It's his choice.\""};
    static const char *const en_third[] = {"\"I'd rather talk about the race.\"", "\"I don't talk about my team-mate's plans.\""};
    const char *text_en = i % 3 == 0   ? choose(en_first, pick)
                          : i % 3 == 1 ? "\"If he wants to go, he should go now.\""
                                       : choose(en_third, pick);
    return tr(l, text_en);
}
std::string a_signing(Lang l, int i, int pick)
{
    static const char *const en_first[] = {"\"A great signing. He'll bring a lot to the team.\"",
                                           "\"Good for them. He's a fine driver.\""};
    static const char *const en_third[] = {"\"I don't worry about what others do.\"",
                                           "\"I look at my own car, not at theirs.\""};
    const char *text_en = i % 3 == 0   ? choose(en_first, pick)
                          : i % 3 == 1 ? "\"I think he's overrated.\""
                                       : choose(en_third, pick);
    return tr(l, text_en);
}
std::string a_none(Lang l) { return tr(l, "\"It's not my decision.\""); }
std::string r_future(Lang l, int i, int pick, const std::string &team)
{
    static const char *const en_first[] = {"Fully committed: you rule out leaving %1. The team's management is delighted.",
                                           "No doubts: you're staying at %1, and you say so.",
                                           "You close the door on the market, just what your bosses at %1 wanted to hear."};
    static const char *const en_second[] = {"You leave the door open: \"I'll listen to offers\". The paddock takes note, and so do %1.",
                                            "You won't rule anything out: \"I'll listen to offers\". %1's rivals have heard you.",
                                            "\"I'll listen to offers\": you put yourself on the market, and %1 have heard it."};
    static const char *const en_third[] = {"You sidestep the questions about your future at %1.",
                                           "You keep your plans for next season to yourself. %1 would like to know them too.",
                                           "No headline today: you won't be drawn on your future at %1."};
    const char *text_en = i % 3 == 0   ? choose(en_first, pick)
                          : i % 3 == 1 ? choose(en_second, pick)
                                       : choose(en_third, pick);
    return fmt(tr(l, text_en), team);
}
std::string r_mate(Lang l, int i, int pick, const std::string &mate)
{
    static const char *const en_first[] = {"Sportsmanship in the garage: kind words for %1 despite the rumours.",
                                           "Nothing but respect for %1, stay or go."};
    static const char *const en_second[] = {"Open war in the garage: \"if he wants to go, he should go now\". %1 was quick to reply.",
                                            "\"If he wants to go, he should go now\": the words about %1 won't go down well in the garage."};
    static const char *const en_third[] = {"Silence on %1's future.", "You won't get into %1's future."};
    const char *text_en = i % 3 == 0   ? choose(en_first, pick)
                          : i % 3 == 1 ? choose(en_second, pick)
                                       : choose(en_third, pick);
    return fmt(tr(l, text_en), mate);
}
std::string r_wish(Lang l, int pick, const std::string &driver)
{
    static const char *const en[] = {"A public request: you want %1 as your team-mate. The team will bear it in mind.",
                                     "You have a name for the other side of the garage: %1. The bosses have heard it.",
                                     "If it were up to you, %1 would be your next team-mate."};
    return fmt(tr(l, choose(en, pick)), driver);
}
std::string r_signing(Lang l, int i, int pick, const std::string &driver)
{
    static const char *const en_first[] = {"You praise %1 in the press conference.",
                                           "You have kind words for %1 and the new team."};
    static const char *const en_third[] = {"%1's move leaves you cold.", "A shrug, and nothing more, about %1's move."};
    const char *text_en = i % 3 == 0   ? choose(en_first, pick)
                          : i % 3 == 1 ? "r_signing|Controversy: you call %1 \"overrated\", and %1 hit back."
                                       : choose(en_third, pick);
    return fmt(tr(l, text_en), driver);
}
std::string r_silence(Lang l, int pick)
{
    static const char *const en[] = {"You refused to answer the press about the market. The journalists didn't like it.",
                                     "You left the press room without a word about the market.",
                                     "The question about the market went unanswered."};
    return tr(l, choose(en, pick));
}

std::string t_pressure(Lang l) { return tr(l, "UNDER PRESSURE"); }
std::string t_player(Lang l) { return tr(l, "YOUR FUTURE"); }
std::string t_preseason(Lang l, int year) { return tr(l, "MARKET ") + num(year) + tr(l, ": SEATS IN PLAY"); }

std::string pressure(Lang l, int pick, const std::string &driver, const std::string &team)
{
    static const char *const en[] = {
        "Doubts are growing at %2 over %1: his team-mate is clearly ahead.",
        "%1 needs results now. %2 are starting to look at alternatives.",
        "A tough weekend for %1. Patience at %2 has its limits.",
        "Too often behind his team-mate, %1 is running out of arguments at %2.",
        "Results aren't coming for %1, and %2 have noticed.",
    };
    return fmt(tr(l, choose(en, pick)), driver, team);
}

std::string player_interest(Lang l, int pick, const std::string &team)
{
    static const char *const en[] = {
        "According to the paddock, %1 are following your progress closely for next year.",
        "Your name is doing the rounds at %1. Your manager has had a first call.",
        "%1 have put you on their shortlist for next season.",
        "%1 are asking around the paddock about your plans for next season.",
        "People at %1 talk about you as an option for next year.",
        "Word is %1 have sounded out your manager about next season.",
    };
    return fmt(tr(l, choose(en, pick)), team);
}

std::string player_renewal(Lang l, int pick, const std::string &team)
{
    static const char *const en[] = {"%1 want to extend your contract. The team's management is pleased with you.",
                                     "Talk at %1 is of a new deal for you: you're winning everyone over.",
                                     "%1 would like you to stay, and they want to talk about it soon.",
                                     "%1 are preparing an offer to keep you for longer.",
                                     "The bosses at %1 see you in next year's car."};
    return fmt(tr(l, choose(en, pick)), team);
}

std::string h_player_moved(Lang l, int pick, const std::string &team)
{
    static const char *const en[] = {"YOU JOIN %1", "YOUR NEW TEAM: %1"};
    return fmt(tr(l, choose(en, pick)), where(team));
}

std::string player_moved(Lang l, int pick, const std::string &from, const std::string &to)
{
    static const char *const en[] = {"You leave %1 and drive for %2 from now on. A new garage, a new boss, and everything to prove.",
                                     "Your time at %1 is over. %2 is your team now, and nobody there owes you anything yet."};
    return fmt(tr(l, choose(en, pick)), from, to);
}

std::string preseason(Lang l, int year, int count, const std::string &list)
{
    if (count == 0)
        return fmt(tr(l, "Every driver is signed beyond %1. A quiet market... for now."),
                   num(year));
    return fmt(tr(l, "%2 drivers are out of contract after %1: %3. The silly season begins."),
               num(year), num(count), list);
}

std::string mail_preview_subject(Lang l, int round)
{
    return round <= 1 ? tr(l, "Silly Season: the market opens")
                      : tr(l, "Silly Season: market preview");
}
std::string mail_radar_subject(Lang l) { return tr(l, "Silly Season: market radar"); }
std::string mail_grid_subject(Lang l, int year)
{
    return tr(l, "Silly Season: the ") + num(year) +
           tr(l, " grid");
}
std::string mail_intro(Lang l)
{
    return tr(l, "Here is what's moving in the paddock:");
}
std::string mail_quiet(Lang l)
{
    return tr(l, "A quiet week on the market. Nobody is making a move... yet.");
}
// no personal name: the game shows the mail under its own contact (its name depends on the game's language)
std::string mail_sign(Lang l) { return tr(l, "— The Silly Season desk"); }

std::string mail_letter_subject(Lang l, const std::string &team)
{
    return fmt(tr(l, "%1: a word about your future"), team);
}
std::string mail_letter(Lang l, int pick, const std::string &player, const std::string &team, const std::string &tp,
                        bool seat_open, int next_year)
{
    static const char *const en[] = {
        "We have been following your races closely at %2, and we like what we see. Our door is open: let's keep talking.",
        "Your name keeps coming up in our meetings at %2. I'd like to hear what you are looking for next.",
        "At %2 we build around drivers who deliver, and you are delivering. Let's talk before someone else does.",
    };
    std::string hello = player.empty() ? std::string(tr(l, "Hello,")) : fmt(tr(l, "Dear %1,"), player);
    std::string body = hello + "\n\n" + fmt(tr(l, choose(en, pick)), player, team);
    if (seat_open)
        body += "\n\n" + fmt(tr(l, "We will have a seat free for %1."), num(next_year));
    body += "\n\n" + tp + "\n" + fmt(tr(l, "Team Principal, %1"), team);
    return body;
}
std::string mail_rumour_subject(Lang l) { return tr(l, "Silly Season: a rumour about you"); }
std::string h_mail_about_you(Lang l) { return tr(l, "ABOUT YOU"); }
std::string mail_team_subject(Lang l) { return tr(l, "Silly Season: moves at your team"); }
std::string h_mail_your_team(Lang l) { return tr(l, "YOUR TEAM"); }
std::string mail_season_subject(Lang l, int year)
{
    return fmt(tr(l, "Silly Season: your season and the %1 grid"), num(year));
}
std::string mail_season(Lang l, int place, int points, int wins, int podiums, float value_from, float value_to,
                        int contract, int year)
{
    char v0[16], v1[16];
    std::snprintf(v0, sizeof v0, "%.1f", value_from);
    std::snprintf(v1, sizeof v1, "%.1f", value_to);
    std::string out = tr(l, "YOUR SEASON\n");
    if (place > 0)
        out += fmt(tr(l, "P%1 in the championship with %2 points"), num(place), num(points));
    else
        out += fmt(tr(l, "%1 points"), num(points));
    out += fmt(tr(l, ", %1 wins and %2 podiums.\n"), num(wins), num(podiums));
    if (value_from > 0)
        out += fmt(tr(l, "Your value: from %1 to %2.\n"), v0, v1);
    if (contract > year)
        out += fmt(tr(l, "Contract until %1.\n"), num(contract));
    else
        out += tr(l, "No contract for next year.\n");
    return out;
}
std::string h_mail_more(Lang l) { return tr(l, "AROUND THE PADDOCK"); }
std::string h_negotiations(Lang l) { return tr(l, "OPEN TALKS"); }
std::string h_stock(Lang l) { return tr(l, "DRIVER STOCK"); }
std::string h_up(Lang l) { return tr(l, "Rising"); }
std::string h_down(Lang l) { return tr(l, "Falling"); }
std::string h_pressure(Lang l) { return tr(l, "UNDER PRESSURE"); }
std::string h_expiring(Lang l, int year) { return tr(l, "OUT OF CONTRACT IN ") + num(year); }
std::string h_moves(Lang l, int year) { return tr(l, "MOVES OF ") + num(year); }
std::string h_news(Lang l) { return tr(l, "LATEST NEWS"); }

std::string h_rumours(Lang l) { return tr(l, "RUMOURS AND TALKS"); }
std::string h_deals(Lang l, int year) { return tr(l, "DEALS DONE FOR ") + num(year); }
std::string h_contracts(Lang l, int year) { return tr(l, "CONTRACTS (SEASON ") + num(year) + ")"; }
std::string h_grid(Lang l, int year, bool final)
{
    return ((final ? tr(l, "FINAL GRID ") : tr(l, "PROJECTED GRID "))) +
           num(year);
}
std::string h_history(Lang l) { return tr(l, "TRANSFER HISTORY"); }
std::string h_market(Lang l) { return tr(l, "FREE AGENTS AND JUNIORS"); }
std::string none(Lang l) { return tr(l, "Nothing yet."); }

std::string stage(Lang l, const char *s)
{
    std::string k(s);
    if (k == "rumour")
        return tr(l, "rumour");
    if (k == "talks")
        return tr(l, "stage|talks");
    if (k == "agreed")
        return tr(l, "deal close");
    if (k == "official")
        return tr(l, "official");
    return tr(l, "off");
}

std::string kind(Lang l, const std::string &k)
{
    if (k == "transfer")
        return tr(l, "transfer");
    if (k == "renewal")
        return tr(l, "renewal");
    if (k == "promotion")
        return tr(l, "promotion");
    if (k == "comeback")
        return tr(l, "comeback");
    if (k == "retirement")
        return tr(l, "retirement");
    if (k == "sacked")
        return tr(l, "sacked");
    if (k == "replaced")
        return tr(l, "stand-in");
    if (k == "left")
        return tr(l, "kind|no seat");
    if (k == "promoted")
        return tr(l, "promoted");
    if (k == "demoted")
        return tr(l, "demoted");
    return k;
}

std::string free_seat(Lang l) { return tr(l, "(open)"); }
std::string unknown_seat(Lang l) { return tr(l, "?"); }

// ---------------------------------------------------------------------------------------------------
// 1.1.0 phase 3

std::string trait_line(Lang l, int pick, const std::string &trait, const std::string &driver)
{
    if (trait == "ambition") {
        static const char *const en[] = {"%1 has always gone where the fastest car is.", "The paddock knows it: %1 only thinks about winning."};
        return fmt(tr(l, choose(en, pick)), driver);
    }
    if (trait == "loyalty") {
        static const char *const en[] = {"%1 isn't one to switch teams at the first offer.", "%1's loyalty is well known around the paddock."};
        return fmt(tr(l, choose(en, pick)), driver);
    }
    static const char *const en[] = {"The money is said to have sealed it for %1.", "%1 has never hidden that the contract matters."};
    return fmt(tr(l, choose(en, pick)), driver);
}

std::string h_swoop(Lang l, int pick, const std::string &driver, const std::string &team)
{
    static const char *const en[] = {"LATE SWOOP: %1 TO %2", "LATE SWOOP: %2 GRAB %1", "LATE SWOOP: %2 SIGN %1"};
    return fmt(tr(l, choose(en, pick)), who(driver), where(team));
}

std::string h_domino(Lang l, int pick, const std::string &next, const std::string &team)
{
    static const char *const en[] = {"DOMINO EFFECT: %1 NEXT FOR %2", "%2 MOVE FAST: %1", "NEXT DOMINO: %1 TO %2?",
                                     "%2 TURN TO %1"};
    return fmt(tr(l, choose(en, pick)), who(next), where(team));
}

std::string domino(Lang l, int pick, const std::string &leaver, const std::string &team, const std::string &next,
                   const std::string &next_from)
{
    std::string from = next_from.empty() ? std::string() : (tr(l, " (") + next_from + tr(l, ")"));
    static const char *const en[] = {
        "%1's move leaves a gap at %2, and they haven't waited: %3%4 is already in talks for the seat.",
        "One domino knocks the next. With %1 on the way out, %2 have opened talks with %3%4.",
        "%2 are losing %1 and have wasted no time: talks with %3%4 are under way.",
        "With %1 leaving, %2 want %3%4 in his place, and talks have begun.",
    };
    return fmt(tr(l, choose(en, pick)), leaver, team, next, from);
}

std::string h_refusal(Lang l, int pick, const std::string &driver, const std::string &team)
{
    static const char *const en[] = {"%1 SAYS NO TO %2", "%2 KNOCKED BACK BY %1", "%1 TURNS DOWN %2"};
    return fmt(tr(l, choose(en, pick)), who(driver), where(team));
}

std::string refusal(Lang l, int pick, const std::string &driver, const std::string &team, const std::string &from,
                    bool buyout, const std::string &trait)
{
    if (buyout) {
        static const char *const en[] = {"%2 tried to buy %1 out, but %1 would rather stay at %3.",
                                         "No way through: %1 turns down %2's offer and stays committed to %3."};
        return fmt(tr(l, choose(en, pick)), driver, team, from.empty() ? tr(l, "his team") : from);
    }
    if (trait == "money") {
        static const char *const en[] = {"%1 turns down %2's offer: the numbers didn't add up.",
                                         "The money wasn't right: %1 says no to %2."};
        return fmt(tr(l, choose(en, pick)), driver, team);
    }
    static const char *const en[] = {"%1 turns %2 down: the target is a car that can win.",
                                     "%2 wanted %1, but the driver is holding out for something better."};
    return fmt(tr(l, choose(en, pick)), driver, team);
}

std::string h_deadline(Lang l, int left)
{
    if (left <= 1)
        return tr(l, "DEADLINE DAY: ONE RACE LEFT");
    return tr(l, "DEADLINE DAY: TWO RACES LEFT");
}

std::string deadline(Lang l, int pick, int year, int left, int open, const std::string &list)
{
    std::string races = left <= 1 ? tr(l, "One race") : tr(l, "Two races");
    if (open == 0) {
        static const char *const en[] = {"%1 left before the %2 grid is set. Every seat looks settled, but there's still time for a surprise.",
                                         "%1 to go, and the %2 grid is as good as done: no open seats, for now."};
        return fmt(tr(l, choose(en, pick)), races, num(year));
    }
    static const char *const en[] = {"%1 left before the %2 grid is set, with %3 seats still to fill: %4. Expect things to move fast.",
                                     "%1 to go before the %2 grid is set. Open seats: %3 (%4). The phones won't stop ringing."};
    return fmt(tr(l, choose(en, pick)), races, num(year), num(open), list);
}

std::string h_wants_out(Lang l, int pick, const std::string &driver, const std::string &team)
{
    static const char *const en[] = {"%1 WANTS OUT OF %2", "%1 ASKS TO LEAVE %2", "%1 LOOKING TO QUIT %2",
                                     "%2 COULD LOSE %1"};
    return fmt(tr(l, choose(en, pick)), who(driver), where(team));
}

std::string wants_out(Lang l, int pick, const std::string &driver, const std::string &team)
{
    static const char *const en[] = {"%1 is under contract at %2, but the camp makes it clear: it's a winning car or nothing.",
                                     "Patience gone: %1 has asked %2 to be released at the end of the year.",
                                     "%1 isn't hiding it: with this %2 car he can't fight for wins, and he wants a way out.",
                                     "The contract says %2, but %1 is already looking elsewhere for a faster car."};
    return fmt(tr(l, choose(en, pick)), driver, team);
}

std::string strategy_name(Lang l, const std::string &k)
{
    if (k == "title")
        return tr(l, "Title push");
    if (k == "rebuild")
        return tr(l, "Rebuild");
    if (k == "youth")
        return tr(l, "Youth");
    if (k == "survival")
        return tr(l, "Survival");
    return tr(l, "Contenders");
}

std::string h_strategy(Lang l, int pick, const std::string &team, const std::string &now)
{
    static const char *const en_title[] = {"%1 GO FOR THE TITLE", "%1 AIM FOR THE TOP"};
    static const char *const en_survival[] = {"%1 IN SURVIVAL MODE", "%1 TIGHTEN THEIR BELTS"};
    static const char *const en[] = {"%1 START A REBUILD", "%1 LOOK TO THE FUTURE", "%1 START OVER"};
    const char *text_en = now == "title" ? choose(en_title, pick) : now == "survival" ? choose(en_survival, pick) : choose(en, pick);
    return fmt(tr(l, text_en), where(team));
}

std::string strategy_switch(Lang l, int pick, const std::string &team, const std::string &was, const std::string &now)
{
    std::string a = strategy_name(l, was), b = strategy_name(l, now);
    static const char *const en_title[] = {"%1 change course (%2 > %3): with this car, only winning will do. Proven drivers are the target.",
                                           "A new plan at %1 (%2 > %3): the car is good enough to win, and they want drivers to match."};
    static const char *const en_survival[] = {"%1 change course (%2 > %3): money rules now, and drivers with sponsors move up the list.",
                                              "A new plan at %1 (%2 > %3): the budget comes first, and a driver with backing has an edge."};
    static const char *const en[] = {"%1 change course (%2 > %3): they'll look long term, and at young drivers.",
                                     "A new plan at %1 (%2 > %3): patience, and time for young drivers to grow."};
    const char *text_en = now == "title" ? choose(en_title, pick) : now == "survival" ? choose(en_survival, pick) : choose(en, pick);
    return fmt(tr(l, text_en), team, a, b);
}

std::string h_awards(Lang l, int year) { return tr(l, "SEASON AWARDS ") + num(year); }

std::string award_title(Lang l, const std::string &key)
{
    if (key == "champion")
        return tr(l, "Champion");
    if (key == "constructors")
        return tr(l, "Constructors");
    if (key == "rookie")
        return tr(l, "Rookie of the year");
    if (key == "overachiever")
        return tr(l, "Beat the car");
    return tr(l, "award_title|Most improved");
}

std::string award_detail(Lang l, const std::string &key, int a, int b, float c)
{
    if (key == "champion")
        return strf(tr(l, "%d pts, %d wins"), a, b);
    if (key == "constructors")
        return strf(tr(l, "%d pts"), a);
    if (key == "rookie")
        return strf(tr(l, "%d pts, %d podiums"), a, b);
    if (key == "overachiever")
        return strf(tr(l, "%d pts, %d places above his car"), a, b);
    return strf(tr(l, "value +%.1f"), static_cast<double>(c));
}

std::string award_line(Lang l, const std::string &key, const std::string &english)
{
    // the save keeps the line in English: its numbers, told again
    int a = 0, b = 0, end = 0;
    float c = 0;
    const char *s = english.c_str();
    if (key == "champion")
        (void)std::sscanf(s, "%d pts, %d wins%n", &a, &b, &end);
    else if (key == "constructors")
        (void)std::sscanf(s, "%d pts%n", &a, &end);
    else if (key == "rookie")
        (void)std::sscanf(s, "%d pts, %d podiums%n", &a, &b, &end);
    else if (key == "overachiever")
        (void)std::sscanf(s, "%d pts, %d places above his car%n", &a, &b, &end);
    else
        (void)std::sscanf(s, "value +%f%n", &c, &end);
    if (end <= 0 || static_cast<size_t>(end) != english.size())
        return english;
    return award_detail(l, key, a, b, c);
}

std::string h_media(Lang l) { return tr(l, "MEDIA SCORECARD"); }

std::string media_scorecard(Lang l, const std::string &best, int bh, int bn, int br, const std::string &worst, int wh, int wn, int wr)
{
    return strf(tr(l, "%s got %d of %d stories right this season (reliability %d/5). %s managed only %d of %d (reliability %d/5)."),
                best.c_str(), bh, bn, br, worst.c_str(), wh, wn, wr);
}

std::string h_scout(Lang l, int year) { return tr(l, "SCOUT REPORT ") + num(year); }

std::string scout_intro(Lang l, int year)
{
    return fmt(tr(l, "Your scout's shortlist for your second seat in %1:"),
               num(year));
}

std::string scout_status(Lang l, const std::string &status)
{
    if (status == "f2")
        return tr(l, "F2");
    if (status == "expiring")
        return tr(l, "out of contract");
    return tr(l, "free agent");
}

std::string scout_interest(Lang l, int interest)
{
    if (interest >= 2)
        return tr(l, "keen");
    if (interest == 1)
        return tr(l, "open to it");
    return tr(l, "hard sell");
}

std::string h_number(Lang l, const std::string &driver, int number)
{
    return fmt(tr(l, "#%2 FOR %1"), who(driver), num(number));
}

std::string number_line(Lang l, const std::string &driver, const std::string &team, int number)
{
    return fmt(tr(l, "%1 has a number for life in F1: the #%3 on the %2 car."),
               driver, team, num(number));
}

// 1.1.0 phase 5

const char *tr(const Lang &l, const char *en)
{
    if (l.table) {
        auto it = l.table->map.find(en);
        if (it != l.table->map.end())
            return it->second.c_str();
    }
    return text_of_key(en);
}

std::string tr(const Lang &l, const std::string &en) { return tr(l, en.c_str()); }

namespace {

// 1.2.6: a registered Table is never changed or freed. tr() reads tables from the flow and the render thread without a
// lock and hands out pointers into them, so a new table for a code is a new heap Table and the registry's pointer
// swaps; the old one stays alive for the process. The registry itself is a heap static that is never destroyed, so a
// render-thread tr() while the addon unloads can't touch freed memory.
struct Registry {
    std::mutex m;
    std::map<std::string, const Table *, std::less<>> tables;
};

Registry &registry()
{
    static Registry *r = new Registry;
    return *r;
}

} // namespace

void set_table(const std::string &code, Table t)
{
    const Table *fresh = new Table(std::move(t)); // on purpose never deleted
    Registry &r = registry();
    std::lock_guard<std::mutex> lock(r.m);
    r.tables[code] = fresh;
}

const Table *table_for(std::string_view code)
{
    Registry &r = registry();
    std::lock_guard<std::mutex> lock(r.m);
    auto it = r.tables.find(code);
    return it == r.tables.end() ? nullptr : it->second;
}

Lang lang_of(std::string_view code)
{
    Lang l;
    l.code = std::string(code);
    l.table = table_for(code);
    return l;
}

std::vector<std::string> keys_of(std::string_view json)
{
    std::vector<std::string> out;
    swofty::json::Error err;
    swofty::json::Value v = swofty::json::parse(json, &err);
    if (const swofty::json::Object *obj = err.ok() ? v.if_object() : nullptr)
        for (const auto &e : *obj)
            if (e.first.empty() || e.first[0] != '_')
                out.push_back(e.first);
    return out;
}

namespace {

// how long the placeholder at s[i] is ("%1".."%9", "%s", "%d", "%f", "%.Nf"); 0 when there is none
size_t placeholder_size(std::string_view s, size_t i)
{
    if (s[i] != '%' || i + 1 >= s.size())
        return 0;
    char c = s[i + 1];
    if ((c >= '1' && c <= '9') || c == 's' || c == 'd' || c == 'f')
        return 2;
    if (c != '.')
        return 0;
    size_t j = i + 2;
    while (j < s.size() && s[j] >= '0' && s[j] <= '9')
        ++j;
    return j > i + 2 && j < s.size() && s[j] == 'f' ? j + 1 - i : 0;
}

// A text's placeholders: the numbered ones sorted and once each, then the printf ones as they come. printf reads "%%" as one
// unit, a plain '%', so in a text that goes through it (printf_text) "%%d" holds no placeholder.
std::vector<std::string> placeholders(std::string_view s, bool printf_text)
{
    std::vector<std::string> out;
    for (size_t i = 0; i < s.size();) {
        const bool plain = printf_text && s.substr(i, 2) == "%%";
        size_t n = plain ? 2 : placeholder_size(s, i);
        if (n && !plain)
            out.emplace_back(s.substr(i, n));
        i += n ? n : 1;
    }
    // %1..%9 are looked up by number (the code's fmt()), so a translation may use one twice or once, anywhere; the printf
    // kinds (%s %d %f %.Nf) take their arguments one by one, so they must be the same ones in the same order.
    auto printf_part = std::stable_partition(out.begin(), out.end(), [](const std::string &p) { return p[1] >= '1' && p[1] <= '9'; });
    std::sort(out.begin(), printf_part);
    out.erase(std::unique(out.begin(), printf_part), printf_part);
    return out;
}

// a '%' that printf would take for something else, in a text that goes through it ("%%" is a plain one)
bool loose_percent(std::string_view s)
{
    for (size_t i = 0; i < s.size();) {
        size_t n = s.substr(i, 2) == "%%" ? 2 : placeholder_size(s, i);
        if (s[i] == '%' && !n)
            return true;
        i += n ? n : 1;
    }
    return false;
}

// true when the text holds a codepoint the overlay's built-in font (Titillium Web) can't draw. It covers ASCII, Latin-1,
// curly quotes, dashes, the bullet, the ellipsis, the euro sign and the trademark sign (overlay.md, "Text").
bool needs_other_font(std::string_view s)
{
    for (size_t i = 0; i < s.size();) {
        unsigned char c = static_cast<unsigned char>(s[i]);
        if (c < 0xC4) { // ASCII, and the lead bytes 0xC2/0xC3 of U+0080..U+00FF (a stray continuation byte counts as covered)
            ++i;
            continue;
        }
        int len = c >= 0xF0 ? 4 : c >= 0xE0 ? 3 : 2;
        unsigned cp = len == 2 ? (c & 0x1Fu) : len == 3 ? (c & 0x0Fu) : (c & 0x07u);
        for (int k = 1; k < len && i + k < s.size(); ++k)
            cp = (cp << 6) | (static_cast<unsigned char>(s[i + k]) & 0x3Fu);
        i += len;
        const bool covered = (cp >= 0x2010 && cp <= 0x2015) || cp == 0x2018 || cp == 0x2019 || cp == 0x201A || cp == 0x201C ||
                             cp == 0x201D || cp == 0x201E || cp == 0x2022 || cp == 0x2026 || cp == 0x20AC || cp == 0x2122;
        if (!covered)
            return true;
    }
    return false;
}

// The game's own font. Read on 22 Dec 2026 from the installed F1 25's 2025_asset_groups/ui_package/fonts_efigs_r_p.erp: its two
// text fonts (formula1_cyrgrk-display-reg-web and formula1-tv-600_bold_web, each with two fallback fonts inside) have the
// same 562 characters. Of what a translation can hold they have: ASCII, every letter of Latin-1, Latin Extended-A but the
// letters kGameSwaps lists, the few beyond it below, curly quotes and dashes. Of Cyrillic only АИЙКМРСУ and
// their small ones, no Greek. The Japanese and Chinese games load other fonts, with part of the Cyrillic too.
constexpr unsigned kGameLetters[] = {0x191, 0x192, 0x218, 0x219, 0x21A, 0x21B, 0x1E80, 0x1E81, 0x1E82, 0x1E83, 0x1E84, 0x1E85,
                                     0x1E9E, 0x1EF2, 0x1EF3};
// what it lacks and a plain character can stand for
constexpr std::pair<std::string_view, std::string_view> kGameSwaps[] = {
    {"ů", "u"}, {"Ů", "U"}, {"ď", "d"}, {"Ď", "D"}, {"ť", "t"}, {"Ť", "T"}, {"×", "x"}, {"·", "-"}, {"‚", ","},
    {"Ċ", "C"}, {"ċ", "c"}, {"Đ", "D"}, {"đ", "d"}, {"Ĕ", "E"}, {"ĕ", "e"}, {"Ė", "E"}, {"ė", "e"}, {"Ġ", "G"}, {"ġ", "g"},
    {"Ģ", "G"}, {"ģ", "g"}, {"Ħ", "H"}, {"ħ", "h"}, {"Ĩ", "I"}, {"ĩ", "i"}, {"Ĭ", "I"}, {"ĭ", "i"}, {"Į", "I"}, {"į", "i"},
    {"Ĳ", "IJ"}, {"ĳ", "ij"}, {"Ķ", "K"}, {"ķ", "k"}, {"ĸ", "k"}, {"Ĺ", "L"}, {"ĺ", "l"}, {"Ļ", "L"}, {"ļ", "l"}, {"Ľ", "L"},
    {"ľ", "l"}, {"Ŀ", "L"}, {"ŀ", "l"}, {"Ņ", "N"}, {"ņ", "n"}, {"ŉ", "n"}, {"Ŋ", "N"}, {"ŋ", "n"}, {"Ŏ", "O"}, {"ŏ", "o"},
    {"Ő", "Ö"}, {"ő", "ö"}, {"Ŕ", "R"}, {"ŕ", "r"}, {"Ŗ", "R"}, {"ŗ", "r"}, {"Ŝ", "S"}, {"ŝ", "s"}, {"Ţ", "Ț"}, {"ţ", "ț"},
    {"Ŧ", "T"}, {"ŧ", "t"}, {"Ũ", "U"}, {"ũ", "u"}, {"Ŭ", "U"}, {"ŭ", "u"}, {"Ű", "Ü"}, {"ű", "ü"},
};

} // namespace

bool game_draws(std::string_view s)
{
    for (size_t i = 0; i < s.size();) {
        const size_t n = letter_size(s, i);
        const unsigned char c = static_cast<unsigned char>(s[i]);
        if (c >= 0xC6) { // from U+0180: what is below is there, or has its plain letter
            unsigned cp = n == 2 ? (c & 0x1Fu) : n == 3 ? (c & 0x0Fu) : (c & 0x07u);
            for (size_t k = 1; k < n; ++k)
                cp = (cp << 6) | (static_cast<unsigned char>(s[i + k]) & 0x3Fu);
            const bool sign = (cp >= 0x2000 && cp <= 0x2BFF) || cp == 0xFE0F || cp >= 0x1F000; // punctuation, arrows, symbols, emoji
            if (!sign && std::find(std::begin(kGameLetters), std::end(kGameLetters), cp) == std::end(kGameLetters))
                return false;
        }
        i += n;
    }
    return true;
}

std::string for_game(std::string_view s)
{
    std::string out;
    out.reserve(s.size());
    size_t kept = 0; // up to here it is in `out`
    for (size_t i = 0; i < s.size();) {
        // the swaps start with these bytes alone; the accents of Latin-1 and the bullets, most of a mail's, are let by
        const unsigned char c = static_cast<unsigned char>(s[i]);
        const bool look = c == 0xC4 || c == 0xC5 || c == 0xC2 || (c == 0xC3 && s.substr(i, 2) == "×") || (c == 0xE2 && s.substr(i, 3) == "‚");
        const size_t n = look ? letter_size(s, i) : 1;
        if (look)
            for (const auto &[from, to] : kGameSwaps)
                if (s.substr(i, n) == from) {
                    out.append(s.substr(kept, i - kept)).append(to);
                    kept = i + n;
                    break;
                }
        i += n;
    }
    out.append(s.substr(kept));
    return out;
}

std::string game_code(std::string_view code)
{
    const Table *t = table_for(code);
    return t && !t->game_draws ? "en" : std::string(code);
}

LoadResult load(Table &out, std::string_view json, const std::vector<std::string> &english_keys)
{
    LoadResult r;
    out.map.clear();
    out.needs_font = false;
    out.game_draws = true;
    swofty::json::Error err;
    swofty::json::Value v = swofty::json::parse(json, &err);
    const swofty::json::Object *obj = err.ok() ? v.if_object() : nullptr;
    if (!obj) {
        r.notes.push_back("not a JSON object of texts");
        return r;
    }
    std::unordered_set<std::string> known(english_keys.begin(), english_keys.end());
    auto note = [&](const std::string &n) {
        if (r.notes.size() < 20)
            r.notes.push_back(n);
    };
    for (const auto &e : *obj) {
        const std::string &key = e.first;
        if (!key.empty() && key[0] == '_')
            continue;
        if (e.second.is_null())
            continue; // not translated yet (a template's null): missing, not ignored, English shows
        const std::string *val = e.second.if_string();
        if (!val) {
            ++r.ignored;
            note("not a text: " + key);
            continue;
        }
        if (!known.empty() && !known.count(key)) {
            ++r.ignored;
            note("unknown English text: " + key);
            continue;
        }
        std::vector<std::string> asked = placeholders(text_of_key(key.c_str()), true);
        const bool printf_text = !asked.empty() && !(asked.back()[1] >= '1' && asked.back()[1] <= '9');
        if (!printf_text)
            asked = placeholders(text_of_key(key.c_str()), false);
        if (asked != placeholders(*val, printf_text) || (printf_text && loose_percent(*val))) {
            ++r.ignored;
            note("placeholders differ: " + key);
            continue;
        }
        if (needs_other_font(*val))
            out.needs_font = true;
        if (out.game_draws && !game_draws(*val))
            out.game_draws = false;
        out.map[key] = *val;
        ++r.good;
    }
    for (const std::string &k : english_keys)
        if (!obj->contains(k) || obj->find(k)->is_null())
            ++r.missing;
    r.ok = true;
    return r;
}

LoadResult load_language(const std::string &code, std::string_view json, const std::vector<std::string> &english_keys)
{
    Table t;
    LoadResult r;
    if (english_keys.empty()) {
        r.notes.push_back("no English key list");
        set_table(code, Table{code});
        return r;
    }
    r = load(t, json, english_keys);
    t.code = code;
    set_table(code, std::move(t));
    return r;
}

std::string code_of_game(std::string_view g)
{
    static const std::pair<const char *, const char *> codes[] = {
        {"eng", "en"}, {"spa", "es"}, {"fre", "fr"}, {"ger", "de"}, {"ita", "it"}, {"bra", "pt"}, {"por", "pt"},
        {"pol", "pl"}, {"jpn", "ja"}, {"chi", "zh"}, {"rus", "ru"}, {"cze", "cs"}, {"wel", "cy"},
        {"mex", "es"}, {"jap", "ja"}, {"zhs", "zh"}, {"dut", "nl"}, // 1.2.6: the game's own codes (docs, mods/tracks.md)
    };
    for (const auto &c : codes)
        if (g == c.first)
            return c.second;
    return "";
}

#include "text5.inl"

Telling::Telling(Rotation &r, int year, bool mix) : rotation_(r), outer_(g_telling), mix_(mix)
{
    if (r.year != year) {
        r.year = year;
        r.used.clear();
    }
    g_telling = this;
}

Telling::~Telling()
{
    g_telling = outer_;
    for (const auto &[list, v] : taken_) {
        std::vector<int> &used = rotation_.used[list];
        std::erase(used, v);
        used.push_back(v);
    }
}

int Telling::take(const std::string &list, int count, int wanted)
{
    for (const auto &[id, v] : taken_)
        if (id == list)
            return v < count ? v : wanted; // the same story in its other language
    auto it = rotation_.used.find(list);
    if (mix_) {
        // the lists of a story share its pick: from the second on, each starts somewhere else, or a headline would always
        // come with the same body when both have as many variants
        uint32_t h = 2166136261u ^ static_cast<uint32_t>(rotation_.year) * 2654435761u;
        for (char c : list)
            h = (h ^ static_cast<unsigned char>(c)) * 16777619u;
        h = (h ^ static_cast<uint32_t>(it == rotation_.used.end() ? 0 : it->second.size())) * 16777619u;
        h ^= h >> 15;
        wanted = static_cast<int>((static_cast<uint32_t>(wanted) + h % static_cast<uint32_t>(count)) % static_cast<uint32_t>(count));
    }
    mix_ = true;
    int v = wanted;
    if (it != rotation_.used.end()) {
        const std::vector<int> &used = it->second;
        auto fresh = [&](int x) { return std::find(used.begin(), used.end(), x) == used.end(); };
        int k = 0;
        while (k < count && !fresh((wanted + k) % count))
            ++k;
        if (k < count)
            v = (wanted + k) % count;
        else // all told this season: the one told the longest ago
            v = *std::find_if(used.begin(), used.end(), [&](int x) { return x < count; });
    }
    taken_.push_back({list, v});
    return v;
}

#include "text_boss.inl" // 1.4.0, HOOK boss
#include "text_growth.inl" // HOOK growth
#include "text_offers.inl" // HOOK offers
#include "text_manual.inl" // HOOK manual
#include "text_agent.inl"  // HOOK agent
// 1.4.0: what the paddock remembers
#include "text_memory.inl" // HOOK memory

} // namespace ss::text
