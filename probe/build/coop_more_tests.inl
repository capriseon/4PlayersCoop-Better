// Checks for the smaller co-op features. Included by coop_regression.cpp, which has expect().
#include "../coop_wheel.h"

void test_wheel() {
    using namespace coop_wheel;
    using Do = Swap::Do;
    using Answer = Swap::Answer;
    {
        Swap w;
        Seats s{kDriver, kFront, 1, true, 12.0f};
        expect(w.update(s, 900) == Do::Nothing && w.press(s, 1000) == Answer::Asks, "P2 asks.");
        expect(w.update(s, 1100) == Do::Nothing && w.update(s, 5000) == Do::Nothing && !w.busy(), "Nothing happens while P1 drives on.");
        s.gas = false;
        expect(w.update(s, 5100) == Do::Nothing && w.update(s, 5460) == Do::P2Back && w.back() == 1 && w.busy(), "He lets go: P2 climbs back.");
        s.back = 2;
        expect(w.update(s, 5500) == Do::Nothing, "One thing after the other.");
        s.p2 = 1;
        expect(w.update(s, 5700) == Do::SlideP1 && w.update(s, 5800) == Do::Nothing, "P1 slides over.");
        s.p1 = kNowhere;
        expect(w.update(s, 6200) == Do::Nothing, "On the way he sits nowhere for a moment.");
        s.p1 = kFront;
        expect(w.update(s, 6600) == Do::SeatP2, "The wheel is free.");
        s.p2 = kDriver;
        expect(w.update(s, 6700) == Do::Done && !w.busy() && w.takes(), "P2 drives.");
        expect(w.press(s, 9000) == Answer::Gives && w.update(s, 9010) == Do::P2Back, "And gives it back at once.");
        s.p2 = 2;
        expect(w.update(s, 9100) == Do::SlideP1 && w.p1Goal() == kDriver && w.p2Goal() == kFront, "The other way round.");
        expect(w.update(s, 10700) == Do::PutP1 && w.update(s, 10800) == Do::Nothing, "Whoever does not slide is put there, once.");
        s.p1 = kDriver;
        expect(w.update(s, 10900) == Do::SeatP2 && w.update(s, 11700) == Do::SeatP2, "Asked twice.");
        expect(w.update(s, 12800) == Do::Stuck && !w.busy(), "And not for ever.");
    }
    {
        Swap w;
        Seats s{kDriver, kFront, 1, false, 30.0f};
        w.press(s, 1000);
        expect(w.update(s, 3000) == Do::Nothing && w.update(s, 9100) == Do::NoAnswer, "Too fast for it.");
        w.press(s, 10000);
        expect(w.press(s, 10500) == Answer::Again && !w.asked(), "Never mind.");
        s.back = kNowhere;
        expect(w.press(s, 11000) == Answer::NoRoom, "No back seat.");
        s.back = 1, s.p2 = 2;
        expect(w.press(s, 11000) == Answer::No, "From the back seat it is not his to ask.");
        s.p2 = kFront;
        w.press(s, 12000);
        s.p2 = kNowhere;
        expect(w.update(s, 12100) == Do::NoAnswer, "He got out.");
    }
}

#include "../coop_clean.h"
#include "../coop_crew.h"

void test_clean() {
    using namespace coop_clean;
    Body a;
    a.fellMs = 1000;
    for (std::uint64_t t = 1000; t < 4000; t += 500) a.update(5.0f * static_cast<float>(t - 1000) / 1000.0f, 0, 0, false, t);
    expect(!a.moved && a.settled, "Down the stairs is not dragged.");
    a.update(a.x + 2.0f, 0, 0, false, 4500);
    expect(!a.moved && !a.hidden(), "A step is not enough.");
    a.update(a.x + 4.0f, 0, 0, false, 5000);
    expect(a.hidden() && !a.found(), "Dragged away and never seen.");
    int told = 0;
    for (std::uint64_t t = 5500; t <= 8500; t += 500) told += a.update(a.x + 4.0f, 0, 0, true, t);
    expect(told == 1 && !a.found(), "Told once, with a moment left to do something.");
    for (std::uint64_t t = 9000; t <= 10000; t += 500) a.update(a.x + 4.0f, 0, 0, true, t);
    expect(a.found() && !a.hidden(), "Then it is found.");
    expect(could_see(10, 1, 0.8f) && !could_see(10, 1, -0.5f) && !could_see(40, 1, 1) && !could_see(10, 9, 1), "Behind him, far off or a floor up is out of sight.");

    coop_crew::Job job;
    for (int i = 0; i < 4; ++i) job.down(i % 2, true, false);
    job.lost(0, 100);
    const auto plain = job.finish(false, 60000);
    job.bodies = 4, job.found = 2;
    const auto messy = job.finish(false, 60000);
    job.found = 0, job.hidden = 3;
    const auto tidy = job.finish(false, 60000);
    expect(messy.score == plain.score - 14 && tidy.score == std::min(plain.score + 9, 100) && messy.found == 2 && tidy.hidden == 3 && tidy.bodies == 4, "Bodies count on the score.");
    job.found = 12;
    expect(job.finish(false, 60000).score == std::min(plain.score + 9 - 21, 100), "But only so much.");
}

#include "../coop_breach.h"

void test_breach() {
    using namespace coop_breach;
    using Say = Breach::Say;
    Breach b;
    expect(!b.looks(false, 1000) && b.looks(true, 1000) && !b.looks(true, 1050) && b.looks(true, 1120), "Looks for doors only while it counts.");
    expect(b.at({false, false}) == Say::Nothing && !b.ready() && b.at({false, true}) == Say::OneDoor && b.at({false, true}) == Say::Nothing && b.ready(), "Said once.");
    expect(b.at({true, true}) == Say::BothDoors && b.at({false, true}) == Say::Nothing, "And again when the other one is there too.");
    const auto whose = b.go();
    expect(!whose[0] && whose[1] && !b.go()[1] && !b.ready() && !b.looks(true, 5000), "Whoever is at a door on GO, once.");
    expect(!b.looks(false, 6000) && b.looks(true, 7000) && !b.go()[1], "The next countdown starts afresh.");
    expect(gave_way(40) && gave_way(-40) && !gave_way(3), "A locked door stays.");
}

#include "../coop_decoy.h"

void test_decoy() {
    using namespace coop_decoy;
    using Do = Decoy::Do;
    {
        Decoy d;
        expect(d.press(20, true, true, 1000) == Do::TryAlarm && !d.noise() && d.press(20, true, true, 1100) == Do::Nothing, "From a distance: the alarm, one at a time.");
        expect(d.update(1200) == Do::Nothing && d.update(1400) == Do::CheckAlarm && d.heard(true, 1400) == Do::Nothing && d.noise(), "On when the game says so.");
        expect(d.update(9000) == Do::Nothing && d.update(15500) == Do::AlarmOff && !d.noise() && !d.ready(16000) && d.ready(18600), "It ends, and not one after the other.");
    }
    {
        Decoy d;
        d.press(20, true, true, 1000);
        expect(d.heard(false, 1400) == Do::AlarmOff && !d.noise(), "No alarm and too far away: nothing.");
        d.press(2, true, true, 5000);
        expect(d.heard(false, 5400) == Do::StartEngine && d.noise() && d.update(20000) == Do::EngineOff, "Beside it: the engine instead.");
        d.press(20, true, true, 30000);
        d.heard(false, 30400);
        expect(!d.can(20, true, true) && d.can(2, true, true) && d.press(2, true, true, 40000) == Do::StartEngine, "Three without an alarm: from then on the engine only.");
        expect(!Decoy{}.can(20, false, true) && !Decoy{}.can(2, false, false) && !Decoy{}.can(50, true, true), "Only what the game can do, and not from anywhere.");
    }
    expect(off_middle(0, 10, 0, 0, 1, 0) < 0.01f && std::fabs(off_middle(2, 10, 0, 0, 1, 0) - 2.0f) < 0.01f && off_middle(0, -10, 0, 0, 1, 0) > 1e6f, "The one in the middle of the picture.");
}

#include "../coop_tactics.h"

void test_long_walk() {
    coop_tactics::Lure l;
    using Step = coop_tactics::Lure::Step;
    l.start(0, 0, 0, 1000);
    expect(l.update(9, 16500) == Step::Nothing && l.update(9, 17100) == Step::Look, "A whistle is heard from close by.");
    l = {};
    l.start(0, 0, 0, 1000, 45.0f);
    expect(l.update(9, 40000) == Step::Nothing && l.update(1, 40100) == Step::Look, "Somebody further off gets there too.");
}

#include "../coop_house.h"
#include "../coop_track.h"

void test_tracks() {
    using namespace coop_track;
    expect(way(0, 140) == "140 m ahead" && way(30, 5) == "30 m to the right" && way(-30, -5) == "30 m to the left" && way(3, -40) == "40 m behind you", "Which way, without the map.");
    Track t;
    expect(t.add(0, 0, 0) && !t.add(10, 0, 0) && t.add(100, 0, 0) && t.add(100, 200, 0) && !t.add(NAN, 0, 0) && t.length() == 300.0f, "Gates with some room between them.");
    {
        Run r;
        r.choose(t);
        expect(r.at_start(20, 5, 0) && !r.at_start(60, 0, 0) && !r.go({false, false}, 1000) && r.go({true, true}, 1000), "Whoever is at the start.");
        std::array<Gate, 2> at{{{0, 0, 0}, {0, 0, 0}}};
        auto n = r.update(at, 1100);
        expect(!n.gate[0] && !n.over && r.time(3500) == 2500, "The start is not a gate to go through.");
        at[0] = {100, 200, 0};
        expect(!r.update(at, 5000).gate[0], "No short cuts.");
        at[0] = {95, 5, 0};
        at[1] = {100, 0, 40};
        n = r.update(at, 6000);
        expect(n.gate[0] && !n.gate[1], "On the bridge above is not through.");
        at[0] = {100, 190, 0}, at[1] = {100, 0, 0};
        n = r.update(at, 9000);
        expect(n.there[0] && n.gate[1] && !n.over && r.took[0] == 8000 && n.best[0], "P1 is there first.");
        at[1] = {100, 200, 0};
        n = r.update(at, 11500);
        expect(n.over && n.winner == 0 && r.took[1] == 10500 && r.track.best[0] == 8000 && r.track.best[1] == 10500 && r.state == Run::State::Off, "And wins.");
    }
    {
        Run r;
        t.best = {8000, 0};
        r.choose(t);
        r.go({true, false}, 1000);
        std::array<Gate, 2> at{{{100, 0, 0}, {100, 0, 0}}};
        r.update(at, 3000);
        at[0] = {100, 200, 0};
        const auto n = r.update(at, 10000);
        expect(n.over && n.winner == -1 && !n.best[0] && r.track.best[0] == 8000, "Alone it is against the clock, and nobody wins.");
        r.choose(t);
        r.go({true, true}, 20000);
        at = {{{100, 0, 0}, {0, 0, 0}}};
        r.update(at, 21000);
        at[0] = {100, 200, 0};
        r.update(at, 22000);
        expect(!r.update(at, 80000).over && r.update(at, 83000).winner == 0, "Nobody waits for ever.");
    }
    {
        coop_house::Book b;
        b.tracks.tracks.push_back(t);
        b.tracks.wins = {2, 5};
        std::istringstream in(b.write() + "track = 1 2 3 0 0 0 100 0 0\ntrack = 0 0 2 0 0 0 100 0 0\ntrack = 0 0 99\ntrack = x\n");
        const auto r = coop_house::Book::read(in).tracks;
        expect(r.tracks.size() == 1 && r.tracks[0].gates.size() == 3 && r.tracks[0].best[0] == 8000 && r.tracks[0].gates[2].y == 200.0f && r.wins[1] == 5, "Only whole tracks come back.");
        expect(clock(92430) == "1:32.4" && describe(t, 1) == "Track 2: 3 gates, 0.3 km" && best_times(t) == "P1 0:08.0  P2 -", "Reads well.");
    }
}

#include "../coop_season.h"

void test_season() {
    using namespace coop_season;
    Season s;
    Totals t;
    t.carried = {3, 2}, t.races = {1, 4};
    expect(!s.update(t, true).any() && !s.points[0], "What was there before does not count again.");
    t.carried[1] = 3;
    auto n = s.update(t, true);
    expect(n.gained[1] == 2 && s.points[1] == 2 && words(s, n) == "+2 for P2. Season: 0 : 2", "A job carried.");
    t.tracks[0] = 1, t.cars[0] = 1;
    n = s.update(t, true);
    expect(s.points[0] == 3 && !s.update(t, true).any(), "A track and a car, once.");
    t.races[0] = 9;
    expect(!s.update(t, false).any() && !s.update(t, true).any(), "What happens while it is off is not made up for.");
    t.tracks = {7, 6}, t.cars[1] = 1; // Up to 15 : 15.
    n = s.update(t, true);
    expect(s.points[0] == 15 && s.points[1] == 15 && n.winner == -1, "Even at the end: it goes on.");
    t.races[1] = 5;
    n = s.update(t, true);
    expect(n.winner == 1 && s.number == 2 && !s.points[0] && s.won[1] == 1 && words(s, n) == "P2 wins season 1, 15 : 16. P1 drives!", "The next point decides.");
    t.races[0] = 11;
    s.update(t, true);
    std::string out;
    s.write(out);
    Season r;
    expect(r.read("season", out.substr(9)) && r.number == 2 && r.points[0] == 2 && r.won[1] == 1 && !r.read("jobs", "1"), "It is remembered.");
}

#include "../coop_wanted.h"

void test_wanted() {
    using namespace coop_wanted;
    const auto has = [](const std::string& line, const char* words) { return line.find(words) != std::string::npos; };
    Watch w;
    View v;
    std::uint64_t now = 1000;
    expect(w.update(2, 50, v, 5, now).empty() && !w.rises[0], "Stars from before say nothing.");
    w = {};
    w.update(0, 0, v, 5, now);
    w.shot(1, now += 1000);
    w.killed(1, false, now);
    v.police = 3, v.onP1 = 1, v.nearP1 = 40, v.nearP2 = 12, v.seesP2 = true;
    auto line = w.update(1, 30, v, 60, now += 4000);
    expect(has(line, "0 -> 1 stars") && has(line, "P1 shot never") && has(line, "P2 shot 4 s ago, killed 4 s ago. So: P2.") && has(line, "Police 3: 1 fight P1") && has(line, "60 m apart") && w.rises[2] == 1, "P2's crime, and whom they fight.");
    for (int i = 0; i < 9; ++i) expect(w.update(1, 30, v, 60, now += 1000).empty(), "Not every second.");
    line = w.update(1, 30, v, 60, now += 1000);
    expect(has(line, "1 stars for 10 s (score 30)") && has(line, "P2 only 10 s"), "Once in a while, with who was in sight.");
    w.shot(0, now += 2000);
    line = w.update(1, 45, v, 60, now);
    expect(has(line, "score 30 -> 45 at 1 stars") && has(line, "So: P1"), "The score tells more than the stars. P2 was too long ago.");
    w.shot(1, now);
    expect(has(w.update(2, 80, v, 60, now += 1000), "So: both") && w.rises[3] == 1, "Both could be it.");
    line = w.update(0, 0, v, 60, now += 3000);
    expect(has(line, "2 -> 0 stars") && has(line, "2 at most") && has(line, "P1 alone 0, P2 alone 1, both 1, neither 0"), "The whole of it at the end.");
    now += 60000;
    w.update(0, 0, v, 60, now);
    w.killed(1, true, now);
    v.held = true;
    expect(w.update(0, 0, v, 60, now += 1000).empty(), "Wait for it.");
    v.held = false, v.sent = 2;
    line = w.update(0, 0, v, 60, now += 30000);
    expect(has(line, "no star in the 30 s after P2 killed a police officer") && has(line, "held crimes back") && has(line, "2 sent after P2 by the mod") && w.silent[2] == 1, "Nothing came of it, and the mod's own part in that.");
    expect(w.update(0, 0, v, 60, now += 40000).empty(), "Once.");
    w.killed(1, false, now), w.killed(0, false, now);
    expect(w.update(0, 0, v, 60, now += 31000).empty() && w.silent[2] == 1, "Two at once say nothing about either.");
    w = {};
    v = {};
    v.looked = false, v.police = 1;
    w.update(2, 0, v, 5, now);
    for (int i = 0; i < 9; ++i) w.update(2, 0, v, 5, now += 1000);
    expect(has(w.update(2, 0, v, 5, now += 1000), "both 0 s, neither 0 s"), "Not asked is not the same as not seen.");
    w = {};
    w.update(0, -1, v, 5, now);
    expect(w.update(0, 20, v, 5, now += 1000).empty(), "A score that was not known did not go up.");
}
