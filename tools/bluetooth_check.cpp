// Writes down what our code sees of Bluetooth on this computer: the radio, the paired
// devices, and what AirPods nearby tell for half a minute. It changes nothing.
#include "../src/core/base.h"
#include "../src/core/lang.h"
#include <atomic>
#include <condition_variable>
#include <functional>
#include <map>
#include <mutex>
#include <set>
#include <thread>

#include "../src/core/bluetooth.h"

int WINAPI wWinMain(HINSTANCE, HINSTANCE, PWSTR, int) {
    CoInitializeEx(nullptr, COINIT_MULTITHREADED);
    WCHAR path[MAX_PATH]{};
    GetModuleFileNameW(nullptr, path, MAX_PATH);
    std::wstring file = path;
    file = file.substr(0, file.find_last_of(L'\\') + 1) + L"bluetooth-wynik.txt";
    std::wstring text;
    auto save = [&] {
        const int size = WideCharToMultiByte(CP_UTF8, 0, text.c_str(), (int)text.size(), nullptr, 0, nullptr, nullptr);
        std::string bytes(size, 0);
        WideCharToMultiByte(CP_UTF8, 0, text.c_str(), (int)text.size(), bytes.data(), size, nullptr, nullptr);
        const HANDLE out = CreateFileW(file.c_str(), GENERIC_WRITE, 0, nullptr, CREATE_ALWAYS, 0, nullptr);
        DWORD written = 0;
        if (out != INVALID_HANDLE_VALUE) {
            WriteFile(out, bytes.data(), (DWORD)bytes.size(), &written, nullptr);
            CloseHandle(out);
        }
        return written > 0;
    };
    {
        bluetooth::Radio radio;
        text += Format(L"radio: %d\r\n", radio.State());
        for (auto& d : bluetooth::Paired()) {
            text += Format(L"device: %s, kind %d, connected %d, low energy %d, battery %d, vendor %04X, product %04X, pods %d\r\n", d.name.c_str(), (int)d.kind, d.connected, d.lowEnergy, d.battery, d.vendor, d.product, d.IsPods());
        }
        save();
        std::mutex mutex;
        std::map<std::wstring, std::pair<int, int>> heard;  // How often, and how strong.
        bluetooth::Scanner scanner;
        const bool started = scanner.Start([&](int strength, const uint8_t* data, size_t size) {
            airpods::Packet packet;
            std::wstring line = airpods::Read(data, size, packet) ? L"AirPods" : L"other";
            for (size_t i = 0; i < std::min<size_t>(size, 11); i++) {
                line += Format(L" %02X", data[i]);  // The rest is encrypted, and says who they belong to.
            }
            std::lock_guard lock(mutex);
            auto& one = heard[line];
            one.first++, one.second = strength;
        });
        text += Format(L"listens: %d\r\n", started);
        MessageBoxW(nullptr, L"Otwórz etui AirPods obok komputera i poczekaj 10 sekund. Potem zamknij etui, poczekaj 5 sekund i kliknij OK.", L"Furtheris: sprawdzenie Bluetootha", MB_OK | MB_TOPMOST);
        scanner.Stop();
        std::lock_guard lock(mutex);
        for (auto& [line, one] : heard) {
            if (line.starts_with(L"AirPods")) {
                text += Format(L"%s, %d times, %d dBm\r\n", line.c_str(), one.first, one.second);
            }
        }
        text += Format(L"different packets of Apple in all: %d\r\n", (int)heard.size());
    }
    const bool saved = save();
    MessageBoxW(nullptr, saved ? L"Gotowe. Wynik jest w pliku bluetooth-wynik.txt obok programu." : L"Nie udało się zapisać wyniku.", L"Furtheris: sprawdzenie Bluetootha", MB_OK | MB_TOPMOST);
    return !saved;
}
