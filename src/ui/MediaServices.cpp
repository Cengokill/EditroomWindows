#include "ui/MediaServices.h"

#include "render/CpuCompositor.h"
#include "schedule/TimelineSchedule.h"

#include <QFileInfo>
#include <QFont>
#include <QFontMetricsF>
#include <QPainter>
#include <QPainterPath>
#include <QThreadPool>

#include <algorithm>
#include <cmath>
#include <cstring>

namespace editroom {
namespace {

// The image takes over the frame's pixels: no copy.
QImage toImage(Frame&& f) {
    if (f.width <= 0 || f.height <= 0 || f.rgba.size() != (size_t)f.width * f.height * 4) return {};
    auto* owner = new Frame(std::move(f));
    return QImage(owner->rgba.data(), owner->width, owner->height, owner->width * 4, QImage::Format_RGBX8888, [](void* p) { delete static_cast<Frame*>(p); }, owner);
}

struct Job {
    std::string path;
    Uuid id;
    bool image;
    double duration;
    bool wantsAudio;
};

}  // namespace

MediaServices& MediaServices::get() {
    static MediaServices* s = new MediaServices;
    return *s;
}

Frame MediaServices::sourceFrame(DecoderSet& set, const MediaAsset& asset, double t, int maxWidth, bool fast) {
    std::string path = asset.resolvedPath();
    if (set.unreadable.count(path)) return {};
    auto it = set.decoders.find(path);
    if (it == set.decoders.end()) {
        if (set.decoders.size() >= 4) set.decoders.clear();  // hardware decoders hold GPU surfaces: keep few open
        auto d = std::make_unique<Decoder>();
        if (!d->open(path, nullptr, true, nullptr)) {  // GPU decoding when the codec allows it
            set.unreadable.insert(path);
            return {};
        }
        it = set.decoders.emplace(path, std::move(d)).first;
    }
    Frame f;
    it->second->setMaxWidth(maxWidth);
    it->second->setKeyframesOnly(fast && asset.kind == MediaKind::video);
    if (!it->second->frameAt(std::max(0.0, t), f, nullptr)) {
        if (it->second->usesHardware()) {  // the GPU path failed on this file: retry once in software
            auto soft = std::make_unique<Decoder>();
            if (soft->open(path, nullptr, false, nullptr)) {
                soft->setMaxWidth(maxWidth);
                it->second = std::move(soft);
                if (it->second->frameAt(std::max(0.0, t), f, nullptr)) return f;
            }
        }
        return {};
    }
    return f;
}

QImage MediaServices::renderFrame(const Project& project, double t, int maxWidth, bool fast) {
    int w = std::max(2, std::min(maxWidth, std::max(2, project.width)));
    w &= ~1;
    int h = std::max(2, (int)std::lround(double(w) * project.height / std::max(1, project.width)) & ~1);
    CpuCompositor compositor;
    compositor.textRenderer = makeTextRenderer(project.height);
    std::lock_guard<std::mutex> lock(preview_.mutex);  // safe from a render thread
    Frame frame = compositor.render(project, t, w, h, [&](const MediaAsset& a, double st) { return sourceFrame(preview_, a, st, w, fast); });
    return toImage(std::move(frame));
}

QImage MediaServices::assetFrame(const MediaAsset& asset, double t, int maxWidth, bool fast) {
    if (asset.kind == MediaKind::audio) return {};
    std::lock_guard<std::mutex> lock(skim_.mutex);
    return toImage(sourceFrame(skim_, asset, t, maxWidth, fast));
}

bool MediaServices::fileExists(const MediaAsset& asset) const { return QFileInfo::exists(QString::fromStdString(asset.resolvedPath())); }

void MediaServices::ensure(const MediaAsset& asset) {
    {
        std::lock_guard<std::mutex> lock(mutex_);
        if (entries_.count(asset.id) || pending_.count(asset.id)) return;
        pending_.insert(asset.id);
    }
    Job job{asset.resolvedPath(), asset.id, asset.kind == MediaKind::image, asset.duration, asset.kind != MediaKind::image};
    // Publishes a change of the entry on the UI thread and tells the views to repaint.
    auto publish = [this, id = job.id](std::function<void(Entry&)> apply) {
        QMetaObject::invokeMethod(
            this,
            [this, id, apply = std::move(apply)] {
                {
                    std::lock_guard<std::mutex> lock(mutex_);
                    apply(entries_[id]);
                    pending_.erase(id);
                }
                emit assetReady(QString::fromStdString(id.str()));
            },
            Qt::QueuedConnection);
    };
    // Phase 1 (high priority): thumbnails only. The first picture shows up within milliseconds; the audio
    // and the waveform are a separate, later job, so they never delay the icons.
    QThreadPool::globalInstance()->start(
        [this, job, publish] {
            Decoder d;
            if (!d.open(job.path, nullptr, true, nullptr)) {
                publish([](Entry& e) { e.failed = true; });
                return;
            }
            d.setMaxWidth(224);
            const ProbeInfo info = d.info();
            if (info.hasVideo) {
                double dur = job.duration > 0 ? job.duration : info.duration;
                int count = job.image ? 1 : (int)std::clamp(dur / 2.0, 6.0, 16.0);
                auto grab = [&](bool keyframes) {
                    QList<QImage> strip;
                    d.setKeyframesOnly(keyframes);
                    for (int i = 0; i < count; ++i) {
                        Frame f;
                        double at = job.image ? 0 : dur * (i + 0.5) / count;
                        if (d.frameAt(at, f, nullptr)) strip.append(toImage(std::move(f)));
                    }
                    return strip;
                };
                if (!job.image) {  // one early picture, shown (repeated) until the whole strip arrives
                    Frame f;
                    d.setKeyframesOnly(true);
                    if (d.frameAt(dur / 3, f, nullptr)) {
                        QImage first = toImage(std::move(f));
                        publish([first](Entry& e) { e.strip = QList<QImage>{first}; });
                    }
                }
                QList<QImage> strip = grab(true);
                // Sparse keyframes give repeated pictures: refine with exact frames, still in the background.
                int distinct = 0;
                for (int i = 0; i < strip.size(); ++i)
                    if (i == 0 || strip[i] != strip[i - 1]) ++distinct;
                bool refine = !job.image && strip.size() > 1 && distinct < strip.size() * 3 / 4;
                if (!strip.isEmpty()) publish([strip](Entry& e) { e.strip = strip; });
                if (refine) {
                    QList<QImage> exact = grab(false);
                    if (!exact.isEmpty()) publish([exact](Entry& e) { e.strip = exact; });
                }
                if (strip.isEmpty()) publish([](Entry&) {});
            } else {
                publish([](Entry&) {});  // audio only: the entry exists, the waveform follows
            }
            if (info.hasAudio && job.wantsAudio && info.duration < 1800) {
                // Phase 2 (low priority): the waveform.
                QThreadPool::globalInstance()->start(
                    [job, publish] {
                        Decoder a;
                        if (!a.open(job.path, nullptr, false, nullptr)) return;
                        auto data = std::make_shared<PcmData>();
                        if (a.readPcm(data->samples, data->rate, nullptr) && data->frames() > 0) {
                            auto wave = std::make_shared<Waveform>(waveformFromPcm(data->samples.data(), data->frames(), data->rate, 100));
                            publish([data, wave](Entry& e) {
                                e.pcm = data;
                                e.wave = wave;
                            });
                        }
                    },
                    0);
            }
        },
        1);
}

void MediaServices::forget(const Uuid& id) {
    {
        std::lock_guard<std::mutex> lock(mutex_);
        entries_.erase(id);
    }
    for (DecoderSet* set : {&preview_, &skim_}) {
        std::lock_guard<std::mutex> lock(set->mutex);
        set->decoders.clear();
        set->unreadable.clear();
    }
}

QList<QImage> MediaServices::filmstrip(const Uuid& id) const {
    std::lock_guard<std::mutex> lock(mutex_);
    auto it = entries_.find(id);
    return it == entries_.end() ? QList<QImage>{} : it->second.strip;
}

QImage MediaServices::poster(const Uuid& id) const {
    auto strip = filmstrip(id);
    return strip.isEmpty() ? QImage{} : strip[strip.size() / 3];
}

std::shared_ptr<const PcmData> MediaServices::pcm(const Uuid& id) const {
    std::lock_guard<std::mutex> lock(mutex_);
    auto it = entries_.find(id);
    return it == entries_.end() ? nullptr : it->second.pcm;
}

std::shared_ptr<const Waveform> MediaServices::waveform(const Uuid& id) const {
    std::lock_guard<std::mutex> lock(mutex_);
    auto it = entries_.find(id);
    return it == entries_.end() ? nullptr : it->second.wave;
}

bool MediaServices::failed(const Uuid& id) const {
    std::lock_guard<std::mutex> lock(mutex_);
    auto it = entries_.find(id);
    return it != entries_.end() && it->second.failed;
}

PcmLookup MediaServices::blockingPcmLookup() {
    return [this](const MediaAsset& asset) -> std::shared_ptr<const PcmData> {
        if (auto cached = pcm(asset.id)) return cached;
        if (asset.kind == MediaKind::image) return nullptr;
        Decoder d;
        if (!d.open(asset.resolvedPath(), nullptr, false, nullptr) || !d.info().hasAudio) return nullptr;
        auto data = std::make_shared<PcmData>();
        if (!d.readPcm(data->samples, data->rate, nullptr)) return nullptr;
        return data;
    };
}

FrameLookup MediaServices::makeExportLookup() {
    auto decoders = std::make_shared<std::map<std::string, std::unique_ptr<Decoder>>>();
    auto bad = std::make_shared<std::set<std::string>>();
    return [decoders, bad](const MediaAsset& asset, double t) -> Frame {
        std::string path = asset.resolvedPath();
        if (bad->count(path)) return {};
        auto it = decoders->find(path);
        if (it == decoders->end()) {
            if (decoders->size() >= 6) decoders->clear();
            auto d = std::make_unique<Decoder>();
            if (!d->open(path, nullptr, false, nullptr)) {
                bad->insert(path);
                return {};
            }
            it = decoders->emplace(path, std::move(d)).first;
        }
        Frame f;
        it->second->frameAt(std::max(0.0, t), f, nullptr);
        return f;
    };
}

TextRenderer MediaServices::makeTextRenderer(int projectHeight) {
    return [projectHeight](const Clip& clip, int w, int h, Frame& out) {
        const TextStyle& ts = clip.text;
        if (ts.string.empty() || w <= 0 || h <= 0) return;
        QImage img(w, h, QImage::Format_ARGB32_Premultiplied);
        img.fill(Qt::transparent);
        QPainter p(&img);
        p.setRenderHints(QPainter::Antialiasing | QPainter::TextAntialiasing);
        double s = double(h) / std::max(1, projectHeight);
        QFont font(QString::fromStdString(ts.fontName));
        font.setPixelSize(std::max(4, (int)std::lround(ts.size * s)));
        font.setBold(ts.bold);
        QFontMetricsF fm(font);
        QStringList lines = QString::fromStdString(ts.string).split('\n');
        double lineH = fm.height();
        double top = ts.y * h - lineH * lines.size() / 2;
        QPainterPath path;
        for (int i = 0; i < lines.size(); ++i) {
            double lw = fm.horizontalAdvance(lines[i]);
            path.addText(ts.x * w - lw / 2, top + i * lineH + fm.ascent(), font, lines[i]);
        }
        auto color = [](const Rgba& c, double a = 1) { return QColor::fromRgbF(clampd(c.r, 0, 1), clampd(c.g, 0, 1), clampd(c.b, 0, 1), clampd(c.a * a, 0, 1)); };
        if (ts.showsShadow()) {
            double d = ts.shadow->distance * s;
            for (int k = 0; k < 4; ++k) {
                QPainterPath moved = path.translated(d + k * s, d + k * s);
                p.setPen(QPen(color(ts.shadow->color, ts.shadow->opacity * 0.22), (1 + k) * s * 1.5, Qt::SolidLine, Qt::RoundCap, Qt::RoundJoin));
                p.setBrush(color(ts.shadow->color, ts.shadow->opacity * (k == 0 ? 0.4 : 0.15)));
                p.drawPath(moved);
            }
        }
        if (ts.showsOutline()) {
            p.setPen(QPen(color(ts.outline->color), ts.outline->width * s, Qt::SolidLine, Qt::RoundCap, Qt::RoundJoin));
            p.setBrush(Qt::NoBrush);
            p.drawPath(path);
        }
        p.setPen(Qt::NoPen);
        p.setBrush(color(ts.color));
        p.drawPath(path);
        p.end();
        QImage rgba = img.convertToFormat(QImage::Format_RGBA8888);
        if (out.rgba.size() == (size_t)w * h * 4) std::memcpy(out.rgba.data(), rgba.constBits(), out.rgba.size());
    };
}

}  // namespace editroom
