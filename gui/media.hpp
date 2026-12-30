#pragma once
#include <QImage>
#include <QString>

struct Media {
    QString path, summary, extended, error;
    QImage thumbnail;
    int width = 0, height = 0;
    double seconds = 0;
};
Media inspect(const QString& path);
