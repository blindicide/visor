#include "window.hpp"
#include <QApplication>
#include <QIcon>

int main(int argc, char** argv) {
    QApplication app(argc,argv);
    app.setApplicationName("Visor");
    app.setApplicationVersion(VISOR_VERSION);
    app.setStyle("Fusion");
    app.setWindowIcon(QIcon(":/packaging/visor.png"));
    Window window;
    window.addFiles(app.arguments().mid(1));
    window.show();
    return app.exec();
}
