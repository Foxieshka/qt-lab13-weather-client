#ifndef WEATHERCACHE_H
#define WEATHERCACHE_H

#include <QJsonObject>
#include <QString>

// Файловый кэш последнего успешного ответа API.
//
// Файл лежит в каталоге QStandardPaths::AppDataLocation/cache и содержит
// объект {"savedAt": "<ISO-дата>", "data": { ...нормализованная погода... }}.
// Запись выполняется через QSaveFile: при сбое старый кэш не портится.
class WeatherCache
{
public:
    explicit WeatherCache(const QString &fileName = QStringLiteral("last_weather.json"));

    QString filePath() const { return m_filePath; }
    bool exists() const;

    // savedAt — необязательный выходной параметр с временем сохранения.
    bool save(const QJsonObject &data, QString *errorMessage = nullptr);

    // Возвращает пустой объект, если файла нет или он повреждён.
    QJsonObject load(QString *savedAt = nullptr, QString *errorMessage = nullptr) const;

    bool clear(QString *errorMessage = nullptr);

    static QString cacheDirectory();

private:
    QString m_filePath;
};

#endif // WEATHERCACHE_H
