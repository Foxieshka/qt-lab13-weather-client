#ifndef WEATHERCLIENT_H
#define WEATHERCLIENT_H

#include <QJsonObject>
#include <QObject>
#include <QString>

class QNetworkAccessManager;
class QNetworkReply;

// Виды ошибок, которые можно воспроизвести без интернета.
enum class DemoError {
    NoConnection,
    Timeout,
    BadJson,
    ApiError
};

// HTTP-клиент погоды: GET-запросы к Open-Meteo, разбор JSON и сигналы.
//
// Запрос состоит из двух шагов: сначала геокодер превращает название города
// в координаты, затем по координатам запрашивается текущая погода. Оба шага
// асинхронны, наружу отдаётся уже нормализованный JSON-объект.
class WeatherClient : public QObject
{
    Q_OBJECT

public:
    explicit WeatherClient(QObject *parent = nullptr);

    // Запускает цепочку GET-запросов. Пустой город и занятость клиента
    // приводят к сигналу errorOccurred без обращения к сети.
    void requestWeather(const QString &city);

    // Демонстрационный режим: имитирует сетевую ошибку выбранного вида,
    // чтобы показать обработку ошибок при отключённом интернете.
    void emulateError(DemoError kind);

    bool isBusy() const { return m_busy; }

signals:
    void requestStarted(const QString &city);
    void dataReceived(const QJsonObject &data);
    void errorOccurred(const QString &message);

private slots:
    void onGeocodeFinished();
    void onForecastFinished();

private:
    void startForecast(double latitude, double longitude);
    void handleReplyError(QNetworkReply *reply, const QByteArray &body);
    void fail(const QString &message);
    static QString networkErrorText(QNetworkReply *reply);
    static QString weatherDescription(int code);

    QNetworkAccessManager *m_manager;
    QNetworkReply *m_reply;
    QString m_city;
    QString m_cityName;
    QString m_country;
    bool m_busy;
};

#endif // WEATHERCLIENT_H
