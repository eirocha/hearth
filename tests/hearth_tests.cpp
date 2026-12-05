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

    void ragChunksDocumentsAndExcludesSource() {
        QTemporaryDir dir;
        RagEngine rag(dir.path());
        const QString docPath = dir.filePath("lore.txt");
        write(docPath, QByteArray("Silverhaven is a quiet mountain village known for alchemy. ").repeated(20));

        const int count = rag.indexDocument("hero", docPath);
        QVERIFY(count >= 2);
        const QStringList hits = rag.queryLocal("hero", "mountain village alchemy", 4, "chat-1");
        QVERIFY(!hits.isEmpty());

        rag.indexText("hero", "m1", "mountain village alchemy in active chat", "chat-1");
        const QStringList filtered = rag.queryLocal("hero", "active chat", 4, "chat-1");
        for (const auto &h : filtered)
            QVERIFY(!h.contains("active chat"));

        const int beforeCount = rag.chunkCount("hero");
        rag.removeChunk("hero", "m1");
        QCOMPARE(rag.chunkCount("hero"), beforeCount - 1);
        rag.removeBySource("hero", "doc:lore.txt");
        QCOMPARE(rag.chunkCount("hero"), 0);
    }

    void backendPersonasRegexSummaryAndSlash() {
        QTemporaryDir dir;
        Backend backend(dir.path());
        backend.createCharacter("Tester", "Desc", "Pers", "Scen", "*Seraphina sorri calorosamente.* Olá!", "");
        QCOMPARE(backend.detectedMood(), QString("😊"));

        backend.savePersona(QVariantMap{{"id", "p1"}, {"name", "Kael"}, {"description", "A wandering bard."}});
        QCOMPARE(backend.activePersonaId(), QString("p1"));
        QCOMPARE(backend.config().value("userName").toString(), QString("Kael"));

        backend.saveRegexRule(QVariantMap{{"id", "r1"}, {"pattern", "foo"}, {"replacement", "bar"}, {"placement", "output"}, {"enabled", true}});
        QCOMPARE(backend.regexRules().size(), 1);

        backend.setChatSummary("Kael met Seraphina at the tavern.");
        QCOMPARE(backend.chatSummary(), QString("Kael met Seraphina at the tavern."));
        QVERIFY(backend.estimatedContextTokens() > 0);

        backend.sendMessage("/sys Rain begins to fall.");
        QCOMPARE(backend.messages().size(), 2);
        QCOMPARE(backend.messages().last().toMap().value("role").toString(), QString("system"));

        backend.sendMessage("/help");
        QCOMPARE(backend.messages().size(), 3);

        backend.saveQuickReply(QVariantMap{{"id", "qr1"}, {"label", "Help"}, {"command", "/sys Note | /help"}});
        QCOMPARE(backend.quickReplies().size(), 1);
        backend.runQuickReply("/sys Note");
        QCOMPARE(backend.messages().size(), 4);

        backend.forkChatFrom(1);
        bool foundFork = false;
        for (const auto &v : backend.chats()) {
            if (v.toMap().value("id").toString() == backend.activeChatId()) {
                QCOMPARE(v.toMap().value("forkMessageIndex").toInt(), 1);
                foundFork = true;
            }
        }
        QVERIFY(foundFork);
    }

    void groupMuteSkipsMutedMembers() {
        QTemporaryDir dir;
        Backend backend(dir.path());
        backend.createCharacter("Alice", "A", "P", "S", "Hi", "");
        backend.createCharacter("Bob", "B", "P", "S", "Hey", "");
        const auto chars = backend.characters();
        const QString aliceId = chars.at(0).toMap().value("id").toString();
        const QString bobId = chars.at(1).toMap().value("id").toString();
        backend.createGroup("Tavern", {aliceId, bobId}, "round_robin");
        QCOMPARE(backend.activeGroupMembers().size(), 2);
        backend.toggleGroupMemberMute(aliceId);
        QVERIFY(backend.activeGroupMembers().at(0).toMap().value("muted").toBool());
    }

    void chatSessionFoldedBlocksRoundTrip() {
        QTemporaryDir dir;
        Storage storage(dir.path());
        ChatSession s;
        s.id = "c1";
        s.characterId = "hero";
        s.title = "Test";
        s.foldedBlocks.append({0, 6, "They arrived at the tavern and met the innkeeper."});
        QCOMPARE(s.foldedUpTo(), 6);
        QVERIFY(storage.saveChat(s));

        const ChatSession loaded = storage.loadChat("hero", "c1");
        QCOMPARE(loaded.foldedBlocks.size(), 1);
        QCOMPARE(loaded.foldedUpTo(), 6);
        QCOMPARE(loaded.foldedBlocks.first().summary, QString("They arrived at the tavern and met the innkeeper."));
    }

    void deletedCharacterGoesToTrash() {
        QTemporaryDir dir;
        Storage storage(dir.path());
        Character c;
        c.id = "doomed";
        c.name = "Doomed";
        QVERIFY(storage.saveCharacter(c));
        QVERIFY(storage.deleteCharacter("doomed"));

        QVERIFY(!QFileInfo::exists(dir.path() + "/characters/doomed.json"));
        const QDir trash(dir.path() + "/trash");
        const auto entries = trash.entryInfoList({"doomed.json.*"}, QDir::Files);
        QCOMPARE(entries.size(), 1);
        const QJsonObject restored = Storage::readJsonObject(entries.first().absoluteFilePath());
        QCOMPARE(restored.value("name").toString(), QString("Doomed"));

        // A second deletion gets a unique trashed name instead of colliding.
        QVERIFY(storage.saveCharacter(c));
        QVERIFY(storage.deleteCharacter("doomed"));
        QCOMPARE(trash.entryInfoList({"doomed.json.*"}, QDir::Files).size(), 2);

        // Absent files report failure and add nothing to the trash.
        QVERIFY(!storage.deleteCharacter("doomed"));
        QCOMPARE(trash.entryInfoList({"doomed.json.*"}, QDir::Files).size(), 2);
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
