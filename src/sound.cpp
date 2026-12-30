#include "sound.h"

#include "engine.h"

#include <windows.h>

#include <mmsystem.h>

#include <algorithm>
#include <atomic>
#include <cctype>
#include <cmath>
#include <cstring>
#include <iterator>
#include <string>
#include <vector>

// waveOut, fed by a thread that mixes for itself. PlaySound plays one sound at a time, and DirectSound wants the
// game's window and its device, which the game's own sound has. waveOut's calls can block, but only this thread
// makes them: the game's only ever changes a few words under a lock held for microseconds. Mixing here is also
// what loops the hum without a gap, and stops every sound at the same sample when the game pauses.
namespace {
    using namespace NightVision;
    using Sound::Cue;
    using NightVision::Field;

    constexpr uint32_t kRate = 44100;
    constexpr size_t kBlock = 512; // samples, 12 ms
    constexpr size_t kBlocks = 4;
    constexpr int kBlend = kRate / 4;         // the hum's rise, over the end of PowerOn: BLEND in make_sounds.py
    constexpr int kShutterOpens = kRate * 9 / 20; // after it closed

    struct Clip {
        const int16_t* samples = nullptr;
        int count = 0;
    };

    // By cue and then device, and the variations of each; the hums by device.
    std::vector<Clip> g_clips[static_cast<size_t>(Cue::Count)][kDevices];
    Clip g_hums[kDevices];

    // What devices share: a housing, a power supply.
    constexpr const char* kHousings[kDevices] = {"pnv57", "pvs5", "pvs7", "pvs15", "x200", "renegade", "psq20"};
    constexpr const char* kSupplies[kDevices] = {"gen1", "gen2", "gen3", "dual", "thermal", "thermal", "dual"};
    constexpr const char* kShutters[kDevices] = {"fine", "fine", "fine", "fine", "coarse", "fine", "fine"};
    constexpr const char* kFalls[kDevices] = {"gen1", "gen1", "gen3", "gen3", "gen3", "gen3", "gen3"};
    constexpr struct {
        const char* name;
        const char* const* kinds; // null where every device sounds alike
    } kCues[] = {{"flipdown", kHousings}, {"flipup", kHousings}, {"takeoff", kHousings}, {"puton", kHousings},
                 {"poweron", kSupplies}, {"poweroff", kSupplies},
                 {"shutter", kShutters}, {"click", nullptr}, {"move", nullptr}, {"drop", kFalls}, {"fit", nullptr}};
    static_assert(std::size(kCues) == static_cast<size_t>(Cue::Count));

    struct Voice {
        Clip clip;
        double at = 0.0; // below nought, still to start
        Cue cue = Cue::Count;
        bool ending = false; // fades out in the block being mixed
    };

    // Guarded by g_lock, as is everything the two threads share but the switch.
    SRWLOCK g_lock = SRWLOCK_INIT;
    Voice g_voices[12];
    Device g_wanted = kNone; // the hum asked for
    std::atomic<bool> g_on{true};
    std::atomic<float> g_pace{1.0f};
    HANDLE g_wake = nullptr;

    // The mixer's own.
    Device g_humming = kNone;
    double g_humAt = 0.0;
    float g_humGain = 0.0f;
    bool g_quiet = true;

    // The game's one CTimer, and its byte set while the game is paused.
    FCSE::Relocation<uint8_t**> g_timer{FCSE::Uplay(0x01606360)};
    constexpr ptrdiff_t kPaused = 0x48;

    bool Quiet() {
        const uint8_t* timer = g_timer ? *g_timer.get() : nullptr;
        DWORD process = 0;
        GetWindowThreadProcessId(GetForegroundWindow(), &process);
        return !g_on || timer == nullptr || Field<uint8_t>(timer, kPaused) != 0 || process != GetCurrentProcessId();
    }

    // A WAV in the plugin, as make_sounds.py writes them: 44 bytes of header, then 16-bit mono samples.
    Clip Load(HMODULE module, std::string name) {
        std::transform(name.begin(), name.end(), name.begin(), [](unsigned char c) { return static_cast<char>(std::toupper(c)); });
        HRSRC found = FindResourceA(module, name.c_str(), MAKEINTRESOURCEA(10)); // RT_RCDATA
        HGLOBAL data = found != nullptr ? LoadResource(module, found) : nullptr;
        const auto* bytes = data != nullptr ? static_cast<const uint8_t*>(LockResource(data)) : nullptr;
        const DWORD size = bytes != nullptr ? SizeofResource(module, found) : 0;
        if (size <= 44 || std::memcmp(bytes + 36, "data", 4) != 0) {
            return {};
        }
        return {reinterpret_cast<const int16_t*>(bytes + 44), static_cast<int>((size - 44) / 2)};
    }

    // Between two samples, as slow motion plays them. Past the last is the first again, or for what is no loop nothing.
    float At(const Clip& clip, double at, bool loop) {
        const int n = static_cast<int>(at);
        const float next = n + 1 < clip.count ? clip.samples[n + 1] : loop ? clip.samples[0] : 0.0f;
        return std::lerp(static_cast<float>(clip.samples[n]), next, static_cast<float>(at - n));
    }

    // Adds what plays to `mix`. False once there is nothing left to hear. The lock is held.
    bool Mix(float* mix) {
        bool starting = false; // the power supply is still on its way up to the hum
        bool any = false;
        const double pace = g_pace;
        for (Voice& voice : g_voices) {
            if (voice.clip.count == 0) {
                continue;
            }
            any = true;
            for (size_t i = 0; i < kBlock && voice.at < voice.clip.count; i++, voice.at += pace) {
                if (voice.at >= 0.0) {
                    const float fade = voice.ending ? 1.0f - static_cast<float>(i + 1) / kBlock : 1.0f;
                    mix[i] += fade * At(voice.clip, voice.at, false);
                }
            }
            starting |= voice.cue == Cue::PowerOn && voice.clip.count - voice.at > kBlend;
            if (voice.ending || voice.at >= voice.clip.count) {
                voice = {};
            }
        }
        if (g_humming != g_wanted && g_humGain == 0.0f) {
            g_humming = g_wanted;
            g_humAt = 0.0;
        }
        if (g_humming == kNone) {
            return any;
        }
        const Clip& hum = g_hums[static_cast<size_t>(g_humming)];
        if (hum.count == 0) {
            return any;
        }
        const float step = g_humming != g_wanted ? -4.0f / kBlend : starting ? 0.0f : 1.0f / kBlend;
        for (size_t i = 0; i < kBlock; i++) {
            g_humGain = std::clamp(g_humGain + step, 0.0f, 1.0f);
            mix[i] += g_humGain * At(hum, g_humAt, true);
            g_humAt += pace;
            g_humAt -= g_humAt >= hum.count ? hum.count : 0;
        }
        return true;
    }

    // The next block. False when there is nothing to hear and the thread can wait to be woken.
    bool Fill(int16_t* out) {
        const bool quiet = Quiet();
        if (quiet && g_quiet) {
            // What was stopped is gone already, not a scrap of it left for when the game resumes.
            AcquireSRWLockExclusive(&g_lock);
            std::replace_if(std::begin(g_voices), std::end(g_voices), [](const Voice& voice) { return voice.ending; }, Voice{});
            g_humGain = g_humming == g_wanted ? g_humGain : 0.0f;
            ReleaseSRWLockExclusive(&g_lock);
            return false;
        }
        float mix[kBlock] = {};
        AcquireSRWLockExclusive(&g_lock);
        const bool any = Mix(mix);
        ReleaseSRWLockExclusive(&g_lock);
        for (size_t i = 0; i < kBlock; i++) {
            const float along = static_cast<float>(i + 1) / kBlock;
            const float gain = quiet ? 1.0f - along : g_quiet ? along : 1.0f;
            out[i] = static_cast<int16_t>(std::clamp(mix[i] * gain, -32767.0f, 32767.0f));
        }
        g_quiet = quiet;
        return any;
    }

    DWORD WINAPI Run(void*) {
        const WAVEFORMATEX format = {WAVE_FORMAT_PCM, 1, kRate, kRate * 2, 2, 16, 0};
        static int16_t samples[kBlocks][kBlock];
        static WAVEHDR headers[kBlocks];
        HANDLE played = CreateEventA(nullptr, FALSE, FALSE, nullptr);
        HWAVEOUT out = nullptr;
        bool told = false;
        for (size_t next = 0;; next = (next + 1) % kBlocks) {
            // The device plays them in turn, so when the oldest is still in it they all are.
            while ((headers[next].dwFlags & WHDR_INQUEUE) != 0) {
                if (WaitForSingleObject(played, 1000) == WAIT_TIMEOUT) {
                    waveOutReset(out); // a device that has gone may never give them back
                }
            }
            while (!Fill(samples[next])) {
                // Looks again by itself, as nothing says when the game resumes; asleep, that is all it costs.
                WaitForSingleObject(g_wake, 50);
            }
            if (out == nullptr) {
                std::fill(std::begin(headers), std::end(headers), WAVEHDR{});
                if (waveOutOpen(&out, WAVE_MAPPER, &format, reinterpret_cast<DWORD_PTR>(played), 0, CALLBACK_EVENT) != MMSYSERR_NOERROR) {
                    out = nullptr;
                    if (!told) {
                        FCSE::Logf("sound: there is no output, so the goggles are not heard until there is");
                        told = true;
                    }
                    // Time goes on without it: what should have been heard by now is not heard later.
                    Sleep(kBlock * 1000 / kRate);
                    continue;
                }
            }
            WAVEHDR& header = headers[next];
            header.lpData = reinterpret_cast<char*>(samples[next]);
            header.dwBufferLength = sizeof(samples[next]);
            if (((header.dwFlags & WHDR_PREPARED) == 0 && waveOutPrepareHeader(out, &header, sizeof(header)) != MMSYSERR_NOERROR) ||
                waveOutWrite(out, &header, sizeof(header)) != MMSYSERR_NOERROR) {
                // Unplugged: gives the buffers back, and opens whatever is there next time.
                waveOutReset(out);
                for (WAVEHDR& each : headers) {
                    waveOutUnprepareHeader(out, &each, sizeof(each));
                }
                waveOutClose(out);
                out = nullptr;
                Sleep(kBlock * 1000 / kRate);
            }
        }
    }

    // The lock is held.
    void Start(Cue cue, Device device, int delay) {
        const std::vector<Clip>& clips = g_clips[static_cast<size_t>(cue)][static_cast<size_t>(device)];
        if (clips.empty()) {
            return;
        }
        // Each variation in turn, so none is heard twice running.
        static size_t turn = 0;
        for (Voice& voice : g_voices) {
            if (voice.clip.count == 0) {
                voice = {clips[turn++ % clips.size()], static_cast<double>(-delay), cue, false};
                return;
            }
        }
    }

    void EndVoices() {
        AcquireSRWLockExclusive(&g_lock);
        for (Voice& voice : g_voices) {
            voice.ending = true;
        }
        ReleaseSRWLockExclusive(&g_lock);
    }
}

bool Sound::Install() {
    HMODULE module = nullptr;
    GetModuleHandleExA(GET_MODULE_HANDLE_EX_FLAG_FROM_ADDRESS | GET_MODULE_HANDLE_EX_FLAG_UNCHANGED_REFCOUNT,
                       reinterpret_cast<const char*>(&g_lock), &module);
    bool whole = true;
    for (size_t device = 0; device < kDevices; device++) {
        for (size_t cue = 0; cue < std::size(kCues); cue++) {
            const auto& [name, kinds] = kCues[cue];
            const std::string start = std::string(name) + "_" + (kinds != nullptr ? std::string(kinds[device]) + "_" : "");
            std::vector<Clip>& clips = g_clips[cue][device];
            for (Clip clip = Load(module, start + "1"); clip.count != 0;) {
                clips.push_back(clip);
                clip = Load(module, start + std::to_string(clips.size() + 1));
            }
            whole = whole && !clips.empty();
        }
        g_hums[device] = Load(module, std::string("hum_") + kSupplies[device] + "_1");
        whole = whole && g_hums[device].count != 0;
    }
    if (!whole) {
        FCSE::Logf("sound: some of the sounds are not in the plugin, so they are not heard");
    }
    if (!g_timer) {
        FCSE::Logf("sound: the game's clock was not found, so the goggles are silent");
        return false;
    }
    g_wake = CreateEventA(nullptr, FALSE, FALSE, nullptr);
    HANDLE thread = g_wake != nullptr ? CreateThread(nullptr, 0, &Run, nullptr, 0, nullptr) : nullptr;
    if (thread == nullptr) {
        FCSE::Logf("sound: its thread cannot be started, so the goggles are silent");
        return false;
    }
    // Ahead of the game's own work, or a busy frame would be heard as a crackle.
    SetThreadPriority(thread, THREAD_PRIORITY_HIGHEST);
    CloseHandle(thread);
    return whole;
}

void Sound::SetOn(bool on) {
    g_on = on;
    if (!on) {
        // Not the hum, which is there again when they are turned back on.
        EndVoices();
    }
}

void Sound::SetPace(float pace) { g_pace = pace; }

void Sound::Play(Cue cue, Device device) {
    // Not kept for later either: a click on resuming would be a click at nothing.
    if (g_wake == nullptr || device == kNone || cue == Cue::Count || Quiet()) {
        return;
    }
    AcquireSRWLockExclusive(&g_lock);
    const bool power = cue == Cue::PowerOn || cue == Cue::PowerOff;
    const auto moves = [](Cue one) { return one >= Cue::FlipDown && one <= Cue::PutOn; };
    for (Voice& voice : g_voices) {
        // Turned back halfway, they never reach the stop they were going to.
        voice.ending |= moves(cue) && moves(voice.cue);
        // One supply, which cannot rise and fall at once; nor is a core that is off calibrated.
        voice.ending |= power && (voice.cue == Cue::PowerOn || voice.cue == Cue::PowerOff || voice.cue == Cue::Shutter);
    }
    Start(cue, device, 0);
    if (cue == Cue::Shutter) {
        Start(Cue::Shutter, device, kShutterOpens);
    }
    ReleaseSRWLockExclusive(&g_lock);
    SetEvent(g_wake);
}

void Sound::Hum(Device device) {
    AcquireSRWLockExclusive(&g_lock);
    g_wanted = device;
    ReleaseSRWLockExclusive(&g_lock);
    if (g_wake != nullptr) {
        SetEvent(g_wake);
    }
}

void Sound::Stop() {
    AcquireSRWLockExclusive(&g_lock);
    g_wanted = kNone;
    ReleaseSRWLockExclusive(&g_lock);
    EndVoices();
}
