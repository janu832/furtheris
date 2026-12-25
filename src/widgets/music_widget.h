// What plays now, on the desktop.
#pragma once
#include "music_face.h"
#include "widget.h"

class MusicWidget : public DesktopWidget<MusicFace> {
   public:
    MusicWidget()
        : DesktopWidget({L"FurtherisMusic", &g_settings.music, &g_settings.musicX, &g_settings.musicY, &g_settings.musicSize, 80, 400}) {}

    void Stop() { m_music.Stop(); }

   protected:
    bool Wanted() const override {
        if (!g_settings.music) {
            if (m_listening) {
                m_listening = false;
                m_music.Stop();
            }
            return false;
        }
        if (!m_listening) {
            m_listening = true;
            if (g_testDraw || g_film) {
                m_music.Pretend(nullptr);
            } else {
                m_music.Start();
            }
        }
        // It stays a moment, as there's nothing between two songs.
        const double now = Seconds();
        if (!g_settings.musicHides || m_music.Get().there) {
            m_heardAt = now;
        }
        return now - m_heardAt < 4;
    }
    int Update(float scale, int hot, int down) override {
        const int change = m_face.Set(m_music, scale, hot, down);
        return change == 2 ? kResized : change == 1 ? kRepaint : kSame;
    }
    int PartAt(float x, float y) const override { return m_face.PartAt(x, y); }
    void Click(int part, float x, float) override {
        if (part == music_face::kTrack) {
            m_music.Seek(m_face.TimeAt(x));
        } else {
            m_music.Do((Music::Command)part);
        }
    }

   private:
    mutable Music m_music;
    mutable bool m_listening = false;
    mutable double m_heardAt = -10;
};
