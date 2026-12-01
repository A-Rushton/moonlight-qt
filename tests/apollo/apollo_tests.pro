QT += testlib
QT -= gui
CONFIG += console testcase c++17
CONFIG -= app_bundle
TEMPLATE = app
TARGET = tst_apollo

APP_DIR = $$PWD/../../app

SOURCES += \
    tst_apollo.cpp \
    $$APP_DIR/backend/apollohost.cpp \
    $$APP_DIR/backend/nvapp.cpp

HEADERS += \
    $$APP_DIR/backend/apollohost.h \
    $$APP_DIR/backend/nvapp.h \
    $$APP_DIR/streaming/clipboardsyncpolicy.h

INCLUDEPATH += $$APP_DIR
