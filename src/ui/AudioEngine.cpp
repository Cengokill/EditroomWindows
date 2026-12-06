#include "ui/AudioEngine.h"

#include "ui/MediaServices.h"

#include <algorithm>
#include <chrono>

namespace editroom {

AudioEngine& AudioEngine::get() {
    static AudioEngine* e = new AudioEngine;
    return *e;
}

AudioEngine::AudioEngine() {
    scrubThread_ = std::thread([this] { scrubLoop(); });  // lives as long as the (never destroyed) singleton
    connect(&MediaServices::get(), &MediaServices::assetReady, this, [this] {
        std::lock_guard<std::mutex> lock(mutex_);
        dirty_ = true;
        if (running_) {
            auto m = std::make_shared<Mixer>(project_, [](const MediaAsset& a) { return MediaServices::get().pcm(a.id); });
            mixer_ = m;
            dirty_ = false;
        }
    });
}

void AudioEngine::setProject(const Project& project) {
    std::lock_guard<std::mutex> lock(mutex_);
    project_ = project;
    dirty_ = true;
    if (running_) {
        mixer_ = std::make_shared<Mixer>(project_, [](const MediaAsset& a) { return MediaServices::get().pcm(a.id); });
        dirty_ = false;
    }
}

void AudioEngine::rebuild() {
    std::lock_guard<std::mutex> lock(mutex_);
    if (!dirty_ && mixer_) return;
    mixer_ = std::make_shared<Mixer>(project_, [](const MediaAsset& a) { return MediaServices::get().pcm(a.id); });
    dirty_ = false;
}

bool AudioEngine::start(double t) {
    std::lock_guard<std::recursive_mutex> ops(ops_);
    scrubOwned_ = false;
    return startLocked(t);
}

bool AudioEngine::startLocked(double t) {
    stopLocked();
    std::vector<MediaAsset> assets;
    {
        std::lock_guard<std::mutex> lock(mutex_);
        assets = project_.assets;
    }
    for (const MediaAsset& a : assets) MediaServices::get().ensure(a);
    rebuild();
    base_ = t;
    played_ = 0;
    std::string error;
    bool ok = output_.start(
        [this](float* out, int frames, double&) {
            std::shared_ptr<Mixer> mixer;
            {
                std::lock_guard<std::mutex> lock(mutex_);
                mixer = mixer_;
            }
            double now = base_.load() + double(played_.load()) / 48000.0;
            float l = 0, r = 0;
            if (mixer) mixer->render(now, frames, 48000, out, &l, &r);
            else std::fill(out, out + frames * 2, 0.f);
            for (int i = 0; i < frames * 2; ++i) out[i] = std::clamp(out[i], -1.f, 1.f);
            played_ += frames;
            peakL_ = std::max(peakL_.load(), std::min(1.f, l));
            peakR_ = std::max(peakR_.load(), std::min(1.f, r));
        },
        &error);
    running_ = ok;
    return ok;
}

void AudioEngine::stop() {
    std::lock_guard<std::recursive_mutex> ops(ops_);
    scrubOwned_ = false;
    stopLocked();
}

void AudioEngine::stopLocked() {
    if (running_ || output_.running()) output_.stop();
    running_ = false;
}

void AudioEngine::scrub(double t) {
    {
        std::lock_guard<std::mutex> lock(scrubMutex_);
        scrubTime_ = t;
        scrubPending_ = true;
    }
    scrubWake_.notify_one();
}

// Opens the audio device for a short burst at the scrub position, then closes it again. Device start-up
// takes tens of milliseconds, so it must not happen on the UI thread while the playhead is dragged.
void AudioEngine::scrubLoop() {
    using Clock = std::chrono::steady_clock;
    bool burst = false;
    Clock::time_point stopAt;
    for (;;) {
        double t = 0;
        {
            std::unique_lock<std::mutex> lock(scrubMutex_);
            if (burst) scrubWake_.wait_until(lock, stopAt, [this] { return scrubPending_; });
            else scrubWake_.wait(lock, [this] { return scrubPending_; });
            if (scrubPending_) {
                t = scrubTime_;
                scrubPending_ = false;
            } else {
                // The burst is over: close the device unless playback took it over meanwhile.
                lock.unlock();
                std::lock_guard<std::recursive_mutex> ops(ops_);
                if (scrubOwned_) {
                    scrubOwned_ = false;
                    stopLocked();
                }
                burst = false;
                continue;
            }
        }
        std::lock_guard<std::recursive_mutex> ops(ops_);
        if (running_ && !scrubOwned_) {  // real playback is running: scrubbing must not disturb it
            burst = false;
            continue;
        }
        if (startLocked(t)) {
            scrubOwned_ = true;
            burst = true;
            stopAt = Clock::now() + std::chrono::milliseconds(90);
        } else burst = false;
    }
}

void AudioEngine::poll() {
    float l = peakL_.exchange(0), r = peakR_.exchange(0);
    shownL_ = std::max(l, shownL_.load() * 0.82f);
    shownR_ = std::max(r, shownR_.load() * 0.82f);
    if (shownL_ < 0.0005f) shownL_ = 0;
    if (shownR_ < 0.0005f) shownR_ = 0;
}

void AudioEngine::peaks(float& left, float& right) {
    left = peakL_.exchange(0);
    right = peakR_.exchange(0);
}

}  // namespace editroom
