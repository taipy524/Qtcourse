INCLUDEPATH += $$PWD
LIBS += -L$$PWD/../lib -lchatshared
PRE_TARGETDEPS += $$PWD/../lib/libchatshared.a
