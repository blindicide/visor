#include "window.hpp"
#include "pipeline.hpp"
#include <QtWidgets>
#include <QtConcurrent/QtConcurrentRun>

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
QString convert(visor::Options opt, const QString& dir, const QString& base) {
    QTemporaryFile temp(QDir(dir).filePath(".visor-XXXXXX.mp4"));
    if (!temp.open()) return "Cannot create file in destination: " + temp.errorString();
    temp.close();
    opt.output = temp.fileName().toStdString();
    try {
        auto result = visor::run(opt);
        const QString root = QDir(dir).filePath(base+"-"+QString::fromStdString(opt.filter));
        QString path = root+".mp4";
        for (int i=2; QFile::exists(path); ++i) path = root+"-"+QString::number(i)+".mp4";
        if (!temp.rename(path)) return "Cannot save output: " + temp.errorString();
        temp.setAutoRemove(false);
        return QString("Saved: %1\n%2 frames  ·  %3 fps  ·  %4× real time  ·  %5")
            .arg(path).arg(result.scale_ms.size()).arg(result.scale_ms.size()/result.wall_seconds,0,'f',1)
            .arg(result.media_seconds/result.wall_seconds,0,'f',2).arg(QString::fromStdString(result.filter));
    } catch (const std::exception& e) { return QString::fromUtf8(e.what()); }
}
}

Window::Window() {
    setWindowTitle("Visor  •  Video converter");
    resize(1060,740);
    setAcceptDrops(true);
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
    auto* footer = new QHBoxLayout;
    auto* stats = new QVBoxLayout;
    status = label("Add videos to get started", "muted");
    stats->addWidget(status);
    stats->addWidget(progress = new QProgressBar);
    progress->setTextVisible(false);
    progress->setValue(0);
    footer->addLayout(stats,1);
    footer->addWidget(cancel = new QPushButton("Cancel batch"));
    footer->addWidget(start = new QPushButton("Convert all"));
    start->setObjectName("primary");
    root->addLayout(footer);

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
        int i = list->currentRow();
        if (i<0) return;
        jobs.removeAt(i);
        delete list->takeItem(i);
        refresh();
    });
    connect(clear,&QPushButton::clicked,this,[this]{jobs.clear(); list->clear(); refresh();});
    connect(list,&QListWidget::currentRowChanged,this,&Window::describe);
    connect(more,&QPushButton::toggled,this,&Window::describe);
    connect(&probe,&QFutureWatcher<Media>::finished,this,[this]{
        Media media = probe.result();
        jobs.push_back({media,media.error.isEmpty()?"Ready":"Unsupported",media.error});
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
        for (int i=0;i<jobs.size();++i) if (jobs[i].media.error.isEmpty()) {
            jobs[i].state="Queued"; jobs[i].detail.clear(); updateRow(i);
        }
        next();
    });
    connect(cancel,&QPushButton::clicked,this,[this]{stop=true; cancel->setEnabled(false);});
    connect(&worker,&QFutureWatcher<QString>::finished,this,[this]{
        auto& job = jobs[current];
        job.detail = worker.result();
        bool ok = job.detail.startsWith("Saved:");
        job.state = ok ? "Complete" : (stop ? "Cancelled" : "Failed");
        if (ok) ++completed;
        updateRow(current);
        next();
    });
    auto* timer = new QTimer(this);
    connect(timer,&QTimer::timeout,this,[this]{
        if (current<0) return;
        int percent = length>0 ? int(100*std::min(1.0,position.load()/length)) : 0;
        progress->setValue(percent);
        status->setText(QString("Video %1 of %2   ·   %3").arg(current+1).arg(jobs.size())
            .arg(length>0 ? QString::number(percent)+"%" : QString::number(int(position.load()))+" s"));
    });
    timer->start(150);
    engine->setCurrentIndex(1);
    engine->setCurrentIndex(0);
}

void Window::addFiles(const QStringList& paths) {
    if (current>=0) return;
    for (const auto& path : paths) {
        QFileInfo file(path);
        if (!file.isFile()) continue;
        QString full = file.absoluteFilePath();
        if (!pending.contains(full) && std::none_of(jobs.begin(),jobs.end(),[&](const Job& j){return j.media.path==full;}))
            pending.append(full);
    }
    if (!scanning && !pending.isEmpty()) scan();
}

void Window::scan() {
    scanning = !pending.isEmpty();
    refresh();
    if (scanning) {
        status->setText("Reading video metadata…");
        probe.setFuture(QtConcurrent::run(inspect,pending.takeFirst()));
    } else status->setText("Review the queue and choose a preset");
}

void Window::describe() {
    int i = list->currentRow();
    more->setText(more->isChecked()?"Summary":"Extended");
    if (i<0 || i>=jobs.size()) { info->clear(); return; }
    const auto& job = jobs.at(i);
    QString text = more->isChecked() ? job.media.extended : job.media.summary;
    if (!job.detail.isEmpty()) text = job.detail+"\n\n"+text;
    info->setPlainText(text);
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
    cancel->setEnabled(busy);
    start->setText(ready ? QString("Convert %1 video%2").arg(ready).arg(ready==1?"":"s") : "Convert videos");
    start->setEnabled(ready && valid && !busy && !scanning);
    describe();
}

void Window::updateRow(int i) {
    auto& j = jobs[i];
    list->item(i)->setText(QFileInfo(j.media.path).fileName()+"\n"+j.state+"   ·   "+j.media.summary.section('\n',0,0));
    if (list->currentRow()==i) describe();
}

void Window::next() {
    while (++current<jobs.size() && (stop || !jobs[current].media.error.isEmpty())) {
        if (jobs[current].state=="Queued") {jobs[current].state="Ready"; updateRow(current);}
    }
    if (current>=jobs.size()) {
        current=-1;
        status->setText(QString("%1   ·   %2 of %3 saved").arg(stop ? "Cancelled" : "Batch finished").arg(completed).arg(jobs.size()));
        progress->setValue(stop?0:100);
        refresh();
        return;
    }
    auto& j = jobs[current];
    j.state="Converting";
    updateRow(current);
    list->setCurrentRow(current);
    position=0;
    progress->setValue(0);
    length=j.media.seconds;
    if (seconds->value() && (!length || seconds->value()<length)) length=seconds->value();
    refresh();
    visor::Options opt;
    opt.input=j.media.path.toStdString();
    opt.width=targetW->value(); opt.height=targetH->value();
    opt.filter=filter->currentData().toString().toStdString();
    opt.speed=speed->currentText().toStdString();
    opt.seconds=seconds->value(); opt.crf=quality->value(); opt.copy_audio=audio->isChecked();
    opt.progress=[this](double s){position=s; return !stop;};
    QFileInfo file(j.media.path);
    auto dir = folder->text().isEmpty() ? file.absolutePath() : folder->text();
    worker.setFuture(QtConcurrent::run(convert,opt,dir,file.completeBaseName()));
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
