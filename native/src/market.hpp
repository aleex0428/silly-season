// Silly Season: the driver market engine.
//
// Plain C++ with no game calls, so tests run it on the host for whole careers. The plugin (plugin.cpp)
// feeds it what the game shows (the real grid, ratings, race results, the round) and applies the seat
// changes it returns through the core's career operations.
#pragma once
#include <array>
#include <cstdint>
#include <map>
#include <optional>
#include <set>
#include <string>
#include <vector>

#include <swofty/json.hpp>

#include "player.hpp"
#include "text.hpp"

namespace ss {

using swofty::json::Value;

// ---------------------------------------------------------------------------------------------------
// Settings (the addon's options)

enum class Intensity { realistic, lively, chaos };
enum class Rumours { off, few, normal, many };
enum class NewsFilter { all, official, none };

struct Settings {
    Intensity intensity = Intensity::realistic;
    Rumours rumours = Rumours::normal;
    NewsFilter news = NewsFilter::all;
    bool midseason = true;          // mid-season sackings and replacements
    bool protect_teammate = false;  // the player's team-mate keeps his seat
    bool legends = false;           // icons (Senna, Schumacher...) can be signed
    bool esports = true;            // 1.3.3: the game's esports drivers (Opmeer, Leigh...) are free agents
    bool progression = false;       // young drivers grow, veterans fade (writes ratings)
    bool standins = true;           // a driver can miss a race (illness, injury) and a reserve steps in
    bool talents = true;            // new young drivers appear every season (renamed fictional reserves)
    bool press = true;              // the press asks the player about the market
    bool personality = true;        // drivers' characters (ambition, loyalty, money) shape their choices
    bool strategies = true;         // each team follows a plan (title push, rebuild...)
    bool deadline = true;           // deadline day: the last two races, deals close fast
    bool living = true;             // 1.1.0 phase 5: sister-team swaps, budgets and sponsors, team principals
    bool academies = true;          // 1.1.0 phase 6: reserve drivers, academies that sign and promote, partner teams
    bool on_track = true;           // 1.1.3: overtakes, incidents and mechanical failures (game telemetry) move the market
    // 1.4.0: off, that part of the market is as in 1.3.2
    bool offers = true;             // teams make the player offers, and his own team wants to renew him or not
    bool boss = true;               // his team principal's trust, goals and answers
    bool talent_growth = true;      // Silly Season's own drivers get better (and worse) once they race in F1
    // 1.4.2: off, that part doesn't exist
    bool manual = true;             // the player can say who takes a seat next season
    bool agent = true;              // his agent
    bool yearbook = true;           // the season in one picture
    // 1.4.0: what the plugin knows of the career, not options the player sees HOOK offers
    bool any_team = false;          // Any Team Transfers is on: the game's contract menu lists every team
    bool follows_real = false;      // a Progressive career that follows the real driver: no offers, and no grudges, ever
    bool grid_known = true;         // this visit's read of the game's grid was good: his team is the one he has
    std::string lang = "en";        // "en" or "es"
};

Intensity intensity_of(std::string_view s);
Rumours rumours_of(std::string_view s);
NewsFilter news_of(std::string_view s);

// ---------------------------------------------------------------------------------------------------
// The model

struct Driver {
    std::string id;       // the game's driver label: "lando_norris"
    std::string name;     // "Lando Norris"
    std::string nat;
    std::string kind;     // f1, reserve, f2, pool, legend
    std::string academy;  // junior family ("redbull") or empty
    std::string reserve_of; // the team whose reserve driver he is, or empty
    float salary = 0;     // estimated salary, millions a season
    std::string initials; // the game's three letters (timing screens)
    bool female = false;
    std::vector<std::string> name_keys; // the game's first and last name keys, when only he uses them
    std::string alias_first, alias_last; // a new talent's invented name (written over name_keys)
    bool regen = false;   // a new talent made by Silly Season
    float backing = 0;    // sponsor money he brings, millions a season
    int clause_rank = 0;  // exit clause: he may leave if his team finishes below this place (0: none)
    bool wants_out = false; // clause triggered or a feud: he leaves at the season's end if he can
    int f2_pos = 0;       // this season's F2 position (0: not in F2)
    std::vector<std::string> feuds; // drivers he won't share a garage with
    int born = 2000;
    int stat = 0;         // the game's stat id
    int seasons = 0;      // F1 seasons completed
    float pace = 70, racecraft = 70, awareness = 70, experience = 50;
    float pace_peak = 70, racecraft_peak = 70, awareness_peak = 70, experience_peak = 70;
    // 1.1.0: what the game shows for him in this career (read at Team HQ): its overall rating, with the perks,
    // specialists and car the game counts in, and his focus, a statistic the market doesn't model. 0: not read
    float game_overall = 0, focus = 0;
    // 1.1.3: for a driver the game doesn't rate, how far the game's ratings sit above the market's model on average
    // (calibrate_ratings), so every driver is on the game's scale
    float rating_shift = 0;
    // 1.1.3: this season on track, from the game's telemetry (races only; zero without UDP telemetry): passes made
    // and suffered, incidents he was involved in, retirements with a mechanical failure, and the round of his last
    float s_overtakes = 0, s_overtaken = 0, s_incidents = 0, s_failures = 0;
    int failed_round = 0;
    int s_track_rounds = 0; // 1.1.3: races he ran this season that came with the game's telemetry (0: no data yet)
    // 1.1.5, realistic exits: the last season he held a race seat (0: never, or unknown in an older save), where he
    // races now off the F1 grid ("wec", "indycar", "formula_e"; empty: nowhere), and why he retired ("age", "top",
    // "no_car", "no_seat", "quiet"; empty: not retired, or before 1.1.5)
    int last_raced = 0;
    std::string away;
    std::string exit_reason;

    // career state
    std::string team;     // team label while on the grid, else empty
    int seat = -1;        // 0 or 1 on the grid
    int contract = 0;     // last season of the contract (inclusive), 0 = none
    float form = 0;       // -1 (awful) .. +1 (on fire)
    int points = 0;       // this season
    int starts = 0;       // this season, races with a result
    bool retiring = false;     // decided this season
    bool retired = false;      // left F1 for good
    bool released = false;     // sacked or bought out this season, now free
    bool ratings_seen = false; // the game reported this driver's career ratings
    bool pressured = false;    // "under pressure" was reported this season
    float last_value = 0;      // market value at the last round, for the driver stock
    float trend = 0;           // value change over the last round

    // personality, 0..1, drawn once per career (-1 until drawn): ambition wants a fast car, loyalty stays put,
    // money follows the budget
    float ambition = -1, loyalty = -1, money = -1;
    int wins = 0, podiums = 0;  // this season
    float value_start = 0;      // market value at the season's first race (the most improved award)
    int number = 0;             // racing number Silly Season gave a new talent (0: none given)
    int number_tries = 0;       // numbers the game refused
    std::string home;           // the only team he races for (Konnersport's drivers); empty: any
    std::vector<float> values;      // market value after each round of this season (index round - 1; 0: no value)
    std::vector<float> values_last; // the same for last season

    // 1.1.0 phase 5: his career in this market (seasons before this one; this season's are added when shown)
    int c_starts = 0, c_wins = 0, c_podiums = 0, c_points = 0, titles = 0;
    // this season, race by race (index round - 1): his position (0 not raced, -1 not classified) and his team
    std::vector<int> race_pos;
    std::vector<std::string> race_team;

    // 1.4.0
    int arc = 0; // how a driver of Silly Season's develops: 1 early, 2 steady, 3 late, 4 never makes it; 0: not drawn
    std::vector<Milestone> milestones; // what the paddock remembers of him, oldest first (kMilestones)

    float overall() const;
    float potential() const;
    int age(int year) const { return year - born; }
};

struct Team {
    std::string id;       // "mclaren_26"
    std::string name;     // "McLaren"
    std::string code;     // "MCL"
    std::string family;   // "mclaren", "redbull" (Red Bull and Racing Bulls share it)
    int stat = 0;
    float prestige = 70;    // how attractive the brand is
    float performance = 70; // how good the car is (drifts each season)
    float patience = 0.5f;  // 0 = sacks quickly, 1 = very patient
    bool junior = false;    // a family's second team (Racing Bulls): brings on young drivers
    uint32_t colour = 0x808080; // 0xRRGGBB
    float budget = 100;     // money for drivers; poor teams like drivers with sponsors
    std::string td_name;    // technical director (invented)
    float td_rating = 70;   // how good he is: moves the car's level each winter
    std::array<std::string, 2> seats;
    int points = 0;         // this season
    std::string strategy = "contend"; // title, contend, rebuild, youth, survival
    bool optional = false;  // a team only some careers have (Konnersport): planned once seen on the grid
    bool active = true;     // an optional team the game shows
    // 1.1.0 phase 5: the team principal (invented) and the money
    std::string tp_name;
    int tp_since = 0;       // the season he took over
    bool tp_new = false;
    float budget_start = 0; // the budget at the season's start (its trend this season)
    // 1.1.0 phase 6: the reserve driver Silly Season's market gives the team (first in line for a stand-in). A second
    // team (Racing Bulls) and a partner team (Haas) share their senior team's.
    std::string reserve;
    int reserve_until = 0;  // his deal's last season

    float attraction() const { return 0.55f * performance + 0.45f * prestige; }
};

enum class Stage { rumour, talks, agreed, official, collapsed };
const char *stage_name(Stage s);

// A deal for next season: a renewal, a transfer, a promotion or a comeback.
struct Deal {
    std::string driver;
    std::string team;
    std::string kind;     // renewal, transfer, promotion, comeback
    int year = 0;         // the season it starts
    int until = 0;        // last season of the new contract
    Stage stage = Stage::rumour;
    bool fake = false;    // a rumour with nothing behind it
    int opened = 0;       // round it surfaced
    int source = -1;      // the outlet that reported it (text::outlet), -1: none
    int clause = 0;       // exit clause of the new contract: the team must finish in this top (0: none)
    int id = 0;           // increasing, never reused
    int chain = 0;        // the deal whose move opened this seat (the domino), 0: none
    std::string waits;    // the driver whose exit must be official before this deal can be
    bool scored = false;  // its outlet's record took the outcome (it came true or fell through)
    bool operator==(const Deal &) const = default;
};

// 1.4.5: a driver told to stop at the end of the season, or talked out of stopping (exits.inl)
struct Exit {
    std::string driver, team;
    int year = 0;
    bool hand = false;            // it was the player's word that he stops; else he had announced it himself, and he is talked round
    bool told = false;            // the paddock knows it
    bool back = false;            // hand and told, and he goes on after all: it is told at the next race
    bool heard = false;           // and it has been
    std::string reason;           // why he was stopping
    // what he had when he was told to stop, for a change of mind before anybody knows
    std::vector<Deal> deals;
    std::vector<Renewal> shelved; // one at most
    std::vector<Pick> seat;       // one at most
    bool operator==(const Exit &) const = default;
};

struct NewsItem {
    int id = 0;           // increasing, never reused
    int year = 0, round = 0;
    std::string kind;     // rumour, talks, official, retirement, sacking, collapse, grid, summary, pressure,
                          // player, preseason
    std::string title, body;          // in the language shown now (localize)
    // 1.2.6: *_es hold the local text, written in `lang` when the story was made (as before, Spanish by default);
    // saves from before 1.2.6 have no tag: Spanish
    std::string title_en, body_en, title_es, body_es;
    std::string lang = "es";
    bool official = false;
    bool shown = false;
    // what the story is about, for stacking the updates of one story and for the signing card
    std::string driver, from, to; // driver id, team ids
    int until = 0;                // a signing's last contract season
    bool big = false;             // a bombshell signing (a star to a car at least as good)
    std::string topic;            // 1.4.0: what a story of the player's offers or his boss tells ("offer", "boss_no"...)
};

struct Move {
    int year = 0, round = 0;
    std::string driver, from, to;
    std::string kind;     // transfer, renewal, promotion, comeback, retirement, sacked, replaced, left
};

// A seat change for the plugin to apply in the game, in order.
struct SeatChange {
    std::string team;
    int seat = 0;
    std::string driver;
    std::string reason;
};

struct RatingChange {
    std::string driver;
    float experience, racecraft, awareness, pace;
};

struct State {
    int schema = 1;
    // 1.1.3 (15 Nov): goes up by one with every save written: of two copies of one career (the career data and the
    // storage), the higher is the newer. 0: a save from before 1.1.3, taken as before.
    uint64_t revision = 0;
    std::string group;      // career data group: f1_career_2026
    std::string career;     // the core's career id
    int year = 2026;
    int season_index = 0;
    int round = 0;          // last completed round
    int rounds = 24;
    int round_base = 0;     // rounds of this season raced before the market met the career (no results for them)
    int results_read = 0;   // rounds of this season whose real results the market has taken from the game
    // 1.1.3: a fingerprint of each round of results the market took (index round - 1; its winner, runner-up and
    // classified cars), so a shorter standings table is told apart from another career's
    std::vector<uint32_t> result_keys;
    // 1.1.3: standings the market found before this career raced (another championship's: F2 Revamp's F1 table),
    // by their fingerprints: left out of the results and of the round count while the game still shows them
    std::vector<uint32_t> foreign_keys;
    // 1.1.3 (15 Nov): how result_keys and foreign_keys were made. 1: the winner, runner-up and classified count; 2: the
    // whole classification (two races can share a winner and a runner-up). A save of scheme 1 is moved to 2 once its
    // keys are checked against the standings.
    int key_scheme = 2;
    // 1.1.3 (15 Nov): each round of each season, once counted, and how: by season index, one character a round
    // (index round - 1): 's' simulated by the market, 't' taken from the game's standings, 'k' the standings came
    // after the market had simulated it (the simulated count stays), '-' not counted. A round is counted once.
    std::map<int, std::string> counted;
    char counted_as(int round) const;           // for this season ('-' when not counted)
    void count_round(int round, char how);      // for this season
    // the game's results waiting for their round in complete_round (round -> driver ids and positions): each round's
    // results go in before that round's market decisions. Not saved.
    std::map<int, std::vector<std::pair<std::string, int>>> incoming;
    // 1.2.6: the wordings the stories and the press took this season, so the next one of a kind comes out in other words
    // (add_news). Texts only: no decision of the market reads it.
    text::Rotation variants;
    // 1.1.3: the new season's seat writes, from the news to the game's rows: announced (the market's plan), requested
    // (the game said ok) and confirmed (a later read of the rows shows the driver in that team's seat)
    struct SeatCheck {
        std::string team, driver;
        int seat = 0;
        int year = 0;
        int state = 0; // 0 announced, 1 requested, 2 confirmed
        // 1.1.3 (15 Nov): reads of the rows that didn't show a requested seat yet (the game can be slow to show it):
        // taken back after two
        int misses = 0;
        // the driver's deal before the market's plan, given back if the game never takes the move
        std::string prev_team;
        int prev_contract = 0;
        float prev_salary = 0;
        bool have_prev = false;
    };
    std::vector<SeatCheck> seat_checks;
    std::string winter_grid_before;
    std::vector<SeatChange> winter_moves;
    int track_rounds = 0;   // 1.1.3: rounds of this season whose race came with the game's telemetry
    uint32_t last_meeting = 0; // the player's last secret meeting reported (the game's id)
    uint64_t seed = 1;
    uint64_t rng = 1;
    std::string player;     // the player's driver label, if known
    std::string player_team;
    // Konnersport and APXGP race in one slot of the game, and a career has one of them: which, once its drivers said it.
    // slot_mended: 1.4.0 and before took this career's APXGP for Konnersport; the other team's drivers stay on the market
    std::string slot_team;
    bool slot_mended = false;
    std::string player_name; // how texts name the player ("Tú", "You"); set by the plugin, not saved
    std::string view_lang = "en";  // the language news and press are shown in (localize); not saved
    // 1.2.6: the language stories are written in besides English (their *_es texts): the table text::lang_of finds
    // for it, English text when there is none; set by the plugin, not saved
    std::string local_lang = "es";
    int legacy_news = 0;     // news items from_json dropped (an old save's texts, maybe not in English); not saved

    std::map<std::string, Driver> drivers;
    std::vector<Team> teams;          // in the game's order
    std::vector<Deal> deals;          // for next season
    std::vector<NewsItem> news;
    std::vector<Move> history;
    std::vector<SeatChange> pending;  // seat changes for the plugin

    // a driver missing one race: `in` drives `race`, then `out` gets the seat back. The model keeps
    // `out` in the seat throughout.
    struct Standin {
        std::string out, in, team;
        int seat = 0;
        int race = 0;
        // 1.2.2: 1 once the game's rows showed `in` in the seat; 0 while the game may still be slow to show it (F2
        // Revamp, players' reports): the stand-in waits for a read of the seat instead of being called off at once
        int shown = 0;
    };
    std::vector<Standin> standins;

    // the press: one question for the player at a time
    struct Press {
        int id = 0;
        std::string topic;    // future, mate, wish, signing
        std::string subject;  // the driver it is about
        std::string question;              // shown text (localize)
        std::vector<std::string> answers;  // shown text
        std::string question_en, question_es;
        std::vector<std::string> answers_en, answers_es;
        std::string lang = "es";           // 1.2.6: the language of the *_es texts (as NewsItem::lang)
        std::vector<std::string> options;  // per answer: what it means (driver ids for "wish")
        int asked = 0;        // round
    };
    std::optional<Press> press;
    int next_press_id = 1;
    int player_loyalty = 0;      // -2 (wants out) .. +2 (committed), from the player's answers
    std::string teammate_wish;   // the driver the player asked for
    // drivers the market leaves alone: the team-mate in the player's own My Team team, whom the game
    // shows outside every team the market knows. Set from the game's grid at each Team HQ; not saved.
    std::set<std::string> protected_ids;

    // History mode: a career whose line-ups follow the real seasons (Progressive Career on the Swofty Seasons).
    // The market doesn't plan next season's grid: the real one is told through the season, move by move.
    bool real = false;
    // 1.3.0: Progressive's "Single season": the same real year every season, and the game moves the drivers. Never `real`:
    // the market observes, as in My Team
    bool single = false;
    struct RealMove {
        std::string driver, from, to, kind; // transfer, promotion, comeback, retirement, left
        int until = 0;                      // the new contract's last season, from the data
        int rumour_at = 0, talks_at = 0, official_at = 0;
        int done = 0;                       // 1 rumoured, 2 talks, 3 official
    };
    std::vector<RealMove> real_moves;
    struct RealChange { // a mid-season stand-in or swap of the real season, told before its race
        std::string team, out, in, kind;
        int seat = 0, round = 0, until = 0;
        bool told = false;
    };
    std::vector<RealChange> real_changes;
    std::map<std::string, std::array<std::string, 2>> real_next; // next season's real grid
    // left alone by the market: protected, or a driver whose only team isn't in this career
    bool shielded(const std::string &id) const;

    std::vector<std::string> f2_table; // this season's F2 order, best first
    int f2_reported = 0;         // 1: mid-season leader reported, 2: champion reported
    int talents_year = 0;
    bool staff_done = false;     // this season's technical market happened

    bool retirements_drawn = false;   // this season
    int midseason_moves = 0;          // this season
    bool midseason_done = false;
    bool finalised = false;           // next season's grid is final
    std::map<std::string, std::array<std::string, 2>> next_grid;

    int next_deal_id = 1;
    // the outlets' record: a hidden accuracy that drifts each winter, and the stories that came true or didn't
    struct Outlet {
        float accuracy = 0.5f;
        int hits = 0, misses = 0;               // all seasons
        int season_hits = 0, season_misses = 0; // this season
    };
    std::vector<Outlet> outlets;      // one per text::outlet, made at init and load
    // the season awards, newest last
    struct Award {
        int year = 0;
        std::string key;  // champion, constructors, rookie, overachiever, improved
        std::string who;  // driver or team id
        std::string name; // as shown that year
        std::string line; // the detail ("412 pts, 9 wins")
    };
    std::vector<Award> awards;
    std::set<std::string> refusals_told; // "driver|team" refusals already told this season
    bool strategy_reviewed = false;   // this season's mid-season look at the teams' strategies
    bool ambition_checked = false;    // this season's look at ambitious drivers stuck in slow cars
    bool deadline_told = false;       // this season's deadline day was announced
    int scout_told = 0;               // scout reports this season (My Team)
    int reveal_year = 0;              // the season whose final grid the player has seen revealed (F7)
    std::string own_mate;             // My Team: the player's team-mate in his own team; set by the plugin, not saved

    // 1.1.0 phase 5
    // the drivers the game takes for a race seat now (race drivers and free agents; not reserves, not drivers without a
    // single career row). Set by the plugin from the career's rows at each Team HQ; not saved. Empty and unknown: anyone.
    bool game_rows_known = false;
    std::set<std::string> game_seatable;
    bool seatable(const std::string &id) const { return !game_rows_known || game_seatable.count(id) > 0; }
    // a mid-season change the game must still confirm: undone when it refuses it
    struct Change {
        std::string kind;            // sacking, swap
        std::string team, other;     // the team, and for a swap the sister team
        int seat = 0, other_seat = 0;
        std::string out, in;         // sacking: the driver out and the one in; swap: senior's driver out, junior's in
        int out_contract = 0, in_contract = 0;
        int news = 0;                // the news item that told it
        int round = 0;
        std::vector<std::pair<int, int>> deals; // deals it called off: id, their stage before
    };
    std::vector<Change> changes;     // this season's, newest last
    int team_comfort = 0;            // -2..+2: how happy the player's team is with him (the press)
    bool push_signing = false;       // the player asked his team for reinforcements (this season)
    int sponsor_news = 0;            // sponsor stories this season
    int principals_out = 0;          // team principals sacked this season
    int farewells_year = 0;          // the season whose farewells were told
    // signings another addon made in the game (F2 Revamp's promotions from F2): the market treats them as its own
    struct Outside {
        std::string driver, team, source;
        int until = 0;               // the contract's last season
        int year = 0;                // the season it was signed in
        bool told = false;           // the driver was seen in that team's car: contract set, news and move told
    };
    std::vector<Outside> outside;
    // 1.1.0 phase 6
    int academy_year = 0;            // the season the academies last signed young drivers
    int reserves_year = 0;           // the season whose reserves were signed (for the next one)
    // the overlays the player has seen, once a season each
    int awards_shown = 0;            // the awards ceremony of this season
    // 1.1.3, on track: the season whose best overtaker was told; incident (3, 5) and reliability stories told
    int overtakes_told = 0;
    std::set<std::string> track_told;
    int cover_shown = 0;             // the cover of this season
    // 1.1.0, from player reports: a career whose race seats only the game can change (My Team: the core can't write
    // seats there). The market tells rumours and talks, never signs or sacks anyone itself, and reports as official
    // the moves the game makes (observe_grid).
    bool observer = false;

    // 1.2.2: the teams the player follows from Your Future (3 at most), and each team's interest in him at the last
    // two GPs: `interest_now` was taken at round `interest_round`, `interest_prev` at the GP before it
    std::vector<std::string> followed;
    std::map<std::string, int> interest_now, interest_prev;
    int interest_round = -1, interest_year = 0;

    int next_news_id = 1;
    int seen_news = 0;                // the player has read up to this id (menu, panel)
    int banner_news = 0;              // the overlay banner has shown up to this id
    int preview_year = 0;             // the season preview was written for this year

    // 1.3.0: the bell: what the player has read, one by one. The market never looks at it: whether a story could have
    // been seen (and can't be taken back any more) is still seen_news and NewsItem::shown.
    struct Notices {
        int read_to = -1;       // the news up to this id are read, the later ones aren't; -1: a save from before (seen_news)
        std::set<int> flipped;  // but these, the other way round
        // what isn't a story of the market: a team that starts or stops wanting him
        struct Own {
            int id = 0; // below 0: never a news item's
            int year = 0, round = 0;
            std::string kind, team; // keen, cooled
            int value = 0;          // its interest then
            bool read = false;
        };
        std::vector<Own> own;
        int next_own = 1;
        int before = 0; // the race whose "before" report was shown: season * 100 + round
    };
    Notices notices;

    // the texts of the game's inbox mails (lng keys the plugin overrides)
    struct Mail {
        std::string subject, body;
    };
    Mail mail_preview, mail_radar, mail_grid;
    std::map<std::string, int> letters;

    // 1.4.0
    PlayerCareer me;                      // the player's offers, boss, requests and promises
    std::vector<Rivalry> rivalries;
    std::vector<Yearbook> books;          // 1.4.2: the seasons, the oldest first
    int book_shown = 0;                   // the season whose yearbook came on screen
    std::vector<Pick> picks;              // 1.4.2: next season's seats given by hand
    std::vector<Renewal> renewals;        // 1.4.3: contracts made longer by hand, until they end
    std::vector<Exit> exits;              // 1.4.5: this season's, who stops or goes on by hand
    std::map<std::string, int> recalled;  // "what|who" -> the last season its story was told

    Team *team(std::string_view id);
    const Team *team(std::string_view id) const;
    Driver *driver(std::string_view id);
    const Driver *driver(std::string_view id) const;
    void drop_lost_deals(); // the deals of drivers who aren't in the career any more
    bool locked(const Team &t, int seat, const Settings &s) const;
    // 1.4.0: the offer of another team the player accepted for next season; nullptr: none
    const Offer *player_deal() const;
    // locked, for next season's plan: with that deal, his team's seats are open, his team-mate's protection included
    bool held(const Team &t, int seat, const Settings &s) const { return locked(t, seat, s) && !(t.id == player_team && player_deal()); }
};

// ---------------------------------------------------------------------------------------------------
// Tuning (16 Dec): the numbers that move signings, retirements, values and appeal, in one place. The addon always
// uses these defaults (it reads no file); tools/balance_lab.py --tuning changes them in its own runs only, to try a
// balance change before touching the code. Each field keeps the exact type of the literal it replaced, so the
// defaults give the very same results as before.
#define SS_HAS_TUNING 1
struct Tuning {
    float value_form = 4.0f;                 // a driver's value: overall + this x form (-1..+1)
    int retire_from_age = 34;                // no age retirement before this age
    // 1.2.5 (tools/ajuste_ss.py, 16 Dec): retirement x1.25, poaching x1.25, a driver weighs the car and the money a
    // little less and his own team more: turnover nearer the real F1's, fewer absurd stories
    std::array<double, 12> retire_by_age = {0.0625, 0.125, 0.2, 0.2875, 0.375, 0.45, 0.525, 0.6, 0.675, 0.75, 0.8125, 0.875};
    float retire_weak_below = 76;            // an overall under this retires more often...
    double retire_weak_mult = 1.5;           // ...by this much
    float retire_strong_above = 88;          // an overall above this retires less often...
    double retire_strong_mult = 0.6;         // ...by this much
    double retire_contracted_mult = 0.25;    // a contract beyond this season: retirement chance times this
    double retire_chaos_mult = 1.3;          // Chaos intensity: retirement chance times this
    double retire_max = 0.9;                 // the most a retirement chance can be
    double retire_no_car = 0.09;             // a veteran in a car that can't win, out of contract: added chance
    std::array<double, 3> noise_sigma = {2.5, 4.5, 8.0};  // realistic, lively, chaos: noise in a team's choice
    std::array<double, 3> poach_chance = {0.375, 0.5625, 0.8125}; // realistic, lively, chaos: a rival poaches a target
    std::array<int, 3> midseason_cap = {2, 3, 4};          // realistic, lively, chaos: mid-season changes a season
    float appeal_car_base = 0.35f;           // a team's appeal to a driver: weight of the car...
    float appeal_car_ambition = 0.3f;        // ...plus this x his ambition
    float appeal_brand = 0.3f;               // weight of the brand
    float appeal_money_base = 0.075f;         // weight of the money...
    float appeal_money_greed = 0.35f;        // ...plus this x his love of money
    float appeal_home = 15.0f;               // his own team: + this x his loyalty
    float appeal_academy = 6.0f;             // the family that raised him: + this x his loyalty
    float appeal_junior_step_back = 6.0f;    // a second team, for an established driver: - this x his ambition
};
Tuning &tuning();
// The lab's only way in: sets the fields named in overrides ({"field": value}; keys starting with "_" are notes) and
// gives back the names it doesn't know. Never called by the addon.
std::vector<std::string> set_tuning(const Value &overrides);
// Every field with its value, and a note on what it moves, as JSON (balance_lab --tuning-template)
std::string tuning_template();

// ---------------------------------------------------------------------------------------------------
// Engine

// A new career from data/baseline.json. False when the baseline has no such career group.
bool init(State &st, const Value &baseline, std::string_view group, uint64_t seed, std::string *error = nullptr);

// Merge drivers the baseline knows that the state lacks (after an addon update), keep everything else.
void refresh_from_baseline(State &st, const Value &baseline);

// The grid as the game shows it: driver label + team label per car, and the player's car.
struct GridCar {
    std::string driver, team;
    bool human = false;
    // 1.1.3: the game's own seat index in the team (0 or 1) when the source says it (the career's rows); -1 when it
    // doesn't (a session's cars). The market keeps the game's index, because a seat is written to the game by it.
    int seat = -1;
};
void sync_grid(State &st, const std::vector<GridCar> &cars);

// The eleventh team of a 2025 career: the teams that wait for the game to show them can share its slot (one stat id).
// The one this career has: what its drivers said, else the one on the grid now, else the first; "" when none has it.
std::string slot_team(const State &st, int stat);
// The cars (drivers' stat ids) the game shows for that slot or for teams the market can't tell: a team's own drivers say
// which of them it is, and that stays when they leave. APXGP joins the market here, the first time its drivers show.
// named: the team whose own stat id the rows carry, "" when they carry the shared slot's: no driver is needed then
void meet_slot(State &st, const Value &baseline, const std::vector<int> &shown, const std::string &named = {});

// A rating the game reported for this career (0 experience, 1 racecraft, 2 awareness, 3 pace).
void observe_rating(State &st, std::string_view driver, int stat, float value, bool growth = true); // growth: Settings::talent_growth

// A race result (1-based position; 0 = no classification) of round `round` (0: the round after the last completed).
void record_result(State &st, std::string_view driver, int position, int round = 0);

// The round `round` of `rounds` is done: rumours, talks, deals, retirements, mid-season moves.
void complete_round(State &st, const Settings &s, int round, int rounds);

// The season's last race is done: settle every seat for next season.
void finalise_season(State &st, const Settings &s);
// 1.4.0: whether this career's market has the player in it: offers and a boss. Not where only the game (My Team, a single
// season) or the real seasons decide, nor while he has no team the market knows.
bool player_market(const State &st);
// 1.4.0, shared by offers.inl, boss.inl, growth.inl and memory.inl
void trust(State &st, int change, const char *why, const std::string &about); // his principal's trust, with its reason
int trust_step(const State &st); // -2 (below 25) .. +2 (80 or more); 40 to 60 is 0
float confidence(const State &st, const Settings &s); // 0-100: his principal's trust, or what the press left with the boss off
void promised(State &st, const char *kind, const std::string &team);
void settle_promises(State &st, const char *kind, const std::string &team, bool kept); // the open ones of that kind and team
void hold_grudge(State &st, const std::string &team); // three seasons without calling him
void remember(State &st, const std::string &driver, const char *kind, const std::string &team, const std::string &about, int weight);
// HOOK boss: his principal (boss.inl)
bool boss_on(const State &st, const Settings &s);    // his principal counts here: the option, and a career whose market has him
void boss_met(State &st, const Settings &s);         // whose trust it is now: a first one, another team's or a new principal's
int team_mood(const State &st, const Settings &s);   // -2..+2 for what the market asks: trust_step, or the press's old scale without a boss
float goodwill(const State &st, const Settings &s);  // the same without steps: 0 from 40 to 60, +2 at 80, -2 at 20
bool turned_down(const State &st, const Settings &s, const char *kind, const std::string &about); // he asked for it and got a no
std::string trust_reason(text::Lang l, const State &st, const TrustChange &c); // short sentences for the panel
std::string boss_goal(text::Lang l, const State &st);                          // empty: no goal this season
std::string request_line(text::Lang l, const State &st, const Request &q);
std::string promise_line(text::Lang l, const State &st, const Promise &p);
std::string agreed_goal(text::Lang l, const State &st); // what they expect of him this season since he said yes; empty: nothing
// 1.4.0, offers.inl: what the player does with an offer, and what the game says he signed HOOK offers
enum class OfferAct { accept, decline, ask_role, ask_goal, use };
bool can_answer(const State &st, const Settings &s, int id, OfferAct act); // for the panel: the button works now
// false: it can't be done (nothing changes; but an offer whose seat has just gone is withdrawn, and told)
bool answer_offer(State &st, const Settings &s, int id, OfferAct act);
void player_signed(State &st, const std::string &team); // State::me.signed_* are set already
// what became of the deal he accepted last season. The new season calls it; call it again once the game's grid is read when
// that visit couldn't (Settings::grid_known). Does nothing when there is no deal to judge.
void judge_deal(State &st, const Settings &s);
// 1.4.0, memory.inl (HOOK memory). For the panel, a driver's Story: a milestone's title ("Sacked by Williams") and its line
// ("In mid-season, after round 9."); its year is Milestone::year
std::string milestone_title(text::Lang l, const State &st, const Driver &d, const Milestone &m);
std::string milestone_line(text::Lang l, const State &st, const Driver &d, const Milestone &m);
// a new talent takes that driver's id: call it while he still has the old name
void forget_person(State &st, Driver &d);
// what was kept under one id goes on under another (hand_over)
void follow_person(State &st, const std::string &from, const std::string &to);
// a driver raced for a team as a stand-in
void stood_in(State &st, const std::string &driver, const std::string &team, int round);
// drops the milestones the game turned down (a sacking, a retirement)
void settle_milestones(State &st);
// the rivalries (they replace Driver::feuds, which only an old save fills). 0: none, 3: they can't share a garage
int rivalry_level(const State &st, const std::string &a, const std::string &b);
// a new reason between two drivers: it begins or goes up a level. cause: incident, mates, seat, press. The new level
int stir(State &st, const std::string &a, const std::string &b, const char *cause);
void clashed(State &st, const std::string &a, const std::string &b, int round); // a collision between them in that race
void take_old_feuds(State &st); // a save from before 1.4.0: its feuds become rivalries at their worst
// for the panel: what is between them, in words, and a driver's rivalries, the worst first
std::string rivalry_line(text::Lang l, const State &st, const Rivalry &x);
std::vector<const Rivalry *> rivalries_of(const State &st, const std::string &driver);
bool in_feud(const State &st, const std::string &driver); // one of level 2 or 3
// what the player said this season that the press can still ask him about; nullptr: nothing
const Promise *promise_to_ask(const State &st);
void answer_promise(State &st, const Settings &s, const State::Press &p, int choice);

// The new season has started in the game: returns the seat changes to apply, advances the year.
std::vector<SeatChange> start_new_season(State &st, const Settings &s, std::vector<RatingChange> *ratings = nullptr);

// Seat changes waiting for the plugin (mid-season replacements). Clears them.
std::vector<SeatChange> take_pending(State &st);
// the game put a secret meeting with another team on the player's calendar: the paddock hears of it
void report_meeting(State &st, const std::string &team);
// History mode: one season of the real data, as the plugin reads it (Progressive's data/years.json)
struct RealSeason {
    int year = 0;
    std::map<std::string, std::array<std::string, 2>> grid;           // team id -> its two drivers ("" for none)
    std::map<std::string, std::pair<std::string, std::string>> names; // team id -> its name and code that year
    std::map<std::string, float> gap;                                 // team id -> pace gap to the fastest car, %
    struct Change {
        int round = 0, rounds = 0; // the real round, of the real calendar's rounds
        std::string team, out, in, kind;
        int seat = 0, until = 0;
    };
    std::vector<Change> changes;
    std::map<std::string, std::array<float, 4>> ratings; // driver -> experience, racecraft, awareness, pace
};
struct RealPerson {
    std::string name, nat;
    int born = 0;
};
struct RealContext {
    std::map<std::string, RealPerson> people; // drivers the baseline doesn't have
    std::map<std::string, int> until_now;     // driver -> his last season with this year's team
    std::map<std::string, int> until_next;    // driver -> his last season with next year's team
    std::set<std::string> earlier, later;     // drivers on a grid before this year / after next year
};
// a season of the real data begins (call it once the season's round count is known). next: the year after,
// whose grid the season's moves lead to; null when there is none, and the market plans freely from then on.
void real_season(State &st, const RealSeason &now, const RealSeason *next, const RealContext &ctx);

// a stand-in the game refused: the regular driver races after all, and the news of it goes
void cancel_standin(State &st, const std::string &team, int seat, const std::string &in);

// that, with a team's seats as if none had been given by hand (1.4.2, manual.inl)
std::map<std::string, std::array<std::string, 2>> grid_as(const State &st, const Settings &s, const std::string &without);
// Next season's grid as planned right now (final, or a projection with the deals so far).
std::map<std::string, std::array<std::string, 2>> projected_grid(const State &st, const Settings &s);

// Persistence. dump_save is the save's text (1.1.3): compact JSON, and every number with a fraction, which in the
// save is always a float, in its float's shortest text ("70.123", not the double's "70.12300109863281"). It reads back
// to the very same float. One pass over the tree: 1.1.3 first shortened the numbers in the tree and then dumped it,
// which made building the save half as slow again (tools/bench_ab.py).
Value to_json(const State &st);
bool from_json(State &st, const Value &v);
std::string dump_save(const Value &v);
#define SS_HAS_DUMP_SAVE 1 // tests/bench.cpp also builds against older commits (tools/bench_ab.py)


// Texts for the in-game menu (news.cpp).
std::string report_rumours(const State &st, const Settings &s);
std::string report_deals(const State &st, const Settings &s);
std::string report_contracts(const State &st, const Settings &s);
std::string report_grid(const State &st, const Settings &s);
std::string report_history(const State &st, const Settings &s);
std::string report_driver_market(const State &st, const Settings &s);

std::string report_news(const State &st, const Settings &s);
std::string report_stock(const State &st, const Settings &s);

// Unseen news items allowed by the filter, oldest first; marks them shown. Joined into one popup body.
std::vector<NewsItem> take_news(State &st, const Settings &s, size_t max);

// The official news not told yet (signings, retirements, sackings), oldest first: the simulations take them as the screen
// did until 1.2.10 (v13/notices_data.inl does it now).
std::vector<NewsItem> take_breaking(State &st, size_t max);

// Shows every news item and the press question in this language (each is stored in both).
// shows news and press in `code` ("en", "es"...): an item written in that language shows its local text, any other
// item its English
void localize(State &st, const std::string &code);

// 1.2.6: while it lives, the market speaks in the language the GAME's own font can draw (text::game_code): the news, the
// press question and the player's name; `settings` are the ones to write with. For the mails, the pop-ups and the Team HQ
// rows. Nothing changes for a language the game can draw; for one it can't (Russian) all of it is English, whole.
struct GameWords {
    GameWords(State &st, const Settings &shown);
    ~GameWords();
    GameWords(const GameWords &) = delete;
    GameWords &operator=(const GameWords &) = delete;
    Settings settings;

  private:
    State &st_;
    bool other_;
    std::string view_, player_;
};

// News the player hasn't read in the menu or the panel.
int unread(const State &st);
void mark_seen(State &st);

// 1.3.0 (notices.inl): what the player has read. `notices_start` begins to keep it (what the panel had shown before
// counts as read); until then it is seen_news.
void notices_start(State &st);
bool notice_unread(const State &st, int id);
void notice_mark(State &st, int id, bool read);
void notices_read_all(State &st);
// a team that starts (keen) or stops (cooled) wanting him: its id, or 0 when this round already told it
int add_own_notice(State &st, const std::string &kind, const std::string &team, int value);

// The season's opening item: seats in play, contract years. Once per season.
void season_preview(State &st, const Settings &s);

// Rebuild the inbox mail texts from the current state.
void refresh_mails(State &st, const Settings &s);

// The press question waiting for the player, if any; answer it with 0, 1 or 2.
const State::Press *press_pending(const State &st);
bool answer_press(State &st, const Settings &s, int choice);

// New talents' names, as the game's name keys and the text to show: (key, text).
std::vector<std::pair<std::string, std::string>> name_overrides(const State &st);
// Ratings the plugin writes into the career for new talents (their game rows hold someone else's).
std::vector<RatingChange> talent_ratings(const State &st);

std::string report_f2(const State &st, const Settings &s);
std::string report_staff(const State &st, const Settings &s);
// a driver's teams over the years: "McLaren 2026-27, Williams 2028"
std::string trajectory(const State &st, const std::string &driver);
int team_rank(const State &st, const std::string &team); // 1 = leads the constructors' points
float driver_value(const Driver &d);

// --- 1.1.0 phase 3 -----------------------------------------------------------------------------------

// how a team is building ("title", "contend", "rebuild", "youth", "survival") and its label for the hub
const char *strategy_label(const std::string &strategy); // "TITLE PUSH"
// how much a team appeals to a driver, by his personality (roughly the team's attraction, 50..100)
float appeal(const State &st, const Driver &d, const Team &t);
// the outlet's reliability as the paddock sees it now, 1..5
int outlet_rating(const State &st, int outlet);
// deadline day: the last two races before the grid is final. Races left (1 or 2), 0 when it isn't
int deadline_races_left(const State &st);

// the scout's shortlist for a team's seat next season: the player's team (My Team: his own, which the model
// doesn't hold) when `team` is empty
struct ScoutPick {
    std::string driver;
    float fit = 0;        // how well he suits the team, best first
    int interest = 0;     // 0 hard sell, 1 open, 2 keen
    std::string status;   // free, expiring, f2
};
std::vector<ScoutPick> scout(const State &st, const Settings &s, const std::string &team, size_t max);

// racing numbers for new talents with an F1 seat: the numbers to try, best first
struct NumberWish {
    std::string driver;
    std::vector<int> numbers;
};
std::vector<NumberWish> talent_numbers(const State &st);
// the game took (ok) or refused a number; after a few refusals the talent keeps the game's number
void number_result(State &st, const std::string &driver, int number, bool ok);

// --- drivers of the game the baseline doesn't have ------------------------------------------------------

// a driver as the game database holds him (another addon's: More Driver Models, an editor's line-up)
struct GameDriver {
    std::string id;       // the game's driver label
    std::string name;     // as the plugin could tell it
    std::string nat, initials;
    std::string kind = "pool"; // pool, reserve, f2: the career list he came from
    int stat = 0;
    int born = 0;         // 0 or 1900: unknown
    bool rated = false;   // the game has career statistics for him
    bool legend = false;  // an icon of the past (Prost, Mansell): signed only with the Legends option
    float pace = 0, racecraft = 0, awareness = 0, experience = 0;
    float pace_peak = 0, racecraft_peak = 0, awareness_peak = 0, experience_peak = 0;
};
// the career's driver lists hold drivers the market doesn't know: they join it as free agents (returns how
// many). A driver the market added earlier without ratings (seen on the grid) takes the game's.
int adopt_game_drivers(State &st, const std::vector<GameDriver> &list);
// A driver of F1's past, by the game's label (or another addon's): an icon, or one who last raced in F1 in 2021 or before
// or retired for good. Only the Legends option puts him on the market.
bool past_driver(std::string_view id);
// whether the market can sign him now (the option, retired or not, the player's own seats)
bool on_the_market(const State &st, const Settings &s, const std::string &id);
// kept off the market by a setting: a driver of F1's past, or an esports driver who neither races nor has signed for next season
bool left_out(const Driver &d, const State &st, const Settings &s);
// 1.3.3: the esports drivers a setting keeps out leave the teams' reserve seats and their talks (each Team HQ visit)
int drop_left_out(State &st, const Settings &s);

// --- 1.1.0 phase 4 -----------------------------------------------------------------------------------

// this season's chains of moves: each chain the deal ids in order, the move that opened a seat first
std::vector<std::vector<int>> transfer_chains(const State &st);
const Deal *deal_with_id(const State &st, int id);

// --- 1.1.0 phase 5 -----------------------------------------------------------------------------------

// a mid-season change (a sacking, a sister-team swap) the game refused: the market takes it back, its news
// goes. `team`, `seat` and `driver` are the refused seat change's. True when a change was undone.
bool cancel_change(State &st, const std::string &team, int seat, const std::string &driver);

// how likely a story is to end in a signing, 0..100, from what the paddock can see (the stage, who reports it)
int deal_odds(const State &st, const Settings &s, const Deal &d);

// the player's market: each team's interest in him
struct Suitor {
    std::string team;
    int interest = 0;       // 0..100
    std::string status;     // keen, watching, cool; "own" for his team (how keen it is to keep him)
    bool seat_open = false; // a seat there runs out this season
};
std::vector<Suitor> player_suitors(const State &st, const Settings &s);
// 1.2.3 (players' reports): the game's text markup rendered as the game shows it: {o:upper}M{/o}{o:lower}c{/o}
// {o:upper}L{/o}aren -> McLaren. Any other {x:...} / {/x} tag is dropped, its text kept.
std::string clean_markup(const std::string &s);
// 1.2.2: each team's interest kept once a GP (State::interest_now / interest_prev), and the followed teams
void snapshot_interest(State &st, const Settings &s);
bool toggle_follow(State &st, const std::string &team); // false: three are followed already

// --- 1.4.2: signings by hand (manual.inl) ---------------------------------------------------------------

const Pick *pick_for(const State &st, const std::string &driver); // the pick that names him, or null
bool manual_on(const State &st, const Settings &s);               // seats can be given now in this career
bool seat_pickable(const State &st, const Settings &s, const std::string &team, int seat); // not the player's, nor a protected team-mate's
// what giving that seat to a driver means
struct PickView {
    std::string driver;
    bool ok = false;
    std::string state; // here, free, f2, ending, contract, talks, agreed, official; can't be: retiring, reserve; "": not on the list
    std::string team;  // whose driver he is, or whom he talks to or has signed for
    int until = 0;     // his contract
};
PickView pick_view(const State &st, const Settings &s, const std::string &team, int seat, const std::string &driver);
std::vector<PickView> pick_pool(const State &st, const Settings &s); // the same for any seat ("here" is for the caller to see)
std::vector<PickView> pick_list(const State &st, const Settings &s, const std::string &team, int seat); // the best drivers first
// years: how long he signs for, 1 to kHandYears; 0: what the market would give. The same driver again: only the years change
bool pick_seat(State &st, const Settings &s, const std::string &team, int seat, const std::string &driver, int years = 0);
bool unpick_seat(State &st, const Settings &s, const std::string &team, int seat); // the market decides again
void drop_picks(State &st, const Settings &s);                                     // all of them (the option is off)
std::vector<std::string> offers_lost(const State &st, const Settings &s, const std::string &team, int seat, const std::string &driver); // the teams whose offer to the player goes

// --- 1.4.3: two drivers change places, and contracts made longer (renew.inl) ------------------------------

int market_years(const State &st, const Settings &s, const std::string &driver); // what the market would give him, 1 to kHandYears
// next season's seat, or the driver who has it now if nobody has settled it and he has no other: team -> its two
using SeatGrid = std::map<std::string, std::array<std::string, 2>>;
SeatGrid sitting_grid(const State &st, const Settings &s);
SeatGrid sitting_grid(const State &st, SeatGrid projected); // from projected_grid(), for who has it already
int runs_until(const State &st, const Settings &s, const std::string &driver); // his contract in a swap: what he has signed, or what the market would give
bool announced(const State &st, const std::string &driver, const std::string &team); // his signing for that team is official
struct SwapView {
    bool ok = false;
    std::string other, team;     // who leaves the seat, and the team he goes to
    int seat = 0;                // the seat there
    int until = 0, other_until = 0; // the contracts: each keeps the years he has
};
SwapView swap_view(const State &st, const Settings &s, const std::string &team, int seat, const std::string &driver);
bool swap_seats(State &st, const Settings &s, const std::string &team, int seat, const std::string &driver);
struct RenewView {
    std::string state;  // can; done: announced with the years he said, only to take back; can't be: taken (his team has signed two others), yours (it waits for the player), signed (elsewhere), given (another seat by hand), gone (his seat, to somebody else), held, renewed, long; "": not on the list
    std::string team;   // his own, or the one that state speaks of
    int from = 0;       // the season his contract ends, without his hand
    int until = 0;      // with it; 0: he hasn't touched it
    int most = 0;       // the years he can add
    int seat = 0;       // his, or the one of his team he has been given
    bool breaks = false; // an announced signing for that seat falls
    // 1.4.5. state: stop (he has announced that he stops: until says how long he would go on), stays (he was talked round, for one more year)
    bool can_stop = false; // he can be told to stop, whatever the state
    bool stops = false;    // he has been, and nobody knows yet: the state is the one he would have
    bool loses = false;    // an announced signing of his breaks with it
    bool hand = false;     // that he stops, or that he goes on, is the player's word
};
RenewView renew_view(const State &st, const Settings &s, const std::string &driver, const SeatGrid *projected = nullptr);
bool renew(State &st, const Settings &s, const std::string &driver, int years);
bool renew_costs(const State &st, const Settings &s, const std::string &driver); // his team would take back its offer to the player
bool unrenew(State &st, const Settings &s, const std::string &driver); // the contract he had

// --- 1.4.5: who stops and who goes on, by hand (exits.inl) ------------------------------------------------

bool too_few_free(const State &st); // hardly anybody left for the seats: nobody else can be told to stop
bool stop_driver(State &st, const Settings &s, const std::string &driver);  // at the end of the season; one who was talked round stops after all
bool keep_driver(State &st, const Settings &s, const std::string &driver);  // he goes on: one more year if he had announced it himself
bool keep_costs(const State &st, const Settings &s, const std::string &driver); // his team would take back its offer to the player

// --- 1.4.2: his agent (agent.inl) -------------------------------------------------------------------------

bool agent_on(const State &st, const Settings &s); // he has one in this career
std::string agent_name(const State &st);
bool agent_can(const State &st, const Settings &s, const std::string &aim, const std::string &team); // he can ask for that now
bool ask_agent(State &st, const Settings &s, const std::string &aim, const std::string &team = {});
bool can_leak(const State &st, const Settings &s);
bool agent_leak(State &st, const Settings &s);
// what the agent says of a story that touches him: 1 true, -1 smoke, 0 nothing to say. Right nearly always
int agent_word(const State &st, const Settings &s, const Deal &d);

// --- 1.4.2: the yearbook (yearbook.inl) --------------------------------------------------------------------

void unwrite_signing(State &st, const std::string &driver, const std::string &team); // season_change_refused
std::vector<Yearbook> past_books(const State &st); // the seasons before there was a yearbook, with what was kept: the champion and the moves

// young drivers and academies: "" for none
bool can_join_academy(const State &st, const Settings &s, const std::string &driver);
std::vector<std::string> academies(const State &st);
bool move_academy(State &st, const Settings &s, const std::string &driver, const std::string &team);

// a driver's career in this market, this season included
struct CareerTotals {
    int seasons = 0, starts = 0, wins = 0, podiums = 0, points = 0, titles = 0, teams = 0;
};
CareerTotals career_totals(const State &st, const Driver &d);

// the season so far against his team-mate (the rounds both raced for the same team): his wins and the mate's
struct HeadToHead {
    std::string mate;
    int ahead = 0, behind = 0;
};
HeadToHead head_to_head(const State &st, const Driver &d);

// another addon put `driver` in a `team` car with a contract to `until` (F2 Revamp: source "F2 Revamp"). The same
// signing told again changes nothing; a longer contract replaces a shorter one. False for an unknown driver or team.
bool outside_signing(State &st, const std::string &driver, const std::string &team, int until, const std::string &source);
// after the grid is read: each outside signing whose driver is now in that team's car gets its contract, once with
// a news item and a move. Returns how many were told now.
int apply_outside(State &st);

// --- 1.1.0, from player reports -----------------------------------------------------------------------------

// a seat of the new season's grid the game refused, after the plugin read the grid again (the market now holds the
// game's grid): the signing it told falls through. Its news goes if the player hasn't seen it; if he has, a story
// says the deal is off. True when the market had told such a signing.
// in_game: a read of the game's rows (made after the writes) shows the driver in that team. 1.1.3: the caller says so;
// the market's own grid never decides it
bool season_change_refused(State &st, const std::string &team, const std::string &driver, bool in_game);
// observer careers (My Team): `before` is each driver's team before the grid was read again (driver -> team id).
// The moves the game made are told as official signings, the deals that predicted them come true. `winter`: the
// game's new season has begun and the market hasn't turned yet. Returns the moves told (0 when the read looks
// partial or too different to be this career's: the market just follows it).
int observe_grid(State &st, const Settings &s, const std::map<std::string, std::string> &before, bool winter);
// the career turns out to be one only the game can change seats in: the market becomes an observer, and says so once
void become_observer(State &st);

// 1.1.3: one race's on-track events, read from the game's telemetry while it ran
struct TrackEvent {
    std::string kind;    // overtake, collision, retirement
    std::string a, b;    // overtake: who passed, who was passed; collision: the two cars; retirement: the driver
    int reason = 0;      // retirement: the game's reason (8: mechanical failure, 3: terminal damage)
};
// the race of round `round` (the one whose results come next): counts, form and the stories they make. A mechanical
// failure leaves that round's retirement out of the driver's form. Off with Settings::on_track.
void apply_track_events(State &st, const Settings &s, const std::vector<TrackEvent> &events, int round);
// what the game shows for a driver now (its ratings screen): the overall and experience, racecraft, focus, awareness
// and pace. The market's model takes them, so it never drifts from the game. A new talent keeps the market's own
// numbers (his game row still holds the old reserve's until the plugin writes his). False: unknown driver or skipped.
// 1.2.7: the player was kept under another driver's id (a created driver, taken for the stock driver whose number he
// has): this season's figures, his deal and what was told of him go to his own id, and `from` keeps none of them
void hand_over(State &st, const std::string &from, const std::string &to);
// What is still to come of a driver, under another name: next season's grid and the seat changes not written yet. The
// player's own must never keep the name of the stock driver he was taken for: that driver would get his seat.
void rename_ahead(State &st, const std::string &from, const std::string &to);
bool observe_game_ratings(State &st, const std::string &driver, float overall, float experience, float racecraft, float focus,
                          float awareness, float pace);
// 1.1.3: after the game's ratings were read, the drivers it doesn't rate (F2, some free agents, new talents) are moved
// onto its scale by the average gap between the game's overall and the market's model. Returns that gap (0 with
// fewer than 8 drivers read).
float calibrate_ratings(State &st);

// --- 1.1.0 phase 6: academies and reserves -------------------------------------------------------------

// the family whose academy a team also brings on: Haas for Ferrari's ("" for none). A second team (Racing Bulls) shares
// its senior team's family already.
std::string partner_family(const std::string &family);
// the team whose reserve and academy this one shares: Red Bull for Racing Bulls, Ferrari for Haas, else itself
const Team *lead_team(const State &st, const Team &t);
// the reserve driver a team can call on: its own, else its lead team's ("" for none)
std::string reserve_for(const State &st, const Team &t);
// the driver comes from the academy this team brings on (its own family's, or its partner's)
bool in_academy(const Team &t, const Driver &d);
// the team whose reserve the driver is, or null
const Team *reserve_team_of(const State &st, const std::string &driver);

} // namespace ss
