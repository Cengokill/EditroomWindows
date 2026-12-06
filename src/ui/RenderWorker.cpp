#include "ui/RenderWorker.h"

#include "ui/MediaServices.h"

#include <atomic>

namespace editroom {

RenderWorker::RenderWorker(QObject* parent) : QObject(parent) {
    qRegisterMetaType<QImage>("QImage");
    thread_ = std::thread([this] { run(); });
}

RenderWorker::~RenderWorker() {
    {
        std::lock_guard<std::mutex> lock(mutex_);
        quit_ = true;
        pending_.reset();
    }
    wake_.notify_all();
    if (thread_.joinable()) thread_.join();
}

quint64 RenderWorker::submit(Request request) {
    quint64 id;
    {
        std::lock_guard<std::mutex> lock(mutex_);
        id = request.id = nextId_++;
        pending_ = std::move(request);
    }
    wake_.notify_one();
    return id;
}

void RenderWorker::run() {
    for (;;) {
        Request job;
        {
            std::unique_lock<std::mutex> lock(mutex_);
            wake_.wait(lock, [this] { return quit_ || pending_.has_value(); });
            if (quit_) return;
            job = std::move(*pending_);
            pending_.reset();
            busy_ = true;
        }
        QImage image;
        if (job.skim) image = MediaServices::get().assetFrame(*job.skim, job.t, job.width, job.fast);
        else if (job.project) image = MediaServices::get().renderFrame(*job.project, job.t, job.width, job.fast);
        busy_ = false;
        quint64 id = job.id;
        bool fast = job.fast;
        QMetaObject::invokeMethod(
            this, [this, id, image, fast] { emit rendered(id, image, fast); }, Qt::QueuedConnection);
    }
}

}  // namespace editroom
