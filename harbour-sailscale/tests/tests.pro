TEMPLATE = app
TARGET = tst_appstate
CONFIG += testcase c++11
QT = core testlib

INCLUDEPATH += ../src
SOURCES += tst_appstate.cpp ../src/appstate.cpp
HEADERS += ../src/appstate.h
