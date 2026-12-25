// Measurements for the prototype: how smooth it is, and what it costs.
#pragma once
#include "base.h"

class Stats {
   public:
    void Tick(double interval, bool drew, double cpuMs) {
        std::lock_guard lock(m_mutex);
        if (interval > 0 && interval < 0.25) {
            m_ticks++;
            m_intervals.push_back((float)(interval * 1000));
        }
        if (drew) {
            m_cpu.push_back((float)cpuMs);
        }
        for (auto* list : {&m_intervals, &m_cpu, &m_gpu}) {
            if (list->size() > 60000) {
                list->erase(list->begin(), list->begin() + 30000);
            }
        }
    }
    void Gpu(double ms) {
        std::lock_guard lock(m_mutex);
        m_gpu.push_back((float)ms);
    }
    // How far a title bar was from its window when a frame was shown.
    void Lag(int mode, int pixels) {
        std::lock_guard lock(m_mutex);
        m_lag[mode].push_back((float)pixels);
    }

    std::wstring Report() {
        std::lock_guard lock(m_mutex);
        DWM_TIMING_INFO timing{sizeof(timing)};
        double refresh = 0;
        if (SUCCEEDED(DwmGetCompositionTimingInfo(nullptr, &timing)) && timing.rateRefresh.uiDenominator) {
            refresh = (double)timing.rateRefresh.uiNumerator / timing.rateRefresh.uiDenominator;
        }
        std::wstring text = L"Furtheris, pomiary\r\n\r\n";
        text += Format(L"Monitor: %.0f Hz\r\n", refresh);
        float normal = Percentile(m_intervals, 0.5);
        size_t late = std::count_if(m_intervals.begin(), m_intervals.end(), [&](float ms) { return ms > normal * 1.5f; });
        text += Format(L"Rytm: zwykle %.2f ms, spóźnione klatki: %.2f%% z %zu\r\n", normal,
                       m_intervals.empty() ? 0.0 : 100.0 * late / m_intervals.size(), m_intervals.size());
        text += Format(L"Szkło rysowane w %.1f%% klatek\r\n", m_intervals.empty() ? 0.0 : 100.0 * m_cpu.size() / m_intervals.size());
        text += Line(L"Procesor na klatkę", m_cpu, L"ms");
        text += Line(L"Karta graficzna na klatkę", m_gpu, L"ms");

        FILETIME created, exited, kernel, user, now;
        GetProcessTimes(GetCurrentProcess(), &created, &exited, &kernel, &user);
        GetSystemTimeAsFileTime(&now);
        auto value = [](FILETIME t) { return (double)(((ULONGLONG)t.dwHighDateTime << 32) | t.dwLowDateTime); };
        text += Format(L"Procesor średnio od startu: %.2f%% jednego rdzenia\r\n\r\n",
                       100 * (value(kernel) + value(user)) / std::max(1.0, value(now) - value(created)));

        const wchar_t* names[] = {L"Ramka, przeciąganie przez Furtheris", L"Ramka, przeciąganie przez Windows"};
        for (int i = 0; i < 2; i++) {
            size_t off = std::count_if(m_lag[i].begin(), m_lag[i].end(), [](float px) { return px > 0; });
            text += m_lag[i].empty()
                        ? Format(L"%s: jeszcze nie sprawdzone\r\n", names[i])
                        : Format(L"%s: klatek %zu, rozjechanych %.1f%%\r\n", names[i], m_lag[i].size(),
                                 100.0 * off / m_lag[i].size()) +
                              Line(L"  odległość ramki od okna", m_lag[i], L"px");
        }
        return text;
    }

   private:
    static float Percentile(std::vector<float> list, double p) {
        if (list.empty()) {
            return 0;
        }
        size_t at = (size_t)(p * (list.size() - 1));
        std::nth_element(list.begin(), list.begin() + at, list.end());
        return list[at];
    }
    static std::wstring Line(const wchar_t* name, const std::vector<float>& list, const wchar_t* unit) {
        return Format(L"%s: zwykle %.2f, 95%% poniżej %.2f, najwięcej %.2f %s\r\n", name, Percentile(list, 0.5),
                      Percentile(list, 0.95), Percentile(list, 1.0), unit);
    }

    std::mutex m_mutex;
    size_t m_ticks = 0;
    std::vector<float> m_intervals, m_cpu, m_gpu;
    std::vector<float> m_lag[2];
};

inline Stats g_stats;
