// Included at the end of InspectorPanel.cpp (inside namespace editroom): the section builders.

QWidget* InspectorPanel::projNum(const QString& label, double lo, double hi, double step, int decimals, const QString& suffix, double scale, std::function<double(const Project&)> get,
                                 std::function<void(Project&, double)> set) {
    auto* row = new QWidget;
    auto* h = new QHBoxLayout(row);
    h->setContentsMargins(0, 0, 0, 0);
    auto* l = new QLabel(label);
    l->setFixedWidth(84);
    l->setStyleSheet(QString("color:%1;").arg(themePalette().dim.name()));
    auto* spin = new QDoubleSpinBox;
    spin->setRange(lo, hi);
    spin->setDecimals(decimals);
    spin->setSingleStep(step);
    spin->setSuffix(suffix);
    spin->setKeyboardTracking(false);
    h->addWidget(l);
    h->addWidget(spin, 1);
    connect(spin, &QDoubleSpinBox::valueChanged, this, [=](double ui) {
        if (refreshing_ || building_) return;
        doc_->edit([&](Project& p) { set(p, ui / scale); });
    });
    refreshers_.push_back([=] {
        if (spin->hasFocus()) return;
        QSignalBlocker b(spin);
        spin->setValue(clampd(get(doc_->project()) * scale, lo, hi));
    });
    return row;
}

QWidget* InspectorPanel::projCheck(const QString& label, std::function<bool(const Project&)> get, std::function<void(Project&, bool)> set) {
    auto* box = new QCheckBox(label);
    connect(box, &QCheckBox::toggled, this, [=](bool on) {
        if (refreshing_ || building_) return;
        doc_->edit([&](Project& p) { set(p, on); });
    });
    refreshers_.push_back([=] {
        QSignalBlocker b(box);
        box->setChecked(get(doc_->project()));
    });
    return box;
}

QWidget* InspectorPanel::projColor(const QString& label, std::function<Rgba(const Project&)> get, std::function<void(Project&, Rgba)> set) {
    auto* row = new QWidget;
    auto* h = new QHBoxLayout(row);
    h->setContentsMargins(0, 0, 0, 0);
    auto* l = new QLabel(label);
    l->setFixedWidth(84);
    l->setStyleSheet(QString("color:%1;").arg(themePalette().dim.name()));
    auto* button = new QPushButton;
    button->setFixedHeight(22);
    h->addWidget(l);
    h->addWidget(button, 1);
    connect(button, &QPushButton::clicked, this, [=] {
        QColor chosen = QColorDialog::getColor(toQ(get(doc_->project())), this, label);
        if (!chosen.isValid()) return;
        Rgba rgba = fromQ(chosen);
        doc_->edit([&](Project& p) { set(p, rgba); });
    });
    refreshers_.push_back([=] { button->setStyleSheet(QString("QPushButton{background:%1;border:1px solid #666;border-radius:4px;}").arg(toQ(get(doc_->project())).name())); });
    return row;
}

void InspectorPanel::buildSequence() {
    auto* title = new QLabel("Sequence");
    title->setStyleSheet("font-size:15px;font-weight:700;");
    layout_->addWidget(title);

    struct Preset { const char* name; int w, h; };
    static const Preset presets[] = {{"4K (3840 × 2160)", 3840, 2160}, {"1440p (2560 × 1440)", 2560, 1440}, {"1080p (1920 × 1080)", 1920, 1080}, {"720p (1280 × 720)", 1280, 720},
                                     {"Vertical 1080 (1080 × 1920)", 1080, 1920}, {"Vertical 4K (2160 × 3840)", 2160, 3840}, {"Square 1080 (1080 × 1080)", 1080, 1080}};
    const int presetCount = (int)(sizeof(presets) / sizeof(presets[0]));
    auto* frameBody = new QWidget;
    auto* fv = new QVBoxLayout(frameBody);
    fv->setContentsMargins(0, 0, 0, 0);
    auto* frame = new QComboBox;
    for (auto& pr : presets) frame->addItem(pr.name);
    frame->addItem("Custom…");
    fv->addWidget(frame);
    auto* custom = new QWidget;
    auto* ch = new QHBoxLayout(custom);
    ch->setContentsMargins(0, 0, 0, 0);
    auto* cw = new QSpinBox;
    cw->setRange(16, 16384);
    auto* cheight = new QSpinBox;
    cheight->setRange(16, 16384);
    ch->addWidget(cw);
    ch->addWidget(new QLabel("×"));
    ch->addWidget(cheight);
    fv->addWidget(custom);
    layout_->addWidget(section("Frame", frameBody));
    connect(frame, &QComboBox::activated, this, [=](int i) {
        if (i < presetCount) {
            doc_->edit([&](Project& p) {
                p.width = presets[i].w;
                p.height = presets[i].h;
                p.settingsLocked = true;
            });
        } else custom->setVisible(true);
    });
    auto commitCustom = [=] {
        if (refreshing_) return;
        doc_->edit([&](Project& p) {
            p.width = cw->value();
            p.height = cheight->value();
            p.settingsLocked = true;
        });
    };
    connect(cw, &QSpinBox::editingFinished, this, commitCustom);
    connect(cheight, &QSpinBox::editingFinished, this, commitCustom);
    refreshers_.push_back([=] {
        const Project& p = doc_->project();
        int found = presetCount;
        for (int i = 0; i < presetCount; ++i)
            if (presets[i].w == p.width && presets[i].h == p.height) found = i;
        QSignalBlocker b1(frame), b2(cw), b3(cheight);
        frame->setCurrentIndex(found);
        cw->setValue(p.width);
        cheight->setValue(p.height);
        custom->setVisible(found == presetCount);
    });

    auto* rateBody = new QWidget;
    auto* rv = new QVBoxLayout(rateBody);
    rv->setContentsMargins(0, 0, 0, 0);
    auto* rate = new QComboBox;
    static const double rates[] = {23.976, 24, 25, 29.97, 30, 48, 50, 59.94, 60, 100, 119.88, 120};
    for (double r : rates) rate->addItem(QString::number(r) + " fps");
    rv->addWidget(rate);
    auto* lock = new QCheckBox("Lock frame rate and size");
    lock->setToolTip("While unlocked the sequence follows the first video added.");
    rv->addWidget(lock);
    layout_->addWidget(section("Frame rate", rateBody));
    connect(rate, &QComboBox::activated, this, [=](int i) {
        doc_->edit([&](Project& p) {
            p.fps = rates[i];
            p.settingsLocked = true;
        });
    });
    connect(lock, &QCheckBox::toggled, this, [=](bool on) {
        if (refreshing_) return;
        doc_->edit([&](Project& p) { p.settingsLocked = on; });
    });
    refreshers_.push_back([=] {
        const Project& p = doc_->project();
        int idx = 4;
        double best = 1e9;
        for (int i = 0; i < 12; ++i)
            if (std::abs(rates[i] - p.fps) < best) {
                best = std::abs(rates[i] - p.fps);
                idx = i;
            }
        QSignalBlocker b1(rate), b2(lock);
        rate->setCurrentIndex(idx);
        lock->setChecked(p.settingsLocked);
    });

    auto* hdrBody = new QWidget;
    auto* hv = new QVBoxLayout(hdrBody);
    hv->setContentsMargins(0, 0, 0, 0);
    auto* range = new QComboBox;
    range->addItems({"SDR — Rec. 709", "HDR — HLG"});
    hv->addWidget(range);
    auto* note = new QLabel("HDR exports use 10-bit HEVC (HLG).");
    note->setWordWrap(true);
    note->setStyleSheet(QString("color:%1;").arg(themePalette().dim.name()));
    hv->addWidget(note);
    layout_->addWidget(section("Dynamic range", hdrBody, nullptr, {}, true, true));
    connect(range, &QComboBox::activated, this, [=](int i) {
        doc_->edit([&](Project& p) { p.hdr = i == 1 ? std::optional<bool>(true) : std::optional<bool>(); });
    });
    refreshers_.push_back([=] {
        QSignalBlocker b(range);
        range->setCurrentIndex(doc_->project().isHDR() ? 1 : 0);
    });

    auto* stats = new QLabel;
    stats->setStyleSheet(QString("color:%1;").arg(themePalette().dim.name()));
    layout_->addWidget(stats);
    refreshers_.push_back([=] {
        const Project& p = doc_->project();
        stats->setText(QString("%1 clips · %2 video / %3 audio tracks · %4")
                           .arg(p.clips.size()).arg(p.videoTracks.size()).arg(p.audioTracks.size())
                           .arg(formatTimecode(p.duration(), p.fps, AppSettings::instance().smpteTimecode)));
    });
}

void InspectorPanel::buildCaptions() {
    auto* title = new QLabel("Subtitles");
    title->setStyleSheet("font-size:15px;font-weight:700;");
    layout_->addWidget(title);
    auto* note = new QLabel("Subtitle blocks come from a speech transcript. Transcription is not available in the Windows version yet; the style below is saved in the project and applies to blocks as soon as they exist.");
    note->setWordWrap(true);
    note->setStyleSheet(QString("color:%1;").arg(themePalette().dim.name()));
    layout_->addWidget(note);
    auto ensure = [](Project& p) -> CaptionStyle& {
        if (!p.captions) p.captions = CaptionTrack{};
        return p.captions->style;
    };
    auto read = [](const Project& p) { return p.captions ? p.captions->style : CaptionStyle{}; };
    auto* body = new QWidget;
    auto* v = new QVBoxLayout(body);
    v->setContentsMargins(0, 0, 0, 0);
    v->setSpacing(6);
    v->addWidget(projNum("Size", 8, 200, 1, 0, "", 1, [=](const Project& p) { return read(p).size; }, [=](Project& p, double x) { ensure(p).size = x; }));
    v->addWidget(projNum("Position", 0, 100, 1, 0, " %", 100, [=](const Project& p) { return read(p).y; }, [=](Project& p, double x) { ensure(p).y = x; }));
    v->addWidget(projColor("Text colour", [=](const Project& p) { return read(p).textColor; }, [=](Project& p, Rgba c) { ensure(p).textColor = c; }));
    v->addWidget(projCheck("Highlight current word", [=](const Project& p) { return read(p).highlight; }, [=](Project& p, bool on) { ensure(p).highlight = on; }));
    v->addWidget(projColor("Highlight", [=](const Project& p) { return read(p).highlightColor; }, [=](Project& p, Rgba c) { ensure(p).highlightColor = c; }));
    v->addWidget(projCheck("Outline", [=](const Project& p) { return read(p).outline; }, [=](Project& p, bool on) { ensure(p).outline = on; }));
    v->addWidget(projColor("Outline colour", [=](const Project& p) { return read(p).outlineColor; }, [=](Project& p, Rgba c) { ensure(p).outlineColor = c; }));
    layout_->addWidget(section("Style", body));
    auto* generate = new QPushButton("Generate Subtitles…");
    connect(generate, &QPushButton::clicked, this, [this] {
        emit infoRequested("Generate Subtitles",
                           "Speech transcription is not available in the Windows version yet (no on-device speech model is bundled).\n\nThe subtitle track and its style are already part of the project, so projects stay compatible with Editroom for Mac.");
    });
    layout_->addWidget(generate);
}

void InspectorPanel::buildClips() {
    const Project& project = doc_->project();
    const Clip* any = sourceClip(Src::any);
    const Clip* visual = sourceClip(Src::visual);
    const Clip* audio = sourceClip(Src::audio);
    if (!any) {
        layout_->addWidget(new QLabel("Nothing selected"));
        return;
    }
    auto* head = new QHBoxLayout;
    QString name;
    if (doc_->selection.size() == 1) {
        if (any->kind == ClipKind::text) name = "Text";
        else if (any->kind == ClipKind::solid) name = "Solid";
        else if (const MediaAsset* a = project.asset(any->assetID)) name = QString::fromStdString(a->name);
        else name = "Clip";
    } else name = QString("%1 clips").arg(doc_->selection.size());
    auto* title = new QLabel(QFontMetrics(font()).elidedText(name, Qt::ElideMiddle, 170));
    title->setToolTip(name);
    title->setStyleSheet("font-size:14px;font-weight:700;");
    head->addWidget(title, 1);
    auto* plus = new QToolButton;
    plus->setObjectName("glassIcon");
    plus->setIcon(Icons::icon(Glyph::Plus));
    plus->setIconSize(QSize(14, 14));
    plus->setToolTip("Add an effect");
    plus->setFixedSize(28, 28);
    plus->setPopupMode(QToolButton::InstantPopup);
    auto* pm = new QMenu(plus);
    auto addEffect = [&](const QString& label, bool present, std::function<void(Clip&)> fn) {
        QAction* a = pm->addAction(label, this, [this, fn] { applyEdit(Src::visual, fn); });
        a->setEnabled(visual && !present);
    };
    addEffect("Color", visual && visual->grade, [](Clip& c) { c.grade = ColorGrade{}; });
    addEffect("Hue/Saturation", visual && visual->hueSaturation, [](Clip& c) { c.hueSaturation = HueSaturation{}; });
    addEffect("Levels", visual && visual->levels, [](Clip& c) { c.levels = LevelsAdjust{}; });
    addEffect("Mask", visual && visual->mask, [](Clip& c) { c.mask = ClipMask{}; });
    addEffect("Green Screen", visual && visual->greenScreen, [](Clip& c) { c.greenScreen = ChromaKey{}; });
    QAction* vi = pm->addAction("Voice Isolation (not available on Windows)");
    vi->setEnabled(false);
    plus->setMenu(pm);
    head->addWidget(plus);
    auto* more = new QToolButton;
    more->setObjectName("glassIcon");
    more->setIcon(Icons::icon(Glyph::Dots));
    more->setIconSize(QSize(16, 16));
    more->setFixedSize(28, 28);
    more->setPopupMode(QToolButton::InstantPopup);
    auto* mm = new QMenu(more);
    mm->addAction("Copy All Properties", this, [this] { ops::copyProperties(*doc_); });
    mm->addAction("Paste All Properties", this, [this] { ops::pasteProperties(*doc_); });
    mm->addSeparator();
    mm->addAction("Reset All", this, [this] {
        applyEdit(Src::any, [](Clip& c) {
            c.grade.reset();
            c.hueSaturation.reset();
            c.levels.reset();
            c.mask.reset();
            c.greenScreen.reset();
            c.dropShadow.reset();
            c.transform.reset();
            c.transitionIn.reset();
            c.fadeIn = c.fadeOut = 0;
            c.fadeInCurve.reset();
            c.fadeOutCurve.reset();
            c.gainDB = 0;
            c.ramp.reset();
        });
    });
    mm->addAction("Remove All Effects", this, [this] {
        applyEdit(Src::visual, [](Clip& c) {
            c.grade.reset();
            c.hueSaturation.reset();
            c.levels.reset();
            c.mask.reset();
            c.greenScreen.reset();
            c.dropShadow.reset();
            c.voiceIsolation.reset();
        });
    });
    more->setMenu(mm);
    head->addWidget(more);
    layout_->addLayout(head);

#define NUM(label, lo, hi, step, dec, suf, scale, src, GET, SET) \
    num({label, lo, hi, step, dec, suf, scale, [](const Clip& c) -> double { return GET; }, [](Clip& c, double v) { SET; }, src})

    // ---- Text ----
    if (visual && visual->kind == ClipKind::text) {
        auto* edit = new QPlainTextEdit;
        edit->setFixedHeight(66);
        edit->setPlaceholderText("Text");
        auto* commit = new QTimer(edit);
        commit->setSingleShot(true);
        commit->setInterval(500);
        connect(commit, &QTimer::timeout, this, [this] {
            if (doc_) doc_->commitLive();
        });
        connect(edit, &QPlainTextEdit::textChanged, this, [=] {
            if (refreshing_ || building_) return;
            std::string text = edit->toPlainText().toStdString();
            applyLive(Src::visual, [=](Clip& c) {
                if (c.kind == ClipKind::text) c.text.string = text;
            });
            commit->start();
        });
        refreshers_.push_back([=] {
            if (const Clip* c = sourceClip(Src::visual); c && !edit->hasFocus()) {
                QString t = QString::fromStdString(c->text.string);
                if (edit->toPlainText() != t) {
                    QSignalBlocker b(edit);
                    edit->setPlainText(t);
                }
            }
        });
        auto* fontRow = new QWidget;
        auto* fh = new QHBoxLayout(fontRow);
        fh->setContentsMargins(0, 0, 0, 0);
        auto* fonts = new QFontComboBox;
        fh->addWidget(fonts, 1);
        connect(fonts, &QFontComboBox::activated, this, [=] {
            std::string family = fonts->currentFont().family().toStdString();
            applyEdit(Src::visual, [=](Clip& c) { c.text.fontName = family; });
        });
        refreshers_.push_back([=] {
            if (const Clip* c = sourceClip(Src::visual)) {
                QSignalBlocker b(fonts);
                fonts->setCurrentFont(QFont(QString::fromStdString(c->text.fontName)));
            }
        });
        fh->addWidget(check("Bold", [](const Clip& c) { return c.text.bold; }, [](Clip& c, bool on) { c.text.bold = on; }, Src::visual));
        auto* textBody = column({edit, fontRow,
                                 NUM("Size", 8, 500, 1, 0, "", 1, Src::visual, c.text.size, c.text.size = v),
                                 color("Colour", [](const Clip& c) { return c.text.color; }, [](Clip& c, Rgba col) { c.text.color = col; }, Src::visual),
                                 NUM("Position X", 0, 100, 0.5, 1, " %", 100, Src::visual, c.text.x, c.text.x = v),
                                 NUM("Position Y", 0, 100, 0.5, 1, " %", 100, Src::visual, c.text.y, c.text.y = v)});
        layout_->addWidget(section("Text", textBody));

        SectionMenu outlineMenu{[](Clip& c) { c.text.outline = TextOutline{}; }, [](Clip& c) { c.text.outline.reset(); },
                                [](const Clip& c) { auto v = c.text.outline; return [v](Clip& t) { t.text.outline = v; }; }, Src::visual};
        auto* outlineBody = column({check("Enabled", [](const Clip& c) { return c.text.showsOutline(); },
                                          [](Clip& c, bool on) {
                                              if (!c.text.outline) c.text.outline = TextOutline{};
                                              c.text.outline->on = on;
                                          }, Src::visual),
                                    NUM("Width", 0, 40, 0.5, 1, "", 1, Src::visual, c.text.outline ? c.text.outline->width : 0.0, (c.text.outline ? c.text.outline : (c.text.outline = TextOutline{}))->width = v),
                                    color("Colour", [](const Clip& c) { return c.text.outline ? c.text.outline->color : Rgba::black(); },
                                          [](Clip& c, Rgba col) {
                                              if (!c.text.outline) c.text.outline = TextOutline{};
                                              c.text.outline->color = col;
                                          }, Src::visual)});
        layout_->addWidget(section("Outline", outlineBody, &outlineMenu));

        SectionMenu shadowMenu{[](Clip& c) { c.text.shadow = TextShadow{}; }, [](Clip& c) { c.text.shadow.reset(); },
                               [](const Clip& c) { auto v = c.text.shadow; return [v](Clip& t) { t.text.shadow = v; }; }, Src::visual};
        auto* shadowBody = column({check("Enabled", [](const Clip& c) { return c.text.showsShadow(); },
                                         [](Clip& c, bool on) {
                                             if (!c.text.shadow) c.text.shadow = TextShadow{};
                                             c.text.shadow->on = on;
                                         }, Src::visual),
                                   NUM("Opacity", 0, 100, 1, 0, " %", 100, Src::visual, c.text.shadow ? c.text.shadow->opacity : 0.0, (c.text.shadow ? c.text.shadow : (c.text.shadow = TextShadow{}))->opacity = v),
                                   NUM("Blur", 0, 60, 1, 0, "", 1, Src::visual, c.text.shadow ? c.text.shadow->blur : 0.0, (c.text.shadow ? c.text.shadow : (c.text.shadow = TextShadow{}))->blur = v),
                                   NUM("Distance", 0, 60, 1, 0, "", 1, Src::visual, c.text.shadow ? c.text.shadow->distance : 0.0, (c.text.shadow ? c.text.shadow : (c.text.shadow = TextShadow{}))->distance = v)});
        layout_->addWidget(section("Shadow", shadowBody, &shadowMenu));
    }
    // ---- Solid ----
    if (visual && visual->kind == ClipKind::solid) {
        layout_->addWidget(section("Solid", color("Fill colour", [](const Clip& c) { return c.color; }, [](Clip& c, Rgba col) { c.color = col; }, Src::visual)));
    }
    // ---- Playback ----
    bool plays = (visual && usesSource(visual->kind)) || audio;
    if (plays) {
        auto* speedRow = new QWidget;
        auto* sh = new QHBoxLayout(speedRow);
        sh->setContentsMargins(0, 0, 0, 0);
        auto* sl = new QLabel("Speed");
        sl->setFixedWidth(84);
        sl->setStyleSheet(QString("color:%1;").arg(themePalette().dim.name()));
        auto* speed = new QDoubleSpinBox;
        speed->setRange(5, 3000);
        speed->setDecimals(0);
        speed->setSuffix(" %");
        speed->setKeyboardTracking(false);
        sh->addWidget(sl);
        sh->addWidget(speed, 1);
        connect(speed, &QDoubleSpinBox::valueChanged, this, [=](double v) {
            if (refreshing_ || building_) return;
            ops::setSpeed(*doc_, v / 100.0);
        });
        refreshers_.push_back([=] {
            if (const Clip* c = sourceClip(Src::any); c && !speed->hasFocus()) {
                QSignalBlocker b(speed);
                speed->setValue(c->speed * 100);
            }
        });
        auto* direction = combo("Direction", {"Forward", "Reverse"}, [](const Clip& c) { return c.playsBackwards() ? 1 : 0; },
                                [](Clip& c, int i) { c.reversed = i == 1 ? std::optional<bool>(true) : std::optional<bool>(); });
        // Speed ramp: ease in and out of the clip speed.
        static const auto rampParams = [](const Clip& c) -> std::array<double, 4> {
            double L = std::max(1e-6, c.duration * c.speed), s0 = c.sourceStart;
            if (!c.ramp) return {0.25, 0.25, 0.5 * c.speed, 0.5 * c.speed};
            return {clampd((c.ramp->inTo - s0) / L, 0, 0.5), clampd((s0 + L - c.ramp->outFrom) / L, 0, 0.5), c.ramp->startSpeed, c.ramp->endSpeed};
        };
        static const auto setRamp = [](Clip& c, int field, double v) {
            auto p = rampParams(c);
            p[field] = v;
            double L = c.duration * c.speed, s0 = c.sourceStart;
            c.ramp = SpeedRamp::drawn(s0, s0 + L, {0, p[0], 1 - p[1], 1}, p[2], p[3], c.speed);
            if (!c.ramp) c.ramp = SpeedRamp{s0, s0, s0 + L, s0 + L, p[2], p[3]};
        };
        auto* rampBox = check("Speed ramp", [](const Clip& c) { return c.ramp.has_value(); },
                              [](Clip& c, bool on) {
                                  if (!on) c.ramp.reset();
                                  else setRamp(c, 0, rampParams(c)[0]);
                              });
        auto* curveWidget = new QLabel;
        curveWidget->setFixedHeight(54);
        curveWidget->setStyleSheet(QString("background:%1;border:1px solid %2;border-radius:4px;color:%3;").arg(themePalette().field.name(), themePalette().border.name(), themePalette().dim.name()));
        refreshers_.push_back([=] {
            const Clip* c = sourceClip(Src::any);
            if (!c || !c->ramp) {
                curveWidget->setPixmap({});
                curveWidget->setText("  No speed ramp");
                return;
            }
            QPixmap pm2(250, 54);
            pm2.fill(Qt::transparent);
            QPainter p(&pm2);
            p.setRenderHint(QPainter::Antialiasing);
            p.setPen(QPen(themePalette().accent, 2));
            double L = c->duration * c->speed, s0 = c->sourceStart;
            double hi = std::max({c->ramp->startSpeed, c->ramp->endSpeed, c->speed}) * 1.1, lo = 0;
            QPainterPath path;
            for (int i = 0; i <= 100; ++i) {
                double sp = c->ramp->speedAt(s0 + L * i / 100.0, c->speed);
                QPointF pt(4 + (pm2.width() - 8) * i / 100.0, 50 - 46 * (sp - lo) / (hi - lo));
                if (i == 0) path.moveTo(pt);
                else path.lineTo(pt);
            }
            p.drawPath(path);
            p.end();
            curveWidget->setText("");
            curveWidget->setPixmap(pm2);
        });
        auto* rampBody = column({rampBox, curveWidget,
                                 NUM("Ease in", 0, 50, 1, 0, " %", 100, Src::any, rampParams(c)[0], setRamp(c, 0, v)),
                                 NUM("Ease out", 0, 50, 1, 0, " %", 100, Src::any, rampParams(c)[1], setRamp(c, 1, v)),
                                 NUM("Start speed", 5, 1000, 5, 0, " %", 100, Src::any, rampParams(c)[2], setRamp(c, 2, v)),
                                 NUM("End speed", 5, 1000, 5, 0, " %", 100, Src::any, rampParams(c)[3], setRamp(c, 3, v))});
        auto* playBody = column({NUM("Volume", -60, 24, 0.5, 1, " dB", 1, Src::any, c.gainDB, c.gainDB = v), speedRow, direction, rampBody});
        SectionMenu playMenu{[](Clip& c) {
                                 c.gainDB = 0;
                                 c.ramp.reset();
                                 c.reversed.reset();
                             },
                             nullptr, [](const Clip& c) { double g = c.gainDB; return [g](Clip& t) { t.gainDB = g; }; }, Src::any};
        layout_->addWidget(section("Playback", playBody, &playMenu));
    }
    // ---- Transform ----
    if (visual && visual->isTransformable()) {
        SectionMenu tm{[](Clip& c) { c.transform = ClipTransform{}; }, [](Clip& c) { c.transform.reset(); },
                       [](const Clip& c) { auto v = c.transform; return [v](Clip& t) { t.transform = v; }; }, Src::visual};
        // Quarter turns for footage filmed sideways or upside down, and a reset.
        auto* turnRow = new QWidget;
        auto* turnLayout = new QHBoxLayout(turnRow);
        turnLayout->setContentsMargins(0, 0, 0, 0);
        auto addTurn = [this, turnLayout](const QString& label, const QString& tip, std::function<void(ClipTransform&)> change) {
            auto* b = new QPushButton(label);
            b->setToolTip(tip);
            connect(b, &QPushButton::clicked, this, [this, change] {
                applyEdit(Src::visual, [change](Clip& c) {
                    ClipTransform& t = ensureTransform(c);
                    change(t);
                    if (t.isIdentity()) c.transform.reset();
                });
            });
            turnLayout->addWidget(b);
        };
        auto quarter = [](double delta) {
            return [delta](ClipTransform& t) {
                double r = std::fmod(t.rotation + delta, 360.0);
                if (r > 180) r -= 360;
                if (r <= -180) r += 360;
                t.rotation = r;
            };
        };
        addTurn("↺ 90°", "Rotate 90° counter-clockwise", quarter(-90));
        addTurn("↻ 90°", "Rotate 90° clockwise", quarter(90));
        addTurn("Reset", "Back to 0°", [](ClipTransform& t) { t.rotation = 0; });
        auto* body = column({NUM("Scale", 5, 1000, 1, 0, " %", 100, Src::visual, c.transform ? c.transform->scale : 1.0, ensureTransform(c).scale = v),
                             NUM("Position X", -100, 100, 0.5, 1, " %", 100, Src::visual, c.transform ? c.transform->x : 0.0, ensureTransform(c).x = v),
                             NUM("Position Y", -100, 100, 0.5, 1, " %", 100, Src::visual, c.transform ? c.transform->y : 0.0, ensureTransform(c).y = v),
                             NUM("Rotation", -360, 360, 1, 1, "°", 1, Src::visual, c.transform ? c.transform->rotation : 0.0, ensureTransform(c).rotation = v),
                             turnRow,
                             check("Animate zoom", [](const Clip& c) { return c.transform && c.transform->zoom; },
                                   [](Clip& c, bool on) {
                                       auto& t = ensureTransform(c);
                                       if (on) t.zoom = ZoomMove{t.scale, t.scale * 1.2};
                                       else t.zoom.reset();
                                   }, Src::visual),
                             NUM("Zoom from", 5, 1000, 1, 0, " %", 100, Src::visual, c.transform && c.transform->zoom ? c.transform->zoom->from : 1.0, if (c.transform && c.transform->zoom) c.transform->zoom->from = v),
                             NUM("Zoom to", 5, 1000, 1, 0, " %", 100, Src::visual, c.transform && c.transform->zoom ? c.transform->zoom->to : 1.0, if (c.transform && c.transform->zoom) c.transform->zoom->to = v),
                             check("Animate pan X", [](const Clip& c) { return c.transform && c.transform->xMove; },
                                   [](Clip& c, bool on) {
                                       auto& t = ensureTransform(c);
                                       if (on) t.xMove = AxisMove{t.x, t.x + 0.1};
                                       else t.xMove.reset();
                                   }, Src::visual),
                             NUM("Pan X from", -100, 100, 0.5, 1, " %", 100, Src::visual, c.transform && c.transform->xMove ? c.transform->xMove->from : 0.0, if (c.transform && c.transform->xMove) c.transform->xMove->from = v),
                             NUM("Pan X to", -100, 100, 0.5, 1, " %", 100, Src::visual, c.transform && c.transform->xMove ? c.transform->xMove->to : 0.0, if (c.transform && c.transform->xMove) c.transform->xMove->to = v),
                             check("Animate pan Y", [](const Clip& c) { return c.transform && c.transform->yMove; },
                                   [](Clip& c, bool on) {
                                       auto& t = ensureTransform(c);
                                       if (on) t.yMove = AxisMove{t.y, t.y + 0.1};
                                       else t.yMove.reset();
                                   }, Src::visual),
                             NUM("Pan Y from", -100, 100, 0.5, 1, " %", 100, Src::visual, c.transform && c.transform->yMove ? c.transform->yMove->from : 0.0, if (c.transform && c.transform->yMove) c.transform->yMove->from = v),
                             NUM("Pan Y to", -100, 100, 0.5, 1, " %", 100, Src::visual, c.transform && c.transform->yMove ? c.transform->yMove->to : 0.0, if (c.transform && c.transform->yMove) c.transform->yMove->to = v)});
        layout_->addWidget(section("Transform", body, &tm));
    }
    // ---- Transitions ----
    if (visual) {
        SectionMenu trm{[](Clip& c) { c.transitionIn.reset(); }, [](Clip& c) { c.transitionIn.reset(); },
                        [](const Clip& c) { auto v = c.transitionIn; return [v](Clip& t) { t.transitionIn = v; }; }, Src::visual};
        auto* body = column({combo("Transition in", {"None", "Cross dissolve", "Dip to black", "Wipe"},
                                   [](const Clip& c) { return c.transitionIn ? 1 + (int)c.transitionIn->kind : 0; },
                                   [](Clip& c, int i) {
                                       if (i == 0) c.transitionIn.reset();
                                       else c.transitionIn = Transition{(TransitionKind)(i - 1), c.transitionIn ? c.transitionIn->duration : std::min(0.5, c.duration / 2)};
                                   }, Src::visual),
                             NUM("Duration", 0.05, 5, 0.05, 2, " s", 1, Src::visual, c.transitionIn ? c.transitionIn->duration : 0.5, if (c.transitionIn) c.transitionIn->duration = v)});
        layout_->addWidget(section("Transitions", body, &trm));
    }
    // ---- Fades ----
    QStringList curves;
    for (FadeCurve fc : {FadeCurve::linear, FadeCurve::easeIn, FadeCurve::easeOut, FadeCurve::smooth}) curves << fadeLabel(fc);
    auto fadeBody = [&](Src src) {
        return column({NUM("Fade in", 0, 10, 0.05, 2, " s", 1, src, c.fadeIn, (c.fadeIn = std::min(v, c.duration), c.clampFades())),
                       combo("In curve", curves, [](const Clip& c) { return (int)c.inCurve(); }, [](Clip& c, int i) { c.fadeInCurve = (FadeCurve)i; }, src),
                       NUM("Fade out", 0, 10, 0.05, 2, " s", 1, src, c.fadeOut, (c.fadeOut = std::min(v, c.duration), c.clampFades())),
                       combo("Out curve", curves, [](const Clip& c) { return (int)c.outCurve(); }, [](Clip& c, int i) { c.fadeOutCurve = (FadeCurve)i; }, src)});
    };
    SectionMenu fadeMenu{[](Clip& c) {
                             c.fadeIn = c.fadeOut = 0;
                             c.fadeInCurve.reset();
                             c.fadeOutCurve.reset();
                         },
                         nullptr, nullptr, Src::visual};
    if (visual) layout_->addWidget(section("Image fades", fadeBody(Src::visual), &fadeMenu, {}, true, true));
    if (audio) {
        SectionMenu am = fadeMenu;
        am.src = Src::audio;
        layout_->addWidget(section("Audio fades", fadeBody(Src::audio), &am, {}, true, true));
    }
    // ---- Colour ----
    if (visual && visual->grade) {
        SectionMenu gm{[](Clip& c) { c.grade = ColorGrade{}; }, [](Clip& c) { c.grade.reset(); },
                       [](const Clip& c) { auto v = c.grade; return [v](Clip& t) { t.grade = v; }; }, Src::visual};
        auto* lookCombo = combo("Look", kLooks,
                                [](const Clip& c) {
                                    if (!c.grade || !c.grade->look) return 0;
                                    if (c.grade->look->rfind("lut:", 0) == 0) return (int)kLooks.size() - 1;
                                    int i = kLooks.indexOf(QString::fromStdString(*c.grade->look));
                                    return i < 0 ? 0 : i;
                                },
                                [this](Clip& c, int i) {
                                    auto& g = ensureGrade(c);
                                    if (i == 0) g.look.reset();
                                    else if (i < (int)kLooks.size() - 1) g.look = kLooks[i].toStdString();
                                    else {
                                        QString path = QFileDialog::getOpenFileName(this, "Choose a LUT", {}, "Cube LUT (*.cube)");
                                        if (!path.isEmpty()) g.look = "lut:" + path.toStdString();
                                    }
                                },
                                Src::visual);
        auto* wheels = new QWidget;
        auto* wl = new QHBoxLayout(wheels);
        wl->setContentsMargins(0, 0, 0, 0);
        wl->setSpacing(2);
        wl->addWidget(wheel("Shadows", [](const Clip& c) { return c.grade ? c.grade->shadows : WheelPoint{}; }, [](Clip& c, WheelPoint p) { ensureGrade(c).shadows = p; },
                            [](const Clip& c) { return c.grade ? c.grade->shadowsLevel : 0.0; }, [](Clip& c, double v) { ensureGrade(c).shadowsLevel = v; }));
        wl->addWidget(wheel("Midtones", [](const Clip& c) { return c.grade ? c.grade->midtones : WheelPoint{}; }, [](Clip& c, WheelPoint p) { ensureGrade(c).midtones = p; },
                            [](const Clip& c) { return c.grade ? c.grade->midtonesLevel : 0.0; }, [](Clip& c, double v) { ensureGrade(c).midtonesLevel = v; }));
        wl->addWidget(wheel("Highlights", [](const Clip& c) { return c.grade ? c.grade->highlights : WheelPoint{}; }, [](Clip& c, WheelPoint p) { ensureGrade(c).highlights = p; },
                            [](const Clip& c) { return c.grade ? c.grade->highlightsLevel : 0.0; }, [](Clip& c, double v) { ensureGrade(c).highlightsLevel = v; }));
        auto* body = column({wheels,
                             NUM("Exposure", -3, 3, 0.05, 2, "", 1, Src::visual, c.grade ? c.grade->exposure : 0.0, ensureGrade(c).exposure = v),
                             NUM("Contrast", -100, 100, 1, 0, "", 1, Src::visual, c.grade ? c.grade->contrast : 0.0, ensureGrade(c).contrast = v),
                             NUM("Saturation", -100, 100, 1, 0, "", 1, Src::visual, c.grade ? c.grade->saturation : 0.0, ensureGrade(c).saturation = v),
                             NUM("Temperature", -100, 100, 1, 0, "", 1, Src::visual, c.grade ? c.grade->temperature : 0.0, ensureGrade(c).temperature = v),
                             NUM("Tint", -100, 100, 1, 0, "", 1, Src::visual, c.grade ? c.grade->tint : 0.0, ensureGrade(c).tint = v),
                             lookCombo,
                             NUM("Look amount", 0, 100, 1, 0, " %", 100, Src::visual, c.grade ? c.grade->lookIntensity : 1.0, ensureGrade(c).lookIntensity = v)});
        layout_->addWidget(section("Color", body, &gm, [this](bool on) { applyEdit(Src::visual, [on](Clip& c) { if (c.grade) c.grade->off = !on; }); }, !visual->grade->off));
    }
    // ---- Hue / Saturation ----
    if (visual && visual->hueSaturation) {
        static int range = 0;
        SectionMenu hm{[](Clip& c) { c.hueSaturation = HueSaturation{}; }, [](Clip& c) { c.hueSaturation.reset(); },
                       [](const Clip& c) { auto v = c.hueSaturation; return [v](Clip& t) { t.hueSaturation = v; }; }, Src::visual};
        auto* rangeRow = new QWidget;
        auto* rh = new QHBoxLayout(rangeRow);
        rh->setContentsMargins(0, 0, 0, 0);
        auto* rangeBox = new QComboBox;
        rangeBox->addItems({"Master", "Reds", "Yellows", "Greens", "Cyans", "Blues", "Magentas"});
        rangeBox->setCurrentIndex(range);
        rh->addWidget(rangeBox);
        connect(rangeBox, &QComboBox::activated, this, [this](int i) {
            range = i;
            refreshValues();
        });
        auto ensureHS = [](Clip& c) -> HueSaturation& {
            if (!c.hueSaturation) c.hueSaturation = HueSaturation{};
            return *c.hueSaturation;
        };
        auto* body = column({rangeRow,
                             num({"Hue", -180, 180, 1, 0, "°", 1, [](const Clip& c) { return c.hueSaturation ? c.hueSaturation->shifts[range].hue : 0.0; },
                                  [ensureHS](Clip& c, double v) { ensureHS(c).shifts[range].hue = v; }, Src::visual}),
                             num({"Saturation", -100, 100, 1, 0, "", 1, [](const Clip& c) { return c.hueSaturation ? c.hueSaturation->shifts[range].saturation : 0.0; },
                                  [ensureHS](Clip& c, double v) { ensureHS(c).shifts[range].saturation = v; }, Src::visual}),
                             num({"Lightness", -100, 100, 1, 0, "", 1, [](const Clip& c) { return c.hueSaturation ? c.hueSaturation->shifts[range].lightness : 0.0; },
                                  [ensureHS](Clip& c, double v) { ensureHS(c).shifts[range].lightness = v; }, Src::visual})});
        layout_->addWidget(section("Hue/Saturation", body, &hm, [this](bool on) { applyEdit(Src::visual, [on](Clip& c) { if (c.hueSaturation) c.hueSaturation->on = on; }); }, visual->hueSaturation->on));
    }
    // ---- Levels ----
    if (visual && visual->levels) {
        SectionMenu lm{[](Clip& c) { c.levels = LevelsAdjust{}; }, [](Clip& c) { c.levels.reset(); },
                       [](const Clip& c) { auto v = c.levels; return [v](Clip& t) { t.levels = v; }; }, Src::visual};
        auto ensureLv = [](Clip& c) -> LevelsAdjust& {
            if (!c.levels) c.levels = LevelsAdjust{};
            return *c.levels;
        };
        auto* body = column({num({"Black", 0, 254, 1, 0, "", 1, [](const Clip& c) { return c.levels ? c.levels->black : 0.0; }, [ensureLv](Clip& c, double v) { ensureLv(c).black = v; }, Src::visual}),
                             num({"Midtones", 0.1, 9.99, 0.01, 2, "", 1, [](const Clip& c) { return c.levels ? c.levels->gamma() : 1.0; }, [ensureLv](Clip& c, double v) { ensureLv(c).midtones = v; }, Src::visual}),
                             num({"White", 1, 255, 1, 0, "", 1, [](const Clip& c) { return c.levels ? c.levels->white : 255.0; }, [ensureLv](Clip& c, double v) { ensureLv(c).white = v; }, Src::visual})});
        layout_->addWidget(section("Levels", body, &lm, [this](bool on) { applyEdit(Src::visual, [on](Clip& c) { if (c.levels) c.levels->on = on; }); }, visual->levels->on));
    }
    // ---- Mask ----
    if (visual && visual->mask) {
        SectionMenu mm2{[](Clip& c) { c.mask = ClipMask{}; }, [](Clip& c) { c.mask.reset(); },
                        [](const Clip& c) { auto v = c.mask; return [v](Clip& t) { t.mask = v; }; }, Src::visual};
        auto ensureMask = [](Clip& c) -> ClipMask& {
            if (!c.mask) c.mask = ClipMask{};
            return *c.mask;
        };
        auto* squareButton = new QPushButton("Make square");
        connect(squareButton, &QPushButton::clicked, this, [this] {
            double aspect = doc_->project().aspect();
            applyEdit(Src::visual, [aspect](Clip& c) {
                if (!c.mask) return;
                double side = std::min(c.mask->width * aspect, c.mask->height);
                c.mask->width = side / aspect;
                c.mask->height = side;
            });
        });
        auto* body = column({num({"Corners", 0, 100, 1, 0, "", 1, [](const Clip& c) { return c.mask ? c.mask->corners : 0.0; }, [ensureMask](Clip& c, double v) { ensureMask(c).corners = v; }, Src::visual}),
                             num({"Blur", 0, 100, 1, 0, "", 1, [](const Clip& c) { return c.mask ? c.mask->feather : 0.0; }, [ensureMask](Clip& c, double v) { ensureMask(c).feather = v; }, Src::visual}),
                             num({"Shadow", 0, 100, 1, 0, "", 1, [](const Clip& c) { return c.mask && c.mask->shadow ? *c.mask->shadow : 0.0; },
                                  [ensureMask](Clip& c, double v) { ensureMask(c).shadow = v > 0 ? std::optional<double>(v) : std::nullopt; }, Src::visual}),
                             num({"Position X", 0, 100, 0.5, 1, " %", 100, [](const Clip& c) { return c.mask ? c.mask->x : 0.5; }, [ensureMask](Clip& c, double v) { ensureMask(c).x = v; }, Src::visual}),
                             num({"Position Y", 0, 100, 0.5, 1, " %", 100, [](const Clip& c) { return c.mask ? c.mask->y : 0.5; }, [ensureMask](Clip& c, double v) { ensureMask(c).y = v; }, Src::visual}),
                             num({"Width", 1, 200, 0.5, 1, " %", 100, [](const Clip& c) { return c.mask ? c.mask->width : 0.6; }, [ensureMask](Clip& c, double v) { ensureMask(c).width = v; }, Src::visual}),
                             num({"Height", 1, 200, 0.5, 1, " %", 100, [](const Clip& c) { return c.mask ? c.mask->height : 0.6; }, [ensureMask](Clip& c, double v) { ensureMask(c).height = v; }, Src::visual}),
                             num({"Rotation", -180, 180, 1, 0, "°", 1, [](const Clip& c) { return c.mask ? c.mask->rotation : 0.0; }, [ensureMask](Clip& c, double v) { ensureMask(c).rotation = v; }, Src::visual}),
                             check("Invert (keep outside)", [](const Clip& c) { return c.mask && c.mask->keepOutside; }, [ensureMask](Clip& c, bool on) { ensureMask(c).keepOutside = on; }, Src::visual),
                             squareButton});
        layout_->addWidget(section("Mask", body, &mm2, [this](bool on) { applyEdit(Src::visual, [on](Clip& c) { if (c.mask) c.mask->on = on; }); }, visual->mask->on));
    }
    // ---- Green screen ----
    if (visual && visual->greenScreen) {
        SectionMenu gs{[](Clip& c) { c.greenScreen = ChromaKey{}; }, [](Clip& c) { c.greenScreen.reset(); },
                       [](const Clip& c) { auto v = c.greenScreen; return [v](Clip& t) { t.greenScreen = v; }; }, Src::visual};
        auto ensureKey = [](Clip& c) -> ChromaKey& {
            if (!c.greenScreen) c.greenScreen = ChromaKey{};
            return *c.greenScreen;
        };
        auto* body = column({combo("Key colour", {"Green", "Blue"}, [](const Clip& c) { return c.greenScreen && c.greenScreen->blue ? 1 : 0; },
                                   [ensureKey](Clip& c, int i) { ensureKey(c).blue = i == 1; }, Src::visual),
                             num({"Threshold", 0, 100, 1, 0, "", 1, [](const Clip& c) { return c.greenScreen ? c.greenScreen->threshold : 40.0; }, [ensureKey](Clip& c, double v) { ensureKey(c).threshold = v; }, Src::visual}),
                             num({"Feather", 0, 100, 1, 0, "", 1, [](const Clip& c) { return c.greenScreen ? c.greenScreen->feather : 10.0; }, [ensureKey](Clip& c, double v) { ensureKey(c).feather = v; }, Src::visual})});
        layout_->addWidget(section("Green Screen", body, &gs, [this](bool on) { applyEdit(Src::visual, [on](Clip& c) { if (c.greenScreen) c.greenScreen->on = on; }); }, visual->greenScreen->on));
    }
    // ---- Drop shadow ----
    if (visual && visual->kind != ClipKind::text) {
        SectionMenu ds{[](Clip& c) { c.dropShadow = TextShadow{}; }, [](Clip& c) { c.dropShadow.reset(); },
                       [](const Clip& c) { auto v = c.dropShadow; return [v](Clip& t) { t.dropShadow = v; }; }, Src::visual};
        auto ensureDs = [](Clip& c) -> TextShadow& {
            if (!c.dropShadow) c.dropShadow = TextShadow{};
            return *c.dropShadow;
        };
        auto* body = column({check("Enabled", [](const Clip& c) { return c.dropShadow && c.dropShadow->on; }, [ensureDs](Clip& c, bool on) { ensureDs(c).on = on; }, Src::visual),
                             num({"Opacity", 0, 100, 1, 0, " %", 100, [](const Clip& c) { return c.dropShadow ? c.dropShadow->opacity : 0.6; }, [ensureDs](Clip& c, double v) { ensureDs(c).opacity = v; }, Src::visual}),
                             num({"Blur", 0, 80, 1, 0, "", 1, [](const Clip& c) { return c.dropShadow ? c.dropShadow->blur : 14.0; }, [ensureDs](Clip& c, double v) { ensureDs(c).blur = v; }, Src::visual}),
                             num({"Distance", 0, 80, 1, 0, "", 1, [](const Clip& c) { return c.dropShadow ? c.dropShadow->distance : 5.0; }, [ensureDs](Clip& c, double v) { ensureDs(c).distance = v; }, Src::visual})});
        layout_->addWidget(section("Drop Shadow", body, &ds, {}, true, true));
    }
#undef NUM
}

}  // namespace editroom
