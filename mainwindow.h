#ifndef MAINWINDOW_H
#define MAINWINDOW_H

#include <QJsonObject>
#include <QWidget>

#include "weathercache.h"

class QAction;
class QFrame;
class QLabel;
class QLineEdit;
class QPlainTextEdit;
class QPushButton;
class WeatherClient;

class MainWindow : public QWidget
{
    Q_OBJECT

public:
    explicit MainWindow(QWidget *parent = nullptr);
    ~MainWindow() override = default;

private slots:
    void requestWeather();
    void showCachedWeather();
    void clearCache();
    void onRequestStarted(const QString &city);
    void onDataReceived(const QJsonObject &data);
    void onErrorOccurred(const QString &message);
    void onEmulateError(QAction *action);

private:
    void setupUi();
    void setupErrorMenu();
    QFrame *createCard(const QString &caption, QLabel *value, bool big = false);
    void displayWeather(const QJsonObject &data, bool fromCache,
                        const QString &savedAt = QString());
    void setLoading(bool loading);
    void resetCards();
    void log(const QString &line);
    void setStatus(const QString &text, const QString &color);
    QString formatUpdated(const QString &iso) const;

    WeatherClient *m_client;
    WeatherCache m_cache;

    QLineEdit *m_cityEdit;
    QPushButton *m_requestButton;
    QPushButton *m_cacheButton;
    QPushButton *m_errorButton;
    QPushButton *m_clearButton;
    QLabel *m_cityLabel;
    QLabel *m_tempValue;
    QLabel *m_humidityValue;
    QLabel *m_windValue;
    QLabel *m_feelsValue;
    QLabel *m_descriptionValue;
    QLabel *m_updatedLabel;
    QLabel *m_badge;
    QLabel *m_status;
    QLabel *m_cachePathLabel;
    QPlainTextEdit *m_log;
};

#endif // MAINWINDOW_H
