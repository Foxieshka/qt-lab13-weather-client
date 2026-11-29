#include <QApplication>

#include "mainwindow.h"

int main(int argc, char *argv[])
{
    QApplication app(argc, argv);

    // Имя и организация определяют путь QStandardPaths::AppDataLocation,
    // в котором лежит файл кэша ответов API.
    QCoreApplication::setOrganizationName(QStringLiteral("SKFU"));
    QCoreApplication::setApplicationName(QStringLiteral("WeatherClient"));
    QCoreApplication::setApplicationVersion(QStringLiteral("1.0"));

    MainWindow window;
    window.show();

    return app.exec();
}
