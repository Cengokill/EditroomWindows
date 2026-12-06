#pragma once

#include "audio/Mixer.h"
#include "audio/WasapiOutput.h"

#include <QObject>
#include <QTimer>

#include <atomic>
#include <condition_variable>
#include <memory>
#include <mutex>
#include <thread>

namespace editroom {

// Real-time audio for the viewer: mixes the sequence through WASAPI and measures the output level.
class AudioEngine : public QObject {
    Q_OBJECT
public:
    static AudioEngine& get();
    void setProject(const Project& project);  // snapshot; rebuilt lazily
    bool start(double timelineTime);
    void stop();
    bool running() const { return running_; }
    // ~90 ms burst while dragging the playhead. Returns at once: the audio device is opened on a helper thread.
    void scrub(double timelineTime);
    void peaks(float& left, float& right);    // peak since the previous call
    void poll();                              // call ~30x/s: refreshes the decaying levels
    void levels(float& left, float& right) const { left = shownL_; right = shownR_; }

private:
    AudioEngine();
    void rebuild();
    bool startLocked(double timelineTime);  // ops_ held
    void stopLocked();                      // ops_ held
    void scrubLoop();
    WasapiOutput output_;
    std::recursive_mutex ops_;  // serialises start/stop between the UI thread and the scrub thread
    std::mutex mutex_;
    std::shared_ptr<Mixer> mixer_;
    Project project_;
    bool dirty_ = true;
    std::atomic<bool> running_{false};
    bool scrubOwned_ = false;  // the running stream is a scrub burst (ops_)
    std::mutex scrubMutex_;
    std::condition_variable scrubWake_;
    bool scrubPending_ = false;
    double scrubTime_ = 0;
    std::thread scrubThread_;
    std::atomic<double> base_{0};
    std::atomic<long long> played_{0};
    std::atomic<float> peakL_{0}, peakR_{0};
    std::atomic<float> shownL_{0}, shownR_{0};
};

}  // namespace editroom
