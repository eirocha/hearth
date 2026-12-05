#pragma once

#include <QJsonArray>
#include <QJsonObject>
#include <QString>
#include <QVariantList>
#include <QVariantMap>

struct Character {
    QString id;
    QString name;
    QString description;
    QString personality;
    QString scenario;
    QString firstMessage;
    QString exampleDialogue;
    QString systemPrompt;
    QString postHistoryInstructions;
    QStringList alternateGreetings;
    QStringList tags;
    QString avatarPath;
    QString linkedLorebookId;
    QJsonObject rawExtensions;

    QJsonObject toJson() const;
    static Character fromJson(const QJsonObject &obj, const QString &idFallback = {});
    static Character fromCardJson(const QJsonObject &card, const QString &idFallback = {});
    QJsonObject toCardV2Json() const;
};

struct ChatMessage {
    QString id;
    QString role; // "user", "assistant", "system"
    QString name; // speaker name (important for group chats)
    QString timestamp;
    QStringList swipes;
    QStringList reasoningSwipes;
    int swipeIndex = 0;
    QString imagePath; // optional generated/attached image

    QString activeText() const {
        if (swipes.isEmpty()) return {};
        const int idx = qBound(0, swipeIndex, swipes.size() - 1);
        return swipes.at(idx);
    }

    QString activeReasoning() const {
        if (reasoningSwipes.isEmpty()) return {};
        const int idx = qBound(0, swipeIndex, reasoningSwipes.size() - 1);
        return reasoningSwipes.at(idx);
    }

    QJsonObject toJson() const;
    static ChatMessage fromJson(const QJsonObject &obj);
};

struct FoldedBlock {
    int fromIndex = 0;
    int toIndex = 0;
    QString summary;
};

struct ChatSession {
    QString id;
    QString characterId; // or groupId when isGroup == true
    bool isGroup = false;
    QString title;
    QString updatedAt;
    QString summary;
    QString parentChatId;
    int forkMessageIndex = -1;
    QList<FoldedBlock> foldedBlocks;
    QList<ChatMessage> messages;

    int foldedUpTo() const {
        int hi = 0;
        for (const auto &b : foldedBlocks)
            hi = qMax(hi, b.toIndex);
        return hi;
    }

    QJsonObject toJson() const;
    static ChatSession fromJson(const QJsonObject &obj);
};

struct GroupChat {
    QString id;
    QString name;
    QStringList memberIds;
    QStringList mutedIds;
    QJsonObject weights;
    QString activationMode = "round_robin"; // "round_robin", "natural", "manual"
    QString avatarPath;

    QJsonObject toJson() const;
    static GroupChat fromJson(const QJsonObject &obj);
};

class Storage {
public:
    explicit Storage(const QString &rootDir = {});

    QString rootDir() const { return m_root; }
    QString charactersDir() const { return m_root + "/characters"; }
    QString chatsDir() const { return m_root + "/chats"; }
    QString groupsDir() const { return m_root + "/groups"; }
    QString lorebooksDir() const { return m_root + "/lorebooks"; }
    QString presetsDir() const { return m_root + "/presets"; }
    QString vectorsDir() const { return m_root + "/vectors"; }
    QString mediaDir() const { return m_root + "/media"; }
    QString trashDir() const { return m_root + "/trash"; }

    static bool writeAtomic(const QString &path, const QByteArray &data, bool restrictPermissions = false);
    static QJsonObject readJsonObject(const QString &path);
    static bool writeJsonObject(const QString &path, const QJsonObject &obj, bool restrictPermissions = false);

    // Config
    QJsonObject loadConfig() const;
    bool saveConfig(const QJsonObject &cfg) const;

    // Characters
    QList<Character> listCharacters() const;
    Character loadCharacter(const QString &id) const;
    bool saveCharacter(const Character &c) const;
    bool deleteCharacter(const QString &id) const;

    // PNG Card v2/v3
    static QJsonObject extractCardFromPng(const QByteArray &pngData);
    static QByteArray embedCardInPng(const QByteArray &pngData, const QJsonObject &cardJson);
    bool importCharacterFile(const QString &filePath, Character *outChar = nullptr, QJsonObject *outEmbeddedBook = nullptr) const;
    bool exportCharacterFile(const QString &id, const QString &destPath) const;

    // Chats
    QList<ChatSession> listChats(const QString &ownerId) const;
    ChatSession loadChat(const QString &ownerId, const QString &chatId) const;
    bool saveChat(const ChatSession &chat) const;
    bool deleteChat(const QString &ownerId, const QString &chatId) const;

    // Groups
    QList<GroupChat> listGroups() const;
    bool saveGroup(const GroupChat &g) const;
    bool deleteGroup(const QString &id) const;

    // Presets
    QList<QJsonObject> listPresets() const;
    bool savePreset(const QJsonObject &preset) const;
    bool deletePreset(const QString &id) const;

    // SillyTavern bulk importer
    struct ImportStats {
        int characters = 0;
        int chats = 0;
        int lorebooks = 0;
        int presets = 0;
    };
    ImportStats importFromSillyTavern(const QString &stUserDir) const;

    static QString makeId(const QString &prefix = {});
    static QString slugify(const QString &name);

private:
    void ensureDirs() const;
    void seedDefaultsIfEmpty() const;

    // Deletes move files (or directories) into trashDir() instead of removing
    // them, so an accidental delete is recoverable. Entries are named after the
    // original file plus a deletion timestamp; pruneTrash() discards entries
    // older than kTrashRetentionDays.
    bool moveToTrash(const QString &path) const;
    void pruneTrash() const;

    QString m_root;
};
