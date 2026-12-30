# Silly Season for F1 25 (Swofty Launcher)

![Silly Season](docs/logo-header.png)

A living driver market for F1 25's **Career mode**. Through the season rumours appear; some turn into talks and official
signings, others are denied. Veterans announce their retirement, impatient teams sack underperforming drivers and the
academies promote their F2 youngsters. When a new season starts, the game's grid really changes. And you are part of it:
teams make you offers, your boss judges you and the paddock remembers.

- **Addon:** `alexs.silly-season` 1.4.5
- **Requires:** Swofty Launcher 1.13.8 or later and F1 25 on Steam
- **Careers:** Driver Career and My Team (where the game makes the moves: see Known limits) for 2026 (`f1_career_2026`) and 2025 (`f1_career_2025`), and Progressive
  Career on the Swofty Seasons (`swofty.swofty-seasons-progressive`) in history mode. Careers from other addons keep
  their own market.

## New in 1.4.5

- **Retirements by hand:** talk a driver who stops into one more year, or have anybody retire, from Grid > Contracts.
- **A guide:** what you can do in the F7 panel and where, on one page. It opens by itself the first time.

## New in 1.4.3

- **Contracts by hand:** say how many years a driver signs for, let two drivers change places in one go, and renew
  anybody from Grid > Contracts.
- **Fairer grudges:** without Any Team Transfers, a team you couldn't sign for no longer holds it against you.

## New in 1.4.2

- **Signings by hand:** say who takes a seat next season, and the market moves around it. Young drivers can change
  academy too.
- **Your agent:** ask for a team, something better or a new deal, and your agent works at it race after race.
- **The yearbook:** each season on one page, made for a screenshot.

## New in 1.4.0

- **Contract offers:** in your contract's last season teams make you real offers, and you accept, bargain or use them with
  your own team. You sign in the game's own contract menu.
- **Your boss** sets a goal for the season, trusts you more or less, answers what you ask for and remembers what you say.
- **New generations:** the invented drivers keep developing in F1, and a few become champions.
- **A paddock with a memory:** each driver's card has a Story page with his milestones and rivalries.

## New in 1.3.0

- **A new F7 panel**, designed from scratch: a front page with the story of the moment, six sections, big letters and
  each team's colour.
- **Everything that comes on screen has a new look and waits its turn**: one thing at a time, the most important first.
- **Notifications:** a bell in the panel keeps every story, read or unread, so nothing is missed.
- **Reports around each race**, and settings for what comes on screen, where and how big.
- **Progressive's Single season careers** are followed as the game plays them.

See [CHANGELOG.md](CHANGELOG.md) for all changes.

## New in 1.1.0

The biggest update so far. In short (every change is in [CHANGELOG.md](CHANGELOG.md)):

- **The real season:** race results, standings and secret meetings come from your career, and the panel shows the game's
  own driver ratings.
- **A deeper market:** driver personalities, team plans, the domino effect, deadline day, outlets that keep score,
  season awards, academies and reserve drivers, sister-team swaps, sponsors and team principals.
- **History mode** for Progressive Career on the Swofty Seasons (2008 to 2026).
- **An F7 hub** with driver and team cards, search, and overlays (redesigned in 1.3.0).
- **Other addons:** their drivers join the market, My Team's own team is the twelfth team, and F2 Revamp is supported.
  Checked on 24 Dec with Progressive Career 0.12.18, F2 Revamp 0.9.5, Career Mode Editor 0.4.21, the Swofty Seasons
  2008 to 2024 and Swofty Launcher 1.13.25.
- **Fixes from your reports:** sackings and signings the game refuses are taken back, My Team no longer announces moves
  that never happen, and driver progression no longer overwrites the game's ratings.

## Install

1. Drag `dist/alexs.silly-season.swoftyaddon` onto the launcher window, or run:
   ```
   swofty addons install dist/alexs.silly-season.swoftyaddon
   swofty addons enable alexs.silly-season
   ```
2. Press **Play**. Start a new career or load one.

## In the game

The news comes to you without opening any menu:

- **Mails in your Team HQ inbox** from a paddock insider:
  - **Market preview** at the start of every race weekend (practice 1): what happened since the last race.
  - **Market radar** after every race: open talks, the driver stock (who is rising and who is falling), who is under
    pressure and whose contract is running out.
  - **The new grid** when the season's moves are settled: next year's grid and every change.
  - They are the game's own mails: Silly Season adds its mail groups to the database and fills their text live.
- **What comes on screen at Team HQ**, one thing at a time and the most important first. Never during a session or over
  the panel:
  - **Bands** for signings, renewals, retirements, farewells, sackings and stand-ins.
  - **White cards** for what is about you: a team that starts or stops wanting you, your own news, and the press, whose
    question you answer with 1, 2 or 3.
  - **Reports** after each race (what changed for you, then the market) and, on a later visit, before the next one (what
    is at stake).
  - **Full-screen moments:** the awards, the yearbook, the new season's cover, next season's grid team by team, and the market's
    summary when it closes. Enter, Esc or A skips them.
  - A thin **strip** for the smaller news and deadline day, and a small **card** with the latest headlines when you
    arrive.
  - At most three stories a visit besides your own; the rest wait on the panel's bell. **News on screen** picks what
    shows (important, everything, only mine or nothing), **Where it shows** the corner and **Size on screen** how big.
- **The market panel: F7** (or the key you pick in **Panel key**, or **Back + Y** on a controller), outside sessions and
  while a session is paused. It fills the screen and has six sections:
  - **Home:** the story of the moment, your situation, what is new since your last visit and the contracts that end. **H**
    (RT on a controller) opens the guide.
  - **Market:** every move with its state (rumour, talks, agreed, confirmed), the season's timeline and the news.
  - **Your future:** who wants you and how much, your boss, the offers, your agent, the press and your career. You can
    follow teams here.
  - **Grid:** the drivers and their value, the teams, next season's line-ups, the contracts and the championship. On next
    season's, Enter or A on a seat chooses its driver, **X** gives it back to the market and **Z** all of them; **G** plays
    the grid again and **V** checks every seat against the game's. In the contracts, **X** renews a driver, talks one who stops
    into another year or has him retire.
  - **Scouting:** who fits your team, Formula 2 and the free drivers. **M** moves a young one to another academy.
  - **Archive:** past moves, records, awards and each season's yearbook (**J**).
  - **The bell** (N, or Y on a controller): every notification, with filters, and what you haven't read.
  - **Driver and team cards** open from almost anywhere, and two of them can be compared (C). A driver's card has a
    second page, **Story** (Tab, LT or RT).
  - Q/E or LB/RB change section, Tab or LT/RT its pages, the arrows or the d-pad pick, Enter or A opens and / or X
    searches. F7, Esc or B closes it. The mouse works everywhere.
- **The Team HQ tab shows unread news:** `SILLY SEASON (3)`.
- **SILLY SEASON tab in Team HQ** (after STANDINGS). The manifest adds it to 2026 careers; for 2025 careers the plugin
  adds it with a `hub.tab` record that reuses the same template.
  - **Silly Season:** change the value with left or right to open each report as a pop-up.
  - Intensity, rumours, mid-season changes and protect your team-mate.
- **Pop-ups back at Team HQ:** off by default, because the mails already bring the news. Turn them on for all news or
  official news only.
- **ADDON SETTINGS** (main menu, under Career) holds every option, in five sections (Market, Teams and drivers, News and press, Team HQ screens, Panel and language): mails, the panel, what comes on screen, effects (turn them off on slower PCs), pop-ups, driver progression and who runs the market (keep **Silly Season**: with **The game** the game also retires and sacks drivers on its own, which can clash with the market). Mails turn on or off after restarting the game.

## A season of Silly Season

| When | What happens |
|---|---|
| Season start | Preview: which drivers are out of contract and which seats are in play |
| From race 2 | Rumours, few at first and more as the season goes on; some true, some false |
| 15 % – 70 % | Drivers **under pressure** when their team-mate clearly beats them |
| From 30 % | **Your future:** teams watching you, or your team wanting to renew you |
| From 35 % | **Contract offers**, when yours ends this season: up to two from other teams, and your own team's new deal |
| Any race | **Stand-ins:** a driver misses a race and the team's reserve steps in, then gives the seat back |
| From 20 % | Some rumours become talks; others cool off |
| 40 % – 65 % | Sacking window: a driver on a bad run can lose his seat straight away |
| From 55 % | Official renewals |
| From 60 % | Retirement announcements and official signings for next year |
| Last race | The market closes and the final grid is published |
| First Team HQ of the new season | Silly Season applies the seat changes in the game |

### How teams decide

- Teams pick in order of attraction (car performance and prestige). Ferrari, McLaren and Mercedes choose before Haas.
- Each candidate gets a score from his real ratings in the game (pace, racecraft, awareness and experience), recent
  form, age, room to grow and whether he is already in the team.
- **Academies:** Red Bull and Racing Bulls, Mercedes, Ferrari, McLaren, Alpine, Williams, Audi and Aston Martin prefer
  their youngsters. Racing Bulls works as the junior team and rarely signs veterans.
- **Contracts:** a driver signed for next year stays. A clearly better team can buy out a top driver's contract, which
  frees his old seat.
- **Retirements:** from 34, more likely the older and slower the driver. A veteran left without a seat usually retires.
- **Form:** from your career's real race results, read from the game's standings at every Team HQ. If they can't be
  read, Silly Season simulates the race from car and driver level.
- **When a race counts:** once the weekend's race is run. Practice or qualifying alone doesn't move the market.
- **Your seat is never touched.** Your team-mate can change unless you turn on **Protect my team-mate**.
- **The grid comes from your save:** at every Team HQ Silly Season reads who sits in each seat, so transfers made with
  the Career Mode Editor, other addons' line-ups and a season already under way are part of the market. In My Team your
  own team shows in the panel and your team-mate is never signed by another team.

### Your offers

They come in your contract's last season, or after you break it in the game, once Silly Season has read it at Team HQ
(F7 > Your future > Offers).

- **What an offer says:** your role (number one, equal or number two), who would drive beside you as things stand, and
  the place in the standings they expect. The years and the money are the game's.
- **What you can do:** accept, turn it down, ask once for a better role or an easier goal (they answer after the next
  race, and may walk away), or use it with your own team, which bids more or takes it badly. You have three races, two
  near the end of the season.
- **If you accept,** the team keeps a seat for you and yours goes on the market. **Sign in the game's contract menu** when
  your contract ends. The game lists two or three teams of its own choice; with **Any Team Transfers** on, all of them.
- **At the new season** the market looks at where you are. At the team you agreed with, you kept your word, and at the
  end of that year they judge whether you did what they expected. If you are still at your old team because
  the game didn't offer you the move, nobody minds. The same goes for a third team without **Any Team Transfers**: the game may not have listed the one
  that waited. With it on you could sign for anybody, so that team won't call you for three seasons.

### Your boss

- Your team principal sets a goal for the season (the team's place, and beating your team-mate when that is fair).
- **Trust**, from 0 to 100, moves with your results against what the car can do, with the duel against your team-mate, with
  what you tell the press and with the promises you keep. 40 to 60 is the ordinary.
- With 40 or more your team offers you a new deal between 35 % and 60 % of the season; with less, it tells you there won't
  be one.
- Ask for a team-mate or for reinforcements and you get an answer in a race or two: they try, or they say why not.
- Say that you stay and leave, and that team holds it against you for three seasons.

Offers and your boss are for Driver Career, and for Progressive after its real seasons. My Team, real seasons and Single
season careers don't have them. Each has its own setting, and with it off that part plays as in 1.3 (an offer you had
already accepted still counts until the new season).

### Generations and memory

- **Invented drivers** each get a career when they are born, and nobody tells you which: early, steady, late or a promise
  that never comes true. They improve every winter, racing helps, and from 33 they fade. Their ratings are written into the
  game at each new season. The game's own drivers are left to the game.
- **Milestones** (debut, first win, title, sacking, farewell...) and **rivalries** (their cause and how bad they are) stay
  on each driver's card. A rivalry grows with new reasons, cools down without them and can end in peace.

### History mode: Progressive Career on the Swofty Seasons

Progressive Career 0.12.18 moves through the real seasons from 2008 to 2026 and puts each year's real line-up on the grid.
In its careers Silly Season tells that story instead of writing its own:

- Next year's real moves come out through the season: rumours from the outlets, talks, then the official signing,
  each at its own moment. Debuts are settled late, as rookies' seats usually are.
- Real retirements are announced mid-season, and drivers who lose their seat are off the grid when it closes.
- The real mid-season stand-ins and swaps are announced before their race, scaled to your calendar.
- The tabloids still print stories that won't happen, and deny them later.
- Team names, car pace and driver ratings are each year's real ones (from Progressive's data). The season addons'
  drivers (Schumacher, Barrichello, Kovalainen, Vettel, Räikkönen, Kubica...) are part of the market, with their
  real nationality and age.
- Silly Season never writes a seat while the real years last: Progressive does. Stand-ins, new talents and sackings
  of its own stay off.
- From 2026 on, Progressive leaves the grid free and Silly Season's own market takes over.
- Silly Season tells the year from the drivers' looks on your grid at the first Team HQ, and reads Progressive's
  `data/years.json` from the game folder. Without it, Silly Season stays out of the career.

### Press conferences

After a few races the press asks you about the market. A card at Team HQ asks you, the
panel keeps it under Your future, and the question stays open for two races. Four kinds:

- **Your future:** commit to the team and your renewal is talked about; listen to offers and more teams show interest.
- **Rumours about your team-mate:** say "he should go now" and a feud starts; he will look for a way out even under
  contract.
- **Your ideal team-mate:** pick one of three available drivers and the team will consider him for the seat.
- **Other drivers' moves:** criticise a driver and a rivalry starts; he will be less keen on being your team-mate.

Answer on that card, in the F7 panel (1, 2, 3, click or controller) or on the **Press conference** row of the Team HQ tab, after reading
the question in the "Press conference" report. F1 25's own press conferences only exist in Braking Point and the My
Team intro, so this one is Silly Season's own.

### New talents, F2 and engineers

- **New talents:** every season 17 to 19 year-olds with their own names join F2. They are the game's fictional reserve
  drivers, renamed live (only those with a name key of their own). The game keeps their nationality, face and three
  initials, so the new surname starts with those letters. Two of them are women and get female names. Their new ratings
  drive the market at once and reach the game when they get an F1 seat (a reserve has no ratings row in the career
  until he races).
- **Simulated F2:** the leader is announced mid-season, the champion and podium at the end. The top three have a better
  chance of stepping up to F1.
- **Invented technical directors** with a level. Each season there can be a technical move: a good director at a small
  team leaves for a richer one, and next year's car shows it.

### Money, clauses and feuds

- **Drivers with sponsors:** some fictional drivers bring money, and teams with a small budget value them more.
- **Exit clauses:** some signings of top drivers include a clause tied to the team's position in the constructors'
  championship. If the team misses it, the driver is free even under contract.
- **Feuds:** team-mates of similar level can clash. The worse the rivalry, the less likely that they share a garage again,
  and at its worst the slower one asks to leave.

### Outlets, money and the review

- **Every rumour comes from a fictional outlet with a reliability:** The Pit Wall and Paddock Confidential (high),
  Full Throttle (medium), Box Box Daily and Grid Gossip (low). True rumours mostly come from the reliable outlets and
  false ones from the tabloids.
- **Signings and sackings include quotes from team management**, always by role and never by a real person's name.
- **Estimated salaries** from the driver's level and the team's prestige.
- **Market review** when each season closes: signing of the year, biggest leap, bet for the future and retirements.

### On track (needs UDP telemetry)

With **On-track reputation** on (experimental, off by default) and the game's **UDP Telemetry** turned on (Settings > Telemetry
Settings > UDP Telemetry: On), Silly Season counts what happens in your races:

- **Overtakes** raise a driver's form and value a little, and past half distance the season's best overtaker makes the
  news.
- **Incidents** (every collision a driver is involved in) cost form. The third and fifth of a season make a story, and a
  driver with many is a worry for teams fighting at the front.
- **Mechanical failures** don't count against the driver's form: the team takes the blame, and a team's third breakdown
  of the season makes a reliability story.
- Driver cards show the season's overtakes, incidents and mechanical DNFs.

Only races count, from lights out to the end of the race. The game reports an overtake at every change of the running
order, so each pair of cars counts once per fight: a place swapped back and forth within 30 seconds doesn't count, and
neither does anything while the game is paused or before a flashback or a restart. Only the drivers of your career's
grid count; cars another addon's entry list adds are left out, and the log names them. Without UDP telemetry nothing
changes: the market runs on results alone, as before.

### Intensity

- **Realistic:** 4 to 8 changes per winter, few false rumours and at most one sacking per season.
- **Lively:** more signings, more false rumours, more buy-outs and up to 2 sackings.
- **Chaos:** anyone can end up anywhere, cars change a lot from year to year and up to 3 sackings.

## Files

```
silly-season/
├── swofty.json            manifest: options, the Team HQ tab and the DLL
├── data/baseline.json     grids, academies, contracts and ratings (editable)
├── data/ui/               the overlay's own soft-shadow and glow textures (made by tools/make_ui_textures.py)
├── data/fonts/            Sofia Sans (SIL Open Font License), cut down by tools/make_look_fonts.py
├── db/emails.json         mail groups in the game's inbox (made by tools/make_emails.py)
├── assets/lang.json       the mails' default texts
├── native/
│   ├── silly_season.dll   the compiled plugin
│   ├── build.bat          builds with MSVC; "test" also runs the simulations, "preview" draws the panel to SVG
│   ├── include/           Swofty SDK (MIT), with a one-line MSVC patch
│   ├── src/market.*       the market engine (plain C++, no game calls)
│   ├── src/text.*         every text the player reads
│   ├── src/plugin.cpp     the link to F1 25: events, seats, the Team HQ tab, pop-ups and saving
│   ├── src/kit.inl        what the panel and the overlays share
│   ├── src/v13/           the F7 panel and everything that comes on screen
│   ├── src/overlays.inl   which of them shows, and when
│   └── tests/             sim_test.cpp (76 careers of 10 seasons with checks), overlay_preview.cpp
└── tools/
    ├── extract_gamedb.py  reads a COPY of gamedatabases.2025.bin
    └── make_baseline.py   writes data/baseline.json
```

### Editing contracts, academies or team attraction

`data/baseline.json` is read every time the game starts. You can edit the contracts in
`careers.f1_career_2026.contracts`, the teams' `prestige` and `performance` or the drivers' `academy`. Changes apply to
**new** careers; careers already started keep their own state.

To rebuild it from your game, always work on a copy of the database:

```
python -I tools/extract_gamedb.py ../_swofty-ref/tools copy/gamedatabases.2025.bin gamedb.json
python -I tools/make_baseline.py gamedb.json data/baseline.json
```

## Building

You need Visual Studio 2022 or later with **Desktop development with C++**.

```
native\build.bat                       builds native\silly_season.dll
native\build.bat test                  also builds and runs the simulations
native\build.bat preview <dir> [en|es] draws the whole panel and everything that comes on screen into SVG files
```

To package:

```
python -I -X utf8 ../_swofty-ref/tools/pack_addon.py . dist
```

## Translating Silly Season

Every text the addon shows lives in a file, `{ "English text": "translation" }`, so you can translate it without
touching any code. Silly Season ships English, Spanish (`data/lang/es.json`) and automatic translations into Polish,
Russian, Italian, Welsh, German and Czech. Those six were made by a machine: corrections are very welcome (issue #1 of
[aleex0428/silly-season](https://github.com/aleex0428/silly-season/issues/1)).

**Where your file goes.** `$DATA/addon-storage/alexs.silly-season/lang/<code>.json`, for example `lang/pl.json`. Put
it there **before you launch the game** (the launcher moves that folder in at launch). It works for the languages
the addon lists (Español, Polski, Русский, Italiano, Cymraeg, Deutsch, Čeština) and for the ones the game itself has
(fr, pt, nl under Automatic): such a file wins over the shipped one, entry by entry (what it doesn't have reads as
the shipped text), and updates never touch it. Pick the language in the addon's **Language** setting: Automatic (the
game's language, else English), English, one of the listed ones, or **Own file**, which loads only `lang/custom.json`.
A language the addon doesn't have (Hungarian, say) is tried as `lang/custom.json` with the setting on **Own file**,
whatever language the game runs in; a file named `lang/hu.json` is never read. It applies the next time a career loads,
and `swofty/loader.log` says how many texts were good, ignored and missing.

**Start and keep a file.** The tools are not in the published addon: download or clone this repository and run the
scripts from its `tools` folder (Python 3.9+). They write `lang/` in the folder you run them from; copy the file to the
storage folder above. To use the installed addon's texts instead of the repository's, add `--lang-dir <the addon's
data/lang folder>`.

```
python lang_template.py --lang custom        writes lang/custom.json: every English text with a null to fill in
python lang_template.py --update lang/custom.json   after an update: adds the new texts, drops the removed ones
python lang_check.py lang/custom.json        checks it before you play or send it
python lang_check.py lang/custom.json --lang-dir "<installed addon folder>/data/lang"
```

`null` means "not translated": the addon shows English there (an empty `""` is a real translation that shows
nothing). `--update` copies the file to `.bak` first (`.bak2`, `.bak3`… if one exists, never overwriting it), lists
what it drops together with your translation of it, and does nothing when there is nothing to change. `lang_check.py`
exits 0 when there are no errors; `--strict` makes its warnings errors too.

**The rules**
- **Placeholders** (`%1`, `%2`… and `%s`, `%d`, `%.1f`) must be there exactly as in the English: the same numbers
  (you may move them or repeat one) and the same `%s`/`%d`/`%f` in the same order (a percent sign in one of those
  texts is `%%`). An entry that breaks this is ignored, the English shows, and the log says so. A broken JSON file is
  ignored whole. A translation can't break the game.
- **Context keys** like `"news_tag|OUT"` are the text `OUT` in the context `news_tag` (the same English word may
  need two translations). Translate the value as the text only: it carries no context.
- **Spaces** at the start or end of a text stay (`" (since "` is glued to the next piece). Keep headlines about as long
  as the English: a headline fits about 44 characters, and `lang_check.py` warns about longer ones.
- **Letters** outside Latin-1 (Cyrillic, ő, ğ, ŵ…) are drawn with the bundled fonts (Sofia Sans) in the F7 panel and the
  addon's notices. The mails, the pop-ups and the lines in Team HQ's menu use the game's own font: it has the letters of
  Polish, German, Italian, Spanish and Welsh and most of Czech's, but almost no Cyrillic or Greek, so a language that
  needs those shows English there.

**Sending it.** Open a GitHub issue or a pull request at
[aleex0428/silly-season](https://github.com/aleex0428/silly-season) with your file (a new language or a correction),
and say which game version you tried it in.

## Where the state lives

- `$DATA/addon-storage/alexs.silly-season/careers/<career>.json`: the launcher keeps it between sessions.
- Also in the core's per-career data (`$DATA/careers/data/<career>/alexs.silly-season.json`), which travels with the
  save in the save vault.
- Log: look for `[silly-season]` lines in `swofty/loader.log` in the game folder, or run `swofty logs`.

## Known limits

- If you load an older save, the market state doesn't go back with it.
- **The career needs Silly Season:** the launcher warns before Play if you turn it off for a career that uses it.
  Playing that career without it lets the game's grid drift away from the market.
- **Two careers with the same driver** can share one id on the current Swofty core. If a saved market is ahead of the
  career you load, Silly Season starts a fresh market for it rather than mixing them.
- **Reading the grid** uses the game's entrant rows as Swofty's experimental game headers lay them out. If a game update
  moves them, Silly Season notices, keeps its own grid and says so in the log (`real grid: not read`).
- **My Team:** Silly Season follows the game's own market. It tells the rumours, talks and odds, and reports each move as official once
  the driver turns up in his new car. Your own team is never touched. With **Who runs the market = Silly Season** the
  game's retirement and sacking lists are emptied in every mode (the `career.market` record can't tell My Team apart), so
  in My Team nobody retires or is sacked; choose **The game** if you want the game to do both there.
- **Driver progression** moves Silly Season's own view of each driver (value, interest, cards). Only the new talents'
  ratings are written into the game: the game develops its own drivers, and Swofty can't read where it took them.
- **A seat the game refuses at the new season** is taken back: the market follows the game's grid, and a signing you
  had already read about turns into a "DEAL OFF" story.
- **Who runs the market = Silly Season** empties the game's own retirement and sacking lists (the `career.market`
  record, experimental in Swofty). If something looks wrong, switch it to **The game** and restart.
- **The panel and what comes on screen** use Swofty's experimental overlay. It draws with Frame Generation on since launcher 1.8.25.
  If they never show on an NVIDIA card with DLSS, update the launcher to 1.8.38 or later.
- **Stand-ins:** the Swofty core takes the regular driver off the grid while the reserve races and signs him again when
  he returns, so in the game's data his contract becomes a new one. Silly Season keeps the original contract. Turn off
  **Stand-ins** if you prefer.
- **New talents:** the new name is a live text change, applied only while the career is loaded. The age the game shows
  is still its row's, and the initials don't change.
- **Your seat and your signature are the game's.** Silly Season's offers change the market around you, but it never moves
  you: you sign in the game's contract menu, and it can't add a team to that menu.
- The current Swofty core doesn't announce the end of each weekend or season: everything is worked out at Team HQ from
  the current round.
- **Ratings:** Silly Season reads each driver's ratings from the career with the game's own functions (Swofty's
  experimental game headers), so cards show the game's **Rating** next to the **Market value**. If a game update moves
  them, it keeps its own numbers and says so in the log (`game ratings: not read`).
- **Your contract's end year** is the game's own, read at Team HQ in Driver Career. The other drivers' are Silly Season's.
