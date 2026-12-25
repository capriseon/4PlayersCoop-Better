// Checks for coop_things.h, against a list of objects laid out as the game does it. Included by coop_regression.cpp.
#include "../coop_things.h"
#include "../coop_same.h"
#include "../coop_side_by_side.h"
#include <set>
#include "../coop_steady_light.h"

void test_things() {
    using namespace coop_things;
    constexpr std::uint32_t kStride = 0x400, kRoom = 3000;
    for (int layout = 0; layout < 4; ++layout) { // Metres or squares, in the object itself or behind a pointer.
        const bool squares = layout & 1, behind = layout & 2;
        std::vector<std::uint8_t> items(std::size_t{kStride} * kRoom), far(std::size_t{0x200} * kRoom), pool(0x38);
        std::vector<std::uint32_t> info(kRoom);
        const auto put = [](std::uint8_t* at, const auto& v) { std::memcpy(at, &v, sizeof(v)); };
        const auto address = [](const void* p) { return reinterpret_cast<std::uintptr_t>(p); };
        std::vector<Spot> spots(kRoom);
        std::uint32_t seed = 7;
        const auto random = [&](float span) { seed = seed * 1664525u + 1013904223u; return (static_cast<float>(seed >> 8) / 16777216.0f - 0.5f) * span; };
        for (std::uint32_t i = 0; i < kRoom; ++i) {
            info[i] = i % 3 ? 0x80u : 0u; // Every third is an empty slot.
            spots[i] = {-1600.0f + random(400.0f), -1700.0f + random(400.0f), 6.0f + random(20.0f)};
            auto* object = &items[std::size_t{kStride} * i];
            for (int b = 0; b < 0x380; b += 4) put(object + b, random(9000.0f)); // Anything at all around it.
            for (int b = 0; b < 0x100; b += 8) put(object + b, std::uint64_t{3});
            auto* to = behind ? &far[std::size_t{0x200} * i] + 0x30 : object + 0x90;
            if (behind) put(object + 0x40, static_cast<std::uint64_t>(address(&far[std::size_t{0x200} * i])));
            Spot s = spots[i];
            if (squares) {
                const std::int16_t sx = static_cast<std::int16_t>(std::lround(s.x / 32.0f)), sy = static_cast<std::int16_t>(std::lround(s.y / 32.0f));
                s.x -= 32.0f * sx, s.y -= 32.0f * sy;
                put(to + 12, sx), put(to + 14, sy);
            }
            put(to, s);
        }
        put(&pool[0], static_cast<std::uint64_t>(address(items.data()))), put(&pool[0x28], static_cast<std::uint64_t>(address(info.data())));
        put(&pool[0x8], kStride), put(&pool[0xC], kRoom), put(&pool[0x30], std::uint32_t{0x80});
        const std::uint64_t global = address(pool.data());
        const auto within = [&](const auto& v, std::uintptr_t at, std::size_t n) { return at >= address(v.data()) && at + n <= address(v.data()) + v.size() * sizeof(v[0]); };
        const auto readable = [&](std::uintptr_t at, std::size_t n) { return at == address(&global) || within(items, at, n) || within(far, at, n) || within(pool, at, n) || within(info, at, n); };
        Pool list;
        expect(open(address(&global), readable, list) && list.capacity == kRoom, "The list opens.");
        Finder finder;
        std::vector<Known> known;
        const auto object = [&](std::uint32_t i) { return list.items + std::size_t{kStride} * i; };
        for (std::uint32_t i = 1; known.size() < 6; i += 3) known.push_back({object(i), spots[i]});
        expect(!finder.learn(known, list, readable) && finder.near_to(list, spots[1], 0, 9, 9, readable).empty(), "A few are not enough to be sure.");
        for (std::uint32_t i = 100; known.size() < 30; i += 3) known.push_back({object(i), spots[i]});
        known[0].at.x += 3.0f; // One hangs from something and says another place.
        expect(finder.learn(known, list, readable) && finder.agreed() == 29, "It learns where objects keep their place.");
        expect(finder.where() == Where{behind ? 0x40 : -1, behind ? 0x30 : 0x90, squares ? Form::Squares : Form::World}, "And it is the right spot.");
        const Spot me = spots[500];
        const auto got = finder.near_to(list, me, 0.0f, 30.0f, 12, readable);
        std::vector<std::pair<float, std::uintptr_t>> truth;
        for (std::uint32_t i = 0; i < kRoom; ++i) {
            const float x = spots[i].x - me.x, y = spots[i].y - me.y, z = spots[i].z - me.z;
            if (i % 3 && x * x + y * y + z * z < 900.0f) truth.push_back({x * x + y * y + z * z, object(i)});
        }
        std::sort(truth.begin(), truth.end());
        bool right = truth.size() > 12 && got.size() == 12 && finder.live() == 2000;
        for (std::size_t i = 0; right && i < got.size(); ++i) right = got[i].object == truth[i].second;
        expect(right, "The nearest twelve of the whole list, nearest first, and none of the empty slots.");
        for (const auto& n : finder.near_to(list, me, 5.0f, 30.0f, 500, readable)) expect(n.away >= 25.0f && n.away <= 900.0f, "Not nearer than asked.");
        for (auto& k : known) k.at.y += 1.0f;
        Finder other;
        expect(!other.learn(known, list, readable), "Nothing is learned from places that are nowhere in the objects.");
        put(&pool[0xC], std::uint32_t{0x40000000});
        expect(!open(address(&global), readable, list), "A list that makes no sense stays closed.");
    }
    {
        const auto file = std::filesystem::temp_directory_path() / "coop_trial_held.txt";
        {
            TrialMark trial(file);
            trial.begin("notice_brake", 1000);
            std::ifstream held(file); // Somebody has it open, so it cannot be taken away.
            trial.update(1000 + TrialMark::kSurvivedMs);
            TrialMark next(file);
            expect(next.take_last().empty() && !trial.active(), "A mark that cannot be taken away blames nobody.");
        }
        std::error_code error;
        std::filesystem::remove(file, error);
    }
}

void test_steady_light() {
    using coop_light_choice::Steady;
    Steady light;
    int changes = 0;
    bool now = light.afresh();
    const auto play = [&](int frames, bool handed) {
        for (int i = 0; i < frames; ++i) {
            light.frame(handed);
            if (light.afresh() != now) now = !now, ++changes;
        }
    };
    expect(light.afresh(), "Until own frames come back the light starts afresh.");
    play(10, true), play(5, false), play(Steady::kHanding - 1, true);
    expect(light.afresh() && !changes, "And until they have for a while.");
    play(3000, true);
    expect(!light.afresh() && changes == 1, "Then it goes on, and nothing else is tried out in plain view.");
    for (int i = 0; i < 40; ++i) play(Steady::kPatience, false), play(1, true);
    expect(!light.afresh() && changes == 1, "Own frames that are missing now and then change nothing.");
    play(Steady::kPatience + 1, false);
    expect(light.afresh() && changes == 2, "When they really stop coming it starts afresh.");
    play(Steady::kAgain, true);
    expect(!light.afresh() && changes == 3, "And it goes on soon once they are back, now that it is known to work.");
    light.rest();
    expect(light.afresh(), "The next split has to find them first.");
    light = {};
    play(40, true), play(Steady::kSpare + 1, false);
    expect(light.afresh(), "Before it has proven itself it gives up sooner.");

    // Flicker is counted for each way and each player, and only while the camera stands still.
    coop_light_choice::Flicker<576, 4> flicker;
    std::uint32_t seed = 5;
    const auto show = [&](int frames, std::size_t way, float noise1, float noise2, bool still) {
        for (int i = 0; i < frames; ++i) {
            decltype(flicker)::Small picture;
            for (auto& dot : picture) {
                seed = seed * 1664525u + 1013904223u;
                dot = static_cast<std::uint8_t>(90.0f + (static_cast<float>(seed >> 8) / 16777216.0f - 0.5f) * 2.0f * (i & 1 ? noise2 : noise1));
            }
            flicker.sample(i & 1, picture, still, way);
        }
    };
    show(400, 0, 1.0f, 12.0f, false);
    expect(!flicker.count(0, 0) && !flicker.count(0, 1), "While everybody moves nothing is counted.");
    show(400, 0, 1.0f, 12.0f, true), show(2 * flicker.kSettle, 1, 6.0f, 6.0f, true);
    expect(flicker.count(0, 0) > 150 && !flicker.count(1, 0) && !flicker.count(1, 1), "Nor right after a change.");
    show(100, 1, 6.0f, 6.0f, true);
    expect(flicker.of(0, 0) < 3.0 && flicker.of(0, 1) > 10.0 && flicker.of(1, 0) > 4.0 && flicker.of(1, 0) < 10.0, "One player's flicker is not the other's.");
}

// The number by which the shaders choose the pixels of a frame.
void test_frame_numbers() {
    // Why it matters: which of four pixels far shadows are worked out for, as in VODKA's CS_RTDistantShadowTrace32_Tiled.
    const auto pixels = [](int first, int step) {
        unsigned seen = 0;
        for (int i = 0, n = first; i < 64; ++i, n += step) seen |= 1u << ((n & 1) | (((n + 1) >> 1) & 1) << 1);
        return seen;
    };
    expect(pixels(0, 1) == 15 && pixels(0, 2) != 15 && pixels(1, 2) != 15 && (pixels(0, 2) | pixels(1, 2)) == 15, "In turns each player only ever gets two of the four pixels.");
    expect(pixels(0, 3) == 15 && pixels(1, 3) == 15, "Three on for every one of his would give him all of them.");

    coop_turns::Places places;
    for (int i = 0; i < 600; ++i) places.note(i & 1, static_cast<float>(i % 8) / 8.0f - 0.5f, static_cast<float>(i % 3) / 3.0f - 0.5f);
    expect(places.count(0) == 12 && places.count(1) == 12 && places.common() == 0, "Eight places in turns: each gets half of them.");
    places = {};
    for (int i = 0; i < 600; ++i) places.note(i & 1, static_cast<float>(i % 23) / 23.0f - 0.5f, 0.0f);
    expect(places.count(0) == 23 && places.common() == 23, "With 23 both get all.");

    coop_turns::Search search;
    std::vector<std::uint8_t> memory(1u << 20);
    std::vector<std::uint32_t> counters{50000, 7, 90000, 50001, 123456};
    std::uint32_t seed = 9;
    for (int round = 0; round < coop_turns::Search::kRounds; ++round) {
        for (std::size_t i = 0; i + 4 <= memory.size(); i += 4) seed = seed * 1664525u + 1013904223u, std::memcpy(&memory[i], &(seed), 4);
        const auto put = [&](std::size_t block, std::uint32_t offset, std::uint32_t value) { std::memcpy(&memory[block * 256 + offset], &value, 4); };
        put(100 + static_cast<std::size_t>(round) * 8, 1520, counters[2] - 2); // Somewhere else each time, and two frames old.
        put(700, 40, 50000);                                                   // Was right once.
        put(900 + static_cast<std::size_t>(round) * 8, 1524, counters[4]);     // The wrong place.
        if (round != 3) put(1500, 220, counters[0]);
        search.round(counters);
        search.look(0x50000000, memory.data(), memory.size() / 2);
        search.look(0x50000000 + memory.size() / 2, memory.data() + memory.size() / 2, memory.size() / 2);
        for (auto& c : counters) c += 12;
    }
    const auto hits = search.done();
    expect(hits.size() == 2 && hits[0].counter == 2 && hits[0].offset == 0 && hits[0].rounds == 6 && hits[0].around[8] == counters[2] - 14 && hits[0].at == 0x50000000ull + (100 + 40) * 256 + 1520, "The counter in the shaders' block is found, wherever the block is.");
    expect(hits[1].counter == 0 && hits[1].offset == 1 && hits[1].rounds == 5, "Also when it was missed once.");
    expect(search.apart(3, 0) == 1 && search.apart(2, 0) == 9, "And who else it could be.");

    // Histories that are told of one level at a time.
    coop_past::Finder finder;
    const coop_past::Shape probes{2048, 88, 1, 4, 42, 0};
    expect(coop_past::screen_probes(probes) && coop_past::screen_probes({2048, 256, 1, 1, 54, 0}) && !coop_past::screen_probes({2048, 512, 1, 1, 42, 0}) && !coop_past::light_store({2048, 256, 1, 4, 42, 0}), "The screen's own little maps are told from the world's.");
    static const int one = 0, two = 0, three = 0;
    for (int frame = 0; frame < 40; ++frame) {
        const void* mine = frame & 1 ? static_cast<const void*>(&two) : &one;
        for (std::uint32_t level = 0; level < 4; ++level) finder.note(mine, probes, 3, true, false, 1, 1u << level), finder.note(mine, probes, 1, false, false, 3, 1u << level);
        finder.note(&three, {1120, 624, 1, 2, 26, 0}, 3, true, false, 1, 1), finder.note(&three, {1120, 624, 1, 2, 26, 0}, 1, false, false, 3, 2);
        finder.end(frame & 1);
        finder.begin();
    }
    expect(finder.pairs() == 1 && finder.steady() == 0, "All levels left the same way: it counts. Left differently: it does not.");
}

void test_side_by_side() {
    coop_side::Recorder r;
    coop_side::Now n;
    n.fov = 50.0f, n.camY = -4.0f, n.camZ = 1.5f, n.camX = 0.5f;
    const auto run = [&](int ms, const auto& change) {
        for (int t = 0; t < ms; t += 25) n.ms += 25, n.y += n.speed * 0.025f, n.camY = n.y - 4.0f, change(t), r.frame(n);
    };
    run(500, [](int) {});
    for (int again = 0; again < 3; ++again) {
        n.move = true;
        run(1000, [&](int t) { n.speed = t < 100 ? 0.0f : std::min(3.0f, (t - 100) * 0.01f); });
        n.move = false;
        run(1000, [&](int t) { n.speed = std::max(0.0f, 3.0f - t * 0.01f); });
    }
    const auto about = [](double v, double want, double by) { return std::fabs(v - want) <= by; };
    expect(r.startsMoving.count == 3 && about(r.startsMoving.value(), 150, 30) && about(r.startsRunning.value(), 300, 40), "How long it takes to get going.");
    expect(r.stops.count == 3 && about(r.stops.value(), 275, 40) && about(r.slides.value(), 0.42, 0.12) && about(r.fastestRun, 3.0, 0.01), "And to stop.");
    n.aim = true;
    run(800, [&](int t) { n.aiming = t >= 200, n.fov = 50.0f - std::min(t, 400) * 0.05f; });
    expect(r.aims.count == 1 && about(r.aims.value(), 200, 30) && r.path(coop_side::Recorder::AimIn).count == 1, "Aiming.");
    expect(about(r.path(coop_side::Recorder::AimIn).fov[8].value(), 30, 0.5) && about(r.path(coop_side::Recorder::AimIn).fov[2].value(), 42.5, 2.6) &&
           about(r.path(coop_side::Recorder::AimIn).away[0].value(), 4, 0.1) && about(r.path(coop_side::Recorder::AimIn).side[0].value(), 0.5, 0.01), "With what the camera did.");
    n.fire = true;
    run(2000, [&](int t) { if (t == 50 || t == 850 || t == 950 || t == 1050) ++n.shots; const int since = t < 850 ? t - 50 : t - 1050; n.pitch = since > 0 && since < 300 ? 0.02f : 0.0f; });
    expect(about(r.triggers.value(), 50, 30) && r.between.count == 3 && about(r.between.value(), 333, 5), "Shots.");
    expect(r.path(coop_side::Recorder::Shot).count >= 1 && r.path(coop_side::Recorder::Shot).pitch[2].value() > 0.9 && r.path(coop_side::Recorder::Shot).pitch[7].value() < 0.2, "And the kick of the camera, up and back.");
    int lines = 0;
    r.tell("P1", [&](const char* line) { ++lines; if (std::getenv("V")) std::puts(line); });
    expect(lines == 4, "All of it in a few lines.");
}

// NEO 4.5: P2's cover, his first and last steps, the kick of his gun and the punch under his shots.
void test_p2_feel() {
    using namespace coop_keyboard;
    Cover cover;
    cover.enter({0, 1}, 1000);
    expect(cover.along({1, 0}) == 1 && cover.along({-1, 0.2f}) == -1 && cover.along({0.3f, 1}) == 0 && cover.along({0, 0}) == 0, "Keys along the wall go along it.");
    expect(!cover.wants_out({1, 0}, 2000) && !cover.wants_out({1, 0}, 2600), "Going along the wall does not leave it.");
    expect(!cover.wants_out({0, -1}, 3000) && cover.wants_out({0, -1}, 3200), "Away from it does.");

    // A run that ends: slower and slower, never pushed.
    Footwork feet;
    float speed = 4.5f, way = 0.0f;
    feet.stops(4.5f, 0.0f, 1000);
    for (std::uint64_t t = 1000; t < 1600; t += 33) {
        const float most = feet.stop(speed, t);
        if (most >= 0.0f) expect(most <= speed, "Nobody is sped up by stopping."), speed = most;
        else speed = std::max(speed - 5.0f * 0.033f, 0.0f); // What the game does by itself.
        way += speed * 0.033f;
    }
    expect(way > 0.35f && way < 0.95f, "He stands after about as far as P1.");
    feet.starts(5000);
    float first = 0.0f;
    speed = 0.0f;
    for (std::uint64_t t = 5000; t < 5400; t += 33) {
        if (const float want = feet.start(speed, 2.6f, t); want > 0.0f) speed = want;
        if (!first && speed > 0.4f) first = static_cast<float>(t - 5000) + 1.0f;
    }
    expect(first > 0.0f && first < 80.0f && speed <= 2.6f && speed > 1.5f, "He is on his way at once, and no faster than he may be.");
    expect(feet.start(0.0f, 2.6f, 9000) == 0.0f && feet.stop(3.0f, 9000) < 0.0f, "Otherwise he is left alone.");
    feet.stops(0.4f, 0.0f, 10000);
    expect(feet.stop(3.0f, 10010) < 0.0f, "A slow step needs no help to stop.");

    // The kick: up a tenth of a second later, as far as asked for, and most of it gone soon after.
    coop_split::FollowCamera camera;
    const auto open = [](coop_split::Point3, coop_split::Point3) { return 1.0f; };
    camera.start(0.0f);
    for (int i = 0; i < 100; ++i) camera.place({0, 0, 0}, false, true, 0.008f, 1.0f, 1.78f, open);
    const float level = std::asin(camera.place({0, 0, 0}, false, true, 0.0f, 1.0f, 1.78f, open).forward.z);
    camera.kick(1.5f, 0.0f);
    float highest = 0.0f, when = 0.0f, later = 0.0f;
    for (int i = 1; i <= 75; ++i) {
        const float up = (std::asin(camera.place({0, 0, 0}, false, true, 0.008f, 1.0f, 1.78f, open).forward.z) - level) * 57.29578f;
        if (up > highest) highest = up, when = static_cast<float>(i) * 8.0f;
        later = up;
    }
    expect(highest > 1.25f && highest < 1.8f && when > 70.0f && when < 180.0f && later < 0.5f, "The gun kicks the way P1's does.");

    // Its sound.
    coop_boom::Mixer mixer;
    std::vector<float> out(480 * 2);
    mixer.add(coop_feel::Gun::Pistol, 1.0f, 0.0f);
    expect(!mixer.mix(out.data(), 480, 2) && out[100] == 0.0f, "Nothing sounds before it is made.");
    mixer.prepare();
    for (int i = 0; i < 40; ++i) mixer.add(coop_feel::Gun::Rifle, 0.7f, 0.0f); // More than there is room for.
    float loudest = 0.0f;
    int blocks = 0;
    while (true) {
        std::fill(out.begin(), out.end(), 0.0f);
        const bool more = mixer.mix(out.data(), 480, 2);
        for (const float v : out) loudest = std::max(loudest, std::fabs(v)), expect(std::isfinite(v), "Only sound comes out.");
        ++blocks;
        if (!more || blocks > 400) break;
    }
    expect(loudest > 0.2f && blocks < 200, "Shots sound and end.");
    for (int gun = 0; gun < 6; ++gun) {
        const auto sound = coop_boom::make(static_cast<coop_feel::Gun>(gun), 1);
        float peak = 0.0f;
        for (const float v : sound) peak = std::max(peak, std::fabs(v));
        expect(peak > 0.25f && peak <= 1.0f && std::fabs(sound.front()) < 0.01f && std::fabs(sound.back()) < 0.01f, "Every gun has one, without a click at the ends.");
    }
}

// A turn that slips, and a frame that nobody sees, must not cost the light of a player's last frame.
void test_turns_that_slip() {
    using coop_past::Finder;
    Finder finder;
    std::array<int, 12> spots{};
    const coop_past::Shape shape{960, 540, 1, 1, 26, 0};
    int parity = 0;
    const auto draw = [&](int player, bool extra = false) {
        for (int pass = 0; pass < (extra ? 2 : 1); ++pass, parity ^= 1)
            for (int i = 0; i < 6; ++i) finder.note(&spots[static_cast<std::size_t>(i * 2 + parity)], shape, 1, true, true, 1);
        const auto turn = finder.end(player);
        finder.begin();
        return turn;
    };
    for (int i = 0; i < 60; ++i) draw(i & 1);
    expect(finder.pairs() == 6, "Six pairs.");
    expect(draw(1) == Finder::Turn::Slipped && finder.pairs() == 6, "Twice the same player: the pictures change owners.");
    bool fine = true;
    for (int i = 0; i < 40; ++i) fine = fine && draw(i & 1) == Finder::Turn::Fine && finder.pairs() == 6;
    expect(fine, "And it goes on without learning again.");
    expect(draw(1, true) == Finder::Turn::Two && finder.pairs() == 6, "A frame that was not shown.");
    for (int i = 0; i < 40; ++i) fine = fine && draw(i & 1) == Finder::Turn::Fine && finder.pairs() == 6;
    expect(fine, "The same.");
}

// One click is one punch, and nobody fights by himself.
void test_one_punch() {
    using coop_fight::Leash;
    expect(!Leash::punch_over(1000, 0, false, 1900) && Leash::punch_over(1000, 0, false, 2400), "A punch that never shows is given up on.");
    expect(!Leash::punch_over(1000, 1300, true, 1700) && Leash::punch_over(1000, 1300, false, 1600) && Leash::punch_over(1000, 1300, true, 2100), "It is over when it ends, and before the next one.");
    Leash leash;
    int orders = 0;
    for (std::uint64_t t = 5000; t < 6000; t += 33) orders += leash.call(true, t);
    expect(orders >= 4 && orders <= 6 && !leash.settled(true, 6000), "He is told to stop until he does, not in every frame.");
    expect(!leash.call(false, 6000) && !leash.settled(false, 6100) && leash.settled(false, 6500), "And then he is quiet.");
}

// P2's bullets stay on whoever is under the crosshair, and ahead of him when he moves.
void test_bullets_on_body() {
    using namespace coop_aim;
    const Point3 body{10, 20, 5}, still{};
    const auto side = on_body({10.3f, 20, 5.2f}, body, still);
    expect(std::fabs(side.x - 10.0f - kHalfBody) < 0.001f && std::fabs(side.z - 5.2f) < 0.001f, "Beside him is on his side, as high as aimed.");
    const auto head = on_body({10.1f, 20, 5.65f}, body, still);
    expect(std::fabs(head.x - 10.0f - kHalfHead) < 0.001f && std::fabs(head.z - 5.65f) < 0.001f, "His head is narrower.");
    const auto mid = on_body({10.05f, 20, 4.4f}, body, still);
    expect(std::fabs(mid.x - 10.05f) < 0.001f && std::fabs(mid.z - 4.4f) < 0.001f, "On his leg stays on his leg.");
    expect(on_body({14, 20, 5}, body, still).x == 14.0f, "Somebody else's bullet is left alone.");
    const auto runs = on_body({10, 20, 5}, body, {0, 4, 0});
    expect(runs.y > 20.15f && runs.y < 20.4f, "Ahead of somebody who runs.");
    Track track;
    for (int i = 0; i < 40; ++i) track.update(1, 2, {static_cast<float>(i) * 0.12f, 0, 0}, 1000 + static_cast<std::uint64_t>(i) * 40);
    expect(std::fabs(track.speed.x - 3.0f) < 0.1f, "Three metres per second.");
    track.update(3, 4, {90, 0, 0}, 2700);
    expect(track.speed.x == 0.0f, "Another one starts from nothing.");
}

// Which callers are told where the next player is.
void test_far_detail() {
    using namespace coop_far;
    const auto factor = Table::factor();
    expect(factor != 0, "Every caller gets a slot of its own.");
    std::array<int, 3> told{};
    for (int w = 0; w < 3; ++w) {
        const auto table = Table::fill(static_cast<Way>(w), factor);
        for (const auto& s : sites) {
            const bool listed = table[Table::slot(s.back, factor)] == s.back;
            expect(listed == goes_by_next(static_cast<Way>(w), s.kind), "Only the callers of this way are in its table.");
            told[static_cast<std::size_t>(w)] += listed;
        }
    }
    expect(told[0] == 1 && told[1] > 40 && told[2] == static_cast<int>(sites.size()), "Each way takes in more of them.");
    expect(parse("") == Way::First && parse("2") == Way::Second && parse("off") == Way::Off && next(Way::Off) == Way::First, "The setting reads and goes round.");
}

// What the game decides once and keeps goes by whoever is closer to it.
void test_same_detail() {
    using namespace coop_same;
    const auto factor = Table::factor();
    expect(factor != 0, "Every one of these has a slot of its own.");
    std::set<std::uint32_t> slots;
    for (const auto& a : asks) {
        slots.insert(Table::slot(a.back, factor));
        expect(std::any_of(coop_far::sites.begin(), coop_far::sites.end(), [&](const auto& s) { return s.back == a.back; }), "It is one of the callers whose calls are checked.");
        expect((a.level == 0) == (a.bits == 0) && (a.in != In::Xmm6 || !a.offset), "A level comes with its bits, and a register is a place by itself.");
    }
    expect(slots.size() == asks.size(), "No two share one.");
    const std::array<Spot, 2> eyes{{{{0, 0, 0}}, {{100, 0, 0}}}};
    expect(closer({{10, 5, 0}}, eyes) == 0 && closer({{80, 5, 0}}, eyes) == 1 && closer({{50, 0, 0}}, eyes) == 0, "Whoever is closer, and P1 when it is the same.");
    expect(closer({{NAN, 0, 0}}, eyes) == -1 && closer({{1e20f, 0, 0}}, eyes) == -1, "That is no place.");

    Swings swings;
    int back = 0;
    for (int i = 0; i < 10; ++i) back += swings.look(0x1000, 1, static_cast<std::uint8_t>(i & 1));
    expect(back == 8, "Taking turns counts from the third look on.");
    back = 0;
    for (int i = 0; i < 30; ++i) back += swings.look(0x2000, 1, static_cast<std::uint8_t>(i / 10));
    expect(back == 0, "Walking away from something does not.");
    expect(!swings.look(0x3000, 1, 1) && !swings.look(0x3000, 2, 2) && !swings.look(0x3000, 1, 1), "Two levels of the same thing are not mixed up.");

    Compare compare;
    expect(!compare.holds_back(), "Right away while nobody knows how far apart they are.");
    for (int i = 0; i < 100; ++i) compare.update(5.0f, 0.03f);
    expect(!compare.holds_back(), "And side by side.");
    int before = 0, after = 0, frames = 0;
    while (after == 0 && frames < 2000) {
        const auto say = compare.update(60.0f, 0.03f);
        before += say == Compare::Say::Before, after += say == Compare::Say::After;
        expect(!compare.holds_back(), "The game does not get its way first any more.");
        ++frames;
    }
    expect(before == 0 && after == 1 && frames > 380 && frames < 420, "Counted for twelve seconds.");
    for (int i = 0; i < 2000; ++i) expect(compare.update(60.0f, 0.03f) == Compare::Say::Nothing && !compare.holds_back(), "Once.");

    // Whoever one of the two sees is seen.
    const Look eye{{0, 0, 0}, {0, 1, 0}};
    expect(sees(eye, {{10, 50, 0}}) && !sees(eye, {{0, -50, 0}}) && !sees(eye, {{50, 5, 0}}) && sees(eye, {{0, -2, 0}}), "In front, behind, beside, and right here.");
    Levels levels;
    expect(levels.better(0x5000, 1, 10) == 1 && levels.better(0x5000, 3, 11) == 1 && levels.better(0x5000, 1, 12) == 1 && levels.better(0x5000, 3, 13) == 1, "In turns: the better one.");
    expect(levels.better(0x5000, 3, 14) == 3 && levels.better(0x5000, 3, 30) == 3, "Worse twice in a row is worse.");
    levels.better(0x6000, 0, 4095);
    expect(levels.better(0x6000, 2, 4096) == 0 && levels.better(0x6000, 2, 4110) == 2, "Also across the end of the count, and nothing old.");

    // How many frames' way the game's own number is.
    coop_movers::Reach reach;
    expect(reach.frames(true, false) == 1 && reach.frames(false, false) == 1, "One until it is known.");
    for (int i = 0; i < 200; ++i) reach.note(true, false, 2.0f + 0.2f * std::sin(static_cast<float>(i))), reach.note(true, true, 1.02f), reach.note(true, false, NAN);
    expect(reach.frames(true, false) == 2 && reach.frames(true, true) == 1 && reach.frames(false, false) == 2 && reach.frames(false, true) == 1, "Measured. Cars go by people until they are.");
    for (int i = 0; i < 100; ++i) reach.note(false, false, 1.0f);
    expect(reach.frames(false, false) == 1 && reach.frames(true, false) == 2, "Then by themselves.");
    for (int i = 0; i < 400; ++i) reach.note(true, false, i % 5 ? 0.05f : 2.0f);
    expect(reach.frames(true, false) == 0, "It may turn out otherwise, and a few wrong ones do not matter.");
    coop_movers::Reach odd;
    for (int i = 0; i < 200; ++i) odd.note(true, true, 0.5f);
    expect(odd.frames(true, true) == 1, "Neither one nor the other: as before.");
    // On 25 December somebody on wheels had his feet still with and without help, and that ended it for everybody.
    coop_strides::Watch cart;
    for (int i = 0; i < 900; ++i) cart.helping(i % 100 > 50), cart.sample(0, 0, i % 100 > 50 ? 0.0001f * (i & 1) : 0.0f, 3.0f, i & 1, false, 0.03f);
    expect(!cart.too_fast(), "Feet that do not swing say nothing.");
}
