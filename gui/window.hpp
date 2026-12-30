#pragma once
#include "media.hpp"
#include <QWidget>
#include <QFutureWatcher>
#include <atomic>

class QPushButton;
class QLabel;
class QListWidget;
class QComboBox;
class QSpinBox;
class QCheckBox;
class QLineEdit;
class QPlainTextEdit;
class QProgressBar;

class Window : public QWidget {
public:
    Window();
    void addFiles(const QStringList& paths);
private:
    struct Job { Media media; QString state, detail; };
    QList<Job> jobs;
    QStringList pending;
    QFutureWatcher<Media> probe;
    QFutureWatcher<QString> worker;
    std::atomic_bool stop{false};
    std::atomic<double> position{0};
    int current = -1, completed = 0;
    double length = 0;
    bool scanning = false;
    QListWidget* list;
    QPushButton *add, *remove, *clear, *start, *cancel, *more;
    QLabel *status, *hint, *count;
    QPlainTextEdit* info;
    QWidget* settings;
    QComboBox *engine, *filter, *size, *speed;
    QSpinBox *targetW, *targetH, *quality, *seconds;
    QCheckBox* audio;
    QLineEdit* folder;
    QProgressBar* progress;
    void scan();
    void refresh();
    void describe();
    void updateRow(int index);
    void next();
    void closeEvent(QCloseEvent*) override;
    void dragEnterEvent(QDragEnterEvent*) override;
    void dropEvent(QDropEvent*) override;
};
