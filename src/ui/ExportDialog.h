#pragma once

#include "core/Project.h"
#include "export/ExportJob.h"

#include <QDialog>

class QComboBox;
class QLabel;
class QLineEdit;
class QPushButton;

namespace editroom {

class CropPreview;

// Export sheet: form on the left, framing preview on the right.
class ExportDialog : public QDialog {
    Q_OBJECT
public:
    ExportDialog(const Project& project, const QString& defaultName, double playhead, QWidget* parent = nullptr);
    ExportSettings settings() const;
    QString path() const;        // full output path
    QString folder() const;
    QString fileName() const;    // without extension

private:
    void chooseFolder();
    void sync();
    QString extension() const;
    Project project_;
    QLineEdit *name_ = nullptr, *folder_ = nullptr;
    QComboBox *range_ = nullptr, *format_ = nullptr, *resolution_ = nullptr, *shape_ = nullptr, *codec_ = nullptr, *quality_ = nullptr, *audio_ = nullptr;
    QLabel *summary_ = nullptr, *ext_ = nullptr;
    QPushButton* ok_ = nullptr;
    CropPreview* preview_ = nullptr;
    QWidget *videoGroup_ = nullptr;
};

}  // namespace editroom
