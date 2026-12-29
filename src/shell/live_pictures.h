// Changes the live pictures of windows (thumbnails of DWM). Each change can wait for the
// next picture of the screen, so another thread does that, and only the newest wish counts.
#pragma once
#include <condition_variable>
#include <map>
#include <mutex>
#include <thread>

#include "../core/base.h"

#include <dwmapi.h>

class LivePictures {
   public:
    static void Put(HTHUMBNAIL picture, const DWM_THUMBNAIL_PROPERTIES& to) {
        All& all = Everything();
        {
            std::lock_guard lock(all.mutex);
            Start(all);
            all.wishes[picture] = to;
        }
        all.wake.notify_one();
    }
    // It isn't to be used anymore after that.
    static void Drop(HTHUMBNAIL picture) {
        if (!picture) {
            return;
        }
        All& all = Everything();
        {
            std::lock_guard lock(all.mutex);
            Start(all);
            all.wishes.erase(picture);
            all.gone.push_back(picture);
        }
        all.wake.notify_one();
    }

   private:
    struct All {
        std::mutex mutex;
        std::condition_variable wake;
        std::map<HTHUMBNAIL, DWM_THUMBNAIL_PROPERTIES> wishes;
        std::vector<HTHUMBNAIL> gone;
        bool started = false;
    };
    // Never gone, as the thread ends with the program.
    static All& Everything() {
        static All& all = *new All;
        return all;
    }
    static void Start(All& all) {
        if (std::exchange(all.started, true)) {
            return;
        }
        std::thread([&all] {
            std::map<HTHUMBNAIL, DWM_THUMBNAIL_PROPERTIES> wishes;
            std::vector<HTHUMBNAIL> gone;
            for (;;) {
                {
                    std::unique_lock lock(all.mutex);
                    all.wake.wait(lock, [&] { return !all.wishes.empty() || !all.gone.empty(); });
                    wishes = std::exchange(all.wishes, {});
                    gone = std::exchange(all.gone, {});
                }
                for (const auto& [picture, to] : wishes) {
                    DwmUpdateThumbnailProperties(picture, &to);
                }
                for (HTHUMBNAIL picture : gone) {
                    DwmUnregisterThumbnail(picture);
                }
            }
        }).detach();
    }
};
