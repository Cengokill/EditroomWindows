#pragma once

#include "core/Project.h"

#include <functional>
#include <vector>

namespace editroom {

class History {
public:
    explicit History(Project project = {}) : current_(std::move(project)) {}
    const Project& current() const { return current_; }
    Project& current() { return current_; }
    void mutate(const std::function<void(Project&)>& body) {
        undo_.push_back(current_);
        redo_.clear();
        body(current_);
    }
    void live(const std::function<void(Project&)>& body) {
        if (!liveBase_) liveBase_ = current_;
        body(current_);
    }
    void commitLive() { if (liveBase_) { undo_.push_back(*liveBase_); redo_.clear(); liveBase_.reset(); } }
    void discardLive() {
        if (liveBase_) {
            current_ = *liveBase_;
            liveBase_.reset();
        }
    }
    bool undo() {
        if (undo_.empty()) return false;
        redo_.push_back(current_);
        current_ = undo_.back();
        undo_.pop_back();
        return true;
    }
    bool redo() {
        if (redo_.empty()) return false;
        undo_.push_back(current_);
        current_ = redo_.back();
        redo_.pop_back();
        return true;
    }

private:
    Project current_;
    std::vector<Project> undo_, redo_;
    std::optional<Project> liveBase_;
};

}  // namespace editroom
