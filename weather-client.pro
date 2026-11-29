QT += widgets network

CONFIG += c++17 console
CONFIG -= app_bundle

TARGET = WeatherClient
TEMPLATE = app

SOURCES += \
    main.cpp \
    weatherclient.cpp \
    weathercache.cpp \
    mainwindow.cpp

HEADERS += \
    weatherclient.h \
    weathercache.h \
    mainwindow.h
