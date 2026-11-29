#include "mainwindow.h"

#include <QAction>
#include <QDateTime>
#include <QDebug>
#include <QDir>
#include <QFileInfo>
#include <QFont>
#include <QFontDatabase>
#include <QFrame>
#include <QGridLayout>
#include <QHBoxLayout>
#include <QJsonValue>
#include <QLabel>
#include <QLineEdit>
#include <QMenu>
#include <QPalette>
#include <QPlainTextEdit>
#include <QPushButton>
#include <QVBoxLayout>

#include "weatherclient.h"

MainWindow::MainWindow(QWidget *parent)
    : QWidget(parent)
    , m_client(new WeatherClient(this))
{
    setupUi();
    setupErrorMenu();

    connect(m_client, &WeatherClient::requestStarted, this, &MainWindow::onRequestStarted);
    connect(m_client, &WeatherClient::dataReceived, this, &MainWindow::onDataReceived);
    connect(m_client, &WeatherClient::errorOccurred, this, &MainWindow::onErrorOccurred);
    connect(m_requestButton, &QPushButton::clicked, this, &MainWindow::requestWeather);
    connect(m_cacheButton, &QPushButton::clicked, this, &MainWindow::showCachedWeather);
    connect(m_clearButton, &QPushButton::clicked, this, &MainWindow::clearCache);
    connect(m_cityEdit, &QLineEdit::returnPressed, this, &MainWindow::requestWeather);

    const QString cachePath = QDir::toNativeSeparators(m_cache.filePath());
    m_cachePathLabel->setText(QStringLiteral("Файл кэша: %1")
                                  .arg(QFileInfo(m_cache.filePath()).fileName()));
    m_cachePathLabel->setToolTip(cachePath);

    log(QStringLiteral("[INIT] приложение запущено, кэш: %1").arg(cachePath));
    if (m_cache.exists()) {
        QString savedAt;
        QString cacheError;
        const QJsonObject cached = m_cache.load(&savedAt, &cacheError);
        if (!cached.isEmpty()) {
            log(QStringLiteral("[CACHE] найден кэш от %1, город: %2")
                    .arg(formatUpdated(savedAt), cached.value(QStringLiteral("city")).toString()));
        } else {
            log(QStringLiteral("[CACHE] файл кэша есть, но не читается: %1").arg(cacheError));
        }
    } else {
        log(QStringLiteral("[CACHE] кэш пуст: при ошибке сети показывать будет нечего"));
    }

    setStatus(QStringLiteral("Введите город и нажмите «Запросить». Данные придут из Open-Meteo, "
                             "а при ошибке сети — из кэша."),
              QStringLiteral("#1f2933"));
}

void MainWindow::setupUi()
{
    setObjectName(QStringLiteral("mainWindow"));
    setAttribute(Qt::WA_StyledBackground, true);
    setWindowTitle(QStringLiteral("Погодный дневник — лабораторная 13"));
    resize(960, 760);
    setMinimumSize(880, 740);

    QFont appFont(QStringLiteral("Segoe UI"));
    appFont.setPointSize(10);
    setFont(appFont);

    setStyleSheet(QStringLiteral(R"(
QWidget#mainWindow { background-color: #eef2f7; }
QLabel#title { font-size: 20pt; font-weight: 600; color: #12324f; }
QLabel#subtitle { color: #52606d; font-size: 9pt; }
QLineEdit { background: #ffffff; border: 1px solid #cbd5e1; border-radius: 6px;
            padding: 6px 9px; font-size: 11pt; color: #1f2933; }
QLineEdit:focus { border: 1px solid #2f6f9f; }
QPushButton { background: #ffffff; border: 1px solid #c3ceda; border-radius: 6px;
              padding: 7px 12px; color: #1f2933; }
QPushButton:hover { background: #f4f8fc; }
QPushButton:disabled { color: #9aa5b1; background: #f1f5f9; }
QPushButton#primaryButton { background: #2f6f9f; color: #ffffff;
                            border: 1px solid #2a618b; font-weight: 600; }
QPushButton#primaryButton:hover { background: #3a7fae; }
QPushButton#primaryButton:disabled { background: #9db8cc; border-color: #9db8cc; }
QPushButton#errorButton { color: #8a1c1c; }
QFrame#card { background: #ffffff; border: 1px solid #d5dee8; border-radius: 10px; }
QLabel#cardCaption { color: #6b7a8c; font-size: 9pt; }
QLabel#cardValue { color: #17324d; font-size: 15pt; font-weight: 600; }
QLabel#cardValueBig { color: #17324d; font-size: 26pt; font-weight: 600; }
QLabel#cityLabel { font-size: 12pt; font-weight: 600; color: #17324d; }
QLabel#updatedLabel { color: #6b7a8c; font-size: 9pt; }
QLabel#cacheBadge { background: #fff3cd; color: #7a5b00; border: 1px solid #f0d27a;
                    border-radius: 8px; padding: 2px 8px; font-size: 9pt; }
QLabel#status { background: #ffffff; border: 1px solid #d5dee8; border-radius: 8px;
                padding: 8px 12px; font-size: 10pt; }
QLabel#logCaption { color: #52606d; font-size: 9pt; }
QLabel#pathLabel { color: #7b8794; font-size: 8pt; }
QPlainTextEdit { background: #0f1b2a; color: #d7e3ee; border: 1px solid #24384f;
                 border-radius: 8px; font-family: Consolas; font-size: 9pt; }
)"));

    auto *root = new QVBoxLayout(this);
    root->setContentsMargins(20, 16, 20, 12);
    root->setSpacing(10);

    auto *title = new QLabel(QStringLiteral("Погодный дневник"), this);
    title->setObjectName(QStringLiteral("title"));
    auto *subtitle = new QLabel(
        QStringLiteral("HTTP + JSON: QNetworkAccessManager, Open-Meteo, разбор QJsonDocument "
                       "и кэш в QStandardPaths"),
        this);
    subtitle->setObjectName(QStringLiteral("subtitle"));
    root->addWidget(title);
    root->addWidget(subtitle);

    auto *requestRow = new QHBoxLayout;
    requestRow->setSpacing(8);
    m_cityEdit = new QLineEdit(this);
    m_cityEdit->setPlaceholderText(QStringLiteral("Город, например Ставрополь"));
    m_cityEdit->setClearButtonEnabled(true);
    m_cityEdit->setMinimumWidth(240);
    m_cityEdit->setText(QStringLiteral("Ставрополь"));

    m_requestButton = new QPushButton(QStringLiteral("Запросить"), this);
    m_requestButton->setObjectName(QStringLiteral("primaryButton"));
    m_requestButton->setDefault(true);
    m_cacheButton = new QPushButton(QStringLiteral("Показать кэш"), this);
    m_errorButton = new QPushButton(QStringLiteral("Эмулировать ошибку"), this);
    m_errorButton->setObjectName(QStringLiteral("errorButton"));
    m_clearButton = new QPushButton(QStringLiteral("Очистить кэш"), this);
    for (QPushButton *button : {m_requestButton, m_cacheButton, m_errorButton, m_clearButton})
        button->setCursor(Qt::PointingHandCursor);

    requestRow->addWidget(m_cityEdit, 1);
    requestRow->addWidget(m_requestButton);
    requestRow->addWidget(m_cacheButton);
    requestRow->addWidget(m_errorButton);
    requestRow->addWidget(m_clearButton);
    root->addLayout(requestRow);

    auto *locationRow = new QHBoxLayout;
    locationRow->setSpacing(10);
    m_cityLabel = new QLabel(QStringLiteral("Город не выбран"), this);
    m_cityLabel->setObjectName(QStringLiteral("cityLabel"));
    m_badge = new QLabel(QStringLiteral("из кэша"), this);
    m_badge->setObjectName(QStringLiteral("cacheBadge"));
    m_badge->hide();
    m_updatedLabel = new QLabel(QStringLiteral("нет данных"), this);
    m_updatedLabel->setObjectName(QStringLiteral("updatedLabel"));
    locationRow->addWidget(m_cityLabel);
    locationRow->addWidget(m_badge);
    locationRow->addStretch(1);
    locationRow->addWidget(m_updatedLabel);
    root->addLayout(locationRow);

    auto *cards = new QGridLayout;
    cards->setSpacing(10);
    m_tempValue = new QLabel(QStringLiteral("—"), this);
    m_humidityValue = new QLabel(QStringLiteral("—"), this);
    m_windValue = new QLabel(QStringLiteral("—"), this);
    m_feelsValue = new QLabel(QStringLiteral("—"), this);
    m_descriptionValue = new QLabel(QStringLiteral("—"), this);

    cards->addWidget(createCard(QStringLiteral("Температура"), m_tempValue, true), 0, 0);
    cards->addWidget(createCard(QStringLiteral("Влажность"), m_humidityValue), 0, 1);
    cards->addWidget(createCard(QStringLiteral("Ветер"), m_windValue), 0, 2);
    cards->addWidget(createCard(QStringLiteral("Ощущается как"), m_feelsValue), 1, 0);
    cards->addWidget(createCard(QStringLiteral("Описание погоды"), m_descriptionValue), 1, 1, 1, 2);
    for (int column = 0; column < 3; ++column)
        cards->setColumnStretch(column, 1);
    root->addLayout(cards, 1);

    m_status = new QLabel(this);
    m_status->setObjectName(QStringLiteral("status"));
    m_status->setWordWrap(true);
    m_status->setMinimumHeight(52);
    m_status->setAlignment(Qt::AlignLeft | Qt::AlignVCenter);
    root->addWidget(m_status);

    auto *logCaption = new QLabel(QStringLiteral("Журнал qDebug"), this);
    logCaption->setObjectName(QStringLiteral("logCaption"));
    m_log = new QPlainTextEdit(this);
    m_log->setReadOnly(true);
    m_log->setMaximumBlockCount(500);
    m_log->setFixedHeight(132);
    m_log->setFont(QFontDatabase::systemFont(QFontDatabase::FixedFont));
    root->addWidget(logCaption);
    root->addWidget(m_log);

    m_cachePathLabel = new QLabel(this);
    m_cachePathLabel->setObjectName(QStringLiteral("pathLabel"));
    m_cachePathLabel->setTextInteractionFlags(Qt::TextSelectableByMouse);
    root->addWidget(m_cachePathLabel);
}

QFrame *MainWindow::createCard(const QString &caption, QLabel *value, bool big)
{
    auto *card = new QFrame(this);
    card->setObjectName(QStringLiteral("card"));
    card->setMinimumHeight(96);
    card->setMaximumHeight(200);
    auto *layout = new QVBoxLayout(card);
    layout->setContentsMargins(14, 10, 14, 10);
    layout->setSpacing(2);

    auto *captionLabel = new QLabel(caption, card);
    captionLabel->setObjectName(QStringLiteral("cardCaption"));
    value->setParent(card);
    value->setObjectName(big ? QStringLiteral("cardValueBig") : QStringLiteral("cardValue"));
    value->setWordWrap(true);

    layout->addWidget(captionLabel);
    layout->addWidget(value);
    layout->addStretch(1);
    return card;
}

void MainWindow::setupErrorMenu()
{
    auto *menu = new QMenu(m_errorButton);
    menu->addAction(QStringLiteral("Нет соединения"));
    menu->addAction(QStringLiteral("Таймаут запроса"));
    menu->addAction(QStringLiteral("Неверный JSON"));
    menu->addAction(QStringLiteral("Ошибка API"));
    m_errorButton->setMenu(menu);
    connect(menu, &QMenu::triggered, this, &MainWindow::onEmulateError);
}

void MainWindow::requestWeather()
{
    const QString city = m_cityEdit->text().trimmed();
    if (city.isEmpty()) {
        setStatus(QStringLiteral("Введите название города — запрос не отправлен."),
                  QStringLiteral("#8a1c1c"));
        m_cityEdit->setFocus();
        return;
    }
    setLoading(true);
    m_client->requestWeather(city);
}

void MainWindow::onRequestStarted(const QString &city)
{
    setLoading(true);
    log(QStringLiteral("[UI] запрос погоды для «%1»").arg(city));
    setStatus(QStringLiteral("Загрузка данных для «%1»… Запрос выполняется асинхронно, "
                             "интерфейс остаётся отзывчивым.").arg(city),
              QStringLiteral("#1f4e79"));
}

void MainWindow::onDataReceived(const QJsonObject &data)
{
    setLoading(false);

    QString cacheError;
    if (m_cache.save(data, &cacheError)) {
        log(QStringLiteral("[CACHE] ответ сохранён: %1")
                .arg(QDir::toNativeSeparators(m_cache.filePath())));
    } else {
        log(QStringLiteral("[CACHE] не удалось сохранить ответ: %1").arg(cacheError));
    }

    displayWeather(data, false);

    const QString city = data.value(QStringLiteral("city")).toString();
    const double temperature = data.value(QStringLiteral("temperature")).toDouble();
    const int humidity = data.value(QStringLiteral("humidity")).toInt();
    setStatus(QStringLiteral("Данные получены: %1, %2 °C, влажность %3 %.")
                  .arg(city)
                  .arg(temperature, 0, 'f', 1)
                  .arg(humidity),
              QStringLiteral("#1e6b3a"));
}

void MainWindow::displayWeather(const QJsonObject &data, bool fromCache, const QString &savedAt)
{
    m_tempValue->setText(QStringLiteral("%1 °C")
                             .arg(data.value(QStringLiteral("temperature")).toDouble(), 0, 'f', 1));
    m_humidityValue->setText(QStringLiteral("%1 %")
                                 .arg(data.value(QStringLiteral("humidity")).toInt()));
    m_windValue->setText(QStringLiteral("%1 м/с")
                             .arg(data.value(QStringLiteral("wind")).toDouble(), 0, 'f', 1));
    m_feelsValue->setText(QStringLiteral("%1 °C")
                              .arg(data.value(QStringLiteral("feelsLike")).toDouble(), 0, 'f', 1));
    m_descriptionValue->setText(data.value(QStringLiteral("description")).toString(
        QStringLiteral("—")));

    QString city = data.value(QStringLiteral("city")).toString(QStringLiteral("—"));
    const QString country = data.value(QStringLiteral("country")).toString();
    if (!country.isEmpty())
        city += QStringLiteral(", ") + country;
    m_cityLabel->setText(city);

    const QString updated = data.value(QStringLiteral("updated")).toString();
    m_updatedLabel->setText(updated.isEmpty()
                                ? QStringLiteral("время не указано")
                                : QStringLiteral("обновлено %1").arg(formatUpdated(updated)));

    if (fromCache) {
        const QString when = formatUpdated(savedAt);
        m_badge->setText(when.isEmpty()
                             ? QStringLiteral("из кэша")
                             : QStringLiteral("из кэша, сохранено %1").arg(when));
        m_badge->setToolTip(QStringLiteral("Данные прочитаны из файла %1")
                                .arg(QDir::toNativeSeparators(m_cache.filePath())));
        m_badge->show();
        log(QStringLiteral("[UI] показаны данные из кэша: %1").arg(city));
    } else {
        m_badge->hide();
        m_badge->setToolTip(QString());
        log(QStringLiteral("[UI] показаны свежие данные: %1").arg(city));
    }
}

void MainWindow::showCachedWeather()
{
    QString savedAt;
    QString cacheError;
    const QJsonObject data = m_cache.load(&savedAt, &cacheError);
    if (data.isEmpty()) {
        log(QStringLiteral("[CACHE] прочитать не удалось: %1").arg(cacheError));
        setStatus(QStringLiteral("Кэш пуст: сначала выполните успешный запрос, "
                                 "чтобы сохранить ответ API."),
                  QStringLiteral("#8a5a00"));
        return;
    }

    displayWeather(data, true, savedAt);
    setStatus(QStringLiteral("Показаны данные из кэша: %1, сохранено %2.")
                  .arg(data.value(QStringLiteral("city")).toString(), formatUpdated(savedAt)),
              QStringLiteral("#7a5b00"));
}

void MainWindow::clearCache()
{
    QString cacheError;
    if (!m_cache.exists()) {
        setStatus(QStringLiteral("Кэш уже пуст — удалять нечего."), QStringLiteral("#52606d"));
        log(QStringLiteral("[CACHE] очистка не требуется: файла нет"));
        return;
    }
    if (m_cache.clear(&cacheError)) {
        setStatus(QStringLiteral("Кэш очищен: %1")
                      .arg(QDir::toNativeSeparators(m_cache.filePath())),
                  QStringLiteral("#52606d"));
        log(QStringLiteral("[CACHE] файл кэша удалён"));
    } else {
        setStatus(QStringLiteral("Не удалось очистить кэш: %1").arg(cacheError),
                  QStringLiteral("#8a1c1c"));
        log(QStringLiteral("[CACHE] ошибка очистки: %1").arg(cacheError));
    }
}

void MainWindow::onErrorOccurred(const QString &message)
{
    setLoading(false);
    log(QStringLiteral("[UI] ошибка: %1").arg(message));

    QString savedAt;
    QString cacheError;
    const QJsonObject cached = m_cache.load(&savedAt, &cacheError);
    if (!cached.isEmpty()) {
        displayWeather(cached, true, savedAt);
        setStatus(QStringLiteral("Ошибка: %1\nПоказаны последние данные из кэша (%2).")
                      .arg(message, formatUpdated(savedAt)),
                  QStringLiteral("#8a1c1c"));
    } else {
        resetCards();
        m_cityLabel->setText(QStringLiteral("Город не выбран"));
        m_updatedLabel->setText(QStringLiteral("нет данных"));
        m_badge->hide();
        setStatus(QStringLiteral("Ошибка: %1\nКэш пуст — показать нечего. "
                                 "Проверьте подключение и повторите запрос.").arg(message),
                  QStringLiteral("#8a1c1c"));
    }
}

void MainWindow::onEmulateError(QAction *action)
{
    const QString text = action->text();
    if (text == QStringLiteral("Нет соединения"))
        m_client->emulateError(DemoError::NoConnection);
    else if (text == QStringLiteral("Таймаут запроса"))
        m_client->emulateError(DemoError::Timeout);
    else if (text == QStringLiteral("Неверный JSON"))
        m_client->emulateError(DemoError::BadJson);
    else if (text == QStringLiteral("Ошибка API"))
        m_client->emulateError(DemoError::ApiError);
}

void MainWindow::setLoading(bool loading)
{
    m_requestButton->setEnabled(!loading);
    m_errorButton->setEnabled(!loading);
    m_clearButton->setEnabled(!loading);
    m_requestButton->setText(loading ? QStringLiteral("Загрузка…")
                                     : QStringLiteral("Запросить"));
}

void MainWindow::resetCards()
{
    for (QLabel *label : {m_tempValue, m_humidityValue, m_windValue,
                          m_feelsValue, m_descriptionValue})
        label->setText(QStringLiteral("—"));
}

void MainWindow::log(const QString &line)
{
    qDebug().noquote() << line;
    m_log->appendPlainText(line);
}

void MainWindow::setStatus(const QString &text, const QString &color)
{
    QPalette palette = m_status->palette();
    palette.setColor(QPalette::WindowText, QColor(color));
    m_status->setPalette(palette);
    m_status->setText(text);
}

QString MainWindow::formatUpdated(const QString &iso) const
{
    const QDateTime dateTime = QDateTime::fromString(iso, Qt::ISODate);
    if (!dateTime.isValid())
        return iso;
    return dateTime.toLocalTime().toString(QStringLiteral("dd.MM.yyyy HH:mm"));
}
