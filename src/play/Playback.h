#pragma once

#include "core/Project.h"

namespace editroom {

class Playback {
public:
    void setProject(const Project* project) { project_ = project; }
    void play() { playing_ = true; }
    void pause() { playing_ = false; }
    void toggle() { playing_ = !playing_; }
    void seek(double t);
    void advance(double seconds);
    double time() const { return time_; }
    bool playing() const { return playing_; }
    bool ended() const { return ended_; }

private:
    const Project* project_ = nullptr;
    double time_ = 0;
    bool playing_ = false;
    bool ended_ = false;
};

}  // namespace editroom
