#include "weatherclient.h"

#include <QDebug>
#include <QJsonArray>
#include <QJsonDocument>
#include <QJsonParseError>
#include <QNetworkAccessManager>
#include <QNetworkReply>
#include <QNetworkRequest>
#include <QUrl>
#include <QUrlQuery>

namespace {

const char *const kGeocoderUrl = "https://geocoding-api.open-meteo.com/v1/search";
const char *const kForecastUrl = "https://api.open-meteo.com/v1/forecast";
const int kTimeoutMs = 8000;

// Геокодер Open-Meteo возвращает название на латинице, даже если запрос был
// на русском. Для русского интерфейса оставляем введённое пользователем
// название, если оно кириллическое, а ответ — латинский.
bool hasCyrillic(const QString &text)
{
    for (const QChar character : text) {
        if (character.script() == QChar::Script_Cyrillic)
            return true;
    }
    return false;
}

// QJsonDocument::fromJson не сообщает, что именно пришло — объект или массив,
// поэтому проверка типа выполняется отдельно.
bool parseObject(const QByteArray &body, QJsonObject *object, QString *error)
{
    QJsonParseError parseError;
    const QJsonDocument document = QJsonDocument::fromJson(body, &parseError);
    if (parseError.error != QJsonParseError::NoError) {
        if (error) {
            *error = QStringLiteral("Некорректный JSON в ответе сервера: %1 (позиция %2)")
                         .arg(parseError.errorString())
                         .arg(parseError.offset);
        }
        return false;
    }
    if (!document.isObject()) {
        if (error)
            *error = QStringLiteral("Некорректный JSON: ожидался объект, пришёл другой тип данных.");
        return false;
    }
    *object = document.object();
    return true;
}

} // namespace

WeatherClient::WeatherClient(QObject *parent)
    : QObject(parent)
    , m_manager(new QNetworkAccessManager(this))
    , m_reply(nullptr)
    , m_busy(false)
{
}

void WeatherClient::requestWeather(const QString &city)
{
    const QString trimmed = city.trimmed();
    if (trimmed.isEmpty()) {
        emit errorOccurred(QStringLiteral("Введите название города — запрос не отправлен."));
        return;
    }
    if (m_busy) {
        emit errorOccurred(QStringLiteral("Предыдущий запрос ещё выполняется, подождите ответа."));
        return;
    }

    m_busy = true;
    m_city = trimmed;
    m_cityName = trimmed;
    m_country.clear();

    QUrl url(QString::fromLatin1(kGeocoderUrl));
    QUrlQuery query;
    query.addQueryItem(QStringLiteral("name"), trimmed);
    query.addQueryItem(QStringLiteral("count"), QStringLiteral("1"));
    query.addQueryItem(QStringLiteral("language"), QStringLiteral("ru"));
    query.addQueryItem(QStringLiteral("format"), QStringLiteral("json"));
    url.setQuery(query);

    QNetworkRequest request(url);
    request.setHeader(QNetworkRequest::UserAgentHeader,
                      QStringLiteral("WeatherClient/1.0 (Qt lab13)"));
    request.setTransferTimeout(kTimeoutMs);

    qDebug().noquote() << "[NET] GET" << url.toString();
    emit requestStarted(trimmed);

    m_reply = m_manager->get(request);
    connect(m_reply, &QNetworkReply::finished, this, &WeatherClient::onGeocodeFinished);
}

void WeatherClient::onGeocodeFinished()
{
    QNetworkReply *reply = qobject_cast<QNetworkReply *>(sender());
    if (!reply)
        return;
    if (reply == m_reply)
        m_reply = nullptr;
    reply->deleteLater();

    const QByteArray body = reply->readAll();
    if (reply->error() != QNetworkReply::NoError) {
        handleReplyError(reply, body);
        return;
    }

    QJsonObject root;
    QString parseError;
    if (!parseObject(body, &root, &parseError)) {
        fail(parseError);
        return;
    }
    if (root.value(QStringLiteral("error")).toBool()) {
        fail(QStringLiteral("Ошибка API: %1")
                 .arg(root.value(QStringLiteral("reason")).toString(
                     QStringLiteral("причина не указана"))));
        return;
    }

    const QJsonArray results = root.value(QStringLiteral("results")).toArray();
    if (results.isEmpty()) {
        fail(QStringLiteral("Город «%1» не найден. Проверьте название или напишите его латиницей.")
                 .arg(m_city));
        return;
    }

    const QJsonObject place = results.first().toObject();
    const double latitude = place.value(QStringLiteral("latitude")).toDouble();
    const double longitude = place.value(QStringLiteral("longitude")).toDouble();
    if (latitude == 0.0 && longitude == 0.0) {
        fail(QStringLiteral("Геокодер вернул некорректные координаты для «%1».").arg(m_city));
        return;
    }

    const QString resolvedName = place.value(QStringLiteral("name")).toString();
    m_cityName = (!hasCyrillic(resolvedName) && hasCyrillic(m_city)) ? m_city : resolvedName;
    if (m_cityName.isEmpty())
        m_cityName = m_city;
    m_country = place.value(QStringLiteral("country")).toString();
    if (m_country.isEmpty())
        m_country = place.value(QStringLiteral("admin1")).toString();

    qDebug().noquote() << "[NET] геокодер: " << resolvedName << m_country
                       << QStringLiteral("(%1, %2)").arg(latitude).arg(longitude);
    startForecast(latitude, longitude);
}

void WeatherClient::startForecast(double latitude, double longitude)
{
    QUrl url(QString::fromLatin1(kForecastUrl));
    QUrlQuery query;
    query.addQueryItem(QStringLiteral("latitude"), QString::number(latitude, 'f', 4));
    query.addQueryItem(QStringLiteral("longitude"), QString::number(longitude, 'f', 4));
    query.addQueryItem(QStringLiteral("current"),
                       QStringLiteral("temperature_2m,relative_humidity_2m,"
                                      "apparent_temperature,weather_code,wind_speed_10m"));
    query.addQueryItem(QStringLiteral("timezone"), QStringLiteral("auto"));
    url.setQuery(query);

    QNetworkRequest request(url);
    request.setHeader(QNetworkRequest::UserAgentHeader,
                      QStringLiteral("WeatherClient/1.0 (Qt lab13)"));
    request.setTransferTimeout(kTimeoutMs);

    qDebug().noquote() << "[NET] GET" << url.toString();

    m_reply = m_manager->get(request);
    connect(m_reply, &QNetworkReply::finished, this, &WeatherClient::onForecastFinished);
}

void WeatherClient::onForecastFinished()
{
    QNetworkReply *reply = qobject_cast<QNetworkReply *>(sender());
    if (!reply)
        return;
    if (reply == m_reply)
        m_reply = nullptr;
    reply->deleteLater();

    const QByteArray body = reply->readAll();
    if (reply->error() != QNetworkReply::NoError) {
        handleReplyError(reply, body);
        return;
    }

    QJsonObject root;
    QString parseError;
    if (!parseObject(body, &root, &parseError)) {
        fail(parseError);
        return;
    }
    if (root.value(QStringLiteral("error")).toBool()) {
        fail(QStringLiteral("Ошибка API: %1")
                 .arg(root.value(QStringLiteral("reason")).toString(
                     QStringLiteral("причина не указана"))));
        return;
    }

    const QJsonObject current = root.value(QStringLiteral("current")).toObject();
    if (current.isEmpty()) {
        fail(QStringLiteral("В ответе API отсутствует блок current с текущей погодой."));
        return;
    }
    if (!current.contains(QStringLiteral("temperature_2m"))
        || !current.contains(QStringLiteral("relative_humidity_2m"))) {
        fail(QStringLiteral("В ответе API нет температуры или влажности."));
        return;
    }

    const int weatherCode = current.value(QStringLiteral("weather_code")).toInt(-1);
    QJsonObject data;
    data.insert(QStringLiteral("city"), m_cityName);
    data.insert(QStringLiteral("country"), m_country);
    data.insert(QStringLiteral("temperature"), current.value(QStringLiteral("temperature_2m")).toDouble());
    data.insert(QStringLiteral("humidity"), current.value(QStringLiteral("relative_humidity_2m")).toInt());
    data.insert(QStringLiteral("feelsLike"), current.value(QStringLiteral("apparent_temperature")).toDouble());
    data.insert(QStringLiteral("wind"), current.value(QStringLiteral("wind_speed_10m")).toDouble());
    data.insert(QStringLiteral("weatherCode"), weatherCode);
    data.insert(QStringLiteral("description"), weatherDescription(weatherCode));
    data.insert(QStringLiteral("updated"), current.value(QStringLiteral("time")).toString());
    data.insert(QStringLiteral("source"), QStringLiteral("Open-Meteo"));

    m_busy = false;
    qDebug().noquote() << "[DATA]" << m_cityName
                       << QStringLiteral("температура %1 °C, влажность %2 %, %3")
                              .arg(data.value(QStringLiteral("temperature")).toDouble(), 0, 'f', 1)
                              .arg(data.value(QStringLiteral("humidity")).toInt())
                              .arg(data.value(QStringLiteral("description")).toString());
    emit dataReceived(data);
}

void WeatherClient::handleReplyError(QNetworkReply *reply, const QByteArray &body)
{
    const int status = reply->attribute(QNetworkRequest::HttpStatusCodeAttribute).toInt();

    // REST API часто отвечает JSON-объектом даже на ошибочный HTTP-код:
    // {"error": true, "reason": "..."} — эту причину показываем пользователю.
    QJsonObject root;
    QString parseError;
    if (status > 0 && parseObject(body, &root, &parseError)
        && root.value(QStringLiteral("error")).toBool()) {
        const QString reason = root.value(QStringLiteral("reason")).toString();
        if (!reason.isEmpty()) {
            fail(QStringLiteral("Ошибка API (HTTP %1): %2").arg(status).arg(reason));
            return;
        }
    }

    QString message = networkErrorText(reply);
    if (status > 0)
        message += QStringLiteral(" (HTTP %1)").arg(status);
    fail(message);
}

void WeatherClient::fail(const QString &message)
{
    m_busy = false;
    m_reply = nullptr;
    qDebug().noquote() << "[ERROR]" << message;
    emit errorOccurred(message);
}

void WeatherClient::emulateError(DemoError kind)
{
    if (m_busy) {
        emit errorOccurred(QStringLiteral("Дождитесь завершения текущего запроса, затем повторите эмуляцию."));
        return;
    }

    QString message;
    switch (kind) {
    case DemoError::NoConnection:
        message = QStringLiteral("Нет соединения с интернетом: не удалось подключиться "
                                 "к api.open-meteo.com (эмуляция).");
        break;
    case DemoError::Timeout:
        message = QStringLiteral("Превышено время ожидания ответа: сервер не ответил "
                                 "за 8 с (эмуляция).");
        break;
    case DemoError::BadJson:
        message = QStringLiteral("Некорректный JSON в ответе сервера: "
                                 "Expected value at offset 42 (эмуляция).");
        break;
    case DemoError::ApiError:
        message = QStringLiteral("Ошибка API (HTTP 400): Parameter 'latitude' "
                                 "is required (эмуляция).");
        break;
    }

    qDebug().noquote() << "[DEMO] эмуляция ошибки:" << message;
    emit errorOccurred(message);
}

QString WeatherClient::networkErrorText(QNetworkReply *reply)
{
    switch (reply->error()) {
    case QNetworkReply::HostNotFoundError:
        return QStringLiteral("Не удалось найти сервер API: проверьте подключение к интернету");
    case QNetworkReply::ConnectionRefusedError:
        return QStringLiteral("Сервер отклонил подключение");
    case QNetworkReply::RemoteHostClosedError:
        return QStringLiteral("Сервер неожиданно закрыл соединение");
    case QNetworkReply::TimeoutError:
        return QStringLiteral("Превышено время ожидания ответа (таймаут 8 с)");
    case QNetworkReply::SslHandshakeFailedError:
        return QStringLiteral("Ошибка защищённого соединения TLS");
    case QNetworkReply::TemporaryNetworkFailureError:
        return QStringLiteral("Временный сбой сети");
    case QNetworkReply::NetworkSessionFailedError:
        return QStringLiteral("Нет соединения с интернетом");
    case QNetworkReply::ProxyConnectionRefusedError:
    case QNetworkReply::ProxyNotFoundError:
        return QStringLiteral("Прокси-сервер недоступен");
    case QNetworkReply::ContentNotFoundError:
        return QStringLiteral("Сервер не нашёл запрошенный ресурс");
    case QNetworkReply::OperationCanceledError:
        return QStringLiteral("Запрос отменён");
    default:
        return QStringLiteral("Сетевая ошибка: %1").arg(reply->errorString());
    }
}

QString WeatherClient::weatherDescription(int code)
{
    // Коды погоды WMO, которые возвращает Open-Meteo.
    switch (code) {
    case 0:
        return QStringLiteral("Ясно");
    case 1:
        return QStringLiteral("Преимущественно ясно");
    case 2:
        return QStringLiteral("Переменная облачность");
    case 3:
        return QStringLiteral("Пасмурно");
    case 45:
    case 48:
        return QStringLiteral("Туман");
    case 51:
    case 53:
    case 55:
        return QStringLiteral("Морось");
    case 56:
    case 57:
        return QStringLiteral("Ледяная морось");
    case 61:
        return QStringLiteral("Небольшой дождь");
    case 63:
        return QStringLiteral("Дождь");
    case 65:
        return QStringLiteral("Сильный дождь");
    case 66:
    case 67:
        return QStringLiteral("Ледяной дождь");
    case 71:
        return QStringLiteral("Небольшой снег");
    case 73:
        return QStringLiteral("Снег");
    case 75:
        return QStringLiteral("Сильный снег");
    case 77:
        return QStringLiteral("Снежные зёрна");
    case 80:
    case 81:
        return QStringLiteral("Ливень");
    case 82:
        return QStringLiteral("Сильный ливень");
    case 85:
    case 86:
        return QStringLiteral("Снегопад");
    case 95:
        return QStringLiteral("Гроза");
    case 96:
    case 99:
        return QStringLiteral("Гроза с градом");
    default:
        return QStringLiteral("Код погоды %1").arg(code);
    }
}
