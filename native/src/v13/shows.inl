// 1.3.0: the one queue of everything that comes on screen by itself (queue.hpp). It picks the next one and starts it; the
// drawing is each overlay's own. Included by overlays.inl; paint thread only.

namespace shows {
using ovl::Show;
using v13::ShowKind;

v13::Visit visit;
UiShow now; // the one on screen
ss::NewsItem review;   // the season's summary (onscreen.inl)
v13::UiBefore stakes;  // the report before a race on screen: the data drops it once the career knows
int before_shown = 0;  // the race whose "before" report was on screen, until the career says so

void reset()
{
    visit = {};
    now = {};
    before_shown = 0;
}

// a story is on screen (not a ceremony, the report or a question)
bool telling() { return now.id != 0 && (ovl::current == Show::band || ovl::current == Show::story || ovl::current == Show::yours || ovl::current == Show::strip); }

void stop()
{
    if (ovl::current != Show::awards && ovl::current != Show::book && ovl::current != Show::cover && ovl::current != Show::summary)
        ovl::current = Show::none;
    now = {};
}

void start()
{
    using ovl::current;
    const auto t = std::chrono::steady_clock::now();
    ovl::at = t;
    switch (now.kind) {
    case ShowKind::band:
        current = Show::band;
        band::start(std::move(now.band), g_ov.shows.size());
        break;
    case ShowKind::strip:
        current = Show::strip;
        ovl::strip = std::move(now.strip);
        break;
    case ShowKind::story:
    case ShowKind::yours:
        current = now.kind == ShowKind::yours ? Show::yours : Show::story;
        ovl::story = std::move(now.story);
        ovl::told = std::move(now.told);
        break;
    case ShowKind::interest:
        current = Show::interest;
        ovl::alert = std::move(now.alert);
        break;
    case ShowKind::press:
        current = Show::press;
        ovl::press_shown = g_ov.press_id;
        ovl::press_answered = -1;
        break;
    case ShowKind::report:
        current = Show::report;
        ovl::report_shown = g_ov.report.id;
        visit.reported = true;
        break;
    case ShowKind::before:
        current = Show::before;
        stakes = g_ov.before;
        before_shown = stakes.id;
        {
            std::lock_guard lock(g_notice_lock);
            g_notice_requests.push_back({now.at.career, NoticeRequest::What::before, {before_shown}});
        }
        break;
    case ShowKind::summary:
        current = Show::summary;
        review = std::move(now.story);
        keyboard::take();
        break;
    case ShowKind::awards:
        current = Show::awards;
        ovl::awards_local = g_ov.awards_pending;
        keyboard::take();
        break;
    case ShowKind::book:
        current = Show::book;
        ovl::book_local = g_ov.book_pending;
        keyboard::take();
        break;
    case ShowKind::cover:
        current = Show::cover;
        ovl::cover_local = g_ov.cover_pending;
        keyboard::take();
        break;
    case ShowKind::reveal: // drawn from the next frame on, by paint() itself
        ui4::reveal_on = true;
        ui4::reveal_manual = false;
        ui4::reveal_at = t;
        keyboard::take();
        break;
    }
    if (now.id > 0) {
        std::lock_guard lock(g_notice_lock);
        g_notice_requests.push_back({now.at.career, NoticeRequest::What::shown, {now.id}});
    }
}

// nothing is on screen: the most important of what waits, if anything does
void next()
{
    std::deque<UiShow> &q = g_ov.shows;
    if (g_ov.screen_level < 0) { // nothing on screen: it is all on the bell
        q.clear();
        return;
    }
    v13::settle(q, g_ov.stamp, visit);
    // a story he read on the panel meanwhile, or that the market took back
    q.erase(std::remove_if(q.begin(), q.end(), [](const UiShow &w) {
                const v13::UiNotice *n = w.id ? g_ov.notices.with(w.id) : nullptr;
                return w.id && (!n || !n->unread);
            }), q.end());
    // what isn't a story waits in the data itself; "Only mine" leaves just the question to him
    const bool matters = g_ov.screen_level > 0;
    const std::pair<bool, UiShow> fixed[] = {
        {g_ov.press_popup && g_ov.press_pending && ovl::press_shown != g_ov.press_id, {{0, ShowKind::press, 2, true}}},
        {matters && g_ov.reveal_pending && g_ov.grid_reveal, {{0, ShowKind::reveal, 4}}},
        {matters && g_ov.awards_pending && ovl::awards_local != g_ov.awards_pending, {{0, ShowKind::awards, 4}}},
        {matters && g_ov.book_pending && ovl::book_local != g_ov.book_pending && board::book_of(g_ov.book_pending), {{0, ShowKind::book, 4}}},
        {matters && g_ov.cover_pending && ovl::cover_local != g_ov.cover_pending, {{0, ShowKind::cover, 4}}},
        {matters && g_ov.race_report && g_ov.report.id > ovl::report_shown, {{0, ShowKind::report, 7}}},
        {matters && g_ov.race_report && g_ov.before.id && g_ov.before.id != before_shown && !visit.reported, {{0, ShowKind::before, 8}}},
    };
    const int at = v13::first_of(q);
    const UiShow *best = at >= 0 ? &q[static_cast<size_t>(at)] : nullptr;
    for (const auto &[waits, w] : fixed)
        if (waits && (!best || w.priority < best->priority))
            best = &w;
    if (!best)
        return;
    const bool queued = at >= 0 && best == &q[static_cast<size_t>(at)];
    UiShow picked = *best;
    if (queued)
        q.erase(q.begin() + at);
    now = std::move(picked);
    now.at = g_ov.stamp;
    visit.told += now.counts && !now.yours;
    visit.called = visit.called || now.call > 0;
    start();
}

} // namespace shows
