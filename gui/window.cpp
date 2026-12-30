#include "window.hpp"
#include "pipeline.hpp"
#include <QtWidgets>
#include <QtConcurrent/QtConcurrentRun>
#include <algorithm>
#include <cmath>
#include <numeric>
#include <vector>

using Metrics = analytics::Metrics;

namespace {
QLabel* label(const QString& text, const char* role = "") {
    auto* l = new QLabel(text);
    l->setTextFormat(Qt::PlainText);
    l->setObjectName(role);
    return l;
}
QSpinBox* number(int lo,int hi,int value) {
    auto* s = new QSpinBox;
    s->setRange(lo,hi);
    s->setValue(value);
    return s;
}
QPalette darkPalette() {
    QPalette p;
    p.setColor(QPalette::Window, QColor("#10141c"));
    p.setColor(QPalette::WindowText, QColor("#e6edf7"));
    p.setColor(QPalette::Base, QColor("#182332"));
    p.setColor(QPalette::AlternateBase, QColor("#1f2b3d"));
    p.setColor(QPalette::Text, QColor("#e6edf7"));
    p.setColor(QPalette::Button, QColor("#242f40"));
    p.setColor(QPalette::ButtonText, QColor("#e6edf7"));
    p.setColor(QPalette::Highlight, QColor("#235963"));
    p.setColor(QPalette::HighlightedText, QColor("#ffffff"));
    p.setColor(QPalette::ToolTipBase, QColor("#263345"));
    p.setColor(QPalette::ToolTipText, QColor("#ffffff"));
    p.setColor(QPalette::Disabled, QPalette::WindowText, QColor("#8999af"));
    p.setColor(QPalette::Disabled, QPalette::Text, QColor("#8999af"));
    p.setColor(QPalette::Disabled, QPalette::ButtonText, QColor("#8999af"));
    return p;
}
void styleCombo(QComboBox* combo) {
    combo->setPalette(darkPalette());
    QAbstractItemView* view = combo->view();
    if (!view) return;
    view->setPalette(darkPalette());
    view->viewport()->setPalette(darkPalette());
    view->setAutoFillBackground(true);
    view->viewport()->setAutoFillBackground(true);
}
QString clockTime(double seconds) {
    if (!(seconds >= 0) || !std::isfinite(seconds)) return "—";
    long long total = std::llround(seconds);
    const long long h = total / 3600;
    const long long m = (total / 60) % 60;
    const long long s = total % 60;
    if (h > 0)
        return QString("%1:%2:%3").arg(h).arg(m,2,10,QChar('0')).arg(s,2,10,QChar('0'));
    return QString("%1:%2").arg(m,2,10,QChar('0')).arg(s,2,10,QChar('0'));
}
QString valueOrDash(bool available, double value, int precision = 1) {
    return available ? QString::number(value, 'f', precision) : QStringLiteral("—");
}
QString filenameFor(const QString& path) {
    return QFileInfo(path).fileName();
}
struct LiveSnapshot {
    bool active = false;
    bool finalizing = false;
    int64_t frames = 0;
    double media_seconds = 0;
    double wall_seconds = 0;
    double scale_ms_total = 0;
    QString filter;
    std::deque<analytics::Sample> samples;
};
LiveSnapshot snapshotLive(const std::shared_ptr<LiveState>& live) {
    LiveSnapshot s;
    std::lock_guard<std::mutex> lock(live->mutex);
    s.active = live->active;
    s.finalizing = live->finalizing;
    s.frames = live->frames;
    s.media_seconds = live->media_seconds;
    s.wall_seconds = live->wall_seconds;
    s.scale_ms_total = live->scale_ms_total;
    s.filter = live->filter;
    s.samples = live->samples;
    return s;
}
QString convert(visor::Options opt, const QString& dir, const QString& base,
                std::shared_ptr<LiveState> state, std::atomic_bool* stop) {
    QTemporaryFile temp(QDir(dir).filePath(".visor-XXXXXX.mp4"));
    auto finish = [&](bool saved, const QString& message, const JobResult& result) {
        std::lock_guard<std::mutex> lock(state->mutex);
        state->active = false;
        state->finalizing = false;
        state->saved = saved;
        state->message = message;
        state->result = result;
        return message;
    };
    if (!temp.open()) {
        JobResult none;
        return finish(false, "Cannot create file in destination: " + temp.errorString(), none);
    }
    temp.close();
    opt.output = temp.fileName().toStdString();
    opt.progress = [state, stop](const visor::Progress& p) {
        std::lock_guard<std::mutex> lock(state->mutex);
        state->active = true;
        state->finalizing = p.finalizing;
        state->frames = p.frames;
        state->media_seconds = p.media_seconds;
        state->wall_seconds = p.wall_seconds;
        state->scale_ms_total = p.scale_ms_total;
        if (!p.filter.empty()) state->filter = QString::fromStdString(p.filter);
        if (!p.finalizing) {
            state->samples.push_back({p.wall_seconds, p.frames, p.media_seconds});
            while (state->samples.size() > 2 &&
                   p.wall_seconds - state->samples.front().wall_seconds > analytics::kRollingWindow * 2.0)
                state->samples.pop_front();
        }
        return !stop->load();
    };
    try {
        auto result = visor::run(opt);
        {
            std::lock_guard<std::mutex> lock(state->mutex);
            state->active = true;
            state->finalizing = true;
        }
        JobResult jr;
        jr.available = true;
        jr.saved = false;
        jr.frames = static_cast<int64_t>(result.scale_ms.size());
        jr.media_seconds = result.media_seconds;
        jr.wall_seconds = result.wall_seconds;
        jr.filter = QString::fromStdString(result.filter);
        if (!result.scale_ms.empty()) {
            std::vector<double> times = result.scale_ms;
            jr.scale_mean_ms = std::accumulate(times.begin(), times.end(), 0.0) / times.size();
            std::sort(times.begin(), times.end());
            size_t p95 = std::min(times.size() - 1, size_t(std::ceil(.95 * times.size())) - 1);
            jr.scale_p95_ms = times[p95];
        }
        const QString root = QDir(dir).filePath(base+"-"+QString::fromStdString(opt.filter));
        QString path = root+".mp4";
        for (int i=2; QFile::exists(path); ++i) path = root+"-"+QString::number(i)+".mp4";
        if (!temp.rename(path)) {
            return finish(false, "Cannot save output: " + temp.errorString(), jr);
        }
        temp.setAutoRemove(false);
        jr.saved = true;
        QString message = QString("Saved: %1\n%2 frames  ·  %3 fps  ·  %4× real time  ·  %5")
            .arg(path).arg(result.scale_ms.size())
            .arg(result.scale_ms.size()/result.wall_seconds,0,'f',1)
            .arg(result.media_seconds/result.wall_seconds,0,'f',2)
            .arg(QString::fromStdString(result.filter));
        return finish(true, message, jr);
    } catch (const std::exception& e) {
        JobResult none;
        return finish(false, QString::fromUtf8(e.what()), none);
    }
}
}

Window::Window() {
    setWindowTitle("Visor  •  Video converter");
    resize(1060,740);
    setAcceptDrops(true);
    setPalette(darkPalette());
    if (qApp) qApp->setPalette(darkPalette());
    QFile style(":/gui/theme.qss");
    if (style.open(QFile::ReadOnly)) setStyleSheet(style.readAll());
    auto* root = new QVBoxLayout(this);
    root->setContentsMargins(24,18,24,20);
    root->setSpacing(15);
    auto* header = new QHBoxLayout;
    auto* logo = label("");
    logo->setPixmap(windowIcon().pixmap(38,38));
    header->addWidget(logo);
    header->addWidget(label("Visor", "title"));
    header->addSpacing(10);
    header->addWidget(label("Video converter", "muted"));
    header->addStretch();
    header->addWidget(add = new QPushButton("＋  Add videos"));
    add->setShortcut(QKeySequence::Open);
    root->addLayout(header);

    auto* body = new QHBoxLayout;
    root->addLayout(body,1);
    body->setSpacing(16);
    auto* left = new QVBoxLayout;
    body->addLayout(left, 3);
    auto* tools = new QHBoxLayout;
    tools->addWidget(count = label("", "section"));
    tools->addStretch();
    tools->addWidget(remove = new QPushButton("Remove"));
    tools->addWidget(clear = new QPushButton("Clear"));
    left->addLayout(tools);
    list = new QListWidget;
    list->setIconSize(QSize(96,54));
    list->setTextElideMode(Qt::ElideMiddle);
    list->setHorizontalScrollBarPolicy(Qt::ScrollBarAlwaysOff);
    list->setAcceptDrops(false);
    list->viewport()->setAcceptDrops(false);
    auto* empty = new QVBoxLayout(list->viewport());
    auto* prompt = label("Drop videos here\nor choose Add videos to begin", "muted");
    prompt->setAlignment(Qt::AlignCenter);
    prompt->setAttribute(Qt::WA_TransparentForMouseEvents);
    empty->addWidget(prompt);
    connect(list->model(),&QAbstractItemModel::rowsInserted,this,[prompt]{prompt->hide();});
    connect(list->model(),&QAbstractItemModel::rowsRemoved,this,[this,prompt]{prompt->setVisible(!list->count());});
    connect(list->model(),&QAbstractItemModel::modelReset,prompt,&QLabel::show);
    left->addWidget(list,3);
    auto* inspector = new QHBoxLayout;
    inspector->addWidget(label("Source analytics", "section"));
    inspector->addStretch();
    inspector->addWidget(more = new QPushButton("Extended"));
    more->setCheckable(true);
    left->addLayout(inspector);
    info = new QPlainTextEdit;
    info->setReadOnly(true);
    info->setPlaceholderText("Select a video to inspect its streams and timing.");
    info->setMinimumHeight(120);
    left->addWidget(info,2);

    settings = new QFrame;
    settings->setObjectName("panel");
    body->addWidget(settings,2);
    auto* form = new QVBoxLayout(settings);
    form->setContentsMargins(18,16,18,16);
    form->setSpacing(9);
    form->addWidget(label("Conversion preset", "section"));
    engine = new QComboBox;
    engine->addItems({"Visor  /  Adaptive", "FFmpeg  /  Standard"});
    form->addWidget(engine);
    filter = new QComboBox;
    form->addWidget(filter);
    hint = label("", "muted");
    hint->setWordWrap(true);
    form->addWidget(hint);
    form->addSpacing(3);
    form->addWidget(label("Output settings", "section"));
    auto* fields = new QFormLayout;
    fields->setFieldGrowthPolicy(QFormLayout::AllNonFixedFieldsGrow);
    fields->setVerticalSpacing(8);
    size = new QComboBox;
    size->addItems({"3840 × 2160   /   4K", "2560 × 1440   /   QHD", "1920 × 1080   /   Full HD",
                    "1280 × 720   /   HD", "854 × 480   /   SD", "640 × 360", "Custom"});
    size->setCurrentIndex(2);
    fields->addRow("Resolution",size);
    auto* custom = new QWidget;
    auto* dims = new QHBoxLayout(custom);
    dims->setContentsMargins(0,0,0,0);
    dims->addWidget(targetW = number(2,8192,1920));
    dims->addWidget(label("×"));
    dims->addWidget(targetH = number(2,8192,1080));
    targetW->setSingleStep(2);
    targetH->setSingleStep(2);
    form->addLayout(fields);
    form->addWidget(custom);
    custom->hide();
    auto* encoding = new QFormLayout;
    encoding->setFieldGrowthPolicy(QFormLayout::AllNonFixedFieldsGrow);
    encoding->setVerticalSpacing(8);
    quality = number(1,51,18);
    quality->setToolTip("Lower CRF increases quality and file size.");
    encoding->addRow("Quality (CRF)", quality);
    speed = new QComboBox;
    speed->addItems({"ultrafast","veryfast","fast","medium","slow"});
    speed->setCurrentIndex(1);
    encoding->addRow("Encoder speed",speed);
    seconds = number(0,86400,0);
    seconds->setSpecialValueText("Full video");
    seconds->setSuffix(" s from start");
    encoding->addRow("Duration",seconds);
    form->addLayout(encoding);
    audio = new QCheckBox("Copy primary audio track");
    audio->setChecked(true);
    form->addWidget(audio);
    form->addWidget(label("MP4  /  H.264   ·   Original cadence\nExtra tracks and subtitles are omitted.","muted"));
    form->addStretch();
    form->addWidget(label("Save to", "section"));
    auto* output = new QHBoxLayout;
    output->addWidget(folder = new QLineEdit);
    folder->setPlaceholderText("Beside each original");
    folder->setClearButtonEnabled(true);
    auto* browse = new QPushButton("Browse…");
    output->addWidget(browse);
    form->addLayout(output);
    for (auto* combo : {engine, filter, size, speed}) styleCombo(combo);

    auto* footerPanel = new QFrame;
    footerPanel->setObjectName("footer");
    auto* footerLayout = new QHBoxLayout(footerPanel);
    footerLayout->setContentsMargins(14,10,14,10);
    footerLayout->setSpacing(12);
    auto* stats = new QVBoxLayout;
    stats->setSpacing(5);
    auto* titleRow = new QHBoxLayout;
    progressTitle = label("Add videos to get started", "footerTitle");
    progressTitle->setSizePolicy(QSizePolicy::Ignored, QSizePolicy::Preferred);
    titleRow->addWidget(progressTitle, 1);
    progressPercent = label("", "footerPercent");
    progressPercent->setAlignment(Qt::AlignRight | Qt::AlignVCenter);
    progressPercent->setMinimumWidth(48);
    titleRow->addWidget(progressPercent);
    stats->addLayout(titleRow);
    progressFile = label("", "footerFile");
    progressFile->setSizePolicy(QSizePolicy::Ignored, QSizePolicy::Preferred);
    progressFile->setMinimumWidth(0);
    stats->addWidget(progressFile);
    progress = new QProgressBar;
    progress->setObjectName("progressBar");
    progress->setTextVisible(false);
    progress->setRange(0,100);
    progress->setValue(0);
    progress->setMinimumHeight(12);
    progress->setMaximumHeight(14);
    stats->addWidget(progress);
    progressDetail = label("", "footerDetail");
    progressDetail->setWordWrap(true);
    progressDetail->setSizePolicy(QSizePolicy::Ignored, QSizePolicy::Preferred);
    stats->addWidget(progressDetail);
    batchCount = label("", "batchCount");
    batchCount->setWordWrap(true);
    batchCount->setSizePolicy(QSizePolicy::Ignored, QSizePolicy::Preferred);
    stats->addWidget(batchCount);
    footerLayout->addLayout(stats,1);
    auto* actions = new QVBoxLayout;
    actions->setSpacing(8);
    actions->addStretch();
    actions->addWidget(cancel = new QPushButton("Cancel batch"));
    actions->addWidget(start = new QPushButton("Convert all"));
    start->setObjectName("primary");
    footerLayout->addLayout(actions);
    root->addWidget(footerPanel);

    connect(engine,&QComboBox::currentIndexChanged,this,[this](int index){
        filter->clear();
        if (!index) {
            filter->addItem("Automatic CPU acceleration", "visor");
            filter->addItem("Scalar reference", "visor-scalar");
        } else {
            filter->addItem("Automatic", "auto");
            filter->addItem("Lanczos", "lanczos");
            filter->addItem("Bicubic", "bicubic");
            filter->addItem("Area averaging", "area");
        }
        refresh();
    });
    connect(size,&QComboBox::currentIndexChanged,this,[this,custom](int i){
        custom->setVisible(i==6);
        if (i<6) {
            const QSize sizes[]={{3840,2160},{2560,1440},{1920,1080},{1280,720},{854,480},{640,360}};
            targetW->setValue(sizes[i].width());
            targetH->setValue(sizes[i].height());
        }
        refresh();
    });
    for (auto* dim : {targetW,targetH}) connect(dim,&QSpinBox::valueChanged,this,&Window::refresh);
    connect(browse,&QPushButton::clicked,this,[this]{
        auto path = QFileDialog::getExistingDirectory(this,"Choose output folder",folder->text());
        if (!path.isEmpty()) folder->setText(path);
    });
    connect(add,&QPushButton::clicked,this,[this]{
        addFiles(QFileDialog::getOpenFileNames(this,"Add videos",{},"Videos (*.mp4 *.mkv *.mov *.avi *.webm *.m4v *.ts *.mpg *.mpeg);;All files (*)"));
    });
    connect(remove,&QPushButton::clicked,this,[this]{
        if (current>=0) return;
        int i = list->currentRow();
        if (i<0) return;
        jobs.removeAt(i);
        delete list->takeItem(i);
        progressTitle->setProperty("batchDone", false);
        refresh();
        updateProgressUi();
    });
    connect(clear,&QPushButton::clicked,this,[this]{
        if (current>=0) return;
        progressTitle->setProperty("batchDone", false);
        jobs.clear(); list->clear(); refresh(); updateProgressUi();
    });
    connect(list,&QListWidget::currentRowChanged,this,&Window::describe);
    connect(more,&QPushButton::toggled,this,&Window::describe);
    connect(&probe,&QFutureWatcher<Media>::finished,this,[this]{
        Media media = probe.result();
        jobs.push_back({media,media.error.isEmpty()?"Ready":"Skipped",media.error,{}});
        auto* item = new QListWidgetItem(QIcon(QPixmap::fromImage(media.thumbnail)),"",list);
        item->setToolTip(media.path);
        updateRow(jobs.size()-1);
        if (list->currentRow()<0) list->setCurrentRow(0);
        scan();
    });
    connect(start,&QPushButton::clicked,this,[this]{
        if (!folder->text().isEmpty() && !QFileInfo(folder->text()).isDir()) {
            QMessageBox::warning(this,"Save to","Select an existing folder."); return;
        }
        completed = 0;
        stop = false;
        progressTitle->setProperty("batchDone", false);
        for (int i=0;i<jobs.size();++i) {
            if (jobs[i].media.error.isEmpty()) {
                jobs[i].state="Queued"; jobs[i].detail.clear(); jobs[i].result={}; updateRow(i);
            } else {
                jobs[i].state="Skipped"; jobs[i].detail=jobs[i].media.error; updateRow(i);
            }
        }
        next();
    });
    connect(cancel,&QPushButton::clicked,this,[this]{stop=true; cancel->setEnabled(false); updateProgressUi();});
    connect(&worker,&QFutureWatcher<QString>::finished,this,[this]{
        auto& job = jobs[current];
        QString message;
        JobResult result;
        bool saved = false;
        {
            std::lock_guard<std::mutex> lock(live->mutex);
            message = live->message;
            saved = live->saved;
            result = live->result;
            live->active = false;
            live->finalizing = false;
        }
        job.detail = message;
        job.result = result;
        bool ok = saved && message.startsWith("Saved:");
        if (ok) { job.state = "Complete"; ++completed; }
        else if (stop.load()) job.state = "Cancelled";
        else job.state = "Failed";
        updateRow(current);
        next();
    });
    auto* timer = new QTimer(this);
    connect(timer,&QTimer::timeout,this,[this]{
        updateProgressUi();
        if (current>=0) describe(true);
    });
    timer->start(150);
    engine->setCurrentIndex(1);
    engine->setCurrentIndex(0);
    refresh();
    updateProgressUi();
}

void Window::addFiles(const QStringList& paths) {
    if (current>=0) return;
    bool added = false;
    for (const auto& path : paths) {
        QFileInfo file(path);
        if (!file.isFile()) continue;
        QString full = file.absoluteFilePath();
        if (!pending.contains(full) && std::none_of(jobs.begin(),jobs.end(),[&](const Job& j){return j.media.path==full;})) {
            pending.append(full);
            added = true;
        }
    }
    if (added) {
        // New work after a finished batch resets the footer summary.
        if (current<0) progressTitle->setProperty("batchDone", false);
    }
    if (!scanning && !pending.isEmpty()) scan();
}

void Window::scan() {
    scanning = !pending.isEmpty();
    refresh();
    if (scanning) {
        probe.setFuture(QtConcurrent::run(inspect,pending.takeFirst()));
    }
    updateProgressUi();
}

QString Window::batchSummary() const {
    if (current<0 && jobs.isEmpty()) return "Batch  ·  0 videos";
    int saved=0, failed=0, skipped=0, cancelled=0, remaining=0;
    for (const auto& j : jobs) {
        if (j.state=="Complete") ++saved;
        else if (j.state=="Failed") ++failed;
        else if (j.state=="Skipped") ++skipped;
        else if (j.state=="Cancelled") ++cancelled;
        else ++remaining;
    }
    QStringList parts;
    if (current>=0) parts << QString("File %1 of %2").arg(current+1).arg(jobs.size());
    else parts << "Batch";
    parts << QString("%1 saved").arg(saved);
    parts << QString("%1 failed").arg(failed);
    if (skipped) parts << QString("%1 skipped").arg(skipped);
    if (cancelled) parts << QString("%1 cancelled").arg(cancelled);
    if (remaining && current>=0) parts << QString("%1 remaining").arg(remaining);
    return parts.join("  ·  ");
}

void Window::describe(bool keepScroll) {
    int i = list->currentRow();
    more->setText(more->isChecked()?"Summary":"Extended");
    QString text;
    if (i>=0 && i<jobs.size()) {
        const auto& job = jobs.at(i);
        text = more->isChecked() ? job.media.extended : job.media.summary;
        if (!job.detail.isEmpty()) text = job.detail+"\n\n"+text;
        if (more->isChecked() && job.result.available) {
            const auto& r = job.result;
            QString finalLine = QString("\n\nFinal result  ·  %1 frames  ·  elapsed %2  ·  %3 fps  ·  %4× real time  ·  %5")
                .arg(r.frames).arg(clockTime(r.wall_seconds))
                .arg(r.wall_seconds>0 ? QString::number(r.frames/r.wall_seconds,'f',1) : "—")
                .arg(r.wall_seconds>0 ? QString::number(r.media_seconds/r.wall_seconds,'f',2) : "—")
                .arg(r.filter.isEmpty() ? "—" : r.filter);
            if (r.frames > 0)
                finalLine += QString("  ·  scale mean %1 ms  ·  p95 %2 ms")
                    .arg(r.scale_mean_ms,0,'f',2).arg(r.scale_p95_ms,0,'f',2);
            text += finalLine;
        }
    }
    if (current>=0 && current<jobs.size()) {
        LiveSnapshot snap = snapshotLive(live);
        const auto& activeJob = jobs.at(current);
        const QString activeName = filenameFor(activeJob.media.path);
        Metrics m = analytics::compute(snap.samples, snap.frames, snap.media_seconds,
            snap.wall_seconds, length, snap.scale_ms_total);
        if (!text.isEmpty()) text += "\n\n";
        text += QString("Conversion analytics  ·  active file: %1").arg(activeName);
        if (snap.finalizing) text += "  ·  finalizing";
        if (more->isChecked()) {
            text += QString("\nAvg FPS (processing): %1  ·  Avg speed: %2× real time")
                .arg(valueOrDash(m.has_avg_fps, m.avg_fps, 1))
                .arg(valueOrDash(m.has_avg_speed, m.avg_speed, 2));
            text += QString("\nRolling FPS (processing): %1  ·  Rolling speed: %2× real time")
                .arg(valueOrDash(m.has_rolling_fps, m.rolling_fps, 1))
                .arg(valueOrDash(m.has_rolling_speed, m.rolling_speed, 2));
            text += QString("\nProcessed frames: %1  ·  Processed media: %2%3")
                .arg(m.frames).arg(clockTime(m.media_seconds))
                .arg(length>0 ? " / "+clockTime(length) : "");
            text += QString("\nElapsed: %1  ·  ETA: %2")
                .arg(clockTime(m.elapsed))
                .arg(m.has_eta ? clockTime(m.eta_seconds) : "—");
            text += QString("\nActive filter/backend: %1")
                .arg(snap.filter.isEmpty() ? QStringLiteral("—") : snap.filter);
            text += QString("\nScaling time: %1")
                .arg(m.has_scale ? QString("%1 ms/frame avg  ·  total %2 s")
                    .arg(m.scale_mean_ms,0,'f',2).arg(snap.scale_ms_total/1000.0,0,'f',2)
                    : QStringLiteral("—"));
        } else {
            text += QString("\nAvg FPS (processing): %1  ·  Avg speed: %2× real time")
                .arg(valueOrDash(m.has_avg_fps, m.avg_fps, 1))
                .arg(valueOrDash(m.has_avg_speed, m.avg_speed, 2));
            text += QString("\nElapsed: %1  ·  ETA: %2")
                .arg(clockTime(m.elapsed))
                .arg(m.has_eta ? clockTime(m.eta_seconds) : "—");
        }
    }
    if (text != info->toPlainText()) {
        const int scroll = info->verticalScrollBar()->value();
        info->setPlainText(text);
        if (keepScroll) info->verticalScrollBar()->setValue(scroll);
    }
}

void Window::refresh() {
    bool busy = current>=0;
    bool valid = targetW->value()%2==0 && targetH->value()%2==0;
    bool shrink = false;
    int ready = 0;
    for (const auto& j : std::as_const(jobs)) if (j.media.error.isEmpty()) {
        ++ready;
        shrink |= j.media.width>targetW->value() || j.media.height>targetH->value();
    }
    QString help = engine->currentIndex() ? "Automatic uses area for reductions and bicubic otherwise." :
        "Enhance detail and limit halos. For upscaling only.";
    if (!valid) help = "Width and height must be even.";
    else if (!engine->currentIndex() && shrink) {
        valid = false;
        help = "Target is smaller than a source. Select FFmpeg or increase resolution.";
    }
    hint->setText(help);
    hint->setStyleSheet(valid ? "" : "color:#ffbc83");
    count->setText(QString("Video queue  ·  %1").arg(jobs.size()));
    settings->setEnabled(!busy);
    add->setEnabled(!busy && !scanning);
    remove->setEnabled(!busy && !jobs.isEmpty());
    clear->setEnabled(!busy && !jobs.isEmpty());
    cancel->setVisible(busy);
    cancel->setEnabled(busy && !stop.load());
    start->setText(ready ? QString("Convert %1 video%2").arg(ready).arg(ready==1?"":"s") : "Convert videos");
    start->setEnabled(ready && valid && !busy && !scanning);
    describe();
}

void Window::updateRow(int i) {
    if (i<0 || i>=jobs.size() || !list->item(i)) return;
    auto& j = jobs[i];
    list->item(i)->setText(QFileInfo(j.media.path).fileName()+"\n"+j.state+"   ·   "+j.media.summary.section('\n',0,0));
    if (list->currentRow()==i) describe();
}

void Window::resetLive() {
    live = std::make_shared<LiveState>();
}

void Window::updateProgressUi() {
    batchCount->setText(batchSummary());
    if (current<0 || current>=jobs.size()) {
        if (progressTitle->property("batchDone").toBool()) {
            progressPercent->setText(progressPercent->text());
            return;
        }
        progressFile->setText("");
        progressPercent->setText("");
        progress->setRange(0,100);
        progress->setValue(0);
        if (scanning) {
            progressTitle->setText("Reading video metadata…");
            progressDetail->setText("Inspecting queued videos");
        } else if (jobs.isEmpty()) {
            progressTitle->setText("Add videos to get started");
            progressDetail->setText("Queue local videos to convert.");
        } else {
            progressTitle->setText("Ready to convert");
            progressDetail->setText("Review the queue and choose settings.");
        }
        return;
    }
    LiveSnapshot snap = snapshotLive(live);
    auto& job = jobs[current];
    if (snap.finalizing && job.state=="Converting") {
        job.state = "Finalizing";
        updateRow(current);
    }
    bool finalizing = snap.finalizing || job.state=="Finalizing";
    progressTitle->setText(finalizing ? "Finalizing" : "Converting");
    const QString name = filenameFor(job.media.path);
    progressFile->setText(progressFile->fontMetrics().elidedText(name, Qt::ElideMiddle, std::max(80, progressFile->width())));
    progressFile->setToolTip(job.media.path);
    Metrics m = analytics::compute(snap.samples, snap.frames, snap.media_seconds,
        snap.wall_seconds, length, snap.scale_ms_total);
    int percent = -1;
    if (length>0) {
        percent = int(std::min(100.0, std::max(0.0, 100.0*m.media_seconds/length)));
        progress->setRange(0,100);
        progress->setValue(percent);
        progressPercent->setText(QString::number(percent)+"%");
        QString detail = QString("%1 / %2  ·  ETA %3")
            .arg(clockTime(m.media_seconds)).arg(clockTime(length))
            .arg(m.has_eta ? clockTime(m.eta_seconds) : QStringLiteral("—"));
        if (finalizing) detail += "  ·  draining and saving";
        progressDetail->setText(detail);
    } else {
        progress->setRange(0,0);
        progressPercent->setText("—");
        QString detail = QString("%1 processed  ·  ETA %2")
            .arg(clockTime(m.media_seconds)).arg(m.has_eta ? clockTime(m.eta_seconds) : QStringLiteral("—"));
        if (finalizing) detail += "  ·  draining and saving";
        progressDetail->setText(detail);
    }
}

void Window::next() {
    int i = current + 1;
    while (i < jobs.size()) {
        if (jobs[i].state=="Queued") {
            if (stop.load()) {
                jobs[i].state="Cancelled";
                jobs[i].detail="Not started";
                updateRow(i);
                ++i;
                continue;
            }
            break;
        }
        ++i;
    }
    if (i >= jobs.size()) { finishBatch(); return; }
    current = i;
    auto& j = jobs[current];
    j.state="Converting";
    j.detail.clear();
    j.result = {};
    updateRow(current);
    if (list->currentRow()!=current) list->setCurrentRow(current);
    resetLive();
    length = j.media.seconds > 0 ? j.media.seconds : 0;
    if (seconds->value() && (length<=0 || seconds->value()<length)) length = seconds->value();
    refresh();
    visor::Options opt;
    opt.input=j.media.path.toStdString();
    opt.width=targetW->value(); opt.height=targetH->value();
    opt.filter=filter->currentData().toString().toStdString();
    opt.speed=speed->currentText().toStdString();
    opt.seconds=seconds->value(); opt.crf=quality->value(); opt.copy_audio=audio->isChecked();
    auto state = live;
    std::atomic_bool* stopPtr = &stop;
    QFileInfo file(j.media.path);
    auto dir = folder->text().isEmpty() ? file.absolutePath() : folder->text();
    worker.setFuture(QtConcurrent::run(convert,opt,dir,file.completeBaseName(),state,stopPtr));
    updateProgressUi();
}

void Window::finishBatch() {
    current = -1;
    int saved=0, failed=0, skipped=0, cancelled=0;
    for (const auto& j : jobs) {
        if (j.state=="Complete") ++saved;
        else if (j.state=="Failed") ++failed;
        else if (j.state=="Skipped") ++skipped;
        else if (j.state=="Cancelled") ++cancelled;
    }
    progressTitle->setProperty("batchDone", true);
    progressFile->setText("");
    progress->setRange(0,100);
    if (stop.load() || cancelled > 0) {
        progress->setValue(0);
        progressPercent->setText("—");
        progressTitle->setText(saved > 0 ? "Batch cancelled  ·  completed outputs kept" : "Batch cancelled");
        progressDetail->setText(QString("%1 of %2 saved before cancellation").arg(saved).arg(jobs.size()));
    } else if (failed > 0) {
        progress->setValue(0);
        progressPercent->setText("—");
        progressTitle->setText("Batch finished with errors");
        progressDetail->setText(QString("%1 saved  ·  %2 failed  ·  review the queue").arg(saved).arg(failed));
    } else if (saved == 0 && skipped > 0) {
        progress->setValue(0);
        progressPercent->setText("—");
        progressTitle->setText("No videos converted");
        progressDetail->setText(QString("%1 skipped unsupported input%2").arg(skipped).arg(skipped==1?"":"s"));
    } else {
        progress->setValue(100);
        progressPercent->setText("100%");
        progressTitle->setText("Batch finished");
        if (skipped > 0)
            progressDetail->setText(QString("%1 saved  ·  %2 skipped unsupported input%3")
                .arg(saved).arg(skipped).arg(skipped==1?"":"s"));
        else
            progressDetail->setText(QString("%1 video%2 saved").arg(saved).arg(saved==1?"":"s"));
    }
    batchCount->setText(batchSummary());
    refresh();
}

void Window::closeEvent(QCloseEvent* e) {
    if (current>=0) {
        if (QMessageBox::question(this,"Exit Visor","Cancel the batch and exit?")!=QMessageBox::Yes) {
            e->ignore(); return;
        }
        stop=true;
        worker.waitForFinished();
    }
    e->accept();
}
void Window::dragEnterEvent(QDragEnterEvent* e) {
    if (current<0 && !scanning && e->mimeData()->hasUrls()) e->acceptProposedAction();
}
void Window::dropEvent(QDropEvent* e) {
    QStringList paths;
    for (const auto& url : e->mimeData()->urls()) if (url.isLocalFile()) paths.append(url.toLocalFile());
    addFiles(paths);
    e->acceptProposedAction();
}
