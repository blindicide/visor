#include "../gui/window.hpp"
#include <QtWidgets>
#include <cmath>
#include <functional>

namespace {
bool waitFor(const std::function<bool()>& condition, int timeoutMs = 20000) {
    QDeadlineTimer deadline(timeoutMs);
    while (!condition()) {
        if (deadline.hasExpired()) return false;
        QCoreApplication::processEvents(QEventLoop::AllEvents, 20);
        QThread::msleep(2);
    }
    return true;
}
QString labelText(Window& w, const char* name) {
    auto* l = w.findChild<QLabel*>(name);
    return l ? l->text() : QString();
}
double channel(double v) {
    return v <= 0.04045 ? v / 12.92 : std::pow((v + 0.055) / 1.055, 2.4);
}
double luminance(const QColor& c) {
    return 0.2126 * channel(c.redF()) + 0.7152 * channel(c.greenF()) + 0.0722 * channel(c.blueF());
}
double contrast(const QColor& a, const QColor& b) {
    double la = luminance(a), lb = luminance(b);
    if (la < lb) std::swap(la, lb);
    return (la + 0.05) / (lb + 0.05);
}
bool readable(const QColor& fg, const QColor& bg) {
    return contrast(fg, bg) >= 4.5;
}
bool listState(QListWidget* list, int row, const QString& state) {
    return list->count() > row && list->item(row)->text().contains(state);
}
int generate(const QString& path, const QString& size, const QString& rate, const QString& seconds) {
    return QProcess::execute("ffmpeg", {"-v","error","-y","-f","lavfi","-i",
        "testsrc2=size=" + size + ":rate=" + rate, "-t", seconds,
        "-c:v", "libx264", "-preset", "ultrafast", path});
}
}

int main(int argc, char** argv) {
    QApplication app(argc, argv);
    app.setStyle("Fusion");
    app.setWindowIcon(QIcon(":/packaging/visor.png"));
    QTemporaryDir tmp;
    if (!tmp.isValid()) return 1;

    // 1. Existing batch flow, source metadata and extended view.
    auto a = tmp.filePath("Scene A.mp4"), b = tmp.filePath("Scene B.mp4");
    if (generate(a, "480x270", "24", "0.5") || !QFile::copy(a, b)) return 2;
    {
        Window window;
        window.show();
        auto* button = window.findChild<QPushButton*>("primary");
        auto* summary = window.findChild<QPlainTextEdit*>();
        auto* list = window.findChild<QListWidget*>();
        window.addFiles({a, b});
        auto wait = [&]{ return waitFor([&]{ return button->isEnabled() && list->count()==2; }); };
        if (!wait() || !summary->toPlainText().contains("480 × 270")) return 3;
        if (qEnvironmentVariableIsSet("VISOR_SCREENSHOT")) window.grab().save(qEnvironmentVariable("VISOR_SCREENSHOT"));

        // Dropdowns: popup/view palettes pair dark background with readable text.
        QFile qssFile(":/gui/theme.qss");
        if (!qssFile.open(QFile::ReadOnly)) return 7;
        const QString qss = QString::fromUtf8(qssFile.readAll());
        if (!qss.contains("QComboBox QAbstractItemView") || !qss.contains("selection-color")
            || !qss.contains("item:disabled") || qss.contains("QFrame#panel QWidget")) return 7;
        auto combos = window.findChildren<QComboBox*>();
        if (combos.size() < 4) return 7;
        for (auto* combo : combos) {
            auto* view = combo->view();
            const QPalette pal = view->palette();
            if (!readable(pal.color(QPalette::Text), pal.color(QPalette::Base))) return 7;
            if (!readable(pal.color(QPalette::HighlightedText), pal.color(QPalette::Highlight))) return 7;
            if (!readable(pal.color(QPalette::Disabled, QPalette::Text), pal.color(QPalette::Base))) return 7;
            combo->showPopup();
            QCoreApplication::processEvents();
            if (!view->isVisible()) return 7;
            if (qEnvironmentVariableIsSet("VISOR_POPUP_SCREENSHOT"))
                view->grab().save(qEnvironmentVariable("VISOR_POPUP_SCREENSHOT") + "-" + QString::number(combo->currentIndex()) + ".png");
            combo->hidePopup();
        }
        for (auto* toggle : window.findChildren<QPushButton*>()) if (toggle->isCheckable()) toggle->click();
        if (!summary->toPlainText().contains("yuv420p")) return 4;
        button->click();
        if (!waitFor([&]{ return button->isEnabled() && labelText(window, "footerTitle").contains("Batch finished"); })) return 5;
        for (QString file : {"Scene A-visor.mp4","Scene B-visor.mp4"}) {
            auto output = inspect(tmp.filePath(file));
            if (output.width!=1920 || output.height!=1080 || !output.error.isEmpty()) {
                qWarning() << summary->toPlainText(); return 6;
            }
        }
        if (!labelText(window, "batchCount").contains("2 saved")) return 8;
        if (!listState(list, 0, "Complete") || !listState(list, 1, "Complete")) return 8;
    }

    // 2. Footer with analytics hidden: long filename, narrow window, skipped
    // input, completion + cancellation and partial cleanup.
    QTemporaryDir tmp2;
    if (!tmp2.isValid()) return 1;
    auto shortClip = tmp2.filePath("Short.mp4");
    if (generate(shortClip, "320x180", "24", "0.4")) return 2;
    const QString longName = "A deliberately very long movie filename that must stay inside the narrow footer panel during conversion.mp4";
    auto longClip = tmp2.filePath(longName);
    if (generate(longClip, "1280x720", "24", "8")) return 2;
    auto broken = tmp2.filePath("Broken clip.mp4");
    {
        QFile f(broken);
        if (!f.open(QFile::WriteOnly) || f.write("this is not a video") < 0) return 2;
    }
    {
        Window window;
        window.show();
        window.resize(560, 700);
        QCoreApplication::processEvents();
        auto* button = window.findChild<QPushButton*>("primary");
        auto* list = window.findChild<QListWidget*>();
        auto* info = window.findChild<QPlainTextEdit*>();
        window.addFiles({shortClip, longClip, broken});
        if (!waitFor([&]{ return list->count()==3 && button->isEnabled()
            && labelText(window, "batchCount").contains("1 skipped"); })) return 10;
        if (window.width() > 760) return 10;
        if (!info->toPlainText().contains("320 × 180")) return 10;
        bool observedConverting = false, observedLongElided = false;
        QPushButton* cancel = nullptr;
        for (auto* b : window.findChildren<QPushButton*>()) if (b->text() == "Cancel batch") cancel = b;
        if (!cancel) return 11;
        button->click();
        auto waitObservation = [&] {
            const QString title = labelText(window, "footerTitle");
            const QString detail = labelText(window, "footerDetail");
            const QString percent = labelText(window, "footerPercent");
            if ((title.contains("Converting") || title.contains("Finalizing")) && !labelText(window, "footerFile").isEmpty()) {
                if (detail.contains("/") && detail.contains("ETA") && percent.contains("%"))
                    observedConverting = true;
            }
            if (labelText(window, "footerFile").contains("…")
                && window.findChild<QLabel*>("footerFile")->toolTip().endsWith(longName))
                observedLongElided = true;
        };
        if (!waitFor([&]{
            waitObservation();
            return listState(list, 0, "Complete")
                && (listState(list, 1, "Converting") || listState(list, 1, "Finalizing"));
        }, 30000)) return 12;
        // Let the UI timer paint at least one update for the active long file.
        QElapsedTimer paint;
        paint.start();
        while (paint.elapsed() < 350) {
            QCoreApplication::processEvents(QEventLoop::AllEvents, 20);
            waitObservation();
            QThread::msleep(5);
        }
        if (!observedConverting || !observedLongElided) return 13;
        const QString batch = labelText(window, "batchCount");
        if (!batch.contains("File 2 of 3") || !batch.contains("1 saved") || !batch.contains("1 skipped")) return 14;
        // Live analytics refreshes must not jump the Extended text back to the top.
        QPushButton* extended = nullptr;
        for (auto* b : window.findChildren<QPushButton*>()) if (b->isCheckable()) extended = b;
        if (!extended) return 21;
        if (!extended->isChecked()) extended->click();
        QCoreApplication::processEvents();
        auto* scroll = info->verticalScrollBar();
        scroll->setValue(scroll->maximum());
        const int pinned = scroll->value();
        if (pinned <= 0) return 22;
        QElapsedTimer scrollTimer;
        scrollTimer.start();
        while (scrollTimer.elapsed() < 400) {
            QCoreApplication::processEvents(QEventLoop::AllEvents, 20);
            QThread::msleep(5);
        }
        if (scroll->value() != pinned) return 23;
        cancel->click();
        if (!waitFor([&]{ return button->isEnabled()
            && labelText(window, "footerTitle").contains("cancelled", Qt::CaseInsensitive); }, 30000)) return 15;
        if (!listState(list, 0, "Complete") || !listState(list, 1, "Cancelled") || !listState(list, 2, "Skipped")) return 16;
        const QString finalBatch = labelText(window, "batchCount");
        if (!finalBatch.contains("1 saved") || !finalBatch.contains("1 cancelled") || !finalBatch.contains("1 skipped")) return 17;
        if (QDir(tmp2.path()).entryList({".visor-*"}, QDir::Files | QDir::Hidden).size() != 0) return 19;
        int outputs = 0;
        for (const auto& name : QDir(tmp2.path()).entryList({"*-visor*.mp4"}, QDir::Files))
            if (!name.startsWith("Short")) outputs++;
        if (outputs != 0) return 19;
        if (!QFile::exists(tmp2.filePath("Short-visor.mp4"))) return 20;
        if (QDir(tmp2.path()).entryList({"*-visor*.mp4"}, QDir::Files).size() != 1) return 20;
    }
    return 0;
}
