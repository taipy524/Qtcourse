QT += core testlib
QT -= gui

TEMPLATE = app
TARGET = protocol_tests
CONFIG += console testcase
CONFIG -= app_bundle

include($$PWD/../../lab_common.pri)
include($$PWD/../../chatshared/chatshared.pri)

SOURCES += tst_protocol.cpp
