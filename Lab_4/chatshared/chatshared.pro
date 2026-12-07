QT += core
QT -= gui

TEMPLATE = lib
TARGET = chatshared
CONFIG += staticlib

include($$PWD/../lab_common.pri)

DESTDIR = $$PWD/../lib

SOURCES += \
    chatprotocol.cpp

HEADERS += \
    chatprotocol.h \
    appconfig.h \
    outbox.h
