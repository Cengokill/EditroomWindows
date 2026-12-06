#pragma once

#include "core/Project.h"

#include <QImage>
#include <QObject>

#include <atomic>
#include <condition_variable>
#include <memory>
#include <mutex>
#include <optional>
#include <thread>

namespace editroom {

// Renders preview pictures on a background thread so the UI never waits for a decode or a composite.
// Only the most recent request is kept ("latest wins"): while the user drags the playhead, the pictures
// nobody will see are dropped instead of piling up.
class RenderWorker : public QObject {
    Q_OBJECT
public:
    struct Request {
        quint64 id = 0;
        std::shared_ptr<const Project> project;  // sequence render when set
        std::optional<MediaAsset> skim;          // library skim when set
        double t = 0;
        int width = 640;
        bool fast = false;   // keyframes only
        bool refine = false; // second, exact pass after a fast one
    };

    explicit RenderWorker(QObject* parent = nullptr);
    ~RenderWorker() override;
    // Returns the id of the request (also reported with the picture). Replaces any request not started yet.
    quint64 submit(Request request);
    bool busy() const { return busy_; }

signals:
    void rendered(quint64 id, QImage image, bool fast);

private:
    void run();
    std::mutex mutex_;
    std::condition_variable wake_;
    std::optional<Request> pending_;
    quint64 nextId_ = 1;
    bool quit_ = false;
    std::atomic<bool> busy_{false};
    std::thread thread_;
};

}  // namespace editroom
