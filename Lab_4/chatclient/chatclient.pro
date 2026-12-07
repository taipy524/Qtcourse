QT += core gui widgets network

TEMPLATE = app
TARGET = chatclient

include($$PWD/../lab_common.pri)
include($$PWD/../chatshared/chatshared.pri)

SOURCES += \
    main.cpp \
    clientwindow.cpp \
    loginpage.cpp \
    chatpage.cpp \
    chatclient.cpp

HEADERS += \
    clientwindow.h \
    loginpage.h \
    chatpage.h \
    chatclient.h
