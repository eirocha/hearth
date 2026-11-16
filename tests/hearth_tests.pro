QT += core gui quick quickcontrols2 network multimedia testlib dbus
CONFIG += c++17 testcase
TARGET = hearth_tests
TEMPLATE = app

LIBS += -lz
INCLUDEPATH += ../src

HEADERS += \
    ../src/backend.h \
    ../src/filepicker.h \
    ../src/llmclient.h \
    ../src/lorebook.h \
    ../src/mediabridge.h \
    ../src/rag.h \
    ../src/storage.h \
    ../src/theme.h \
    ../src/translator.h

SOURCES += \
    hearth_tests.cpp \
    ../src/backend.cpp \
    ../src/llmclient.cpp \
    ../src/lorebook.cpp \
    ../src/mediabridge.cpp \
    ../src/rag.cpp \
    ../src/storage.cpp \
    ../src/theme.cpp \
    ../src/translator.cpp
