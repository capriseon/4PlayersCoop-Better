// Checks for the rules in coop_contract.h. Included by coop_regression.cpp, which has expect().
#include "../coop_contract.h"
#include "../coop_house.h"
#include <sstream>

void test_contracts() {
    using namespace coop_contract;
    Place at;
    at.x = 400, at.y = 300, at.people = 5;
    {
        const auto c = make(at, 1, 1234);
        expect(c.aim == Aim::TakeOut && c.need == 2 && c.share && !c.unseen && !c.clean && c.bonus == 175, "The first one is about doing it together.");
        bool goods = false, car = false, early = false;
        for (unsigned dice = 0; dice < 600; ++dice) {
            Place rich = at;
            rich.goods = 3, rich.cars = 2;
            const auto a = make(at, 1 + static_cast<int>(dice % 20), dice * 7919u), b = make(rich, 1 + static_cast<int>(dice % 20), dice * 7919u);
            const int ways = a.unseen + a.share + a.clean + a.intact;
            expect(a.aim == Aim::TakeOut && ways >= 1 && ways <= 3 && a.need >= 2 && a.need <= 5 && !a.intact, "Only what the place has, and never just for clearing it.");
            expect(b.bonus >= 100 && b.bonus <= 600 && (b.aim != Aim::Goods || b.need <= 3) && (b.aim == Aim::TakeOut || !b.share) && (b.aim == Aim::Car || !b.intact), "A small bonus. The haul is the thing.");
            goods |= b.aim == Aim::Goods, car |= b.aim == Aim::Car, early |= b.aim == Aim::Car && b.level < 3;
        }
        expect(goods && car && !early, "Goods and cars come up too, cars a little later.");
        expect(make(at, 9, 5).bonus > make(at, 2, 5).bonus, "Harder pays more.");
    }
    {
        Contract c;
        c.at = at, c.need = 4, c.share = true, c.unseen = true, c.arrived = true;
        coop_crew::Job job;
        job.down(0, true, false), job.down(1, true, false), job.down(1, true, false);
        c.job(job.finish(false, 60000));
        expect(c.down() == 3 && !c.taken_out() && c.broken(false, 0) == Contract::Why::None, "Three of four.");
        job = {};
        job.down(1, true, false);
        c.job(job.finish(false, 60000));
        expect(c.down() == 4 && !c.taken_out(), "Enough, but P1 only did one.");
        job = {};
        job.down(0, true, false);
        c.job(job.finish(false, 60000));
        expect(c.taken_out(), "Two each.");
        expect(c.broken(true, 0) == Contract::Why::Noticed && c.broken(false, 2) == Contract::Why::None, "Unnoticed is what counts here, others only when it says so.");
        c.clean = true;
        expect(c.broken(false, 1) == Contract::Why::Others, "Somebody else hurt.");
        c.out = true;
        expect(c.broken(true, 1) == Contract::Why::None, "Out of there nothing can go wrong any more.");
        c.out = false;
        c.spoil();
        expect(c.state == Contract::State::Spoiled && c.misses == 1 && !c.down() && c.broken(true, 1) == Contract::Why::None, "Lost once, not every moment.");
        c.again();
        expect(c.state == Contract::State::On && c.need == 4, "And on again.");
        expect(c.fits(3) && c.need == 3 && !c.fits(9) && c.fits(0) && c.need == 2, "Fewer people make it smaller, never bigger.");
        Contract g;
        g.aim = Aim::Goods, g.need = 3;
        expect(g.goal(true) == "P2 carries 3 things home" && g.goal(false) == "P2 carries 3 things out of there" && g.fits(0) && g.need == 1, "Reads well.");
    }
    {
        coop_crew::Job::Result r;
        r.score = 85, r.grade = 'A';
        reward(r);
        expect(r.score == 95 && r.grade == 'S', "The contract's way is worth ten points.");
    }
    {
        Places p;
        expect(p.saw(0, 0, 5, 4).second && !p.saw(20, 10, 5, 6).second && p.all()[0].people == 6 && !p.saw(NAN, 0, 0, 3).first, "One place, and the most people seen there.");
        p.did(10, 10, 5, 3, 'B');
        p.did(10, 10, 5, 3, 'C');
        expect(p.all().size() == 1 && p.all()[0].jobs == 2 && p.all()[0].best == 'B', "The best grade stays.");
        expect(!p.pick(10, 10, {}, 0) && p.pick(1000, 0, {}, 3), "Not where they stand.");
        p.saw(2000, 0, 5, 3);
        for (unsigned dice = 0; dice < 9; ++dice) expect(p.pick(1000, 0, p.all()[0], dice)->x == 2000, "Somewhere else than last time.");
        for (int i = 0; i < 40; ++i) p.saw(5000.0f + 200.0f * static_cast<float>(i), 0, 5, 3);
        expect(p.all().size() == Places::kMost && p.all()[0].jobs == 2, "Places with a history stay.");
    }
    {
        const std::vector<Spot> camp{{0, 0, 0, 1}, {10, 0, 0, 1}, {0, 12, 0, 1}, {200, 0, 0, 1}, {205, 0, 0, 1}, {5, 5, 60, 1}};
        const auto g = gathering(camp);
        expect(g && g->people == 3 && std::fabs(g->x - 3.33f) < 0.1f, "Three together are a place. Two are not, and another floor is not.");
        expect(!gathering({}) && !gathering({{0, 0, 0, 1}, {1, 0, 0, 1}}), "Nobody there.");
    }
    {
        Look l;
        using News = Look::News;
        std::uint64_t t = 1000;
        for (; t < 5500; t += 500) expect(l.update(true, false, t) == News::None, "Not yet.");
        expect(l.update(true, false, 6000) == News::Ignores && l.update(true, false, 6500) == News::None, "Five seconds in view and nothing happens. Said once.");
        expect(l.update(true, true, 7000) == News::Attacks && l.update(true, true, 7500) == News::None, "Until it does.");
    }
    {
        coop_house::Book b;
        auto& l = b.ledger;
        l.done = 4, l.level = 5, l.earned = 700, l.waiting = 175, l.goods = 9, l.cars = {1, 2};
        l.places.did(400, 300, 5, 6, 'A');
        l.places.near(400, 300)->left = 1798000000, l.places.near(400, 300)->leftGoods = 2;
        std::istringstream in(b.write() + "place = 1 2\nhaul = x\nbonus = -5 99999999\n");
        const auto r = coop_house::Book::read(in).ledger;
        expect(r.done == 4 && r.level == 5 && r.goods == 9 && r.cars == l.cars && r.earned == 0 && r.waiting == 20000, "The last line counts, within reason.");
        expect(r.places.all().size() == 1 && r.places.all()[0].best == 'A' && r.places.all()[0].left == 1798000000 && r.places.all()[0].leftGoods == 2 && r.places.all()[0].people == 6, "The places come back.");
    }
}
