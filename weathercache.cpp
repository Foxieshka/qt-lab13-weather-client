#include "weathercache.h"

#include <QCoreApplication>
#include <QDateTime>
#include <QDebug>
#include <QDir>
#include <QFile>
#include <QJsonDocument>
#include <QJsonParseError>
#include <QSaveFile>
#include <QStandardPaths>

WeatherCache::WeatherCache(const QString &fileName)
{
    const QString directory = cacheDirectory();
    QDir().mkpath(directory);
    m_filePath = directory + QLatin1Char('/') + fileName;
}

QString WeatherCache::cacheDirectory()
{
    // 1. Переменная APP_DATA_DIR — явный каталог данных для демонстрации,
    //    автотестов и портативного запуска.
    QString dataDir = qEnvironmentVariable("APP_DATA_DIR");

    // 2. Штатный кроссплатформенный путь. AppDataLocation уже включает
    //    организацию и приложение из main.cpp (Windows: %APPDATA%\SKFU\WeatherClient,
    //    Linux: ~/.local/share/SKFU/WeatherClient, macOS: ~/Library/Application Support/...).
    if (dataDir.isEmpty())
        dataDir = QStandardPaths::writableLocation(QStandardPaths::AppDataLocation);

    // 3. Fallback: если стандартный каталог недоступен (read-only профиль,
    //    ограничения песочницы), данные кладутся в подпапку data/ рядом с exe.
    if (dataDir.isEmpty() || !QDir().mkpath(dataDir)) {
        dataDir = QCoreApplication::applicationDirPath() + QStringLiteral("/data");
        if (!QDir().mkpath(dataDir))
            qWarning() << "[DATA] не удалось создать локальный каталог данных:" << dataDir;
        else
            qWarning() << "[DATA] fallback на локальный каталог:" << dataDir;
    }
    return dataDir;
}

bool WeatherCache::exists() const
{
    return QFile::exists(m_filePath);
}

bool WeatherCache::save(const QJsonObject &data, QString *errorMessage)
{
    QJsonObject root;
    root.insert(QStringLiteral("savedAt"), QDateTime::currentDateTime().toString(Qt::ISODate));
    root.insert(QStringLiteral("data"), data);

    // QSaveFile пишет во временный файл и подменяет целевой только после
    // успешного commit(): оборванная запись не оставит «половину JSON».
    QSaveFile file(m_filePath);
    if (!file.open(QIODevice::WriteOnly)) {
        if (errorMessage)
            *errorMessage = QStringLiteral("не удалось открыть %1: %2")
                                .arg(m_filePath, file.errorString());
        return false;
    }

    const QByteArray payload = QJsonDocument(root).toJson(QJsonDocument::Indented);
    if (file.write(payload) != payload.size() || !file.commit()) {
        if (errorMessage)
            *errorMessage = QStringLiteral("не удалось записать %1: %2")
                                .arg(m_filePath, file.errorString());
        return false;
    }
    return true;
}

QJsonObject WeatherCache::load(QString *savedAt, QString *errorMessage) const
{
    QFile file(m_filePath);
    if (!file.exists()) {
        if (errorMessage)
            *errorMessage = QStringLiteral("файл кэша ещё не создан");
        return {};
    }
    if (!file.open(QIODevice::ReadOnly)) {
        if (errorMessage)
            *errorMessage = QStringLiteral("не удалось открыть %1: %2")
                                .arg(m_filePath, file.errorString());
        return {};
    }

    QJsonParseError parseError;
    const QJsonDocument document = QJsonDocument::fromJson(file.readAll(), &parseError);
    if (parseError.error != QJsonParseError::NoError || !document.isObject()) {
        if (errorMessage)
            *errorMessage = QStringLiteral("кэш повреждён: %1").arg(parseError.errorString());
        return {};
    }

    const QJsonObject root = document.object();
    const QJsonObject data = root.value(QStringLiteral("data")).toObject();
    if (data.isEmpty() || !data.contains(QStringLiteral("city"))
        || !data.contains(QStringLiteral("temperature"))) {
        if (errorMessage)
            *errorMessage = QStringLiteral("в кэше нет обязательных полей city и temperature");
        return {};
    }

    if (savedAt)
        *savedAt = root.value(QStringLiteral("savedAt")).toString();
    return data;
}

bool WeatherCache::clear(QString *errorMessage)
{
    if (!exists())
        return true;
    if (!QFile::remove(m_filePath)) {
        if (errorMessage)
            *errorMessage = QStringLiteral("не удалось удалить %1").arg(m_filePath);
        return false;
    }
    return true;
}
