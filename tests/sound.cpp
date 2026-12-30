// sound.exe [file.wav]: a pair of goggles put on, paused and taken off, mixed as the plugin does and measured;
// then the real thread, which has to cope with a machine that has no sound card. Needs src/sound_data.rc.
#include <windows.h>

namespace {
    HWND g_front = nullptr;
    HWND Front() { return g_front; }
    // The mixer is stepped by hand at first, so what it makes does not depend on this machine.
    LPTHREAD_START_ROUTINE g_run = nullptr;
    HANDLE Thread(void*, SIZE_T, LPTHREAD_START_ROUTINE run, void*, DWORD, DWORD*) {
        g_run = run;
        return CreateEventA(nullptr, FALSE, FALSE, nullptr);
    }
}
#define GetForegroundWindow Front
#define CreateThread Thread
#include "../src/sound.cpp"
#undef CreateThread

#undef NDEBUG
#include <cassert>
#include <cmath>
#include <cstdio>

namespace {
    uint8_t g_clock[0x100] = {};
    uint8_t* g_clockAt = g_clock;
    int g_lines = 0;
    std::vector<int16_t> g_heard;

    uintptr_t ResolveFrom(FCSE_GameBuild, uint32_t) { return reinterpret_cast<uintptr_t>(&g_clockAt); }
    uintptr_t FindPattern(const char*, uint32_t*) { return 0; }
    void Log(const char* line) {
        g_lines++;
        std::printf("  log: %s\n", line);
    }

    // Mixes this long, silence included, and gives its loudest sample.
    int Hear(float seconds) {
        int loudest = 0;
        for (int left = static_cast<int>(seconds * kRate); left > 0; left -= kBlock) {
            int16_t block[kBlock] = {};
            Fill(block);
            for (const int16_t sample : block) {
                loudest = (std::max)(loudest, std::abs(sample));
            }
            g_heard.insert(g_heard.end(), std::begin(block), std::end(block));
        }
        return loudest;
    }

    int Peak(const Clip& clip) {
        int loudest = 0;
        for (int i = 0; i < clip.count; i++) {
            loudest = (std::max)(loudest, std::abs(clip.samples[i]));
        }
        return loudest;
    }

    void Save(const char* path) {
        const uint32_t size = static_cast<uint32_t>(g_heard.size() * 2);
        const uint32_t header[] = {0x46464952, 36 + size, 0x45564157, 0x20746D66, 16, 1 | 1 << 16, kRate, kRate * 2, 2 | 16 << 16, 0x61746164, size};
        FILE* file = std::fopen(path, "wb");
        assert(file != nullptr);
        std::fwrite(header, sizeof(header), 1, file);
        std::fwrite(g_heard.data(), size, 1, file);
        std::fclose(file);
    }
}

int main(int argc, char** argv) {
    // One of this process's own, never shown.
    const HWND window = CreateWindowExA(0, "STATIC", "", 0, 0, 0, 0, 0, HWND_MESSAGE, nullptr, nullptr, nullptr);
    assert(window != nullptr);
    g_front = window;
    FCSE_PluginAPI api = {};
    api.apiVersion = FCSE_API_VERSION;
    api.Log = &Log;
    api.ResolveFrom = &ResolveFrom;
    api.FindPattern = &FindPattern;
    assert(FCSE::Bind(&api));

    // Every cue of every device is in the file.
    assert(Sound::Install() && g_lines == 0 && g_run != nullptr);

    assert(Hear(0.1f) == 0);
    for (size_t i = 0; i < kDevices; i++) {
        const Device device = static_cast<Device>(i);
        const int hum = Peak(g_hums[i]);
        Sound::Play(Cue::FlipDown, device);
        assert(Hear(0.7f) > 2000);
        Sound::Play(Cue::PowerOn, device);
        Sound::Hum(device);
        assert(Hear(2.5f) > 1000);
        // Then the hum alone, round its loop several times, with no step in it that is not in the loop itself.
        assert(g_humming == device && g_humGain == 1.0f);
        const size_t from = g_heard.size();
        assert(std::abs(Hear(3.0f) - hum) <= 1);
        int step = 0;
        for (int n = 1; n < g_hums[i].count; n++) {
            step = (std::max)(step, std::abs(g_hums[i].samples[n] - g_hums[i].samples[n - 1]));
        }
        for (size_t n = from; n < g_heard.size(); n++) {
            assert(std::abs(g_heard[n] - g_heard[n - 1]) <= step + 2);
        }
        Sound::Hum(kNone);
        Sound::Play(Cue::PowerOff, device);
        Sound::Play(Cue::FlipUp, device);
        Hear(1.2f);
        assert(Hear(0.1f) == 0);
    }
    if (argc > 1) {
        Save(argv[1]);
    }

    // Slowed to half it lasts twice as long, its waves are half as steep, and the hum still loops without a step.
    const auto Length = [](float pace) {
        Sound::SetPace(pace);
        Sound::Play(Cue::FlipDown, Device::Gen1);
        int blocks = 0;
        for (; g_voices[0].clip.count != 0; blocks++) {
            Hear(static_cast<float>(kBlock) / kRate);
        }
        return blocks;
    };
    const int whole = Length(1.0f), slow = Length(0.5f);
    assert(std::abs(slow - 2 * whole) <= 2);
    Sound::Hum(Device::Gen1);
    Hear(3.0f);
    int steepest = 0;
    for (int n = 1; n < g_hums[0].count; n++) {
        steepest = (std::max)(steepest, std::abs(g_hums[0].samples[n] - g_hums[0].samples[n - 1]));
    }
    const size_t slowed = g_heard.size();
    Hear(6.0f);
    for (size_t n = slowed; n < g_heard.size(); n++) {
        assert(std::abs(g_heard[n] - g_heard[n - 1]) <= steepest / 2 + 2);
    }
    Sound::SetPace(1.0f);
    Sound::Hum(kNone);
    Hear(0.7f);

    // Paused, or behind another window, there is nothing; then it goes on where it was.
    Sound::Hum(Device::Gen1);
    Hear(0.5f);
    Sound::Play(Cue::FlipDown, Device::Gen1);
    Hear(0.1f);
    g_clock[kPaused] = 1;
    Hear(0.02f); // fading out
    assert(Hear(0.5f) == 0);
    Sound::Play(Cue::Click, Device::Gen1);
    g_clock[kPaused] = 0;
    assert(Hear(0.7f) > 6000);
    g_front = nullptr;
    Hear(0.02f);
    assert(Hear(0.5f) == 0);
    g_front = window;
    assert(Hear(0.2f) > 500);
    // Switched off, only the hum comes back; and a world unloaded from the pause menu leaves nothing.
    Sound::Play(Cue::FlipDown, Device::Gen1);
    Sound::SetOn(false);
    Hear(0.02f);
    assert(Hear(0.5f) == 0);
    Sound::SetOn(true);
    const int hum = Hear(0.7f);
    assert(hum > 500 && hum <= Peak(g_hums[0]) + 1);
    Sound::Play(Cue::FlipDown, Device::Gen1);
    Hear(0.05f);
    g_clock[kPaused] = 1;
    Hear(0.05f);
    Sound::Stop();
    Hear(0.05f);
    g_clock[kPaused] = 0;
    assert(Hear(0.7f) == 0);
    // Turned back halfway, the first swing is not heard to its stop.
    Sound::Play(Cue::FlipDown, Device::Gen1);
    Hear(0.2f);
    Sound::Play(Cue::FlipUp, Device::Gen1);
    Hear(0.02f);
    assert(std::count_if(std::begin(g_voices), std::end(g_voices), [](const Voice& voice) { return voice.clip.count != 0; }) == 1);
    Hear(0.8f);
    // Switching on brings no shutter of its own: main.cpp plays it.
    Sound::Play(Cue::PowerOn, Device::ThermalLow);
    assert(std::none_of(std::begin(g_voices), std::end(g_voices),
                        [](const Voice& voice) { return voice.clip.count != 0 && voice.cue == Cue::Shutter; }));
    Hear(2.5f);
    // Far more at once than there are voices, and clipping nowhere.
    for (int i = 0; i < 100; i++) {
        Sound::Play(Cue::Drop, Device::Gen1);
    }
    assert(Hear(0.1f) <= 32767);
    Sound::Stop();
    Hear(0.7f);

    // The thread itself, and how long the game waits for it.
    const HANDLE thread = CreateThread(nullptr, 0, g_run, nullptr, 0, nullptr);
    assert(thread != nullptr);
    LARGE_INTEGER rate, before, after;
    QueryPerformanceFrequency(&rate);
    double worst = 0.0;
    for (int i = 0; i < 60; i++) {
        QueryPerformanceCounter(&before);
        Sound::Play(static_cast<Cue>(i % static_cast<int>(Cue::Count)), static_cast<Device>(i % kDevices));
        Sound::Hum(static_cast<Device>(i % (kDevices + 1)));
        QueryPerformanceCounter(&after);
        worst = (std::max)(worst, 1000.0 * static_cast<double>(after.QuadPart - before.QuadPart) / static_cast<double>(rate.QuadPart));
        Sleep(16);
    }
    Sound::Hum(kNone);
    Sleep(1200);
    // It has played everything, or let it go by where there is no output.
    AcquireSRWLockExclusive(&g_lock);
    for (const Voice& voice : g_voices) {
        assert(voice.clip.count == 0);
    }
    ReleaseSRWLockExclusive(&g_lock);
    assert(WaitForSingleObject(thread, 0) == WAIT_TIMEOUT);
    std::printf("sound: ok, %u outputs, the game waited %.3f ms at worst\n", waveOutGetNumDevs(), worst);
}
