// Tests for coop_ears.h. Included by coop_regression.cpp.

// What the sound goes by: measured from what is played, and found by halving.
void test_ears() {
    using namespace coop_ears;
    std::uint32_t seed = 12345;
    const auto luck = [&] { return seed = seed * 1664525u + 1013904223u, static_cast<double>(seed >> 8) / 16777216.0; };
    const auto noise = [&] { return static_cast<float>(luck() + luck() + luck() + luck() - 2.0) * 1.7f; };
    // Four seconds of something with shots in between, by which the frames change left and right by `jump`.
    const auto measured = [&](double jump, double late, double smooth) {
        std::vector<Turn> turns;
        bool p2 = false;
        for (double t = 0.0; t < 4200.0; t += 34.0 + 6.0 * (luck() - 0.5) + (luck() < 0.05 ? 15.0 : 0.0)) turns.push_back({t, p2}), p2 = !p2;
        std::vector<Block> blocks;
        Meter meter;
        std::array<float, 960> buffer{};
        std::size_t turn = 0;
        double now = 0.0, shot = 0.0;
        float low = 0.0f;
        for (double at = 150.0; at < 4150.0; at += 10.0) {
            if (luck() < 0.02) shot = 3.0;
            for (std::size_t i = 0; i < 480; ++i) {
                const double when = at + static_cast<double>(i) / 48.0 - late;
                while (turn + 1 < turns.size() && turns[turn + 1].ms <= when) ++turn;
                now += ((turns[turn].p2 ? 1.0 : -1.0) - now) / (48.0 * smooth);
                low += (noise() - low) * 0.15f, shot *= 0.9997;
                const double s = low * 0.05 + noise() * shot * 0.05;
                buffer[i * 2] = static_cast<float>(s * (1.0 + jump * now)), buffer[i * 2 + 1] = static_cast<float>(s * (1.0 - 0.5 * jump * now) + noise() * 0.003);
            }
            meter.feed(buffer.data(), 480, 2, at, 48000.0, [&](const Block& b) { blocks.push_back(b); });
        }
        return Dither::measure(blocks, turns);
    };
    for (int i = 0; i < 6; ++i) {
        const double still = measured(0.0, 60.0 + 15.0 * i, 20.0), jumps = measured(0.15, 60.0 + 15.0 * i, i < 3 ? 5.0 : 40.0);
        expect(still >= 0.0 && still < 0.19, "Sound that stays put does not follow the frames.");
        expect(jumps > 0.35, "Sound that jumps between the players does, however late it is.");
    }
    expect(Dither::measure({}, {}) < 0.0, "Nothing heard is not an answer.");
    std::vector<Block> quiet(800);
    std::vector<Turn> ticks;
    for (int i = 0; i < 100; ++i) ticks.push_back({i * 35.0, (i & 1) != 0});
    for (std::size_t i = 0; i < quiet.size(); ++i) quiet[i].ms = static_cast<double>(i) * 5.0;
    expect(Dither::measure(quiet, ticks) < 0.0, "Neither is silence.");

    const auto look = [&](std::size_t many, std::vector<std::size_t> guilty, bool mainToo, bool other) {
        Search search(many);
        int steps = 0;
        while (!search.over() && ++steps < 100) {
            const auto held = search.held();
            bool still = !other && (!mainToo || search.main_held());
            for (const auto g : guilty) still = still && std::find(held.begin(), held.end(), g) != held.end();
            search.feed(steps % 7 == 3 ? -1.0 : still ? 0.06 + 0.10 * luck() : 0.45 + 0.25 * luck());
        }
        return search;
    };
    for (const std::size_t g : {std::size_t{0}, std::size_t{1}, std::size_t{77}, std::size_t{200}, std::size_t{354}}) {
        const auto s = look(355, {g}, false, false);
        expect(s.found() && s.held() == std::vector<std::size_t>{g}, "The one place the sound goes by is found.");
    }
    {
        const auto s = look(355, {10, 11}, false, false);
        expect(s.found() && s.held().size() <= 12, "Two next to each other are held together.");
        expect(!look(355, {3, 300}, false, false).found(), "Two far apart are more than it can tell.");
        expect(!look(355, {}, true, false).found() && !look(355, {5}, false, true).found() && !Search(0).found(), "Something else is not blamed on any of them.");
        Search calm(40);
        for (int i = 0; i < 10 && !calm.over(); ++i) calm.feed(0.08);
        expect(calm.over() && !calm.found(), "And without any jumping there is nothing to look for.");
    }
    const std::vector<Holder> list{{0x856E4D0, false}, {0x868230, true}};
    expect(words(list) == "p856E4D0 c868230" && parse(words(list)) == list && parse("").empty() && parse("off pzz c").empty(), "What was found survives in the settings.");

    expect(left_out(20.0f) == 0.0f && left_out(120.0f) == 1.0f && left_out(50.0f) < left_out(80.0f) && left_out(NAN) == 0.0f, "Close to P1 the game plays it itself.");
    const auto right = heard(10, 0, 1, 0, 150), left = heard(-10, 0, 1, 0, 150), far = heard(0, 80, 1, 0, 150);
    expect(right.pan > 0.5f && left.pan < -0.5f && std::fabs(far.pan) < 0.01f && right.loud > far.loud * 2.0f && right.close && !far.close, "Shots come from where they are, as P2 stands.");
    expect(heard(10, 0, 1, 0, 20).loud == 0.0f && heard(200, 0, 1, 0, 150).loud == 0.0f, "Nothing twice, and nothing from miles away.");
    const auto under = coop_boom::make(coop_feel::Gun::Pistol, 1), whole = coop_boom::make(coop_feel::Gun::Pistol, 1, true);
    float edgeUnder = 0.0f, edgeWhole = 0.0f;
    for (std::size_t i = 1; i < 960; ++i) edgeUnder += std::fabs(under[i] - under[i - 1]), edgeWhole += std::fabs(whole[i] - whole[i - 1]);
    expect(edgeWhole > edgeUnder * 1.5f && *std::max_element(whole.begin(), whole.end()) <= 1.0f, "A shot that the game leaves out has its crack.");
}
