// Plays what coop_boom.h makes, next to the game's own sound and in the same process, so whoever streams the game hears
// it too. Included by coop_split.cpp. Everything of the device stays on one thread; when anything about it is missing
// there is just no extra sound.
namespace boom {

coop_boom::Mixer mixer;
std::atomic<bool> running{false}, failed{false}, quit{false};
std::atomic<int> shots{0};
HANDLE thread = nullptr, wake = nullptr;

constexpr GUID kEnumeratorClass{0xBCDE0395, 0xE52F, 0x467C, {0x8E, 0x3D, 0xC4, 0x57, 0x92, 0x91, 0x69, 0x2E}};
constexpr GUID kEnumeratorId{0xA95664D2, 0x9614, 0x4F35, {0xA7, 0x46, 0xDE, 0x8D, 0xB6, 0x36, 0x17, 0xE6}};
constexpr GUID kClientId{0x1CB9AD4C, 0xDBFA, 0x4C32, {0xB1, 0x78, 0xC2, 0xF5, 0x68, 0xA7, 0x03, 0xB2}};
constexpr GUID kRenderId{0xF294ACFC, 0x3146, 0x4483, {0xA7, 0xBF, 0xAD, 0xDC, 0xA7, 0xC2, 0x60, 0xE2}};

// From ole32, which is there in any game that makes a sound.
using CreateFn = HRESULT(WINAPI*)(REFCLSID, IUnknown*, DWORD, REFIID, void**);
using InitFn = HRESULT(WINAPI*)(void*, DWORD);
using UninitFn = void(WINAPI*)();
CreateFn create = nullptr;

// Plays until the device goes away or it is told to stop. False: nothing could be opened.
bool play() {
    Com<IMMDeviceEnumerator> all;
    Com<IMMDevice> device;
    Com<IAudioClient> client;
    Com<IAudioRenderClient> render;
    if (FAILED(create(kEnumeratorClass, nullptr, CLSCTX_ALL, kEnumeratorId, all.out())) ||
        FAILED(all->GetDefaultAudioEndpoint(eRender, eConsole, reinterpret_cast<IMMDevice**>(device.out()))) ||
        FAILED(device->Activate(kClientId, CLSCTX_ALL, nullptr, client.out()))) return false;
    WAVEFORMATEX form{};
    form.wFormatTag = WAVE_FORMAT_IEEE_FLOAT, form.nChannels = 2, form.nSamplesPerSec = coop_boom::kRate, form.wBitsPerSample = 32;
    form.nBlockAlign = 8, form.nAvgBytesPerSec = 8 * coop_boom::kRate;
    // Windows turns it into whatever the device wants: surround, another rate.
    constexpr DWORD kConvert = 0x80000000, kGoodQuality = 0x08000000, kEvents = 0x00040000;
    if (FAILED(client->Initialize(AUDCLNT_SHAREMODE_SHARED, kEvents | kConvert | kGoodQuality, 200000, 0, &form, nullptr)) || FAILED(client->SetEventHandle(wake)) ||
        FAILED(client->GetService(kRenderId, render.out()))) return false;
    UINT32 size = 0;
    if (FAILED(client->GetBufferSize(&size)) || FAILED(client->Start())) return false;
    while (!quit.load()) {
        WaitForSingleObject(wake, 200);
        UINT32 waiting = 0;
        if (FAILED(client->GetCurrentPadding(&waiting))) break;
        const UINT32 room = size - std::min(waiting, size);
        BYTE* to = nullptr;
        if (!room) continue;
        if (FAILED(render->GetBuffer(room, &to)) || !to) break;
        std::memset(to, 0, static_cast<std::size_t>(room) * 8);
        mixer.mix(reinterpret_cast<float*>(to), room, 2);
        if (FAILED(render->ReleaseBuffer(room, 0))) break;
    }
    client->Stop();
    return true;
}

DWORD WINAPI run(void*) {
    const HMODULE ole = LoadLibraryW(L"ole32.dll");
    const auto init = ole ? reinterpret_cast<InitFn>(reinterpret_cast<void*>(GetProcAddress(ole, "CoInitializeEx"))) : nullptr;
    const auto uninit = ole ? reinterpret_cast<UninitFn>(reinterpret_cast<void*>(GetProcAddress(ole, "CoUninitialize"))) : nullptr;
    create = ole ? reinterpret_cast<CreateFn>(reinterpret_cast<void*>(GetProcAddress(ole, "CoCreateInstance"))) : nullptr;
    if (!init || !uninit || !create) {
        failed = true;
        return 0;
    }
    const auto com = init(nullptr, 0); // Many threads.
    mixer.prepare();
    SetThreadPriority(GetCurrentThread(), THREAD_PRIORITY_HIGHEST);
    // Headphones that are pulled out and put back: a new device, a few times.
    int tries = 0;
    while (!quit.load() && tries < 5) {
        if (!play()) ++tries;
        if (!quit.load()) Sleep(800);
    }
    if (tries >= 5) failed = true;
    if (SUCCEEDED(com)) uninit();
    return 0;
}

bool start() {
    if (failed.load()) return false;
    if (running.exchange(true)) return true;
    wake = CreateEventW(nullptr, FALSE, FALSE, nullptr);
    quit = false;
    thread = wake ? CreateThread(nullptr, 0, run, nullptr, 0, nullptr) : nullptr;
    if (!thread) failed = true;
    else log("split screen: first use of the punch under P2's shots");
    return thread != nullptr;
}
void stop() {
    if (!running.load() || !thread) return;
    quit = true;
    SetEvent(wake);
    WaitForSingleObject(thread, 1500);
    CloseHandle(thread);
    thread = nullptr;
    running = false;
}

} // namespace boom
