#pragma once

#include "audio/Mixer.h"
#include "core/Project.h"
#include "media/Decoder.h"
#include "render/CpuCompositor.h"

#include <QImage>
#include <QList>
#include <QObject>

#include <map>
#include <memory>
#include <mutex>
#include <set>

namespace editroom {

using TextRenderer = std::function<void(const Clip&, int, int, Frame&)>;

// Frame rendering for the viewer and the export, plus background thumbnails, audio and waveforms.
class MediaServices : public QObject {
    Q_OBJECT
public:
    static MediaServices& get();

    // Whole-sequence preview frame at timeline time t, no wider than maxWidth.
    // Thread-safe. fast = nearest keyframe instead of the exact frame (used while the playhead is being dragged).
    QImage renderFrame(const Project& project, double t, int maxWidth, bool fast = false);
    // One source frame of a library item (skimming), or a null image.
    QImage assetFrame(const MediaAsset& asset, double t, int maxWidth, bool fast = false);

    // Starts the background job (once per asset) that makes the filmstrip, audio and waveform.
    void ensure(const MediaAsset& asset);
    void forget(const Uuid& id);  // "Reload from Disk"
    QList<QImage> filmstrip(const Uuid& id) const;
    QImage poster(const Uuid& id) const;
    std::shared_ptr<const PcmData> pcm(const Uuid& id) const;
    std::shared_ptr<const Waveform> waveform(const Uuid& id) const;
    bool failed(const Uuid& id) const;
    bool fileExists(const MediaAsset& asset) const;

    // Used by the export thread. Each lookup owns its decoders.
    static FrameLookup makeExportLookup();
    PcmLookup blockingPcmLookup();
    static TextRenderer makeTextRenderer(int projectHeight);

signals:
    void assetReady(const QString& id);

private:
    MediaServices() = default;
    struct Entry {
        QList<QImage> strip;
        std::shared_ptr<PcmData> pcm;
        std::shared_ptr<Waveform> wave;
        bool failed = false;
    };
    // Open decoders of one consumer. The preview renderer and the skimming of the library each own a set
    // (and its mutex), so a render running on a worker thread never waits for a skim on the UI thread.
    struct DecoderSet {
        std::mutex mutex;
        std::map<std::string, std::unique_ptr<Decoder>> decoders;
        std::set<std::string> unreadable;
    };
    Frame sourceFrame(DecoderSet& set, const MediaAsset& asset, double t, int maxWidth, bool fast);  // call with set.mutex held
    DecoderSet preview_, skim_;
    mutable std::mutex mutex_;
    std::map<Uuid, Entry> entries_;
    std::set<Uuid> pending_;
};

}  // namespace editroom
