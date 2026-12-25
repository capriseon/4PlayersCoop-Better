// Asks about both players where the game keeps what it decides (coop_same.h). Included by coop_split.cpp, inside its
// private namespace, after coop_split_far.inl, whose way in to "where is the camera" it shares. on_build_frame() says every
// frame where the two look from.
namespace same {

struct alignas(16) Eyes {
    struct alignas(16) Packed { PackedPosition at; } packed[2]; // P1's and P2's.
    std::array<coop_same::Spot, 2> world;
    std::array<coop_same::Look, 2> looks;
};
std::array<Eyes, 64> eyes; // Somebody may still be reading the last ones, so they go round.
std::size_t eyesNow = 0;
std::atomic<const Eyes*> now{nullptr}; // None: one picture, everything as the game has it.

std::vector<std::uint32_t> table; // Never changed once it is filled.
std::array<std::uint8_t, coop_same::Table::kSlots> which{};
std::atomic<bool> on{false};
bool failed = false;

// For the log: how often each of them asks, how often the game's own answer would have been the far one's, and how often
// a level went back and forth.
struct Count { std::atomic<std::uint32_t> asked{0}, other{0}, swung{0}; };
std::array<Count, coop_same::asks.size()> counts;
std::atomic<bool> counting{false}, asIs{false};
coop_same::Swings swings;
coop_same::Compare compare;
double lastMs = 0.0;

// Who asks at all, and how long after the build. For three seconds, once per version.
struct Asker { std::atomic<std::uint32_t> back{0}; std::array<std::atomic<std::uint32_t>, 4> when{}; };
std::array<Asker, 1024> askers;
constexpr std::uint32_t kThroughFocus = 1u << 31;
std::atomic<bool> census{false};
double censusUntil = 0.0;

// 31F7580(somebody's data, a pass): his level goes to +0x42EE. True when it is another one than before. His thing is the
// first pointer in there, with its place at +0x70 and, in +0x34, whether this picture shows it.
constexpr std::uintptr_t kLevelRva = 0x31F7580;
constexpr std::uint8_t kLevelEntry[]{0x41, 0x57, 0x41, 0x56, 0x56, 0x57, 0x55, 0x53, 0x48, 0x81, 0xEC, 0x88, 0x00, 0x00, 0x00};
using LevelFn = std::uint8_t (*)(std::uint8_t*, void*);
LevelFn nextLevel = nullptr;
void* levelAt = nullptr;
bool levelRefused = false;
coop_same::Levels levels;
std::atomic<std::uint32_t> levelsAsked{0}, levelsLent{0}, levelsKept{0}, levelsChanged{0};

coop_same::Spot spot(const PackedPosition& p) { return {{p.world(0), p.world(1), p.world(2)}}; }

// How many builds ago a frame was built when its picture is upscaled, and how long after the last one that is. Says whose
// place whatever runs while drawing should have.
void drawn(std::uint64_t frame) { // sharpMutex is held.
    static std::array<int, 4> late{};
    static double ms = 0.0;
    static int seen = 0;
    if (seen >= 400) return;
    const auto last = built.load();
    if (last < frame) return;
    ++late[std::min<std::uint64_t>(last - frame, late.size() - 1)];
    ms += clock_ms() - lastBuilt.load();
    if (++seen == 400) log("split screen: a frame's picture is upscaled 0/1/2/more builds later in %d/%d/%d/%d frames, %.1f ms after the last build", late[0], late[1], late[2], late[3], ms / seen);
}

void say_counts(bool before) {
    unsigned asked = 0, other = 0, swung = 0;
    std::vector<std::string> lines(1);
    for (std::size_t i = 0; i < counts.size(); ++i) {
        const unsigned a = counts[i].asked.exchange(0), o = counts[i].other.exchange(0), s = counts[i].swung.exchange(0);
        asked += a, other += o, swung += s;
        char one[56];
        std::snprintf(one, sizeof(one), " %X:%u/%u/%u", coop_same::asks[i].back, a, o, s);
        if (!a) continue;
        if (lines.back().size() > 150) lines.emplace_back();
        lines.back() += one;
    }
    log("split screen: same detail for both, %s: asked %u times, %u of them the far player's place, %u levels went back and forth", before ? "before, as the game does it" : "now", asked, other, swung);
    if (asked)
        for (const auto& line : lines) log("split screen: same detail:%s", line.c_str());
}

void start_census() {
    for (auto& a : askers) {
        a.back = 0;
        for (auto& w : a.when) w = 0;
    }
    censusUntil = clock_ms() + 3000.0;
    log("split screen: first use of the look at who asks for the camera");
    coop_same_counting = 1;
}
void end_census() {
    coop_same_counting = 0;
    std::string line;
    int many = 0;
    for (const auto& a : askers) {
        const auto back = a.back.load();
        if (!back) continue;
        char one[80];
        std::snprintf(one, sizeof(one), " %s%X:%u,%u,%u,%u", back & kThroughFocus ? "f" : "", back & ~kThroughFocus, a.when[0].load(), a.when[1].load(), a.when[2].load(), a.when[3].load());
        line += one;
        ++many;
        if (line.size() < 160) continue;
        log("split screen: who asks:%s", line.c_str());
        line.clear();
    }
    log("split screen: who asks:%s; %d of them, within 3, 12, 24 ms after the build and later, f through the focus", line.c_str(), many);
}

// Every frame of a split, right after it was built. scene.mutex is held.
void frame(const PackedPosition& p1, const Point3& ahead1, const PackedPosition& p2, const Point3& ahead2) {
    if (!on && !coop_same_counting && !census.load(std::memory_order_relaxed)) return;
    auto& e = eyes[eyesNow = (eyesNow + 1) % eyes.size()];
    e.packed[0].at = p1, e.packed[1].at = p2;
    e.world = {spot(p1), spot(p2)};
    for (std::size_t i = 0; i < 2; ++i) {
        const auto& a = i ? ahead2 : ahead1;
        e.looks[i] = {{e.world[i].at[0], e.world[i].at[1], e.world[i].at[2]}, {a.x, a.y, a.z}};
    }
    now.store(&e, std::memory_order_release);
    const double ms = clock_ms(), dt = (ms - std::exchange(lastMs, ms)) / 1000.0;
    const float apart = std::sqrt(coop_same::away(e.world[0], e.world[1]));
    if (on) {
        const auto say = compare.update(apart, static_cast<float>(dt));
        if (say != coop_same::Compare::Say::Nothing) {
            say_counts(say == coop_same::Compare::Say::Before);
            swings.clear();
            if (say == coop_same::Compare::Say::After) counting = false;
        }
        asIs.store(compare.holds_back(), std::memory_order_relaxed);
    }
    if (coop_same_counting) {
        if (ms > censusUntil) end_census();
    } else if (far_detail::hookedAt && apart > coop_same::Compare::kApart && !compare.holds_back() && census.exchange(false)) {
        start_census();
    }
}
void rest() {
    now.store(nullptr, std::memory_order_release);
    if (coop_same_counting) coop_same_counting = 0, census = true; // Another time.
}

std::uint8_t on_level(std::uint8_t* who, void* pass) {
    Inside guard;
    const Eyes* const e = on.load(std::memory_order_relaxed) ? now.load(std::memory_order_acquire) : nullptr;
    if (!e) return nextLevel(who, pass);
    auto* const thing = *reinterpret_cast<std::uint8_t**>(who); // The game reads it first thing itself.
    auto* const shown = reinterpret_cast<volatile std::uint8_t*>(thing + 0x34);
    PackedPosition p;
    std::memcpy(&p, thing + 0x70, sizeof(p));
    const auto at = spot(p);
    // Only this one bit, in one go: somebody else may be writing the others.
    const bool lend = !(*shown & 1) && (coop_same::sees(e->looks[0], at) || coop_same::sees(e->looks[1], at));
    if (lend) __atomic_fetch_or(shown, std::uint8_t{1}, __ATOMIC_ACQ_REL);
    const std::uint8_t before = who[0x42EE];
    nextLevel(who, pass);
    if (lend) __atomic_fetch_and(shown, std::uint8_t{0xFE}, __ATOMIC_ACQ_REL);
    const std::uint8_t level = who[0x42EE], better = levels.better(reinterpret_cast<std::uintptr_t>(who), level, static_cast<std::uint32_t>(built.load(std::memory_order_relaxed)));
    if (better != level) who[0x42EE] = better;
    const auto asked = levelsAsked.fetch_add(1, std::memory_order_relaxed) + 1;
    levelsLent.fetch_add(lend, std::memory_order_relaxed);
    levelsKept.fetch_add(better != level, std::memory_order_relaxed);
    levelsChanged.fetch_add(better != before, std::memory_order_relaxed);
    if (asked == 40000)
        log("split screen: people's detail: asked 40000 times, shown to the other player only %u times, the better one kept %u times, %u changes", levelsLent.load(), levelsKept.load(), levelsChanged.load());
    return better != before;
}
void attach_levels() {
    if (levelAt || levelRefused) return;
    levelRefused = true;
    void *const at = reinterpret_cast<void*>(image + kLevelRva), *next = nullptr;
    if (!readable(image + kLevelRva, sizeof(kLevelEntry)) || std::memcmp(at, kLevelEntry, sizeof(kLevelEntry)) != 0) return log("split screen: people's detail stays as it is (another function)");
    if (MH_CreateHook(at, reinterpret_cast<void*>(&on_level), &next) != MH_OK) return log("split screen: people's detail stays as it is (no hook)");
    nextLevel = reinterpret_cast<LevelFn>(next);
    if (MH_EnableHook(at) != MH_OK) return log("split screen: people's detail stays as it is (no hook)");
    levelAt = at;
    log("split screen: first use of people's detail for whoever sees them");
}

void choose(bool want) {
    if (want == on || (want && failed)) return;
    if (!want) {
        on = false;
        coop_same_table = nullptr;
        log("split screen: same detail for both is off");
        return;
    }
    if (!far_detail::attach()) return void(failed = true);
    if (table.empty()) {
        const auto refuse = [](const char* why) {
            failed = true;
            log("split screen: same detail for both is not possible (%s)", why);
        };
        for (const auto& a : coop_same::asks) {
            if (!readable(image + a.back, 8)) return refuse("the code is not there");
            std::uint64_t have;
            std::memcpy(&have, reinterpret_cast<const void*>(image + a.back), 8);
            if (have != a.next) return refuse("whoever asks is built differently");
            if (std::none_of(coop_far::sites.begin(), coop_far::sites.end(), [&](const auto& s) { return s.back == a.back; })) return refuse("nobody asks from there");
        }
        coop_same_factor = coop_same::Table::factor();
        if (!coop_same_factor) return refuse("no table");
        std::vector<std::uint32_t> filled(coop_same::Table::kSlots);
        for (std::size_t i = 0; i < coop_same::asks.size(); ++i) {
            const auto slot = coop_same::Table::slot(coop_same::asks[i].back, coop_same_factor);
            filled[slot] = coop_same::asks[i].back, which[slot] = static_cast<std::uint8_t>(i);
        }
        table = std::move(filled);
        counting = true;
        log("split screen: first use of the same detail for both");
    }
    attach_levels();
    on = true;
    std::atomic_thread_fence(std::memory_order_release);
    coop_same_table = table.data();
}

void detach() {
    coop_same_table = nullptr;
    coop_same_counting = 0;
    on = false;
    now = nullptr;
    if (levelAt) MH_DisableHook(std::exchange(levelAt, nullptr)), levelRefused = true;
}

} // namespace same

// One of coop_same::asks wants to know where the camera is. `saved` holds its registers, `xmm6` its xmm6. The place of
// whoever is closer to the thing, or nothing when the game should go on by itself.
const void* coop_same_choose(const std::uint64_t* saved, const float* xmm6) {
    Inside guard;
    using namespace same;
    const Eyes* const e = now.load(std::memory_order_acquire);
    if (!e) return nullptr;
    constexpr std::size_t kRsi = 2, kBack = 15;
    const auto back = static_cast<std::uint32_t>(saved[kBack] - image);
    const auto index = which[coop_same::Table::slot(back, coop_same_factor)];
    const auto& ask = coop_same::asks[index];
    const auto* from = ask.in == coop_same::In::Xmm6 ? reinterpret_cast<const std::uint8_t*>(xmm6)
                                                     : reinterpret_cast<const std::uint8_t*>(saved[static_cast<std::size_t>(ask.in)]) + ask.offset;
    coop_same::Spot thing;
    if (ask.packed) {
        PackedPosition p;
        std::memcpy(&p, from, sizeof(p));
        thing = spot(p);
    } else {
        std::memcpy(&thing, from, sizeof(thing));
    }
    const int who = coop_same::closer(thing, e->world);
    if (counting.load(std::memory_order_relaxed)) {
        auto& c = counts[index];
        c.asked.fetch_add(1, std::memory_order_relaxed);
        if (who >= 0) {
            PackedPosition has;
            std::memcpy(&has, coop_far_global, sizeof(has));
            if (coop_same::away(thing, spot(has)) > 1.5f * coop_same::away(thing, e->world[static_cast<std::size_t>(who)]) + 1.0f) c.other.fetch_add(1, std::memory_order_relaxed);
        }
        if (ask.level && swings.look(saved[kRsi], index, static_cast<std::uint8_t>(*reinterpret_cast<const std::uint8_t*>(saved[kRsi] + ask.level) & ask.bits))) c.swung.fetch_add(1, std::memory_order_relaxed);
    }
    if (who < 0 || asIs.load(std::memory_order_relaxed)) return nullptr;
    return &e->packed[who];
}

// Anybody asks, while that is being counted.
void coop_same_count(const std::uint64_t* saved, const float*) {
    Inside guard;
    using namespace same;
    const auto* top = saved + 15;
    auto back = static_cast<std::uint32_t>(top[0] - image);
    if (back == coop_far::kFocusBack) back = static_cast<std::uint32_t>(top[0x70 / 8] - image) | kThroughFocus; // Whoever asked that one (coop_watch.h).
    const double ms = clock_ms() - lastBuilt.load(std::memory_order_relaxed);
    const std::size_t when = ms < 3.0 ? 0 : ms < 12.0 ? 1 : ms < 24.0 ? 2 : 3;
    auto place = back * 0x9E3779B1u >> 22;
    for (std::size_t tries = 0; tries < askers.size(); ++tries, ++place) {
        auto& a = askers[place % askers.size()];
        std::uint32_t empty = a.back.load(std::memory_order_relaxed);
        if (!empty && a.back.compare_exchange_strong(empty, back)) empty = back;
        if (empty != back) continue;
        a.when[when].fetch_add(1, std::memory_order_relaxed);
        return;
    }
}
