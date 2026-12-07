QT += core network testlib
QT -= gui

TEMPLATE = app
TARGET = server_tests
CONFIG += console testcase
CONFIG -= app_bundle

include($$PWD/../../lab_common.pri)
include($$PWD/../../chatshared/chatshared.pri)

INCLUDEPATH += $$PWD/../../chatserver

SOURCES += \
    tst_server.cpp \
    $$PWD/../../chatserver/chatroom.cpp \
    $$PWD/../../chatserver/chatserver.cpp \
    $$PWD/../../chatserver/sessionworker.cpp \
    $$PWD/../../chatserver/connectiontask.cpp

HEADERS += \
    $$PWD/../../chatserver/chatroom.h \
    $$PWD/../../chatserver/chatserver.h \
    $$PWD/../../chatserver/sessionworker.h \
    $$PWD/../../chatserver/connectiontask.h
