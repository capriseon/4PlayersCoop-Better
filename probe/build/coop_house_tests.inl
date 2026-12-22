// Checks for the rules in coop_house.h and coop_notice.h. Included by coop_regression.cpp, which has expect().
#include "../coop_house.h"
#include "../coop_notice.h"
#include <sstream>

void test_house() {
    using namespace coop_house;
    {
        Book b;
        b.home = Spot{12.5f, -300.25f, 7.0f};
        for (std::uint32_t gun = 1; gun < 20; ++gun) b.keep_gun(gun);
        expect(b.guns.size() == Book::kGuns && !b.keep_gun(3) && !b.keep_gun(0), "A few guns, each once.");
        b.look = "Real Dimez";
        coop_crew::Job job;
        job.down(0, true, false), job.down(1, true, true);
        b.job(job.finish(false, 65000));
        b.job(job.finish(true, 65000));
        b.carried = {2, 3}, b.races = {1, 0};
        std::istringstream in(b.write() + "home = nonsense\nplace = 1 2\nwhatever = 5\nlook\n");
        const auto r = Book::read(in);
        expect(r.home && r.home->x == 12.5f && r.home->y == -300.25f && r.guns == b.guns && r.look == b.look, "The house, the guns and the looks come back.");
        expect(r.jobs == 2 && r.unseen == 1 && r.best == b.best && r.last.noticed && r.last.seconds == 65 && r.last.people == 2, "And how the jobs went.");
        expect(r.carried == b.carried && r.races == b.races, "And who did what.");
        std::istringstream broken("home = nan 1 2\nhome = 1e30 2 3\njobs = -5 9 x\ncarried = 99999999 -4\nraces = 3\r\n");
        const auto odd = Book::read(broken);
        expect(!odd.home && odd.jobs == 0 && odd.unseen == 0 && !odd.best && odd.carried[0] == 10000000 && odd.carried[1] == 0 && odd.races[0] == 0,
               "A broken file does no harm.");
        std::istringstream none;
        expect(!Book::read(none).home && Book{}.write().find("home") == std::string::npos, "Nothing yet.");
    }
    {
        Visit v;
        using News = Visit::News;
        expect(v.update(true, true, 1000) == News::None && v.update(true, true, 2300) == News::Arrived && v.home, "Home after a moment.");
        expect(v.update(false, true, 9000) == News::None && v.home, "The yard is still home.");
        expect(v.update(false, false, 10000) == News::None && v.update(false, true, 11000) == News::None && v.update(false, false, 11100) == News::None && v.home, "A step out and back.");
        expect(v.update(false, false, 12700) == News::Left && !v.home && v.update(false, false, 20000) == News::None, "Gone, once.");
        expect(Visit::within({0, 0, 10}, 3, 4, 11, 6) && !Visit::within({0, 0, 10}, 3, 4, 20, 6) && !Visit::within({0, 0, 10}, NAN, 4, 10, 6), "Upstairs is somewhere else.");
    }
    {
        LieLow l;
        expect(!l.update(true, 2, false, 1000) && l.left(1000) == 30 && !l.update(true, 2, false, 30000) && l.update(true, 2, false, 31000), "Two stars, half a minute.");
        l = {};
        l.update(true, 1, false, 1000);
        expect(!l.update(true, 1, true, 15000) && !l.update(true, 1, false, 16100) && l.left(16100) == 15, "Seen: from the start.");
        expect(!l.update(true, 3, false, 20000) && l.left(20000) == 45 && !l.update(false, 3, false, 70000) && l.left(70000) == 0, "More stars or going out: again.");
        expect(!l.update(true, 0, false, 99000) && !l.left(99000), "Nothing to wait for.");
    }
    expect(rested(100, 200) == 116 && rested(195, 200) == 200 && !rested(200, 200) && !rested(0, 200) && !rested(50, 0), "Rest helps the living.");
    {
        Nap n;
        expect(!n.due(500) && n.dark(500) == 0.0f, "Awake.");
        n.start(22, 1000);
        expect(!n.due(1500) && n.dark(1450) > 0.4f && n.due(2200) && !n.due(2300) && n.dark(2300) == 1.0f && n.running(4000) && !n.running(4300) && n.dark(4300) == 0.0f,
               "The clock moves once, while it is black.");
    }
    expect(distance(344) == "340 m" && distance(2140) == "2.1 km", "Distances read well.");
}

void test_notice() {
    using namespace coop_notice;
    const auto hold = [](Person& p, const Around& a, std::uint64_t from, std::uint64_t until) { // The first thing that happens.
        for (auto t = from; t < until; t += 150)
            if (const auto act = p.next(a, t); act != Act::None) return act;
        return Act::None;
    };
    {
        Person p{0x15, 1};
        Around a;
        a.away = 0.7f, a.toward = 0.9f, a.speed = 6.0f;
        expect(p.next(a, 1000) == Act::Stumble && p.next(a, 1150) == Act::None && p.next(a, 7000) == Act::Stumble, "Run over, and not over and over.");
        Person q{0x15, 1};
        a.speed = 2.0f;
        expect(q.next(a, 1000) == Act::Complain, "Pushed at a walk.");
        Person r{0x15, 1};
        a.speed = 6.0f, a.busy = true;
        expect(r.next(a, 1000) == Act::Complain, "Sitting people only complain.");
        Person s{0x15, 1};
        a.busy = false, a.toward = -0.9f;
        expect(s.next(a, 1000) == Act::None, "Past somebody is not into somebody.");
    }
    {
        Around a;
        a.away = 6.0f, a.facing = 0.9f, a.gun = true;
        Person p{0x15, 1}, tough{0x40, 1};
        expect(hold(p, a, 1000, 1700) == Act::None && hold(p, a, 1700, 3000) == Act::WalkOff, "A gun in his hands: they go, after a moment.");
        expect(hold(tough, a, 1000, 3000) == Act::None && hold(tough, a, 3000, 6000) == Act::WalkOff, "Some take longer.");
        a.facing = -0.5f;
        Person back{0x15, 1};
        expect(hold(back, a, 1000, 9000) == Act::None, "Behind his back nobody sees it.");
        a.facing = 0.9f, a.busy = true;
        Person sits{0x15, 1};
        expect(hold(sits, a, 1000, 9000) == Act::None, "Whoever sits stays there.");
    }
    {
        Around a;
        a.away = 3.0f, a.facing = -0.9f, a.own = 1.4f, a.speed = 1.4f, a.toward = 0.9f;
        Person p{0x15, 1};
        expect(hold(p, a, 1000, 5500) == Act::None && hold(p, a, 5500, 7000) == Act::LookBack, "Followed: he looks back.");
        expect(hold(p, a, 7000, 13500) == Act::WalkOff, "And goes when it does not stop.");
        Person q{0x15, 1};
        hold(q, a, 1000, 4500);
        a.away = 20.0f;
        hold(q, a, 4500, 9000);
        a.away = 3.0f;
        expect(q.followMs == 0 && hold(q, a, 9000, 13000) == Act::None, "Letting him go is forgotten.");
    }
    {
        Around a;
        a.away = 2.0f, a.facing = 0.3f;
        Person p{0x15, 1};
        expect(hold(p, a, 1000, 3000) == Act::Look && hold(p, a, 6000, 20000) == Act::None, "Walks up to somebody: a look, once.");
    }
    {
        Driver d;
        using Do = Driver::Act;
        expect(d.next(20, 0, 14, 1000) == Do::Brake && d.next(18, 0, 13, 1200) == Do::None && d.next(8, 0, 6, 2300) == Do::Brake, "Brakes until it stands.");
        expect(d.next(20, 3, 14, 5000) == Do::None && d.next(27, 0, 8, 5200) == Do::None, "Not for somebody on the pavement, or far off.");
        expect(d.next(3, 0, 0, 6000) == Do::None && d.next(3, 0, 0, 8600) == Do::Curse && d.next(3, 0, 0, 9000) == Do::None, "Blocked: he says so, not all the time.");
        Crime c;
        expect(!c.due(5000), "Nothing happened.");
        c.done(1000);
        c.done(3000);
        expect(!c.due(3000) && c.due(3600) && !c.due(10500), "The police get a moment to act by themselves, and it goes stale.");
    }
}
