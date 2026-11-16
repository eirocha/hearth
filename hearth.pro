QT += core gui qml quick quickcontrols2 network dbus multimedia

CONFIG += c++17 release
TARGET = hearth
TEMPLATE = app

LIBS += -lz

HEADERS += \
    src/backend.h \
    src/cli.h \
    src/filepicker.h \
    src/llmclient.h \
    src/lorebook.h \
    src/mediabridge.h \
    src/portalfilepicker.h \
    src/rag.h \
    src/storage.h \
    src/theme.h \
    src/translator.h

SOURCES += \
    src/backend.cpp \
    src/cli.cpp \
    src/llmclient.cpp \
    src/lorebook.cpp \
    src/main.cpp \
    src/mediabridge.cpp \
    src/portalfilepicker.cpp \
    src/rag.cpp \
    src/storage.cpp \
    src/theme.cpp \
    src/translator.cpp

RESOURCES += src/resources.qrc
