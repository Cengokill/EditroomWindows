#include "play/Playback.h"

#include <algorithm>

namespace editroom {

void Playback::seek(double t) {
    time_ = std::max(0.0, t);
    ended_ = false;
}

void Playback::advance(double seconds) {
    if (!playing_ || !project_) return;
    time_ += seconds;
    if (time_ >= project_->duration()) {
        time_ = project_->duration();
        playing_ = false;
        ended_ = true;
    }
}

}  // namespace editroom
