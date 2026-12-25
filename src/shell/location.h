// Where this PC is, as Windows knows it, if it may say so.
#pragma once
#include <optional>

#include "../core/weather.h"
#include "controls.h"

namespace location {

// The switches in the settings of Windows: for all apps, and for ordinary ones.
inline bool IsAllowed() {
    for (PCWSTR key : {L"Software\\Microsoft\\Windows\\CurrentVersion\\CapabilityAccessManager\\ConsentStore\\location", L"Software\\Microsoft\\Windows\\CurrentVersion\\CapabilityAccessManager\\ConsentStore\\location\\NonPackaged"}) {
        for (HKEY root : {HKEY_LOCAL_MACHINE, HKEY_CURRENT_USER}) {
            WCHAR value[32] = L"";
            DWORD size = sizeof(value);
            if (RegGetValueW(root, key, L"Value", RRF_RT_REG_SZ, nullptr, value, &size) == ERROR_SUCCESS && _wcsicmp(value, L"Allow") != 0) {
                return false;
            }
        }
    }
    return true;
}

// Takes a while, so it's asked for on a thread that has COM.
inline std::optional<weather::Place> Find() {
    static const GUID kGeolocator{0xA9C3BF62, 0x4524, 0x4989, {0x8A, 0xA9, 0xDE, 0x01, 0x9D, 0x2E, 0x55, 0x1F}}, kPosition{0xC18D0454, 0x7D41, 0x4FF7, {0xA9, 0x57, 0x9D, 0xFF, 0xB4, 0xEF, 0x7F, 0x5B}},
        kCoordinate{0xEE21A3AA, 0x976A, 0x4C70, {0x80, 0x3D, 0x08, 0x3E, 0xA5, 0x5B, 0xCB, 0xC4}};
    Modern& m = Modern::Get();
    ComPtr<IUnknown> made, locator, operation, position, asked, coordinate, exact;
    if (!m || !IsAllowed() || FAILED(m.Activate(L"Windows.Devices.Geolocation.Geolocator", made.GetAddressOf())) || FAILED(made->QueryInterface(kGeolocator, (void**)locator.GetAddressOf()))) {
        return {};
    }
    const int was = std::exchange(Modern::patience, 2000);
    operation = Modern::Finish(locator.Get(), 13);
    Modern::patience = was;
    double latitude = 0, longitude = 0;
    if (!operation || FAILED(Modern::Call(operation.Get(), 8, position.GetAddressOf())) || !position || FAILED(position->QueryInterface(kPosition, (void**)asked.GetAddressOf())) ||
        FAILED(Modern::Call(asked.Get(), 6, coordinate.GetAddressOf())) || !coordinate || FAILED(coordinate->QueryInterface(kCoordinate, (void**)exact.GetAddressOf())) ||
        FAILED(Modern::Call(exact.Get(), 6, &latitude)) || FAILED(Modern::Call(exact.Get(), 7, &longitude)) || (latitude == 0 && longitude == 0)) {
        return {};
    }
    return weather::Place{weather::NameNear(latitude, longitude), std::round(latitude * 100) / 100, std::round(longitude * 100) / 100, true};
}

}  // namespace location

// Keeps the weather of the first place fresh, for the menu bar and the widgets.
// Nobody waits for its threads: the internet may take long to say that it's gone.
class WeatherWatcher {
   public:
    ~WeatherWatcher() { Stop(); }
    void Start() {
        if (m_running) {
            return;
        }
        m_running = std::make_shared<Running>();
        std::thread([running = m_running, state = m_state] { Run(running, *state); }).detach();
    }
    void Stop() {
        if (m_running) {
            {
                std::lock_guard lock(m_running->mutex);
                m_running->stop = true;
            }
            m_running->wake.notify_all();
            m_running = nullptr;
        }
    }
    void Refresh() {
        if (m_running) {
            {
                std::lock_guard lock(m_running->mutex);
                m_running->again = true;
            }
            m_running->wake.notify_all();
        }
    }
    unsigned Serial() const { return m_state->serial; }
    weather::Report Get() {
        std::lock_guard lock(m_state->mutex);
        return m_state->report;
    }
    void Pretend(const weather::Report& report) { m_state->Set(report); }

   private:
    struct State {
        std::mutex mutex;
        weather::Report report;
        std::atomic<unsigned> serial = 0;
        void Set(const weather::Report& now) {
            std::lock_guard lock(mutex);
            report = now;
            serial++;
        }
    };
    struct Running {
        std::mutex mutex;
        std::condition_variable wake;
        bool stop = false, again = false;
        std::optional<weather::Place> here;  // As Windows said.
        double foundAt = -1e9;
        bool looking = false;
    };

    static void Run(const std::shared_ptr<Running>& shared, State& state) {
        Running& running = *shared;
        if (const weather::Report kept = weather::Kept()) {
            state.Set(kept);
        }
        std::unique_lock lock(running.mutex);
        while (!running.stop) {
            running.again = false;
            const double foundAt = running.foundAt;
            const std::optional<weather::Place> here = running.here;
            lock.unlock();
            // The first place: the one that was chosen, or where this PC is, and
            // New York as long as nobody has said it.
            const std::vector<weather::Place> places = weather::LoadPlaces();
            weather::Place place = places.empty() ? weather::Usual() : places[0];
            if (places.empty() || place.automatic) {
                place = here.value_or(place);
                if (Seconds() - foundAt > 3600) {
                    Look(shared);
                }
            }
            weather::Report report;
            if (place.latitude != 0 || place.longitude != 0) {
                report = weather::Fetch(place, true);
            }
            lock.lock();
            if (report && !running.stop) {
                state.Set(report);
            }
            // Sooner if it didn't work: the internet may only be on its way.
            running.wake.wait_for(lock, std::chrono::seconds(report ? 20 * 60 : 60), [&] { return running.stop || running.again; });
        }
    }
    // Windows may take long to say where it is.
    static void Look(const std::shared_ptr<Running>& running) {
        {
            std::lock_guard lock(running->mutex);
            if (running->looking) {
                return;
            }
            running->looking = true;
        }
        std::thread([self = running] {
            CoInitializeEx(nullptr, COINIT_MULTITHREADED);
            const auto found = location::Find();
            CoUninitialize();
            std::lock_guard lock(self->mutex);
            self->looking = false;
            self->foundAt = Seconds();  // Also when it isn't allowed: it's asked again in an hour.
            if (found) {
                self->here = found;
                self->again = true;
                self->wake.notify_all();
            }
        }).detach();
    }

    std::shared_ptr<Running> m_running;
    std::shared_ptr<State> m_state = std::make_shared<State>();
};
