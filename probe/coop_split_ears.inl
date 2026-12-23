// Keeps the game's ears with P1 (coop_ears.h). Included by coop_split.cpp, inside its private namespace, after
// coop_split_far.inl, whose way in to "where is the camera" it shares. The hooks that place the camera call placed() and
// home(); they hold scene.mutex.
//
// To find out what the sound goes by, it listens to what the speakers play, for a minute, once. Only three numbers for
// every five milliseconds are kept, and those are gone when it is done.
extern "C" {
const std::uint32_t* volatile coop_ears_table = nullptr; // Who is told P1's place. None: everybody goes on as before.
std::uint32_t coop_ears_factor = 0;
const void* volatile coop_ears_place = nullptr;
}

namespace ears {

std::atomic<bool> wanted{false}, calm{false}, active{false}; // Calm: a good moment to measure.
std::mutex mutex; // Around `turns` and `blocks`.
std::vector<coop_ears::Turn> turns;
std::vector<coop_ears::Block> blocks;

// ---- What is held back. scene.mutex is held for all of it.
struct Spot {
    std::uintptr_t at;
    bool packed;
    std::uint8_t kept[0x30]; // The three directions in front of the place, as they were in P1's last frame.
    bool turned;
};
std::vector<Spot> spots;
std::vector<std::uint32_t> callers;
std::array<std::vector<std::uint32_t>, 2> tables; // One is in use while the other is filled.
std::size_t tableNow = 0;
struct alignas(16) Home { PackedPosition at; };
Home homes[2];
std::size_t homeNow = 0;

// More who ask, from the notes of the last sound check: they are not among the ones that detail goes by.
constexpr std::uint32_t kMore[]{0x2E889B, 0x2E8A70, 0x6B0032, 0xF74DBB, 0xF75203, 0xF75639, 0x146E1DA, 0x146E1FC, 0x146E2A4, 0x35B4537, 0x3CD2F3C, 0x3D4466E, 0x3D4480C, 0x5118B9C, 0x53DB5BB};
std::vector<std::uint32_t> all_callers() {
    std::vector<std::uint32_t> out;
    for (const auto& s : coop_far::sites) out.push_back(s.back);
    for (const auto r : kMore)
        if (std::find(out.begin(), out.end(), r) == out.end()) out.push_back(r);
    return out;
}
std::uint32_t factor_for(const std::vector<std::uint32_t>& all) {
    std::vector<std::uint8_t> used(coop_far::Table::kSlots);
    std::uint32_t f = 0x9E3779B1u;
    for (int tries = 0; tries < 6000; ++tries, f = (f * 1664525u + 1013904223u) | 1u) {
        std::fill(used.begin(), used.end(), std::uint8_t{0});
        if (std::none_of(all.begin(), all.end(), [&](std::uint32_t r) { return used[coop_far::Table::slot(r, f)]++; })) return f;
    }
    return 0;
}

bool directions(const std::uint8_t* rows) {
    float v[12];
    std::memcpy(v, rows, sizeof(v));
    for (int r = 0; r < 3; ++r) {
        const float size = v[r * 4] * v[r * 4] + v[r * 4 + 1] * v[r * 4 + 1] + v[r * 4 + 2] * v[r * 4 + 2];
        if (!(std::fabs(size - 1.0f) < 0.02f)) return false;
    }
    return true;
}
void tell(const PackedPosition& mine) {
    homeNow ^= 1;
    homes[homeNow].at = mine;
    std::atomic_thread_fence(std::memory_order_release);
    coop_ears_place = &homes[homeNow];
}
// P1's camera was just taken.
void home(const PackedPosition& mine) {
    if (!active.load(std::memory_order_relaxed)) return;
    tell(mine);
    for (auto& s : spots) {
        const auto* rows = reinterpret_cast<const std::uint8_t*>(s.at - sizeof(s.kept));
        s.turned = directions(rows);
        if (s.turned) std::memcpy(s.kept, rows, sizeof(s.kept));
    }
}
// One picture, or no split at all: the game has P1's place everywhere, and nobody keeps ours up to date.
void rest() { coop_ears_table = nullptr; }
// P2's place was just handed out, `mine` is P1's.
void placed(const PackedPosition& theirs, const PackedPosition& mine) {
    if (!active.load(std::memory_order_relaxed)) return;
    tell(mine);
    if (!callers.empty()) coop_ears_table = tables[tableNow].data();
    for (const auto& s : spots) {
        if (!scene.copies.put(s.at, s.packed, theirs, mine)) continue; // It never got P2's.
        auto* rows = reinterpret_cast<std::uint8_t*>(s.at - sizeof(s.kept));
        if (s.turned && directions(rows)) std::memcpy(rows, s.kept, sizeof(s.kept));
    }
}
void hold(std::vector<Spot> which, std::vector<std::uint32_t> who) {
    std::lock_guard lock(scene.mutex);
    spots = std::move(which);
    callers = std::move(who);
    active = !spots.empty() || !callers.empty();
    rest(); // Until P2's next frame.
    if (callers.empty()) return;
    // Somebody may still be reading the last one, so it takes turns. A change comes every few seconds at most.
    tableNow ^= 1;
    auto& table = tables[tableNow];
    table.assign(coop_far::Table::kSlots, 0u);
    for (const auto r : callers) table[coop_far::Table::slot(r, coop_ears_factor)] = r;
}

// Every camera the game is given, whose it is.
void turn(bool p2) {
    if (!calm.load(std::memory_order_relaxed)) return;
    std::lock_guard lock(mutex);
    if (turns.size() < 2000) turns.push_back({clock_ms(), p2});
}

// ---- Listening. On its own thread, only while something is measured.
HANDLE thread = nullptr;
std::atomic<bool> quit{false}, done{false}, deaf{false};
std::vector<coop_ears::Holder> given, result; // From the settings, and what came of it. Read once `done`.
const char* outcome = "";
std::atomic<const char*> news{nullptr};

struct Listener {
    Com<IMMDeviceEnumerator> all;
    Com<IMMDevice> device;
    Com<IAudioClient> client;
    Com<IAudioCaptureClient> capture;
    coop_ears::Meter meter;

    bool open(boom::CreateFn create) {
        constexpr GUID kCaptureId{0xC8ADBD64, 0xE71E, 0x48A0, {0xA4, 0xDE, 0x18, 0x5C, 0x39, 0x5C, 0xD3, 0x17}};
        if (FAILED(create(boom::kEnumeratorClass, nullptr, CLSCTX_ALL, boom::kEnumeratorId, all.out())) ||
            FAILED(all->GetDefaultAudioEndpoint(eRender, eConsole, reinterpret_cast<IMMDevice**>(device.out()))) ||
            FAILED(device->Activate(boom::kClientId, CLSCTX_ALL, nullptr, client.out()))) return false;
        WAVEFORMATEX form{};
        form.wFormatTag = WAVE_FORMAT_IEEE_FLOAT, form.nChannels = 2, form.nSamplesPerSec = 48000, form.wBitsPerSample = 32;
        form.nBlockAlign = 8, form.nAvgBytesPerSec = 8 * 48000;
        constexpr DWORD kWhatIsPlayed = 0x00020000, kConvert = 0x80000000, kGoodQuality = 0x08000000;
        const HRESULT hr = client->Initialize(AUDCLNT_SHAREMODE_SHARED, kWhatIsPlayed | kConvert | kGoodQuality, 2000000, 0, &form, nullptr);
        if (FAILED(hr) || FAILED(client->GetService(kCaptureId, capture.out())) || FAILED(client->Start())) {
            log("split screen: ears: cannot listen to what is played (%08lX)", static_cast<unsigned long>(hr));
            return false;
        }
        return true;
    }
    bool pump() {
        for (;;) {
            UINT32 waiting = 0, frames = 0;
            if (FAILED(capture->GetNextPacketSize(&waiting))) return false;
            if (!waiting) return true;
            BYTE* data = nullptr;
            DWORD flags = 0;
            UINT64 at = 0, when = 0;
            if (FAILED(capture->GetBuffer(&data, &frames, &flags, &at, &when))) return false;
            const double ms = when ? static_cast<double>(when) / 10000.0 : clock_ms(); // In units of 100 ns, by the same clock.
            {
                std::lock_guard lock(mutex);
                meter.feed(flags & AUDCLNT_BUFFERFLAGS_SILENT ? nullptr : reinterpret_cast<const float*>(data), frames, 2, ms, 48000.0, [](const coop_ears::Block& b) {
                    if (blocks.size() < 4000) blocks.push_back(b);
                });
            }
            capture->ReleaseBuffer(frames);
        }
    }
};

constexpr DWORD kSettleMs = 450, kWindowMs = 4000;
// One measurement, once there is a good moment for it. Below zero: it was cut short or silent.
double window(Listener& listener) {
    const auto clear = [&] {
        std::lock_guard lock(mutex);
        turns.clear(), blocks.clear();
    };
    while (!quit.load() && !calm.load()) Sleep(100);
    for (DWORD t = 0; t < kSettleMs && !quit.load(); t += 30) {
        Sleep(30);
        if (!listener.pump()) return -2.0;
    }
    clear();
    for (DWORD t = 0; t < kWindowMs && !quit.load(); t += 30) {
        Sleep(30);
        if (!listener.pump()) return -2.0;
        if (!calm.load()) return -1.0;
    }
    std::vector<coop_ears::Turn> when;
    std::vector<coop_ears::Block> what;
    {
        std::lock_guard lock(mutex);
        when.swap(turns), what.swap(blocks);
    }
    return quit.load() ? -1.0 : coop_ears::Dither::measure(what, when);
}

// Everything that could be it. The place itself is last, and only for finding out whether anything here is.
struct Choice {
    std::vector<Spot> spots;
    std::vector<std::uint32_t> callers;
    Spot main{};
    bool haveMain = false;
};
Choice choices() {
    Choice out;
    {
        std::lock_guard lock(scene.mutex);
        scene.copies.each(0, [&](std::uintptr_t at, bool packed) {
            Spot s{at, packed, {}, false};
            if (!readable(at - sizeof(s.kept), sizeof(s.kept) + 16)) return;
            if (at == image + 0xA02CF70) out.main = s, out.haveMain = true;
            else out.spots.push_back(s);
        });
    }
    if (far_detail::attach()) {
        out.callers = all_callers();
        if (!coop_ears_factor) coop_ears_factor = factor_for(out.callers);
        if (!coop_ears_factor) out.callers.clear();
    }
    return out;
}
bool set_up(const std::vector<coop_ears::Holder>& list) {
    const auto all = choices();
    std::vector<Spot> which;
    std::vector<std::uint32_t> who;
    for (const auto& h : list) {
        if (h.caller) {
            if (std::find(all.callers.begin(), all.callers.end(), h.rva) == all.callers.end()) return false;
            who.push_back(h.rva);
        } else {
            const auto it = std::find_if(all.spots.begin(), all.spots.end(), [&](const Spot& s) { return s.at - image == h.rva; });
            if (it == all.spots.end()) return false;
            which.push_back(*it);
        }
    }
    hold(std::move(which), std::move(who));
    return true;
}

void work(boom::CreateFn create) {
    // The copies are found while P1 walks about.
    for (int i = 0; i < 100 && !quit.load(); ++i) Sleep(50);
    if (!given.empty()) {
        bool there = false;
        // The copies only count once P1's camera has moved, so it is only over after a while of being apart.
        for (int tries = 0; tries < 30 && !quit.load() && !(there = set_up(given)); tries += calm.load()) Sleep(500);
        if (there) {
            log("split screen: ears: P1's place is kept for the sound: %s", coop_ears::words(given).c_str());
            result = given, outcome = "known";
        } else {
            outcome = "what was found last time is not there";
        }
        if (quit.load()) return;
    }
    while (!quit.load() && !calm.load()) Sleep(100);
    if (quit.load()) return;
    Listener listener;
    if (!listener.open(create)) {
        if (result.empty()) outcome = "cannot listen";
        deaf = true;
        return;
    }
    if (!result.empty()) { // Whether it still helps, for the log.
        double score = -1.0;
        for (int tries = 0; tries < 4 && score < 0.0 && !quit.load(); ++tries) score = window(listener);
        if (score >= 0.0) log("split screen: ears: far apart, the sound follows the frames by %.2f with it (nothing is about %.2f)", score, coop_ears::Dither::kNoise);
        return;
    }
    const auto all = choices();
    const std::size_t many = all.spots.size() + all.callers.size();
    log("split screen: ears: first use of finding out what the sound goes by: %zu copies, %zu callers", all.spots.size(), all.callers.size());
    news = "Finding out what the sound goes by. Stay apart for a minute or two";
    coop_ears::Search search(many);
    int silent = 0;
    while (!search.over() && !quit.load()) {
        std::vector<Spot> which;
        std::vector<std::uint32_t> who;
        const auto held = search.held();
        for (const auto i : held) {
            if (i < all.spots.size()) which.push_back(all.spots[i]);
            else who.push_back(all.callers[i - all.spots.size()]);
        }
        if (search.main_held() && all.haveMain) which.push_back(all.main);
        hold(std::move(which), std::move(who));
        const double score = window(listener);
        if (score < -1.5) {
            outcome = "the sound device went away";
            hold({}, {});
            return;
        }
        if (quit.load()) break;
        log("split screen: ears: %s, %zu held: %.2f", coop_ears::name(search.step()), held.size(), score);
        if (score < 0.0 && calm.load() && ++silent > 20) {
            outcome = "there was nothing to hear";
            hold({}, {});
            return;
        }
        search.feed(score);
    }
    hold({}, {});
    if (quit.load()) {
        outcome = "stopped";
        return;
    }
    if (search.found()) {
        for (const auto i : search.held())
            result.push_back(i < all.spots.size() ? coop_ears::Holder{static_cast<std::uint32_t>(all.spots[i].at - image), false} : coop_ears::Holder{all.callers[i - all.spots.size()], true});
        set_up(result);
        outcome = "found";
        log("split screen: ears: the sound goes by %s. P1's place is kept there from now on", coop_ears::words(result).c_str());
        news = "The sound stays with P1 now and no longer jumps";
    } else {
        outcome = search.why();
        log("split screen: ears: not found: %s", outcome);
        news = "What the sound goes by could not be found";
    }
}
DWORD WINAPI run(void*) {
    const HMODULE ole = LoadLibraryW(L"ole32.dll");
    const auto init = ole ? reinterpret_cast<boom::InitFn>(reinterpret_cast<void*>(GetProcAddress(ole, "CoInitializeEx"))) : nullptr;
    const auto uninit = ole ? reinterpret_cast<boom::UninitFn>(reinterpret_cast<void*>(GetProcAddress(ole, "CoUninitialize"))) : nullptr;
    const auto create = ole ? reinterpret_cast<boom::CreateFn>(reinterpret_cast<void*>(GetProcAddress(ole, "CoCreateInstance"))) : nullptr;
    if (init && uninit && create) {
        const auto com = init(nullptr, 0);
        work(create);
        if (SUCCEEDED(com)) uninit();
    } else {
        outcome = "no sound here";
    }
    done = true;
    return 0;
}
void start(const std::vector<coop_ears::Holder>& known) {
    if (thread) return;
    given = known, result.clear();
    quit = done = false;
    thread = CreateThread(nullptr, 0, run, nullptr, 0, nullptr);
    if (!thread) outcome = "no thread", done = true;
}
void stop() {
    calm = false;
    if (thread) {
        quit = true;
        WaitForSingleObject(thread, 3000);
        CloseHandle(std::exchange(thread, nullptr));
    }
    hold({}, {});
}

} // namespace ears
