QT += core network testlib
QT -= gui

TEMPLATE = app
TARGET = client_tests
CONFIG += console testcase
CONFIG -= app_bundle

include($$PWD/../../lab_common.pri)
include($$PWD/../../chatshared/chatshared.pri)

INCLUDEPATH += $$PWD/../../chatclient $$PWD/../../chatserver

SOURCES += \
    tst_client.cpp \
    $$PWD/../../chatclient/chatclient.cpp \
    $$PWD/../../chatserver/chatroom.cpp \
    $$PWD/../../chatserver/chatserver.cpp \
    $$PWD/../../chatserver/sessionworker.cpp \
    $$PWD/../../chatserver/connectiontask.cpp

HEADERS += \
    $$PWD/../../chatclient/chatclient.h \
    $$PWD/../../chatserver/chatroom.h \
    $$PWD/../../chatserver/chatserver.h \
    $$PWD/../../chatserver/sessionworker.h \
    $$PWD/../../chatserver/connectiontask.h
