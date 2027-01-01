// Short sounds that are made here, so there's no file with them.
#pragma once
#include <mmsystem.h>

#include "base.h"

namespace chime {

struct Note {
    float at, pitch, length, volume;
};

// Like a small bell: a tone with a few above it, that fade away.
inline std::vector<BYTE> Make(const std::vector<Note>& notes, float seconds, float loud = 1) {
    constexpr int kRate = 44100;
    const int count = (int)(seconds * kRate);
    std::vector<float> mix(count);
    for (const Note& note : notes) {
        const int from = (int)(note.at * kRate);
        for (int i = std::max(0, from); i < count; i++) {
            const float t = (float)(i - from) / kRate;
            if (t > note.length * 3) {
                break;
            }
            float value = 0;
            static constexpr float parts[][3] = {{1, 1, 1}, {2, 0.35f, 0.6f}, {3.01f, 0.18f, 0.35f}, {5.4f, 0.07f, 0.15f}};
            for (auto& [times, strong, fade] : parts) {
                value += strong * std::sin(6.2831853f * note.pitch * times * t) * std::exp(-t / (note.length * fade));
            }
            mix[i] += value * note.volume * std::min(1.0f, t * 400);
        }
    }
    std::vector<BYTE> wav(44 + count * 2);
    auto put = [&](int at, DWORD value, int size) { memcpy(wav.data() + at, &value, size); };
    memcpy(wav.data(), "RIFF", 4), put(4, 36 + count * 2, 4), memcpy(wav.data() + 8, "WAVEfmt ", 8);
    put(16, 16, 4), put(20, 1, 2), put(22, 1, 2), put(24, kRate, 4), put(28, kRate * 2, 4), put(32, 2, 2), put(34, 16, 2);
    memcpy(wav.data() + 36, "data", 4), put(40, count * 2, 4);
    for (int i = 0; i < count; i++) {
        const short value = (short)(std::tanh(mix[i]) * 30000 * loud);
        memcpy(wav.data() + 44 + i * 2, &value, 2);
    }
    return wav;
}

// A bell for what's due, the same one at half the volume for a file that somebody sends, and an alarm.
enum Sound { kBell, kSoftBell, kAlarm };

// Only one of them plays at a time. The sound stays in memory for as long as it does.
inline void Play(Sound which) {
    const bool alarm = which == kAlarm;
    static const auto play = (BOOL(WINAPI*)(LPCWSTR, HMODULE, DWORD))(void*)GetProcAddress(LoadLibraryExW(L"winmm.dll", nullptr, LOAD_LIBRARY_SEARCH_SYSTEM32), "PlaySoundW");
    static std::vector<BYTE> sounds[3];
    std::vector<BYTE>& sound = sounds[which];
    if (sound.empty()) {
        sound = alarm ? Make({{0, 880, 0.35f, 0.42f}, {0.16f, 1108.7f, 0.35f, 0.42f}, {0.32f, 1318.5f, 0.5f, 0.42f}, {0.8f, 880, 0.35f, 0.42f}, {0.96f, 1108.7f, 0.35f, 0.42f}, {1.12f, 1318.5f, 0.6f, 0.42f}}, 2.6f)
                      : Make({{0, 1046.5f, 0.35f, 0.36f}, {0.13f, 1568, 0.7f, 0.34f}}, 1.8f, which == kSoftBell ? 0.5f : 1);
    }
    if (play) {
        play((LPCWSTR)sound.data(), nullptr, SND_MEMORY | SND_ASYNC | SND_NODEFAULT | (alarm ? SND_LOOP : 0));
    }
}
inline void Stop() {
    static const auto play = (BOOL(WINAPI*)(LPCWSTR, HMODULE, DWORD))(void*)GetProcAddress(LoadLibraryExW(L"winmm.dll", nullptr, LOAD_LIBRARY_SEARCH_SYSTEM32), "PlaySoundW");
    if (play) {
        play(nullptr, nullptr, 0);
    }
}

}  // namespace chime
