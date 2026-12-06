#include "ui/ExportDialog.h"

#include "ui/AppSettings.h"
#include "ui/MediaServices.h"
#include "ui/Theme.h"

#include <QComboBox>
#include <QDialogButtonBox>
#include <QDir>
#include <QFileDialog>
#include <QFormLayout>
#include <QHBoxLayout>
#include <QLabel>
#include <QLineEdit>
#include <QPainter>
#include <QPainterPath>
#include <QPushButton>
#include <QStandardPaths>
#include <QVBoxLayout>

namespace editroom {

class CropPreview : public QWidget {
public:
    explicit CropPreview(QWidget* parent = nullptr) : QWidget(parent) { setMinimumSize(300, 260); }
    void setFrame(const QImage& image) { image_ = image; update(); }
    void setCrop(double aspect) { crop_ = aspect; update(); }  // 0 = no crop
protected:
    void paintEvent(QPaintEvent*) override {
        QPainter p(this);
        p.setRenderHint(QPainter::SmoothPixmapTransform);
        p.fillRect(rect(), themePalette().window);
        QRectF box = rect().adjusted(12, 12, -12, -12);
        double aspect = image_.isNull() ? 16.0 / 9 : double(image_.width()) / image_.height();
        QRectF pic = box;
        if (box.width() / box.height() > aspect) {
            pic.setWidth(box.height() * aspect);
            pic.moveLeft(box.center().x() - pic.width() / 2);
        } else {
            pic.setHeight(box.width() / aspect);
            pic.moveTop(box.center().y() - pic.height() / 2);
        }
        if (image_.isNull()) p.fillRect(pic, Qt::black);
        else p.drawImage(pic, image_);
        if (crop_ > 0) {
            QRectF keep = pic;
            if (crop_ < aspect) {
                keep.setWidth(pic.height() * crop_);
                keep.moveLeft(pic.center().x() - keep.width() / 2);
            } else {
                keep.setHeight(pic.width() / crop_);
                keep.moveTop(pic.center().y() - keep.height() / 2);
            }
            QPainterPath dim;
            dim.addRect(pic);
            dim.addRect(keep);
            p.setPen(Qt::NoPen);
            p.setBrush(QColor(0, 0, 0, 170));
            p.drawPath(dim);
            p.setPen(QPen(QColor(255, 255, 255, 200), 1.5));
            p.setBrush(Qt::NoBrush);
            p.drawRect(keep);
        }
    }
private:
    QImage image_;
    double crop_ = 0;
};

ExportDialog::ExportDialog(const Project& project, const QString& defaultName, double playhead, QWidget* parent) : QDialog(parent), project_(project) {
    setWindowTitle("Export");
    setModal(true);
    auto* root = new QHBoxLayout(this);
    auto* form = new QFormLayout;
    form->setLabelAlignment(Qt::AlignRight);

    name_ = new QLineEdit(project.exportName ? QString::fromStdString(*project.exportName) : defaultName);
    ext_ = new QLabel;
    auto* nameRow = new QHBoxLayout;
    nameRow->addWidget(name_, 1);
    nameRow->addWidget(ext_);
    form->addRow("File name", nameRow);

    QString dir = project.exportDir ? QString::fromStdString(*project.exportDir) : QStandardPaths::writableLocation(QStandardPaths::MoviesLocation);
    if (dir.isEmpty()) dir = QDir::homePath();
    folder_ = new QLineEdit(dir);
    auto* choose = new QPushButton("Choose…");
    connect(choose, &QPushButton::clicked, this, &ExportDialog::chooseFolder);
    auto* folderRow = new QHBoxLayout;
    folderRow->addWidget(folder_, 1);
    folderRow->addWidget(choose);
    form->addRow("Folder", folderRow);

    range_ = new QComboBox;
    bool hasRange = project.inPoint && project.outPoint && *project.outPoint > *project.inPoint;
    range_->addItem("Whole timeline");
    if (hasRange) {
        range_->insertItem(0, "In to Out");
        range_->setCurrentIndex(0);
    }
    form->addRow("Range", range_);

    format_ = new QComboBox;
    format_->addItem("MP4 (video)", (int)ExportSettings::Format::mp4);
    format_->addItem("WAV (audio only)", (int)ExportSettings::Format::wav);
    if (AppSettings::instance().fcpxmlExport) format_->addItem("FCPXML (timeline)", (int)ExportSettings::Format::fcpxml);
    form->addRow("Format", format_);

    videoGroup_ = new QWidget;
    auto* vf = new QFormLayout(videoGroup_);
    vf->setContentsMargins(0, 0, 0, 0);
    vf->setLabelAlignment(Qt::AlignRight);
    resolution_ = new QComboBox;
    resolution_->addItem("Source", 0);
    resolution_->addItem("4K (2160p)", 2160);
    resolution_->addItem("1440p", 1440);
    resolution_->addItem("1080p", 1080);
    resolution_->addItem("720p", 720);
    vf->addRow("Resolution", resolution_);
    shape_ = new QComboBox;
    shape_->addItem("Sequence", (int)ExportSettings::Shape::original);
    shape_->addItem("Vertical 9:16", (int)ExportSettings::Shape::vertical);
    shape_->addItem("Square 1:1", (int)ExportSettings::Shape::square);
    shape_->addItem("Portrait 4:5", (int)ExportSettings::Shape::portrait);
    vf->addRow("Shape", shape_);
    codec_ = new QComboBox;
    codec_->addItem("H.264", (int)ExportSettings::Codec::h264);
    codec_->addItem("HEVC", (int)ExportSettings::Codec::hevc);
    vf->addRow("Codec", codec_);
    quality_ = new QComboBox;
    quality_->addItem("High", (int)ExportSettings::Quality::high);
    quality_->addItem("Web (smaller)", (int)ExportSettings::Quality::web);
    vf->addRow("Quality", quality_);
    form->addRow(videoGroup_);

    audio_ = new QComboBox;
    audio_->addItem("No audio", -1000);
    audio_->addItem("Audio as is", 0);
    audio_->addItem("Normalise to −14 LUFS", -14);
    audio_->addItem("Normalise to −16 LUFS", -16);
    audio_->addItem("Normalise to −23 LUFS", -23);
    audio_->setCurrentIndex(1);
    form->addRow("Audio", audio_);

    summary_ = new QLabel;
    summary_->setWordWrap(true);
    summary_->setStyleSheet("color:" + themePalette().dim.name());
    form->addRow(summary_);

    auto* left = new QVBoxLayout;
    left->addLayout(form);
    left->addStretch(1);
    auto* buttons = new QDialogButtonBox(QDialogButtonBox::Cancel);
    ok_ = buttons->addButton("Export", QDialogButtonBox::AcceptRole);
    ok_->setDefault(true);
    connect(buttons, &QDialogButtonBox::accepted, this, &QDialog::accept);
    connect(buttons, &QDialogButtonBox::rejected, this, &QDialog::reject);
    left->addWidget(buttons);

    preview_ = new CropPreview;
    auto* right = new QVBoxLayout;
    right->addWidget(preview_, 1);
    auto* caption = new QLabel("Preview of the framing at the playhead");
    caption->setAlignment(Qt::AlignCenter);
    caption->setStyleSheet("color:" + themePalette().dim.name());
    right->addWidget(caption);

    auto* leftWidget = new QWidget;
    leftWidget->setLayout(left);
    leftWidget->setMinimumWidth(380);
    root->addWidget(leftWidget);
    root->addLayout(right, 1);
    resize(860, 460);

    preview_->setFrame(MediaServices::get().renderFrame(project_, playhead, 640));
    for (QComboBox* c : {range_, format_, resolution_, shape_, codec_, quality_, audio_}) connect(c, &QComboBox::currentIndexChanged, this, &ExportDialog::sync);
    connect(name_, &QLineEdit::textChanged, this, &ExportDialog::sync);
    sync();
}

void ExportDialog::chooseFolder() {
    QString d = QFileDialog::getExistingDirectory(this, "Export folder", folder_->text());
    if (!d.isEmpty()) folder_->setText(d);
}

QString ExportDialog::extension() const {
    switch ((ExportSettings::Format)format_->currentData().toInt()) {
    case ExportSettings::Format::wav: return "wav";
    case ExportSettings::Format::fcpxml: return "fcpxml";
    default: return "mp4";
    }
}

void ExportDialog::sync() {
    auto fmt = (ExportSettings::Format)format_->currentData().toInt();
    bool video = fmt == ExportSettings::Format::mp4;
    videoGroup_->setVisible(video);
    audio_->setEnabled(fmt != ExportSettings::Format::fcpxml);
    ext_->setText("." + extension());
    if (project_.isHDR()) {
        codec_->setCurrentIndex(1);
        codec_->setEnabled(false);
    } else codec_->setEnabled(true);
    double crop = 0;
    switch ((ExportSettings::Shape)shape_->currentData().toInt()) {
    case ExportSettings::Shape::vertical: crop = 9.0 / 16; break;
    case ExportSettings::Shape::square: crop = 1; break;
    case ExportSettings::Shape::portrait: crop = 4.0 / 5; break;
    default: break;
    }
    preview_->setCrop(video ? crop : 0);
    ExportSettings s = settings();
    int w = 0, h = 0;
    s.renderSize(project_, w, h);
    QString text;
    if (video) text = QString("%1 × %2 at %3 fps, %4%5").arg(w).arg(h).arg(project_.fps, 0, 'g', 5).arg(codec_->currentText(), project_.isHDR() ? ", HDR HLG 10-bit" : "");
    else if (fmt == ExportSettings::Format::wav) text = "48 kHz stereo, 16-bit";
    else text = "Final Cut Pro XML with the clips, cuts and speeds. Media is referenced, not copied.";
    summary_->setText(text);
    ok_->setEnabled(!name_->text().trimmed().isEmpty());
}

ExportSettings ExportDialog::settings() const {
    ExportSettings s;
    s.format = (ExportSettings::Format)format_->currentData().toInt();
    s.codec = (ExportSettings::Codec)codec_->currentData().toInt();
    if (project_.isHDR()) s.codec = ExportSettings::Codec::hevc;
    s.quality = (ExportSettings::Quality)quality_->currentData().toInt();
    s.shape = (ExportSettings::Shape)shape_->currentData().toInt();
    int h = resolution_->currentData().toInt();
    if (h > 0) s.height = h;
    s.rangeOnly = range_->currentText() == "In to Out";
    int a = audio_->currentData().toInt();
    s.includeAudio = a != -1000;
    if (a < 0 && a != -1000) s.loudness = a;
    return s;
}

QString ExportDialog::folder() const { return folder_->text(); }
QString ExportDialog::fileName() const { return name_->text().trimmed(); }
QString ExportDialog::path() const { return QDir(folder()).filePath(fileName() + "." + extension()); }

}  // namespace editroom
