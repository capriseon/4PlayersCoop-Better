// Checks for coop_things.h, against a list of objects laid out as the game does it. Included by coop_regression.cpp.
#include "../coop_things.h"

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
