#include <QDir>
#include <QFile>
#include <QTemporaryDir>
#include <QtTest>

#include "backend.h"
#include "lorebook.h"
#include "rag.h"
#include "storage.h"
#include "theme.h"
#include "translator.h"

class HearthTests : public QObject {
    Q_OBJECT

private slots:
    void themeFallsBack() {
        QTemporaryDir dir;
        Theme theme(dir.path());
        QCOMPARE(theme.accent(), QString("#FFD60A"));
        QCOMPARE(theme.accentForeground(), QString("black"));
    }

    void themeReadsAccentAndSurface() {
        QTemporaryDir dir;
        QDir(dir.path()).mkpath("theme");
        write(dir.path() + "/theme/colors.toml",
              "accent = \"#112233\"\nbackground = \"#1a1b26\"\ndark_background = \"#13141c\"\n");

        Theme theme(dir.path());
        QCOMPARE(theme.accent(), QString("#112233"));
        QCOMPARE(theme.accentForeground(), QString("white"));
        QCOMPARE(theme.background(), QString("#13141c"));
        QCOMPARE(theme.surface(), QString("#1a1b26"));
    }

    void themeFollowsHyprlandRounding() {
        QTemporaryDir dir;
        const QString response = dir.filePath("response.json"), command = dir.filePath("hyprctl");
        write(command, "#!/bin/sh\ncat '" + response.toUtf8() + "'\n");
        QVERIFY(QFile::setPermissions(command, QFile::ReadOwner | QFile::WriteOwner | QFile::ExeOwner));
        write(response, "{\"int\":0}");

        Theme theme(dir.path(), nullptr, command);
        QCOMPARE(theme.radius(), 0);
        write(response, "{\"int\":8}");
        QTRY_COMPARE(theme.radius(), 8);
    }

    void translatorFollowsLanguageAndPlurals() {
        QTemporaryDir dir;
        write(dir.path() + "/language", "pt-BR\n");
        write(dir.path() + "/pt.json", R"({"Save": "Guardar", "Open": "Abrir"})");
        write(dir.path() + "/pt-BR.json", R"({"Save": "Salvar", "%n memories": {"one": "%n memória", "other": "%n memórias"}})");

        Translator translator(dir.path() + "/language", dir.path());
        QCOMPARE(translator.language(), QString("pt-BR"));
        QCOMPARE(translator.translate("Main", "Save"), QString("Salvar"));
        QCOMPARE(translator.translate("Main", "Open"), QString("Abrir"));
        QCOMPARE(translator.translate("Main", "%n memories", nullptr, 3), QString("%n memórias"));
    }

    void pngCardRoundTrip() {
        QTemporaryDir dir;
        Storage storage(dir.path());

        Character c;
        c.id = "alice";
        c.name = "Alice";
        c.description = "Curator of forgotten books.";
        c.firstMessage = "Welcome to the archive.";
        QVERIFY(storage.saveCharacter(c));

        const QString cardPath = dir.filePath("alice.png");
        QVERIFY(storage.exportCharacterFile("alice", cardPath));

        Character imported;
        QVERIFY(storage.importCharacterFile(cardPath, &imported));
        QCOMPARE(imported.name, QString("Alice"));
        QCOMPARE(imported.description, QString("Curator of forgotten books."));
        QCOMPARE(imported.firstMessage, QString("Welcome to the archive."));
    }

    void lorebookMatchesKeywordsAndRegex() {
        Lorebook book;
        book.id = "world";
        book.scanDepth = 2;
        book.tokenBudget = 500;

        LoreEntry e1;
        e1.id = "1";
        e1.comment = "Citadel";
        e1.keys = {"citadel", "/silver\\s+gate/i"};
        e1.content = "The Citadel stands above the Silver Gate.";
        e1.order = 10;

        LoreEntry e2;
        e2.id = "2";
        e2.comment = "Disabled";
        e2.keys = {"citadel"};
        e2.content = "Should not appear.";
        e2.enabled = false;

        book.entries = {e1, e2};
        const auto res = LorebookEngine::evaluate({book}, {"We approach the Silver Gate at dusk."});
        QVERIFY(res.beforeChar.contains("Citadel stands"));
        QVERIFY(!res.beforeChar.contains("Should not appear"));
        QCOMPARE(res.matchedComments, QStringList{"Citadel"});
    }

    void ragIndexesAndRetrievesRelevantMemory() {
        QTemporaryDir dir;
        RagEngine rag(dir.path());
        rag.indexText("char1", "m1", "Alice hid the brass key inside the grandfather clock.", "chat1");
        rag.indexText("char1", "m2", "The bakery down the street sells fresh sourdough bread.", "chat1");

        const QStringList hits = rag.queryLocal("char1", "Where is the brass key hidden?", 1);
        QCOMPARE(hits.size(), 1);
        QVERIFY(hits.first().contains("grandfather clock"));
    }

    void backendSwipesEditAndFork() {
        QTemporaryDir dir;
        Backend backend(dir.path());
        backend.createCharacter("Tester", "Desc", "Pers", "Scen", "Hello!", "");
        QCOMPARE(backend.messages().size(), 1);

        backend.editMessage(0, "Edited greeting");
        QCOMPARE(backend.messages().first().toMap().value("text").toString(), QString("Edited greeting"));

        backend.forkChatFrom(0);
        QCOMPARE(backend.chats().size(), 2);
    }

private:
    static void write(const QString &path, const QByteArray &contents) {
        QFile file(path);
        QVERIFY(file.open(QIODevice::WriteOnly));
        QCOMPARE(file.write(contents), contents.size());
    }
};

QTEST_MAIN(HearthTests)
#include "hearth_tests.moc"
