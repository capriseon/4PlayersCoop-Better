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
    using Light = coop_light_choice::Steady<576>;
    // `noise` for the two ways; the light only builds up while the player's own frames come back.
    const auto play = [](Light& light, int frames, float going, float afresh, bool handed, bool still, int& changes) {
        static std::uint32_t seed = 5;
        bool now = light.afresh();
        for (int i = 0; i < frames; ++i) {
            light.frame(handed);
            Light::Small picture;
            for (std::size_t k = 0; k < picture.size(); ++k) {
                seed = seed * 1664525u + 1013904223u;
                const float noise = (static_cast<float>(seed >> 8) / 16777216.0f - 0.5f) * 2.0f * (now ? afresh : going);
                picture[k] = static_cast<std::uint8_t>(std::clamp(90.0f + noise, 0.0f, 255.0f));
            }
            light.sample(i & 1, picture, still, now);
            if (light.afresh() != now) now = !now, ++changes;
        }
    };
    int changes = 0;
    Light good;
    expect(good.afresh(), "Until own frames come back the light starts afresh.");
    play(good, 30, 1.0f, 12.0f, true, true, changes);
    expect(good.afresh(), "And until they have for a while.");
    play(good, 900, 1.0f, 12.0f, true, true, changes);
    expect(!good.afresh() && good.known() && !good.worse() && changes <= 3, "Then it goes on, is compared once, and stays with what flickers less.");
    expect(good.flicker(false) < 3.0 && good.flicker(true) > 10.0, "The numbers say how much.");
    good.frame(false);
    expect(!good.afresh(), "One frame without is no reason to throw the light away.");
    for (int i = 0; i < 4; ++i) good.frame(false);
    expect(good.afresh(), "When own frames really stop coming it starts afresh.");
    int again = 0;
    while (good.afresh() && again < 60) good.frame(true), ++again;
    expect(again <= 8, "And it goes on soon once they are back, now that it is known to work.");
    changes = 0;
    Light bad;
    play(bad, 1500, 14.0f, 6.0f, true, true, changes);
    expect(bad.afresh() && bad.worse() && changes <= 5, "If going on flickers more, it starts afresh for good.");
    Light busy;
    play(busy, 1500, 1.0f, 12.0f, true, false, changes = 0);
    expect(!busy.afresh() && !busy.known() && changes == 1, "While everybody moves nothing is tried out.");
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
        expect(compare.holds_back() == !before, "Apart, the game has its way until it is measured.");
        ++frames;
    }
    expect(before == 1 && after == 1 && frames > 500 && frames < 560, "Four seconds, then twelve.");
    for (int i = 0; i < 2000; ++i) expect(compare.update(60.0f, 0.03f) == Compare::Say::Nothing && !compare.holds_back(), "Once.");
}
