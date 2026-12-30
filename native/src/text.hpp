// Silly Season: every text the player reads. The code holds the English; each other language comes from its file
// (data/lang/<code>.json, { "English": "translation" }) through tr() (1.2.6).
#pragma once
#include <map>
#include <string>
#include <string_view>
#include <unordered_map>
#include <utility>
#include <vector>

namespace ss::text {

// 1.2.6: one language's translations: English text -> translation (a key can carry a context, "ctx|English").
// Only the entries that passed the loader's checks are in it; whatever is not in it reads in English.
struct Table {
    std::string code;                                  // file code: "es", "pl"...
    bool needs_font = false;                           // a translation holds a codepoint the overlay's built-in font lacks
    bool game_draws = true;                            // the game's own font has every letter of it (game_draws below)
    std::unordered_map<std::string, std::string> map;  // node-based: pointers into it stay valid
};

struct Lang {
    const Table *table = nullptr;  // null: English
    std::string code = "en";
};

// The languages known at run time: set_table keeps a copy of a language's table under its code. A registered table is
// immutable and lives for the process: a later table for the same code is a new one (the registry's pointer swaps), so a
// Lang's pointer and every text tr() returned stay valid on any thread. lang_of(code) is a Lang with that code and the
// table set for it; English text when there is none.
void set_table(const std::string &code, Table t);
const Table *table_for(std::string_view code);
Lang lang_of(std::string_view code);

// The English keys of a language file: its keys, but the "_" comments; none when the JSON is broken. The shipped
// es.json holds every English key the code asks (tools/lang_extract.py --keys checks it), so its keys are the list
// load() checks other files against.
std::vector<std::string> keys_of(std::string_view json);

// The translation of `en` in l's table, else `en`. A key "ctx|text" looks up the whole key and falls back to the
// text after the first '|'. An empty translation is a valid one.
const char *tr(const Lang &l, const char *en);
std::string tr(const Lang &l, const std::string &en);

struct LoadResult {
    bool ok = false;     // false: the JSON is broken (or not an object); the table stays empty
    int good = 0;        // entries taken (they are in the table)
    int ignored = 0;     // entries refused (not in the table): a value that is not a string, placeholders other than
                         // the English key's, or a key not in english_keys; the "_" comments are not counted
    int missing = 0;     // english_keys the file has no entry for (a refused entry's key is not missing)
    std::vector<std::string> notes;  // why (first few ignored entries)
};

// Reads { "English": "translation" } into `out` (cleared first); keys starting with '_' are comments. An entry whose
// placeholders (%1..%9 by number; %s, %d, %f, %.Nf one by one, in the same order) differ from its key's, or whose key
// is not in english_keys (when that list is not empty), is ignored. Sets out.needs_font and
// out.game_draws.
LoadResult load(Table &out, std::string_view json, const std::vector<std::string> &english_keys);

// load() into a table for `code`, registered with set_table (even when nothing passed: then lang_of(code) reads
// English). english_keys must not be empty: the shipped es.json's keys_of().
LoadResult load_language(const std::string &code, std::string_view json, const std::vector<std::string> &english_keys);

// 1.2.6: letters in any shipped language. upper: capitals for ASCII, Latin-1, Latin Extended-A and Cyrillic (whatever
// else stays). first_letter: a text's first whole letter, as a capital ("" for none). clip: the start of a text that fits
// `limit`, never half a letter; it counts bytes, but a letter of Latin Extended-A or Cyrillic (two bytes) as one, so
// those languages keep as many letters as English. strf: printf into a string as long as it needs, for the formats
// that come from a translation (a fixed buffer cut long ones, in the middle of a letter).
std::string upper(std::string_view s);
std::string first_letter(std::string_view s);
std::string clip(std::string_view s, size_t limit);
std::string strf(const char *format, ...);
// a story's first sentence, with its full stop: the first ". " that no small letter follows (Czech "7. kolo", German
// "18 Mio. von"); the whole text when it is one sentence
std::string first_sentence(std::string_view s);

// 1.2.6: what the GAME draws (the inbox mails, the pop-ups, the Team HQ rows and tab title) is drawn in its own font, which
// has the Latin languages it ships in and little else. game_draws: whether that font has every letter of a text, once
// for_game has swapped the few it lacks for plain ones (the Czech u with a ring -> "u"); signs don't count, only letters.
// game_code: the language those texts go out in: `code`, or "en" when its table has letters the game can't draw (Russian).
bool game_draws(std::string_view s);
std::string for_game(std::string_view s);
std::string game_code(std::string_view code);

// The game's three-letter language code -> the file code ("spa" -> "es"); "" when unknown.
std::string code_of_game(std::string_view game_code);

// Every text with variants picks one by `pick`. 1.2.6: the variants told this season, by list (a list = the ways to
// write one headline, sentence, question or answer), each list's from the longest ago to the latest. Saved with the
// market. Texts only: the market's decisions never depend on it.
struct Rotation {
    int year = 0; // the season `used` is about
    std::map<std::string, std::vector<int>> used;
};

// While one lives (one per story or press question), a text's variant that was already told this season gives way to
// the next one that wasn't; when all were, to the one told the longest ago. Every language of the story gets the same
// variant. What it told goes into the rotation when it ends. One thread at a time, as the State it writes for.
// The first text (the headline) takes the pick it is given; the next ones an offset of it, so a headline and a body
// with as many variants don't always come together. mix: the first one too (a question, whose headline is told apart).
class Telling {
public:
    Telling(Rotation &r, int year, bool mix = false);
    ~Telling();
    Telling(const Telling &) = delete;
    Telling &operator=(const Telling &) = delete;
    int take(const std::string &list, int count, int wanted); // for the texts themselves

private:
    Rotation &rotation_;
    Telling *outer_;
    bool mix_;
    std::vector<std::pair<std::string, int>> taken_; // this story's
};

// news titles
std::string t_rumour(Lang l);
std::string t_talks(Lang l);
std::string t_official(Lang l);
std::string t_retirement(Lang l);
std::string t_sacking(Lang l);
std::string t_collapse(Lang l);
std::string t_bombshell(Lang l);
std::string t_grid(Lang l, int year);
std::string t_season(Lang l, int year);
std::string t_paddock(Lang l, size_t count);

// headlines that say who and where, in capitals ("OCON TO ALPINE?"); `pick` chooses among phrasings.
// Drivers go by their surname, teams by their name.
std::string h_rumour(Lang l, int pick, const std::string &driver, const std::string &team);
std::string h_talks(Lang l, int pick, const std::string &driver, const std::string &team);
std::string h_signing(Lang l, int pick, const std::string &driver, const std::string &team, bool bombshell);
std::string h_renewal(Lang l, int pick, const std::string &driver, const std::string &team);
std::string h_renewals(Lang l, int count);
std::string h_collapse(Lang l, int pick, const std::string &driver, const std::string &team, bool fake);
std::string h_left(Lang l, const std::string &driver, int pick = 0);
std::string h_retirement(Lang l, int pick, const std::string &driver);
std::string h_sacking(Lang l, int pick, const std::string &driver, const std::string &team);
std::string h_pressure(Lang l, int pick, const std::string &driver);
std::string h_player_interest(Lang l, int pick, const std::string &team);
std::string h_player_renewal(Lang l, int pick, const std::string &team);
std::string h_player_moved(Lang l, int pick, const std::string &team);
std::string player_moved(Lang l, int pick, const std::string &from, const std::string &to);
std::string h_leaving(Lang l, int pick, bool reply); // the press asks him whether he leaves for `to`
std::string q_leaving(Lang l, int pick, const std::string &to, const std::string &team);
std::string a_leaving(Lang l, int i, int pick, const std::string &team);
std::string r_leaving(Lang l, int i, int pick, const std::string &to, const std::string &team);
std::string h_standin(Lang l, int pick, const std::string &in, const std::string &out);
std::string h_standin_return(Lang l, int pick, const std::string &driver, const std::string &team);
std::string h_staff(Lang l, int pick, const std::string &director, const std::string &team);
std::string h_feud(Lang l, int pick, const std::string &a, const std::string &b);
std::string h_feud_exit(Lang l, int pick, const std::string &driver, const std::string &team);
std::string h_clause(Lang l, int pick, const std::string &driver);
// a press question (reply false) or the player's answer (reply true); topic: future, mate, wish, signing
std::string h_press(Lang l, int pick, const std::string &topic, const std::string &about, bool reply);
std::string h_press_silence(Lang l, int pick);
// the player's secret meeting with another team, as the paddock hears of it
std::string h_meeting(Lang l, const std::string &team);
std::string meeting(Lang l, int pick, const std::string &team);

// news bodies; `pick` chooses among phrasings
std::string rumour(Lang l, int pick, const std::string &driver, const std::string &team, const std::string &from);
std::string fake_rumour(Lang l, int pick, const std::string &driver, const std::string &team);
std::string talks(Lang l, int pick, const std::string &driver, const std::string &team);
std::string collapse(Lang l, int pick, const std::string &driver, const std::string &team, bool fake);
std::string signing(Lang l, int pick, const std::string &driver, const std::string &team, const std::string &from,
                    int until, const std::string &kind);
std::string renewal(Lang l, int pick, const std::string &driver, const std::string &team, int until);
std::string renewals_summary(Lang l, const std::string &list);
std::string retirement(Lang l, int pick, const std::string &driver, int age, int seasons);
std::string sacking(Lang l, int pick, const std::string &driver, const std::string &team, const std::string &in);
std::string season_start(Lang l, int year, int newcomers, const std::string &list);
std::string left_grid(Lang l, int pick, const std::string &driver);
// 1.1.5, realistic exits: why a driver retires (a sentence after the retirement story), a retirement nobody saw
// coming, and a driver who leaves F1 for another series ("wec", "indycar", "formula_e")
std::string retirement_reason(Lang l, int pick, const std::string &reason, const std::string &driver,
                              const std::string &team);
std::string h_shock_retirement(Lang l, const std::string &driver);
std::string series_name(Lang l, const std::string &series);
std::string h_away(Lang l, int pick, const std::string &driver, const std::string &series);
std::string away(Lang l, int pick, const std::string &driver, const std::string &series, const std::string &team);

// early-season and player items
std::string t_pressure(Lang l);
std::string t_player(Lang l);
std::string t_preseason(Lang l, int year);
std::string pressure(Lang l, int pick, const std::string &driver, const std::string &team);
std::string player_interest(Lang l, int pick, const std::string &team);
std::string player_renewal(Lang l, int pick, const std::string &team);
std::string preseason(Lang l, int year, int count, const std::string &list);

// outlets: fictional media with a reliability, 0 (tabloid) .. 4 (very reliable)
constexpr int kOutlets = 5;
const char *outlet_name(int i);
int outlet_reliability(int i);           // 1..5
std::string outlet_label(Lang l, int i, int rating); // "The Pit Wall (high reliability)", rating 1..5 as seen now

// quotes from the team (by role, never by name), salaries, stand-ins, the season review
std::string boss_quote(Lang l, int pick, const std::string &driver, const std::string &team, const std::string &kind);
std::string salary_line(Lang l, int pick, float millions);
std::string salary_short(Lang l, float millions);
std::string t_standin(Lang l);
std::string standin(Lang l, int pick, const std::string &out, const std::string &team, const std::string &in,
                    int race);
std::string standin_return(Lang l, int pick, const std::string &out, const std::string &team);
std::string t_review(Lang l, int year);
std::string review(Lang l, const std::string &signing, const std::string &revelation, const std::string &leap,
                   const std::string &retired, int moves, int rookies);

// F2, technical staff, sponsors, exit clauses, feuds, new talents
std::string t_f2(Lang l, int pick, bool final);
std::string f2_leader(Lang l, int pick, const std::string &driver, int age);
std::string f2_champion(Lang l, int pick, const std::string &champion, const std::string &second, const std::string &third);
std::string h_f2(Lang l, int year);
std::string t_staff(Lang l);
std::string staff_move(Lang l, int pick, const std::string &name, const std::string &from, const std::string &to);
std::string staff_hire(Lang l, int pick, const std::string &name, const std::string &team, const std::string &gone);
std::string h_staff(Lang l);
std::string backing_line(Lang l, int pick, float millions);
std::string clause_line(Lang l, int pick, int rank);
std::string t_clause(Lang l);
std::string clause_triggered(Lang l, int pick, const std::string &driver, const std::string &team, int rank);
std::string t_feud(Lang l);
std::string feud(Lang l, int pick, const std::string &a, const std::string &b, const std::string &team);
std::string feud_exit(Lang l, int pick, const std::string &driver, const std::string &team);
std::string t_talents(Lang l, int pick, int year);
std::string talents(Lang l, int pick, const std::string &list);

// the press: questions, answers and what the paddock makes of them
std::string t_press(Lang l);
std::string q_future(Lang l, int pick, const std::string &team);
std::string q_mate(Lang l, int pick, const std::string &mate, const std::string &team);
std::string q_wish(Lang l, int pick, const std::string &team);
std::string q_signing(Lang l, int pick, const std::string &driver, const std::string &team);
std::string a_future(Lang l, int i, int pick, const std::string &team);
std::string a_mate(Lang l, int i, int pick);
std::string a_signing(Lang l, int i, int pick);
std::string a_none(Lang l);
std::string r_future(Lang l, int i, int pick, const std::string &team);
std::string r_mate(Lang l, int i, int pick, const std::string &mate);
std::string r_wish(Lang l, int pick, const std::string &driver);
std::string r_signing(Lang l, int i, int pick, const std::string &driver);
std::string r_silence(Lang l, int pick);

// inbox mails (the game shows them under its own contact)
std::string mail_preview_subject(Lang l, int round);
std::string mail_radar_subject(Lang l);
std::string mail_grid_subject(Lang l, int year);
std::string mail_intro(Lang l);
std::string mail_quiet(Lang l);
std::string mail_sign(Lang l);
std::string mail_letter_subject(Lang l, const std::string &team);
std::string mail_letter(Lang l, int pick, const std::string &player, const std::string &team, const std::string &tp,
                        bool seat_open, int next_year);
std::string mail_rumour_subject(Lang l);
std::string h_mail_about_you(Lang l);
std::string mail_team_subject(Lang l);
std::string h_mail_your_team(Lang l);
std::string mail_season_subject(Lang l, int year);
std::string mail_season(Lang l, int place, int points, int wins, int podiums, float value_from, float value_to,
                        int contract, int year);
std::string h_mail_more(Lang l);
std::string h_negotiations(Lang l);
std::string h_stock(Lang l);
std::string h_up(Lang l);
std::string h_down(Lang l);
std::string h_pressure(Lang l);
std::string h_expiring(Lang l, int year);
std::string h_moves(Lang l, int year);
std::string h_news(Lang l);

// report headings and labels
std::string h_rumours(Lang l);
std::string h_deals(Lang l, int year);
std::string h_contracts(Lang l, int year);
std::string h_grid(Lang l, int year, bool final);
std::string h_history(Lang l);
std::string h_market(Lang l);
std::string none(Lang l);
std::string stage(Lang l, const char *stage);
std::string kind(Lang l, const std::string &kind);
std::string free_seat(Lang l);
std::string unknown_seat(Lang l);

// 1.1.0 phase 3: personality, dominoes, deadline day, strategies, awards, the outlets' record, the scout, numbers
std::string trait_line(Lang l, int pick, const std::string &trait, const std::string &driver);
std::string h_swoop(Lang l, int pick, const std::string &driver, const std::string &team);
std::string h_domino(Lang l, int pick, const std::string &next, const std::string &team);
std::string domino(Lang l, int pick, const std::string &leaver, const std::string &team, const std::string &next,
                   const std::string &next_from);
std::string h_refusal(Lang l, int pick, const std::string &driver, const std::string &team);
std::string refusal(Lang l, int pick, const std::string &driver, const std::string &team, const std::string &from,
                    bool buyout, const std::string &trait);
std::string h_deadline(Lang l, int left);
std::string deadline(Lang l, int pick, int year, int left, int open, const std::string &list);
std::string h_wants_out(Lang l, int pick, const std::string &driver, const std::string &team);
std::string wants_out(Lang l, int pick, const std::string &driver, const std::string &team);
std::string strategy_name(Lang l, const std::string &key);
std::string h_strategy(Lang l, int pick, const std::string &team, const std::string &now);
std::string strategy_switch(Lang l, int pick, const std::string &team, const std::string &was, const std::string &now);
std::string h_awards(Lang l, int year);
std::string award_title(Lang l, const std::string &key);
std::string award_detail(Lang l, const std::string &key, int a, int b, float c);
std::string award_line(Lang l, const std::string &key, const std::string &english); // a saved award's English detail, in l
std::string nationality(Lang l, const std::string &id);    // "new_zealand" as a word; one it doesn't know, in English
std::string series_code(Lang l, const std::string &away); // the series a driver left F1 for, short: "WEC", "FORMULA E"
std::string h_media(Lang l);
std::string media_scorecard(Lang l, const std::string &best, int bh, int bn, int br, const std::string &worst, int wh, int wn,
                            int wr);
std::string h_scout(Lang l, int year);
std::string scout_intro(Lang l, int year);
std::string scout_status(Lang l, const std::string &status);
std::string scout_interest(Lang l, int interest);
std::string h_number(Lang l, const std::string &driver, int number);
std::string number_line(Lang l, const std::string &driver, const std::string &team, int number);

// 1.1.0 phase 5: new press topics (deadline, a rival's bombshell, the player's renewal, last season's awards)
std::string q_deadline(Lang l, int pick, const std::string &team, int left);
std::string a_deadline(Lang l, int i, int pick);
std::string r_deadline(Lang l, int i, const std::string &team);
std::string q_rival(Lang l, int pick, const std::string &driver, const std::string &team);
std::string a_rival(Lang l, int i);
std::string r_rival(Lang l, int i, const std::string &driver);
std::string q_renewal(Lang l, int pick, const std::string &team);
std::string a_renewal(Lang l, int i, int pick, const std::string &team);
std::string r_renewal(Lang l, int i, int pick, const std::string &team);
std::string q_award(Lang l, int pick, const std::string &driver, const std::string &award, int year);
std::string a_award(Lang l, int i);
std::string r_award(Lang l, int i, const std::string &driver);
// sister-team swaps, sponsors, team principals, farewells
std::string h_swap(Lang l, const std::string &up, const std::string &senior);
std::string swap(Lang l, int pick, const std::string &up, const std::string &down, const std::string &senior,
                 const std::string &junior);
const char *sponsor_brand(int pick);
std::string h_sponsor(Lang l, int pick, const std::string &team, bool in);
std::string sponsor(Lang l, int pick, const std::string &team, const std::string &brand, int millions, bool in);
std::string h_principal(Lang l, int pick, const std::string &team);
std::string principal_out(Lang l, int pick, const std::string &old, const std::string &team, const std::string &fresh,
                          const std::string &plan);
std::string h_farewell(Lang l, int pick, const std::string &driver);
std::string farewell(Lang l, int pick, const std::string &driver, int seasons, int starts, int wins, int podiums, int titles);
std::string tribute(Lang l, const std::string &driver, int seasons, int wins); // "Name (12 seasons, 3 wins)"
// the inbox mails' new sections
std::string mail_open_seats(Lang l, const std::string &teams);
std::string h_mail_chains(Lang l);
std::string mail_media(Lang l, const std::string &outlet, int hits, int stories);
std::string h_mail_farewells(Lang l);
// 1.1.0 phase 6: academies and reserves
std::string h_academy(Lang l, const std::string &driver, const std::string &team, int pick = 0);
std::string academy(Lang l, int pick, const std::string &driver, const std::string &team, int age);
std::string h_reserves(Lang l, int year);
std::string reserve_line(Lang l, const std::string &team, const std::string &driver, bool renewed);
// a driver another addon moved up from F2 (F2 Revamp)
std::string h_f2_promotion(Lang l, const std::string &driver, const std::string &team);
std::string f2_promotion(Lang l, const std::string &driver, const std::string &team, int until, const std::string &source);
// 1.1.0, from player reports: a signing the game refused at the new season, and My Team's market
std::string h_deal_off(Lang l, const std::string &driver, const std::string &team);
std::string deal_off(Lang l, const std::string &driver, const std::string &team, const std::string &now_team);
std::string h_observer(Lang l);
std::string observer(Lang l);
// 1.1.3: on track
std::string h_incidents(Lang l, int pick, const std::string &driver, int n);
std::string incidents(Lang l, int pick, const std::string &driver, const std::string &team, int n);
std::string h_reliability(Lang l, int pick, const std::string &team);
std::string reliability(Lang l, int pick, const std::string &team, int n);
std::string h_overtake_king(Lang l, int pick, const std::string &driver);
std::string overtake_king(Lang l, int pick, const std::string &driver, const std::string &team, int n);
// 1.4.0, HOOK boss: the player's principal (text_boss.inl)
std::string h_boss_goal(Lang l, int pick, const std::string &team);
std::string boss_goal_set(Lang l, int pick, const std::string &boss, const std::string &team, int place, const std::string &mate, bool late);
std::string h_boss_half(Lang l, int pick);
std::string boss_half(Lang l, int pick, const std::string &boss, bool on_track);
std::string boss_standing(Lang l, const std::string &team, int now, int goal, bool over);
std::string boss_duel(Lang l, const std::string &mate, int ahead, int behind, bool over);
std::string h_boss_verdict(Lang l, int pick, const std::string &team, int met); // met: 2 all of it, 1 half, 0 none, 3 met by the other car, 4 missed, not his fault
std::string boss_verdict(Lang l, int pick, const std::string &boss, const std::string &team, int met, bool leaving); // leaving: he drives elsewhere next season
std::string h_first_year(Lang l, int pick, const std::string &team, int met); // met: 2 yes, 1 nearly, 0 no
std::string first_year(Lang l, int pick, const std::string &team, int goal, int now, int met);
std::string agreed_goal(Lang l, int goal);
std::string h_new_boss(Lang l, int pick, const std::string &boss);
std::string new_boss(Lang l, int pick, const std::string &boss, const std::string &team, int before);
std::string h_request(Lang l, int pick, const std::string &team, const std::string &state);
std::string request_answer(Lang l, int pick, bool signing, const std::string &state, const std::string &boss, const std::string &team,
                           const std::string &driver);
std::string h_promise(Lang l, int pick, const std::string &team, bool kept);
std::string promise_kept(Lang l, int pick, const std::string &boss, const std::string &team);
std::string promise_broken(Lang l, int pick, bool renew, const std::string &from, const std::string &to, int round);
std::string trust_line(Lang l, const std::string &why, const std::string &about, int n);
std::string goal_line(Lang l, int place, const std::string &mate);
std::string request_line(Lang l, bool signing, const std::string &state, const std::string &driver);
std::string promise_line(Lang l, const std::string &kind, const std::string &state, const std::string &team);
// HOOK growth: 1.4.0, how Silly Season's own drivers turn out
std::string h_leap(Lang l, int pick, const std::string &driver);
std::string leap(Lang l, int pick, const std::string &driver, const std::string &team, int age);
std::string h_stall(Lang l, int pick, const std::string &driver);
std::string stall(Lang l, int pick, const std::string &driver, const std::string &team, int age);
std::string h_moves_on(Lang l, int pick, const std::string &driver);
std::string moves_on(Lang l, int pick, const std::string &driver, const std::string &team, int age, int seasons);
std::string h_first_title(Lang l, int pick, const std::string &driver);
std::string first_title(Lang l, int pick, const std::string &driver, const std::string &team, int age, int wins);
// 1.4.0: the player's offers (text_offers.inl) HOOK offers
std::string h_offer(Lang l, int pick, const std::string &team, bool own);
std::string offer(Lang l, int pick, const std::string &team, const std::string &role, const std::string &mate, int goal, int races, bool own);
std::string h_offer_answer(Lang l, int pick, const std::string &team, const std::string &result);
std::string offer_answer(Lang l, int pick, const std::string &team, const std::string &result, const std::string &ask, const std::string &role, int goal, int races);
// 1.4.2: signings by hand (text_manual.inl)
std::string h_torn_up(Lang l, int pick, const std::string &driver, const std::string &team, bool by_team);
std::string torn_up(Lang l, int pick, const std::string &driver, const std::string &team, bool by_team, bool stayed); // stayed: he had renewed there
std::string h_shown_out(Lang l, int pick, const std::string &driver, const std::string &team);
std::string shown_out(Lang l, int pick, const std::string &driver, const std::string &team);
std::string h_pick_off(Lang l, const std::string &team);
std::string pick_off(Lang l, int pick, const std::string &driver, const std::string &team);
// 1.4.3: two drivers change places, and a longer contract taken back
std::string h_trade(Lang l, int pick, const std::string &driver, const std::string &other);
std::string trade(Lang l, int pick, const std::string &driver, const std::string &team, const std::string &other, const std::string &back);
std::string h_trade_talk(Lang l, int pick, const std::string &driver, const std::string &other);
std::string trade_talk(Lang l, int pick, const std::string &driver, const std::string &team, const std::string &other, const std::string &back);
std::string h_renewal_off(Lang l, const std::string &driver, const std::string &team);
std::string renewal_off(Lang l, int pick, const std::string &driver, const std::string &team, int until);
// 1.4.5: he had said that he stopped, and goes on; and he stops after all
std::string h_goes_on(Lang l, int pick, const std::string &driver);
std::string goes_on(Lang l, int pick, const std::string &driver, const std::string &team, int until);
std::string wants_on(Lang l, const std::string &driver); // without a seat yet
std::string h_stops_after_all(Lang l, int pick, const std::string &driver);
std::string stops_after_all(Lang l, int pick, const std::string &driver);
// 1.4.2: his agent and the yearbook (text_agent.inl)
std::string h_agent_close(Lang l, int pick, const std::string &team);
std::string agent_close(Lang l, int pick, const std::string &agent, const std::string &team);
std::string h_agent_warn(Lang l, int pick, const std::string &team);
std::string agent_warn(Lang l, int pick, const std::string &agent, const std::string &team);
std::string h_agent_leak(Lang l, int pick, const std::string &team);
std::string agent_leak(Lang l, int pick, const std::string &team);
std::string h_agent_caught(Lang l, int pick, const std::string &team);
std::string agent_caught(Lang l, int pick, const std::string &team);
std::pair<std::string, std::string> agent_line(Lang l, const std::string &kind, const std::string &team); // a title, and what came of it
std::string book_moment(Lang l, const std::string &kind, const std::string &who, const std::string &team, int value);
std::string h_offer_last(Lang l, int pick, const std::string &team);
std::string offer_last(Lang l, int pick, const std::string &team);
std::string h_offer_accepted(Lang l, int pick, const std::string &team, bool own);
std::string offer_accepted(Lang l, int pick, const std::string &team, bool own, bool listed);
std::string h_offer_declined(Lang l, int pick, const std::string &team);
std::string offer_declined(Lang l, int pick, const std::string &team, bool own);
std::string h_offer_expired(Lang l, int pick, const std::string &team);
std::string offer_expired(Lang l, int pick, const std::string &team, bool own);
std::string h_offer_gone(Lang l, int pick, const std::string &team);
std::string offer_gone(Lang l, int pick, const std::string &team, bool agreed);
std::string h_no_renewal(Lang l, int pick, const std::string &team);
std::string no_renewal(Lang l, int pick, const std::string &team);
std::string h_offer_used(Lang l, int pick, const std::string &team, bool good);
std::string offer_used(Lang l, int pick, const std::string &own, const std::string &rival, bool fresh, bool same, const std::string &role, const std::string &mate, int goal, int races);
std::string offer_used_badly(Lang l, int pick, const std::string &own, const std::string &rival);
std::string h_offer_signed(Lang l, int pick, const std::string &team);
std::string offer_signed(Lang l, int pick, const std::string &team, bool own);
std::string h_offer_elsewhere(Lang l, int pick, const std::string &waiting);
std::string offer_elsewhere(Lang l, int pick, const std::string &waiting, const std::string &team);
std::string h_deal_kept(Lang l, int pick, const std::string &team);
std::string deal_kept(Lang l, int pick, const std::string &team, bool own, int goal);
std::string h_deal_not_closed(Lang l, int pick, const std::string &team, bool blamed);
std::string deal_not_closed(Lang l, int pick, const std::string &team, const std::string &own, bool blamed);
std::string h_deal_surprise(Lang l, int pick, const std::string &now);
std::string deal_surprise(Lang l, int pick, const std::string &waiting, const std::string &now, bool blamed);

// 1.4.0: what the paddock remembers (text_memory.inl). HOOK memory
std::string h_back_again(Lang l, int pick, const std::string &driver, const std::string &team);
std::string back_again(Lang l, int pick, const std::string &driver, const std::string &team, int year, bool sacked);
std::string h_beats_old(Lang l, int pick, const std::string &driver, const std::string &old_team, bool win, bool you);
std::string beats_old(Lang l, int pick, const std::string &driver, const std::string &old_team, const std::string &team, bool win,
                      bool you);
std::string h_rivals_mates(Lang l, int pick, const std::string &a, const std::string &b, const std::string &team, bool you);
std::string rivals_mates(Lang l, int pick, const std::string &a, const std::string &b, const std::string &team, bool again, bool you);
std::string h_year_after(Lang l, int pick, const std::string &driver, const std::string &team);
std::string year_after(Lang l, int pick, const std::string &driver, const std::string &team, const std::string &now);
std::string h_unwanted(Lang l, int pick, const std::string &driver, const std::string &team);
std::string unwanted(Lang l, int pick, const std::string &driver, const std::string &team, int year, const std::string &now);
std::string h_first_title(Lang l, int pick, const std::string &driver, bool you);
std::string first_title(Lang l, int pick, const std::string &driver, int place, bool you);
std::string h_missing(Lang l, int pick, const std::string &driver);
std::string missing(Lang l, int pick, const std::string &driver, const std::string &team, bool elsewhere);
std::string milestone_title(Lang l, const std::string &kind, const std::string &team, const std::string &other, bool other_you);
std::string milestone_line(Lang l, const std::string &kind, const std::string &team, int round, bool standin);
std::string h_clash(Lang l, int pick, const std::string &a, const std::string &b, bool you);
std::string clash(Lang l, int pick, const std::string &a, const std::string &b, bool you);
std::string h_seat_taken(Lang l, int pick, const std::string &out, const std::string &in, const std::string &team, bool you);
std::string seat_taken(Lang l, int pick, const std::string &out, const std::string &in, const std::string &team, bool you);
std::string h_no_way_back(Lang l, int pick, const std::string &a, const std::string &b, bool you);
std::string no_way_back(Lang l, int pick, const std::string &a, const std::string &b, bool you);
std::string h_peace(Lang l, int pick, const std::string &a, const std::string &b, bool you);
std::string peace(Lang l, int pick, const std::string &a, const std::string &b, bool you);
std::string rivalry_line(Lang l, const std::string &a, const std::string &b, const std::string &cause, int level, bool you);
std::string h_promise(Lang l, int pick, bool reply);
std::string q_promise(Lang l, int pick, bool renew, const std::string &team);
std::string a_promise(Lang l, int i, int pick, bool renew);
std::string r_promise(Lang l, int i, int pick, const std::string &team);

} // namespace ss::text
