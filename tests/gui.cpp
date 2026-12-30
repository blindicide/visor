#include "../gui/window.hpp"
#include <QtWidgets>

int main(int argc, char** argv) {
    QApplication app(argc,argv);
    app.setStyle("Fusion");
    app.setWindowIcon(QIcon(":/packaging/visor.png"));
    QTemporaryDir tmp;
    if (!tmp.isValid()) return 1;
    auto a = tmp.filePath("Scene A.mp4"), b = tmp.filePath("Scene B.mp4");
    if (QProcess::execute("ffmpeg",{"-v","error","-f","lavfi","-i","testsrc2=size=480x270:rate=24",
                                    "-t","0.5","-c:v","libx264",a}) || !QFile::copy(a,b)) return 2;
    Window window;
    window.show();
    auto* button = window.findChild<QPushButton*>("primary");
    auto* summary = window.findChild<QPlainTextEdit*>();
    auto* list = window.findChild<QListWidget*>();
    window.addFiles({a,b});
    auto wait = [&]{
        QDeadlineTimer deadline(20000);
        while (!button->isEnabled() && !deadline.hasExpired()) app.processEvents(QEventLoop::AllEvents,50);
        return button->isEnabled();
    };
    if (!wait() || list->count()!=2 || !summary->toPlainText().contains("480 × 270")) return 3;
    if (qEnvironmentVariableIsSet("VISOR_SCREENSHOT")) window.grab().save(qEnvironmentVariable("VISOR_SCREENSHOT"));
    for (auto* toggle : window.findChildren<QPushButton*>()) if (toggle->isCheckable()) toggle->click();
    if (!summary->toPlainText().contains("yuv420p")) return 4;
    button->click();
    if (!wait()) return 5;
    for (QString file : {"Scene A-visor.mp4","Scene B-visor.mp4"}) {
        auto output = inspect(tmp.filePath(file));
        if (output.width!=1920 || output.height!=1080 || !output.error.isEmpty()) {
            qWarning() << summary->toPlainText(); return 6;
        }
    }
    return 0;
}
