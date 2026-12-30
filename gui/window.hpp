#pragma once
#include "analytics.hpp"
#include "media.hpp"
#include <QWidget>
#include <QFutureWatcher>
#include <atomic>
#include <deque>
#include <memory>
#include <mutex>

class QPushButton;
class QLabel;
class QListWidget;
class QComboBox;
class QSpinBox;
class QCheckBox;
class QLineEdit;
class QPlainTextEdit;
class QProgressBar;

struct JobResult {
    bool available = false;
    bool saved = false;
    int64_t frames = 0;
    double media_seconds = 0;
    double wall_seconds = 0;
    double scale_mean_ms = 0;
    double scale_p95_ms = 0;
    QString filter;
};

// Shared between the conversion worker and the UI timer. Every field is
// protected so the UI always sees one consistent progress snapshot.
struct LiveState {
    std::mutex mutex;
    bool active = false;
    bool finalizing = false;
    int64_t frames = 0;
    double media_seconds = 0;
    double wall_seconds = 0;
    double scale_ms_total = 0;
    QString filter;
    std::deque<analytics::Sample> samples;
    bool saved = false;
    QString message;
    JobResult result;
};

class Window : public QWidget {
public:
    Window();
    void addFiles(const QStringList& paths);
private:
    struct Job { Media media; QString state, detail; JobResult result; };
    QList<Job> jobs;
    QStringList pending;
    QFutureWatcher<Media> probe;
    QFutureWatcher<QString> worker;
    std::atomic_bool stop{false};
    std::shared_ptr<LiveState> live = std::make_shared<LiveState>();
    int current = -1, completed = 0;
    double length = 0;
    bool scanning = false;
    QListWidget* list;
    QPushButton *add, *remove, *clear, *start, *cancel, *more;
    QLabel *status, *hint, *count;
    QLabel *progressTitle, *progressFile, *progressPercent, *progressDetail, *batchCount;
    QPlainTextEdit* info;
    QWidget* settings;
    QComboBox *engine, *filter, *size, *speed;
    QSpinBox *targetW, *targetH, *quality, *seconds;
    QCheckBox* audio;
    QLineEdit* folder;
    QProgressBar* progress;
    void scan();
    void refresh();
    void describe(bool keepScroll = false);
    void updateRow(int index);
    void updateProgressUi();
    QString batchSummary() const;
    void next();
    void finishBatch();
    void resetLive();
    void closeEvent(QCloseEvent*) override;
    void dragEnterEvent(QDragEnterEvent*) override;
    void dropEvent(QDropEvent*) override;
};
