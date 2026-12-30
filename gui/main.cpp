#include "window.hpp"
#include <QApplication>
#include <QIcon>
#include <QPalette>

namespace {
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
}

int main(int argc, char** argv) {
    QApplication app(argc,argv);
    app.setApplicationName("Visor");
    app.setApplicationVersion(VISOR_VERSION);
    app.setStyle("Fusion");
    app.setPalette(darkPalette());
    app.setWindowIcon(QIcon(":/packaging/visor.png"));
    Window window;
    window.addFiles(app.arguments().mid(1));
    window.show();
    return app.exec();
}
