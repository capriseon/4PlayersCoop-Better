// Checks for coop_things.h, against a list of objects laid out as the game does it. Included by coop_regression.cpp.
#include "../coop_things.h"
#include "../coop_side_by_side.h"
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
    expect(good.afresh(), "The moment own frames stop coming it starts afresh.");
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
