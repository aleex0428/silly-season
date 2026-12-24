// The language engine: tr(), load(), code_of_game(), the table registry, and how the market keeps its stories'
// local texts (1.2.6). Host only, no game.
//
//   text_test.exe <baseline.json>   (reads ..\data\lang\es.json relative to native\)
#include <algorithm>
#include <cstdio>
#include <cstring>
#include <fstream>
#include <sstream>

#include "../src/market.hpp"
#include "../src/text.hpp"
#include "../src/v13/status.hpp"

using namespace ss::text;

static int failures = 0;
#define CHECK(cond, ...)                                                                                               \
    do {                                                                                                               \
        if (!(cond)) {                                                                                                 \
            std::printf("FAIL %s:%d: ", __FILE__, __LINE__);                                                           \
            std::printf(__VA_ARGS__);                                                                                  \
            std::printf("\n");                                                                                         \
            ++failures;                                                                                                \
        }                                                                                                              \
    } while (0)

static std::string slurp(const char *path)
{
    std::ifstream f(path, std::ios::binary);
    std::stringstream ss;
    ss << f.rdbuf();
    return ss.str();
}

int main(int argc, char **argv)
{
    const std::string es_file = slurp("..\\data\\lang\\es.json");

    // ---- tr
    Table t;
    t.code = "es";
    t.map["Hello"] = "Hola";
    t.map["news_tag|SACKED"] = "DESPEDIDO";
    t.map[" grid"] = "";
    Lang l = lang_of("es");
    l.table = &t;
    CHECK(std::strcmp(tr(l, "Hello"), "Hola") == 0, "hit");
    CHECK(std::strcmp(tr(l, "Bye"), "Bye") == 0, "miss gives the English");
    CHECK(std::strcmp(tr(l, "news_tag|SACKED"), "DESPEDIDO") == 0, "context hit");
    CHECK(std::strcmp(tr(l, "news_tag|OFFICIAL"), "OFFICIAL") == 0, "context miss gives the text after the first |");
    CHECK(std::strcmp(tr(l, "x.1|a|b"), "a|b") == 0, "only the first | splits");
    CHECK(std::strcmp(tr(l, " grid"), "") == 0, "an empty translation is returned");
    CHECK(tr(l, std::string("Hello")) == "Hola", "string overload");
    Lang en = lang_of("en");
    CHECK(en.table == nullptr && en.code == "en", "English has no table");
    CHECK(std::strcmp(tr(en, "Hello"), "Hello") == 0, "no table: English");
    CHECK(std::strcmp(tr(en, "news_tag|SACKED"), "SACKED") == 0, "no table, context: text after |");
    CHECK(lang_of("pl").code == "pl" && lang_of("pl").table == nullptr, "lang_of keeps the code; no table registered: English");

    // ---- the registry: lang_of(code) gives the table set for that code
    CHECK(table_for("de") == nullptr, "nothing registered for de");
    {
        Table de;
        de.code = "de";
        de.map["Hello"] = "Hallo";
        set_table("de", de);
    }
    const Table *de_t = table_for("de");
    CHECK(de_t && de_t->code == "de" && de_t->map.size() == 1, "set_table keeps a copy");
    CHECK(lang_of("de").table == de_t && lang_of("de").code == "de", "lang_of finds the registered table");
    CHECK(std::strcmp(tr(lang_of("de"), "Hello"), "Hallo") == 0, "tr through the registry");
    const char *old_hello = tr(lang_of("de"), "Hello");
    {
        Table de2;
        de2.code = "de";
        de2.map["Hello"] = "Guten Tag";
        set_table("de", de2);
    }
    const Table *de_t2 = table_for("de");
    CHECK(de_t2 && de_t2 != de_t && std::strcmp(tr(lang_of("de"), "Hello"), "Guten Tag") == 0,
          "a new table for a code is a new table, the registry's pointer swaps");
    CHECK(de_t->map.size() == 1 && std::strcmp(old_hello, "Hallo") == 0 && std::strcmp(de_t->map.at("Hello").c_str(), "Hallo") == 0,
          "the old table and the text tr() gave from it are still valid (a render thread may be reading them)");
    CHECK(lang_of("en").table == nullptr && table_for("xx") == nullptr, "English and unknown codes: no table");

    // ---- keys_of: a language file's English keys
    {
        std::vector<std::string> k = keys_of(R"({"_comment":"x","Hello":"Hola","news_tag|SACKED":"DESPIDO"})");
        CHECK(k.size() == 2 && std::count(k.begin(), k.end(), std::string("Hello")) == 1 &&
                  std::count(k.begin(), k.end(), std::string("news_tag|SACKED")) == 1,
              "keys_of skips the _ keys: %zu", k.size());
        CHECK(keys_of("{broken").empty() && keys_of("[1]").empty(), "keys_of of a broken file: none");
    }

    // ---- load
    std::vector<std::string> keys = {"Hello %1", "Win %1 of %2", "Gap %.1f s", "Plain", "Absent"};
    Table a;
    LoadResult r = load(a, R"({"_comment":"x","Hello %1":"Hola %1","Win %1 of %2":"%2 ganó %1","Gap %.1f s":"Hueco %.1f s","Plain":"Llano"})", keys);
    CHECK(r.ok && r.good == 4 && r.ignored == 0 && r.missing == 1, "good file: ok=%d good=%d ignored=%d missing=%d", r.ok, r.good, r.ignored, r.missing);
    CHECK(a.map.count("Win %1 of %2") == 1, "reordered placeholders are fine");
    CHECK(!a.map.count("_comment"), "_ keys skipped");
    Table pn;
    r = load(pn, R"({"He says %1 and %1":"Dice %1","Count %d":"Cuenta %d %d"})", {"He says %1 and %1", "Count %d"});
    CHECK(r.good == 1 && r.ignored == 1 && pn.map.count("He says %1 and %1"), "numbered placeholders by number, printf ones by count");
    CHECK(!a.needs_font, "Latin-1 only: no font needed");

    Table b;
    r = load(b, R"({"Hello %1":"Hola","Win %1 of %2":"%1 ganó %1","Gap %.1f s":"Hueco %.2f s","Plain":"Llano %1"})", keys);
    CHECK(r.ok && r.good == 0 && r.ignored == 4, "bad placeholders (missing, repeated, other format, extra): good=%d ignored=%d", r.good, r.ignored);
    CHECK(b.map.empty(), "ignored entries are not in the table");
    CHECK(std::strcmp(tr([&] { Lang x = lang_of("es"); x.table = &b; return x; }(), "Hello %1"), "Hello %1") == 0, "ignored: English");

    Table c;
    r = load(c, R"({"Hello %1": "Hola %1", )", keys);
    CHECK(!r.ok && c.map.empty(), "broken JSON: ok=false, empty table");
    r = load(c, "[1,2]", keys);
    CHECK(!r.ok, "not an object: ok=false");

    Table d;
    r = load(d, R"({"Hello %1":"Привет %1","Plain":"Łódź","Stale":"x","Absent":7})", keys);
    CHECK(r.ok && r.good == 2 && r.ignored == 2 && d.needs_font, "non-Latin-1: good=%d ignored=%d font=%d", r.good, r.ignored, d.needs_font);
    CHECK(r.missing == 2, "missing: Win and Gap not in the file (Absent is, with a bad value): %d", r.missing);
    Table dn;
    r = load(dn, R"({"Hello %1":null,"Plain":"","Win %1 of %2":null})", keys);
    CHECK(r.ok && r.good == 1 && r.ignored == 0 && r.missing == 4, "null is missing, an empty string is a valid text: good=%d ignored=%d missing=%d", r.good, r.ignored, r.missing);
    CHECK(!dn.map.count("Hello %1") && dn.map.count("Plain") == 1 && dn.map["Plain"].empty(), "null: not in the table; empty: in the table, empty");
    {
        Lang nl = lang_of("es");
        nl.table = &dn;
        CHECK(std::strcmp(tr(nl, "Hello %1"), "Hello %1") == 0 && std::strcmp(tr(nl, "Plain"), "") == 0, "null shows English, empty shows nothing");
    }
    Table d2;
    r = load(d2, R"({"Plain":"Campeón ñ ¿ü?"})", keys);
    CHECK(r.good == 1 && !d2.needs_font, "Latin-1 accents: no font");
    Table d3;
    r = load(d3, "{\"Plain\":\"\xE2\x80\x9Cq\xE2\x80\x9D \xE2\x80\x98x\xE2\x80\x99 \xE2\x80\x93 \xE2\x80\x94 \xE2\x80\xA2 \xE2\x80\xA6 \xE2\x82\xAC \xE2\x84\xA2\"}", keys);
    CHECK(r.good == 1 && !d3.needs_font, "curly quotes, dashes, bullet, ellipsis, euro and trademark are in the built-in font: no font");
    Table d4;
    r = load(d4, "{\"Plain\":\"caf\xC3\xA9 \xE2\x80\x94 \xC4\x87\"}", keys);
    CHECK(r.good == 1 && d4.needs_font, "one letter the built-in font lacks (c with acute) among covered ones: font");
    Table e;
    r = load(e, R"({"Anything":"goes %1"})", {});
    CHECK(r.good == 0 && r.ignored == 1, "english key vs ctx: empty key list accepts all, but placeholders still checked");

    // printf placeholders are read in order: a translation that swaps them would read a number as a text
    {
        Table o;
        r = load(o, R"({"%s got %d":"%d de %s","%d of %d %s":"%d von %d %s"})", {"%s got %d", "%d of %d %s"});
        CHECK(r.good == 1 && r.ignored == 1 && !o.map.count("%s got %d"), "printf placeholders in another order are refused: good=%d ignored=%d",
              r.good, r.ignored);
        r = load(o, R"({"%d done":"100 % sicher, %d","%d pts":"%d %% x","% chance":"% Chance"})", {"%d done", "%d pts", "% chance"});
        CHECK(r.good == 2 && r.ignored == 1 && !o.map.count("%d done"), "a loose %% in a printf text is refused, %%%% isn't, and other texts can have one: good=%d",
              r.good);
        // "%%" is one unit: "%%d" prints "%d" and takes no argument, so the %s after it would read the number
        r = load(o, R"({"%d of %s":"%%d de %s","%d won":"%d %%de","%d lost":"%%%d","%d out":"%d %%%"})", {"%d of %s", "%d won", "%d lost", "%d out"});
        CHECK(r.good == 2 && r.ignored == 2 && !o.map.count("%d of %s") && o.map.count("%d won") && o.map.count("%d lost") && !o.map.count("%d out"),
              "%%%%d isn't a %%d in a printf text: good=%d ignored=%d", r.good, r.ignored);
        r = load(o, R"({"%d  x  %s":"%%d  x  %s","%d%% of %d":"%d%% de %d","up %1":"+%%1"})", {"%d  x  %s", "%d%% of %d", "up %1"});
        CHECK(r.good == 2 && r.ignored == 1 && !o.map.count("%d  x  %s"), "the key is read the same way, and numbered texts as always: good=%d", r.good);
    }

    // ---- 1.2.6: letters, cuts and formats that hold in any language
    CHECK(upper("max verstappen") == "MAX VERSTAPPEN" && upper("Pérez ñ ü") == "PÉREZ Ñ Ü" && upper("÷ß") == "÷ß", "upper: ASCII and Latin-1");
    CHECK(upper("łódź ąćęńśż") == "ŁÓDŹ ĄĆĘŃŚŻ" && upper("příšerně ďťň ůž") == "PŘÍŠERNĚ ĎŤŇ ŮŽ" && upper("ŵŷ ŵyau") == "ŴŶ ŴYAU",
          "upper: Latin Extended-A (Polish, Czech, Welsh): %s %s %s", upper("łódź ąćęńśż").c_str(), upper("příšerně ďťň ůž").c_str(), upper("ŵŷ").c_str());
    CHECK(upper("ı ĳ ſ ÿ ŉ ĸ") == "I Ĳ S Ÿ ŉ ĸ", "upper: the block's odd ones: %s", upper("ı ĳ ſ ÿ ŉ ĸ").c_str());
    CHECK(upper("Формула e ёжик їґ ўј") == "ФОРМУЛА E ЁЖИК ЇҐ ЎЈ", "upper: Cyrillic: %s", upper("Формула e ёжик їґ ўј").c_str());
    CHECK(upper("ЁЖ ŁÓDŹ 12 — €") == "ЁЖ ŁÓDŹ 12 — €", "upper: capitals and signs stay");
    CHECK(upper("a\xD0") == "A\xD0" && upper("\xB0z") == "\xB0Z", "upper: a broken byte stays as it is");
    CHECK(first_letter("élan") == "É" && first_letter("ты") == "Т" && first_letter("łukasz") == "Ł" && first_letter("max") == "M" && first_letter("").empty(),
          "first_letter: a whole letter, a capital");
    CHECK(clip("abcdef", 10) == "abcdef" && clip("abcdef", 4) == "abcd", "clip: ASCII");
    CHECK(clip("aéb", 2) == "a" && clip("aéb", 3) == "aé" && clip("—x", 2).empty(), "clip never leaves half a letter");
    CHECK(clip("Привет, мир", 6) == "Привет" && clip("žluťoučký", 4) == "žluť", "clip counts Cyrillic and Extended-A letters as one: %s",
          clip("Привет, мир", 6).c_str());
    CHECK(first_sentence("Signed until 2027. The paddock knows.") == "Signed until 2027." && first_sentence("One only.") == "One only." &&
              first_sentence("Oscar Piastri vynechá 7. kolo. Nahradí ho Calabresi.") == "Oscar Piastri vynechá 7. kolo." &&
              first_sentence("Rund 18 Mio. von Sponsoren. Mehr.") == "Rund 18 Mio. von Sponsoren." && first_sentence("Asi 18 mil. částka. Ř.") == "Asi 18 mil. částka." &&
              first_sentence("Дебют. Это всё.") == "Дебют." && first_sentence("Two. \"Yes.\"") == "Two." && first_sentence("").empty(),
          "a sentence doesn't end at an ordinal or an abbreviation (a small letter follows)");
    CHECK(strf("%s %d  ·  %d", "НЕЗАВИСИМЫЙ АГЕНТ БЕЗ МЕСТА БОЕВОГО ПИЛОТА В СЛЕДУЮЩЕМ СЕЗОНЕ", 1, 2) ==
              "НЕЗАВИСИМЫЙ АГЕНТ БЕЗ МЕСТА БОЕВОГО ПИЛОТА В СЛЕДУЮЩЕМ СЕЗОНЕ 1  ·  2" && strf("").empty(),
          "strf is as long as it needs");

    // ---- 1.2.6: the game's own font (mails, pop-ups, Team HQ rows): what it can draw, and the letters swapped for it
    {
        CHECK(game_draws("Señor Pérez, ¿sí? „Größe“ — žluťoučký kůň ďábel, zażółć gęślą jaźń, Ŵŷ €") && game_draws("Ferrari • 3 × ▲ ♥"), "the Latin languages, and signs don't count");
        CHECK(!game_draws("Ты") && !game_draws("Рука") && !game_draws("Εσύ") && !game_draws("Bạn") && !game_draws("你"), "Cyrillic, Greek, Vietnamese and Chinese: no");
        CHECK(for_game("kůň Ďábel ťuk ŮŤď, 2×") == "kuň Dábel tuk UTd, 2x" && for_game("‚A‘ · Ő") == ",A‘ - Ö", "the swaps: %s", for_game("kůň Ďábel ťuk ŮŤď, 2×").c_str());
        const std::string kept = "ě ř š č ž ý á í é ą ć ę ł ń ó ś ź ż ä ö ü ß ñ ç ŵ ŷ „ “ ’ – • €";
        CHECK(for_game(kept) == kept && for_game("").empty(), "the rest as it is: %s", for_game(kept).c_str());
        Table ru;
        LoadResult q = load(ru, R"({"A":"Да","B":"Ferrari"})", {"A", "B"});
        CHECK(q.good == 2 && !ru.game_draws, "a table with Cyrillic: the game can't draw it");
        Table cs;
        load(cs, R"({"A":"kůň"})", {"A"});
        CHECK(cs.game_draws, "Czech: it can");
        set_table("t1", ru);
        set_table("t2", cs);
        CHECK(game_code("t1") == "en" && game_code("t2") == "t2" && game_code("en") == "en" && game_code("nope") == "nope", "the language of the game's texts");
    }

    // ---- 1.2.6: texts the code kept in English
    {
        Lang e2 = lang_of("en");
        CHECK(tribute(e2, "Bo", 1, 0) == "Bo (1 season)" && tribute(e2, "Bo", 0, 1) == "Bo (1 season, 1 win)" && tribute(e2, "Bo", 12, 3) == "Bo (12 seasons, 3 wins)",
              "a tribute's singular: %s", tribute(e2, "Bo", 1, 0).c_str());
        CHECK(nationality(e2, "new_zealand") == "New Zealand" && nationality(e2, "britain") == "Britain" && nationality(e2, "atlantis_fr") == "Atlantis Fr" && nationality(e2, "").empty(),
              "a nationality in English: %s", nationality(e2, "new_zealand").c_str());
        CHECK(nationality(e2, "usa") == "USA" && nationality(e2, "uae") == "UAE" && nationality(e2, "czech_republic") == "Czech Republic" &&
                  nationality(e2, "san_marino") == "San Marino" && nationality(e2, "switzerland_fr") == "Switzerland",
              "the ones that aren't just a capital first letter: %s, %s", nationality(e2, "usa").c_str(), nationality(e2, "switzerland_fr").c_str());
        CHECK(series_code(e2, "formula_e") == "FORMULA E" && series_code(e2, "wec") == "WEC" && series_code(e2, "x").empty(), "the series codes");
        CHECK(award_line(e2, "champion", "372 pts, 7 wins") == "372 pts, 7 wins" && award_line(e2, "improved", "value +6.2") == "value +6.2" &&
                  award_line(e2, "rookie", "116 pts, 1 podiums") == "116 pts, 1 podiums" && award_line(e2, "constructors", "800 pts") == "800 pts" &&
                  award_line(e2, "overachiever", "40 pts, 5 places above his car") == "40 pts, 5 places above his car",
              "a stored award in English reads the same");
        Table tt;
        tt.map = {{"%d pts, %d wins", "%d очк., победы: %d"}, {"value +%.1f", "ценность +%.1f"}, {"%d pts", "%d очк."}, {"Britain", "Великобритания"},
                  {"FORMULA E", "ФОРМУЛА E"}, {" season", " сезон"}, {"F2", "Ф2"}};
        set_table("ru", tt);
        Lang ru = lang_of("ru");
        CHECK(award_line(ru, "champion", "372 pts, 7 wins") == "372 очк., победы: 7" && award_line(ru, "improved", "value +6.2") == "ценность +6.2" &&
                  award_line(ru, "constructors", "800 pts") == "800 очк.",
              "and is told in the player's language: %s", award_line(ru, "champion", "372 pts, 7 wins").c_str());
        CHECK(award_line(ru, "champion", "372 pts, 7 wins!") == "372 pts, 7 wins!" && award_line(ru, "champion", "").empty(), "a line it doesn't know stays");
        CHECK(nationality(ru, "britain") == "Великобритания" && series_code(ru, "formula_e") == "ФОРМУЛА E" && tribute(ru, "Bo", 1, 0) == "Bo (1 сезон)" &&
                  scout_status(ru, "f2") == "Ф2",
              "nationalities, series, singular and F2 are keys");
        // Task 7's review: the comeback's fourth wording, and a team name that isn't known
        CHECK(signing(e2, 3, "%A", "%B", "", 2029, "comeback") == "%B have chosen %A, on a deal until 2029.", "comeback 4: %s", signing(e2, 3, "%A", "%B", "", 2029, "comeback").c_str());
        for (int p = 0; p < 6; ++p) {
            std::string x = signing(e2, p, "Bo", "Haas", "", 2029, "transfer");
            CHECK(x.find('-') == std::string::npos, "no team to come from: never a dash for a name: %s", x.c_str());
        }
    }

    // ---- every shipped language: whole, in the code's own keys (es.json's are the code's: lang_extract.py --check)
    {
        std::vector<std::string> k = keys_of(es_file);
        for (const char *code : {"es", "pl", "ru", "it", "cy", "de", "cs"}) {
            std::string text = slurp((std::string("..\\data\\lang\\") + code + ".json").c_str());
            Table t2;
            LoadResult q = load(t2, text, k);
            CHECK(q.ok && q.ignored == 0 && q.missing == 0 && q.good == static_cast<int>(k.size()) && k.size() > 1000,
                  "%s.json: ok=%d good=%d ignored=%d missing=%d of %zu%s%s", code, q.ok, q.good, q.ignored, q.missing, k.size(),
                  q.notes.empty() ? "" : ": ", q.notes.empty() ? "" : q.notes[0].c_str());
            const std::string c2 = code;
            CHECK(t2.needs_font == (c2 == "pl" || c2 == "ru" || c2 == "cs"), "%s.json: needs_font %d", code, t2.needs_font);
            CHECK(t2.game_draws == (c2 != "ru"), "%s.json: game_draws %d", code, t2.game_draws);
        }
    }

    // ---- the shipped Spanish file
    const std::string &es = es_file;
    CHECK(!es.empty(), "es.json readable");
    {
        // keys = the file's own keys (es.json holds every English key the code asks: tools/lang_extract.py --keys):
        // every entry must pass
        std::vector<std::string> k2 = keys_of(es);
        CHECK(k2.size() >= 990, "es.json's English keys: %zu", k2.size());
        Table all;
        LoadResult r1 = load(all, es, {});
        Table again;
        LoadResult r2 = load(again, es, k2);
        CHECK(r1.ok && r1.ignored == 0 && r1.good >= 990, "es.json no key list: good=%d ignored=%d", r1.good, r1.ignored);
        CHECK(r2.ok && r2.ignored == 0 && r2.missing == 0 && r2.good == r1.good, "es.json with its keys: ignored=%d missing=%d", r2.ignored, r2.missing);
        CHECK(!again.needs_font, "es holds an em dash and a euro sign, both in the built-in font: needs_font false");
        Lang es_l = lang_of("es");
        es_l.table = &again;
        CHECK(std::strcmp(tr(es_l, " grid"), "") == 0, "es: ' grid' is an empty translation");
        set_table("es", again);
    }

    // ---- stored texts: a story is written in English and in the local language, tagged with that language; a
    // save from before the tag (1.2.5) reads as Spanish; a story in another language than the one shown reads English
    {
        std::string base = argc > 1 ? slurp(argv[1]) : std::string();
        swofty::json::Error err;
        ss::Value baseline = swofty::json::parse(base, &err);
        CHECK(baseline.is_object(), "baseline readable (argv[1])");
        ss::State st;
        std::string error;
        CHECK(ss::init(st, baseline, "f1_career_2026", 77, &error), "init: %s", error.c_str());
        ss::Settings s;
        CHECK(st.local_lang == "es" && st.view_lang == "en", "defaults: written in es, shown in en");
        ss::season_preview(st, s);
        CHECK(!st.news.empty(), "the preview writes news");
        if (!st.news.empty()) {
            const size_t last = st.news.size() - 1;
            const ss::NewsItem n0 = st.news[last];
            CHECK(n0.lang == "es" && n0.title_es != n0.title_en && !n0.title_es.empty(), "new story: English and Spanish, tagged es: %s / %s",
                  n0.title_en.c_str(), n0.title_es.c_str());
            CHECK(st.news[last].title == n0.title_en, "shown in English by default");
            ss::localize(st, "es");
            CHECK(st.news[last].title == n0.title_es && st.news[last].body == n0.body_es, "shown in Spanish");
            ss::localize(st, "de");
            CHECK(st.news[last].title == n0.title_en, "a language the story isn't written in: English");
            ss::localize(st, "es");
            ss::Value v = ss::to_json(st);
            CHECK(!v["news"][last]["lang"].is_string(), "a Spanish story's save has no tag (the 1.2.5 format)");
            CHECK(v["news"][last]["title_es"].as_string() == n0.title_es, "its Spanish is saved");
            ss::State old;
            CHECK(ss::from_json(old, v), "the save reads");
            CHECK(old.news.size() == st.news.size() && old.news[last].lang == "es", "no tag: Spanish");
            ss::localize(old, "es");
            CHECK(old.news[last].title == n0.title_es, "an old save shown in Spanish: its Spanish");
            v["news"][last]["lang"] = std::string("de");
            v["news"][last]["title_es"] = std::string("DEUTSCH");
            ss::State de_st;
            CHECK(ss::from_json(de_st, v), "a save with a German story reads");
            CHECK(de_st.news[last].lang == "de", "the tag is read");
            ss::localize(de_st, "es");
            CHECK(de_st.news[last].title == n0.title_en, "a German story shown in Spanish: English");
            ss::localize(de_st, "de");
            CHECK(de_st.news[last].title == "DEUTSCH", "and in German: its German");
            ss::Value v2 = ss::to_json(de_st);
            CHECK(v2["news"][last]["lang"].as_string() == "de", "the tag is saved again");
        }
        // the press question keeps its tag the same way
        {
            ss::State ps;
            CHECK(ss::init(ps, baseline, "f1_career_2026", 77, &error), "init press");
            ss::State::Press q;
            q.id = 1;
            q.topic = "future";
            q.question_en = "Q?";
            q.question_es = "¿P?";
            q.answers_en = {"a", "b", "c"};
            q.answers_es = {"x", "y", "z"};
            q.options = {"1", "2", "3"};
            ps.press = q;
            ss::localize(ps, "es");
            CHECK(ps.press->question == "¿P?" && ps.press->answers[0] == "x", "press: Spanish");
            ss::Value pv = ss::to_json(ps);
            CHECK(!pv["press"]["lang"].is_string(), "press: no tag for Spanish");
            pv["press"]["lang"] = std::string("de");
            ss::State pd;
            CHECK(ss::from_json(pd, pv) && pd.press && pd.press->lang == "de", "press: the tag is read");
            ss::localize(pd, "es");
            CHECK(pd.press && pd.press->question == "Q?" && pd.press->answers[0] == "a", "press in German shown in Spanish: English");
            ss::State po;
            pv["press"].erase("lang");
            CHECK(ss::from_json(po, pv) && po.press && po.press->lang == "es", "press without a tag: Spanish");
        }
        // the local language is the one the market writes in
        ss::State st2;
        CHECK(ss::init(st2, baseline, "f1_career_2026", 77, &error), "init 2");
        st2.local_lang = "de";
        ss::season_preview(st2, s);
        if (!st2.news.empty()) {
            const ss::NewsItem &n = st2.news.back();
            CHECK(n.lang == "de" && n.title_es == n.title_en, "local language without a table: tagged de, English text");
        }
    }

    // ---- code_of_game
    struct { const char *g, *f; } codes[] = {{"eng", "en"}, {"spa", "es"}, {"fre", "fr"}, {"ger", "de"}, {"ita", "it"}, {"bra", "pt"}, {"por", "pt"}, {"pol", "pl"}, {"jpn", "ja"}, {"chi", "zh"}, {"rus", "ru"}, {"cze", "cs"}, {"wel", "cy"},
                                             {"mex", "es"}, {"jap", "ja"}, {"zhs", "zh"}, {"dut", "nl"}};
    for (auto &x : codes)
        CHECK(code_of_game(x.g) == x.f, "code_of_game(%s)", x.g);
    // ---- 1.3.0: the nine states of a move
    {
        using v13::Status;
        using ss::Stage;
        struct { Stage stage; bool in_game, refused; Status want; bool solid; } moves[] = {
            {Stage::rumour, false, false, Status::rumour, false},     {Stage::talks, false, false, Status::negotiating, false},
            {Stage::agreed, false, false, Status::pending, true},     {Stage::official, false, false, Status::confirmed, true},
            {Stage::official, true, false, Status::completed, true},  {Stage::collapsed, false, true, Status::rejected, false},
            {Stage::collapsed, false, false, Status::cancelled, false}, {Stage::rumour, true, true, Status::rumour, false}};
        for (auto &m : moves) {
            Status got = v13::status_of(m.stage, m.in_game, m.refused);
            CHECK(got == m.want && v13::status_solid(got) == m.solid, "stage %d (in game %d, refused %d) reads %s", static_cast<int>(m.stage), m.in_game,
                  m.refused, v13::status_name(got));
        }
        for (int i = 0; i < v13::kStatusCount; ++i)
            CHECK(v13::status_name(static_cast<Status>(i))[0] && (v13::status_colour(static_cast<Status>(i)) & 0xFF) == 0xFF, "state %d has a name and a colour", i);
    }

    CHECK(code_of_game("xyz").empty() && code_of_game("").empty() && code_of_game("ENG").empty(), "unknown code");

    std::printf(failures ? "%d check(s) failed\n" : "all text checks passed\n", failures);
    return failures ? 1 : 0;
}
