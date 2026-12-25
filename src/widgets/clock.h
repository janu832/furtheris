// The big clock on the desktop.
#pragma once
#include "clock_face.h"
#include "widget.h"

class ClockWidget : public DesktopWidget<ClockFace> {
   public:
    ClockWidget()
        : DesktopWidget({L"FurtherisClock", &g_settings.clock, &g_settings.clockX, &g_settings.clockY, &g_settings.clockSize, 50, 400}) {}

   protected:
    int Update(float scale, int, int) override {
        SYSTEMTIME now;
        GetLocalTime(&now);
        const bool changed = m_face.Set(now, scale);
        return m_face.Ready() || changed ? kResized : kSame;
    }
};
