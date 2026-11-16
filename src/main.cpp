// hearth — Native Omarchy LLM character & roleplay studio.

#include <QFileInfo>
#include <QGuiApplication>
#include <QIcon>
#include <QQmlApplicationEngine>
#include <QQmlContext>
#include <QQuickStyle>
#include <QUrl>

#include "backend.h"
#include "cli.h"
#include "portalfilepicker.h"
#include "theme.h"
#include "translator.h"

int main(int argc, char *argv[]) {
    if (Cli::shouldRunHeadless(argc, argv)) {
        qputenv("QT_QPA_PLATFORM", "offscreen");
        return Cli::run(argc, argv);
    }

    QGuiApplication app(argc, argv);
    app.setApplicationName("hearth");
    app.setApplicationVersion("0.1.0");
    app.setDesktopFileName("hearth");
    app.setWindowIcon(QIcon::fromTheme("hearth"));

    QQuickStyle::setStyle("Material");

    Translator translator;
    app.installTranslator(&translator);

    Theme theme;
    PortalFilePicker picker;
    Backend backend({}, &picker);

    // If invoked with a character card path (e.g. `hearth card.png`), import it on launch.
    if (argc >= 2) {
        const QString arg = QString::fromLocal8Bit(argv[1]);
        if (arg != "open" && QFileInfo::exists(arg))
            backend.importCharacterFile(arg);
    }

    QQmlApplicationEngine engine;
    QObject::connect(&translator, &Translator::changed, &engine, &QQmlEngine::retranslate);
    engine.rootContext()->setContextProperty("translator", &translator);
    engine.rootContext()->setContextProperty("theme", &theme);
    engine.rootContext()->setContextProperty("backend", &backend);
    engine.load(QUrl("qrc:/Main.qml"));
    if (engine.rootObjects().isEmpty())
        return 1;

    return app.exec();
}
