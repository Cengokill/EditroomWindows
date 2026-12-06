#pragma once

#include "core/Project.h"
#include "export/ExportJob.h"

#include <QObject>
#include <QString>

#include <atomic>
#include <memory>
#include <mutex>
#include <thread>
#include <vector>

namespace editroom {

struct ExportItem {
    int id = 0;
    QString title, path, error;
    enum class State { queued, running, done, failed, cancelled } state = State::queued;
    double progress = 0;
};

// Sequential background exports with progress, cancel and a list of finished files.
class ExportQueue : public QObject {
    Q_OBJECT
public:
    explicit ExportQueue(QObject* parent = nullptr);
    ~ExportQueue() override;
    int enqueue(const Project& project, const ExportSettings& settings, const QString& path, const QString& title);
    void cancel(int id);
    void cancelAll();
    void clearFinished();
    const std::vector<ExportItem>& items() const { return items_; }
    bool busy() const;
    QString summary() const;  // text for the title-bar pill; empty when nothing to show

signals:
    void changed();

private:
    struct Job {
        int id;
        Project project;
        ExportSettings settings;
        QString path;
    };
    void pump();
    void finish(int id, bool ok, const QString& error, bool cancelled);
    ExportItem* find(int id);
    std::vector<ExportItem> items_;
    std::vector<Job> pending_;
    std::atomic<bool> cancelFlag_{false};
    int runningId_ = 0;
    int nextId_ = 1;
    std::thread worker_;
};

}  // namespace editroom
