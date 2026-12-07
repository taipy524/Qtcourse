QT += core gui widgets network

TEMPLATE = app
TARGET = chatserver

include($$PWD/../lab_common.pri)
include($$PWD/../chatshared/chatshared.pri)

SOURCES += \
    main.cpp \
    serverwindow.cpp \
    chatserver.cpp \
    chatroom.cpp \
    sessionworker.cpp \
    connectiontask.cpp \
    sessionlog.cpp

HEADERS += \
    serverwindow.h \
    chatserver.h \
    chatroom.h \
    sessionworker.h \
    connectiontask.h \
    sessionlog.h
