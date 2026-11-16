#include "cli.h"
#include "backend.h"
#include "storage.h"

#include <QCoreApplication>
#include <QDir>
#include <QEventLoop>
#include <QFile>
#include <QFileInfo>
#include <QJsonArray>
#include <QJsonDocument>
#include <QJsonObject>
#include <cstdio>

namespace {
bool hasFlag(const QStringList &args, const QString &flag) {
    return args.contains(flag);
}

QString flagValue(const QStringList &args, const QString &flag) {
    const int idx = args.indexOf(flag);
    if (idx >= 0 && idx + 1 < args.size())
        return args.at(idx + 1);
    return {};
}

void printJson(const QJsonValue &val) {
    QJsonDocument doc = val.isArray() ? QJsonDocument(val.toArray()) : QJsonDocument(val.toObject());
    std::fprintf(stdout, "%s\n", doc.toJson(QJsonDocument::Indented).constData());
}
} // namespace

bool Cli::shouldRunHeadless(int argc, char *argv[]) {
    if (argc < 2)
        return false;
    const QString cmd = QString::fromLocal8Bit(argv[1]);
    return cmd != "open" && !QFileInfo::exists(cmd);
}

int Cli::run(int argc, char *argv[]) {
    QCoreApplication app(argc, argv);
    app.setApplicationName("hearth");
    app.setApplicationVersion("0.1.0");

    const QStringList args = app.arguments();
    const QString cmd = args.value(1);
    const bool jsonOut = hasFlag(args, "--json");

    if (cmd == "--help" || cmd == "-h" || cmd == "help") {
        std::fprintf(stdout,
                     "Usage: hearth [open | <card.png|json>]\n"
                     "       hearth characters [--json]\n"
                     "       hearth import <path> [--json]\n"
                     "       hearth export <character-id> <dest.png|json> [--json]\n"
                     "       hearth chat --character <id|name> --message <text> [--json]\n"
                     "       hearth skill install\n");
        return 0;
    }

    if (cmd == "skill" && args.value(2) == "install") {
        const QString skillDir = QDir::homePath() + "/.gemini/config/skills/hearth";
        QDir().mkpath(skillDir);
        const QByteArray content =
            "---\nname: hearth\ndescription: Drive Hearth (native Omarchy LLM character & chat app) headlessly.\n---\n\n"
            "# Hearth CLI\n\n"
            "- List characters: `hearth characters --json`\n"
            "- Import card or SillyTavern dir: `hearth import <path> --json`\n"
            "- Export card: `hearth export <id> <dest.png> --json`\n"
            "- Chat with a character: `hearth chat --character <id|name> --message \"...\" --json`\n";
        if (!Storage::writeAtomic(skillDir + "/SKILL.md", content)) {
            std::fprintf(stderr, "Failed to install skill\n");
            return 1;
        }
        std::fprintf(stdout, "Installed skill to %s/SKILL.md\n", qPrintable(skillDir));
        return 0;
    }

    Storage storage;

    if (cmd == "characters") {
        const auto chars = storage.listCharacters();
        if (jsonOut) {
            QJsonArray arr;
            for (const auto &c : chars)
                arr.append(c.toJson());
            printJson(arr);
        } else {
            for (const auto &c : chars)
                std::fprintf(stdout, "%s\t%s\n", qPrintable(c.id), qPrintable(c.name));
        }
        return 0;
    }

    if (cmd == "import") {
        const QString target = args.value(2);
        if (target.isEmpty()) {
            std::fprintf(stderr, "Missing path argument\n");
            return 1;
        }
        if (QFileInfo(target).isDir()) {
            const auto stats = storage.importFromSillyTavern(target);
            if (jsonOut) {
                printJson(QJsonObject{
                    {"characters", stats.characters},
                    {"chats", stats.chats},
                    {"lorebooks", stats.lorebooks},
                    {"presets", stats.presets}
                });
            } else {
                std::fprintf(stdout, "Imported %d characters, %d chats, %d lorebooks, %d presets\n",
                             stats.characters, stats.chats, stats.lorebooks, stats.presets);
            }
            return 0;
        }
        Character c;
        if (!storage.importCharacterFile(target, &c)) {
            std::fprintf(stderr, "Failed to import %s\n", qPrintable(target));
            return 1;
        }
        if (jsonOut)
            printJson(c.toJson());
        else
            std::fprintf(stdout, "Imported %s (%s)\n", qPrintable(c.name), qPrintable(c.id));
        return 0;
    }

    if (cmd == "export") {
        const QString id = args.value(2);
        const QString dest = args.value(3);
        if (id.isEmpty() || dest.isEmpty() || !storage.exportCharacterFile(id, dest)) {
            std::fprintf(stderr, "Failed to export character %s\n", qPrintable(id));
            return 1;
        }
        if (jsonOut)
            printJson(QJsonObject{{"exported", dest}});
        else
            std::fprintf(stdout, "Exported %s -> %s\n", qPrintable(id), qPrintable(dest));
        return 0;
    }

    if (cmd == "chat") {
        const QString charQuery = flagValue(args, "--character");
        const QString message = flagValue(args, "--message");
        if (charQuery.isEmpty() || message.isEmpty()) {
            std::fprintf(stderr, "Both --character and --message are required\n");
            return 1;
        }

        Backend backend;
        QString matchedId;
        for (const auto &v : backend.characters()) {
            const QVariantMap m = v.toMap();
            if (m.value("id").toString() == charQuery ||
                m.value("name").toString().compare(charQuery, Qt::CaseInsensitive) == 0) {
                matchedId = m.value("id").toString();
                break;
            }
        }
        if (matchedId.isEmpty()) {
            std::fprintf(stderr, "Character not found: %s\n", qPrintable(charQuery));
            return 1;
        }
        backend.selectCharacter(matchedId);

        QEventLoop loop;
        int exitCode = 0;
        QObject::connect(&backend, &Backend::streamingChanged, &loop, [&]() {
            if (!backend.streaming())
                loop.quit();
        });
        QObject::connect(&backend, &Backend::errorChanged, &loop, [&]() {
            if (!backend.errorMessage().isEmpty()) {
                std::fprintf(stderr, "%s\n", qPrintable(backend.errorMessage()));
                exitCode = 1;
                loop.quit();
            }
        });
        backend.sendMessage(message);
        if (backend.streaming())
            loop.exec();

        if (exitCode == 0) {
            const auto msgs = backend.messages();
            const QString reply = msgs.isEmpty() ? QString() : msgs.last().toMap().value("text").toString();
            if (jsonOut)
                printJson(QJsonObject{{"character", matchedId}, {"reply", reply}});
            else
                std::fprintf(stdout, "%s\n", qPrintable(reply));
        }
        return exitCode;
    }

    std::fprintf(stderr, "Unknown command: %s\n", qPrintable(cmd));
    return 1;
}
