#include "ui/ExportQueue.h"

#include "ui/MediaServices.h"

#include <QFileInfo>
#include <QMetaObject>

#include <algorithm>
#include <filesystem>
#include <fstream>

namespace editroom {

ExportQueue::ExportQueue(QObject* parent) : QObject(parent) {}

ExportQueue::~ExportQueue() {
    cancelFlag_ = true;
    if (worker_.joinable()) worker_.join();
}

ExportItem* ExportQueue::find(int id) {
    for (auto& i : items_)
        if (i.id == id) return &i;
    return nullptr;
}

bool ExportQueue::busy() const {
    for (auto& i : items_)
        if (i.state == ExportItem::State::queued || i.state == ExportItem::State::running) return true;
    return false;
}

int ExportQueue::enqueue(const Project& project, const ExportSettings& settings, const QString& path, const QString& title) {
    ExportItem item;
    item.id = nextId_++;
    item.title = title;
    item.path = path;
    items_.push_back(item);
    pending_.push_back({item.id, project, settings, path});
    emit changed();
    pump();
    return item.id;
}

void ExportQueue::pump() {
    if (runningId_ != 0 || pending_.empty()) return;
    if (worker_.joinable()) worker_.join();
    Job job = std::move(pending_.front());
    pending_.erase(pending_.begin());
    runningId_ = job.id;
    cancelFlag_ = false;
    if (auto* it = find(job.id)) it->state = ExportItem::State::running;
    emit changed();
    worker_ = std::thread([this, job = std::move(job)]() mutable {
        int id = job.id;
        std::string error;
        bool ok = false;
        if (job.settings.format == ExportSettings::Format::fcpxml) {
            std::ofstream out(std::filesystem::path(job.path.toStdWString()), std::ios::binary);
            if (out) {
                out << exportFcpxml(job.project, QFileInfo(job.path).completeBaseName().toStdString());
                ok = true;
            } else error = "Could not write the file";
        } else {
            job.settings.pcm = MediaServices::get().blockingPcmLookup();
            job.settings.textRenderer = MediaServices::makeTextRenderer(job.project.height);
            job.settings.progress = [this, id](double p) {
                QMetaObject::invokeMethod(this, [this, id, p] {
                    if (auto* it = find(id)) it->progress = p;
                    emit changed();
                }, Qt::QueuedConnection);
                return !cancelFlag_.load();
            };
            ok = exportSequence(job.project, job.settings, job.path.toStdString(), MediaServices::makeExportLookup(), &error);
        }
        bool cancelled = cancelFlag_.load();
        QString message = QString::fromStdString(error);
        QMetaObject::invokeMethod(this, [this, id, ok, message, cancelled] { finish(id, ok, message, cancelled); }, Qt::QueuedConnection);
    });
}

void ExportQueue::finish(int id, bool ok, const QString& error, bool cancelled) {
    if (auto* it = find(id)) {
        it->progress = ok ? 1 : it->progress;
        it->state = ok ? ExportItem::State::done : cancelled ? ExportItem::State::cancelled : ExportItem::State::failed;
        it->error = error;
    }
    runningId_ = 0;
    emit changed();
    pump();
}

void ExportQueue::cancel(int id) {
    if (id == runningId_) cancelFlag_ = true;
    else {
        pending_.erase(std::remove_if(pending_.begin(), pending_.end(), [&](const Job& j) { return j.id == id; }), pending_.end());
        if (auto* it = find(id)) it->state = ExportItem::State::cancelled;
        emit changed();
    }
}

void ExportQueue::cancelAll() {
    for (auto& j : pending_)
        if (auto* it = find(j.id)) it->state = ExportItem::State::cancelled;
    pending_.clear();
    cancelFlag_ = true;
    emit changed();
}

void ExportQueue::clearFinished() {
    items_.erase(std::remove_if(items_.begin(), items_.end(), [](const ExportItem& i) { return i.state != ExportItem::State::queued && i.state != ExportItem::State::running; }), items_.end());
    emit changed();
}

QString ExportQueue::summary() const {
    if (items_.empty()) return {};
    for (auto& i : items_)
        if (i.state == ExportItem::State::running) return QString("Exporting %1  %2%").arg(QFileInfo(i.path).fileName()).arg((int)(i.progress * 100));
    int queued = 0, done = 0, failed = 0;
    for (auto& i : items_) {
        if (i.state == ExportItem::State::queued) ++queued;
        else if (i.state == ExportItem::State::done) ++done;
        else if (i.state == ExportItem::State::failed) ++failed;
    }
    if (queued) return QString("%1 queued").arg(queued);
    if (failed) return QString("Export failed");
    if (done) return done == 1 ? QString("Exported") : QString("%1 exported").arg(done);
    return "Export cancelled";
}

}  // namespace editroom
