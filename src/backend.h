#pragma once

#include "filepicker.h"
#include "llmclient.h"
#include "lorebook.h"
#include "mediabridge.h"
#include "rag.h"
#include "storage.h"

#include <QObject>
#include <QVariantList>
#include <QVariantMap>

class Backend : public QObject {
    Q_OBJECT
    Q_PROPERTY(QVariantList characters READ characters NOTIFY charactersChanged)
    Q_PROPERTY(QVariantList groups READ groups NOTIFY groupsChanged)
    Q_PROPERTY(QString activeOwnerId READ activeOwnerId NOTIFY activeChatChanged)
    Q_PROPERTY(bool isGroupActive READ isGroupActive NOTIFY activeChatChanged)
    Q_PROPERTY(QVariantMap activeCharacter READ activeCharacter NOTIFY charactersChanged)
    Q_PROPERTY(QVariantList chats READ chats NOTIFY chatsChanged)
    Q_PROPERTY(QString activeChatId READ activeChatId NOTIFY activeChatChanged)
    Q_PROPERTY(QVariantList messages READ messages NOTIFY messagesChanged)
    Q_PROPERTY(QVariantList lorebooks READ lorebooks NOTIFY lorebooksChanged)
    Q_PROPERTY(QStringList activeLoreHits READ activeLoreHits NOTIFY messagesChanged)
    Q_PROPERTY(QVariantList presets READ presets NOTIFY presetsChanged)
    Q_PROPERTY(QString activePresetId READ activePresetId NOTIFY configChanged)
    Q_PROPERTY(QVariantMap config READ config NOTIFY configChanged)
    Q_PROPERTY(QStringList availableModels READ availableModels NOTIFY modelsChanged)
    Q_PROPERTY(bool streaming READ streaming NOTIFY streamingChanged)
    Q_PROPERTY(bool speaking READ speaking NOTIFY mediaStateChanged)
    Q_PROPERTY(bool recording READ recording NOTIFY mediaStateChanged)
    Q_PROPERTY(bool generatingImage READ generatingImage NOTIFY mediaStateChanged)
    Q_PROPERTY(int ragChunkCount READ ragChunkCount NOTIFY messagesChanged)
    Q_PROPERTY(QString statusMessage READ statusMessage NOTIFY statusChanged)
    Q_PROPERTY(QString errorMessage READ errorMessage NOTIFY errorChanged)
    Q_PROPERTY(bool sillyTavernDetected READ sillyTavernDetected CONSTANT)

public:
    explicit Backend(const QString &dataDir = {}, FilePicker *picker = nullptr, QObject *parent = nullptr);

    QVariantList characters() const;
    QVariantList groups() const;
    QString activeOwnerId() const { return m_activeOwnerId; }
    bool isGroupActive() const { return m_isGroupActive; }
    QVariantMap activeCharacter() const;
    QVariantList chats() const;
    QString activeChatId() const { return m_activeChat.id; }
    QVariantList messages() const;
    QVariantList lorebooks() const;
    QStringList activeLoreHits() const { return m_lastLoreHits; }
    QVariantList presets() const;
    QString activePresetId() const { return m_config.value("activePresetId").toString("default"); }
    QVariantMap config() const { return m_config.toVariantMap(); }
    QStringList availableModels() const { return m_availableModels; }
    bool streaming() const { return m_llm.isStreaming(); }
    bool speaking() const { return m_media.speaking(); }
    bool recording() const { return m_media.recording(); }
    bool generatingImage() const { return m_media.generatingImage(); }
    int ragChunkCount() const { return m_rag.chunkCount(m_activeOwnerId); }
    QString statusMessage() const { return m_statusMessage; }
    QString errorMessage() const { return m_errorMessage; }
    bool sillyTavernDetected() const;

    // Navigation & Characters
    Q_INVOKABLE void selectCharacter(const QString &id);
    Q_INVOKABLE void createCharacter(const QString &name, const QString &description,
                                     const QString &personality, const QString &scenario,
                                     const QString &firstMessage, const QString &systemPrompt);
    Q_INVOKABLE void updateCharacter(const QString &id, const QVariantMap &fields);
    Q_INVOKABLE void deleteCharacter(const QString &id);
    Q_INVOKABLE void importCharacterDialog();
    Q_INVOKABLE void exportCharacterDialog(const QString &id);
    Q_INVOKABLE bool importCharacterFile(const QString &path);
    Q_INVOKABLE void importFromSillyTavern(const QString &stUserDir = {});

    // Groups
    Q_INVOKABLE void selectGroup(const QString &id);
    Q_INVOKABLE void createGroup(const QString &name, const QStringList &memberIds, const QString &mode = "round_robin");
    Q_INVOKABLE void deleteGroup(const QString &id);
    Q_INVOKABLE void triggerGroupTurn(const QString &characterId);

    // Chats & Messages
    Q_INVOKABLE void newChat();
    Q_INVOKABLE void selectChat(const QString &chatId);
    Q_INVOKABLE void deleteChat(const QString &chatId);
    Q_INVOKABLE void sendMessage(const QString &text);
    Q_INVOKABLE void regenerateLast();
    Q_INVOKABLE void stopGeneration();
    Q_INVOKABLE void swipeMessage(int index, int delta);
    Q_INVOKABLE void editMessage(int index, const QString &newText);
    Q_INVOKABLE void deleteMessage(int index);
    Q_INVOKABLE void forkChatFrom(int index);

    // Lorebooks
    Q_INVOKABLE void createLorebook(const QString &name);
    Q_INVOKABLE void saveLoreEntry(const QString &bookId, const QVariantMap &entry);
    Q_INVOKABLE void deleteLoreEntry(const QString &bookId, const QString &entryId);
    Q_INVOKABLE void deleteLorebook(const QString &bookId);
    Q_INVOKABLE void linkLorebookToCharacter(const QString &bookId);

    // Presets & Config
    Q_INVOKABLE void saveConfig(const QVariantMap &cfg);
    Q_INVOKABLE void refreshModels();
    Q_INVOKABLE void selectPreset(const QString &id);
    Q_INVOKABLE void savePreset(const QVariantMap &preset);
    Q_INVOKABLE void deletePreset(const QString &id);

    // RAG & Media
    Q_INVOKABLE void purgeActiveMemory();
    Q_INVOKABLE void speakMessage(int index);
    Q_INVOKABLE void stopSpeaking();
    Q_INVOKABLE void toggleVoiceInput();
    Q_INVOKABLE void generateSceneImage(const QString &prompt);
    Q_INVOKABLE void clearError();

signals:
    void charactersChanged();
    void groupsChanged();
    void chatsChanged();
    void activeChatChanged();
    void messagesChanged();
    void lorebooksChanged();
    void presetsChanged();
    void configChanged();
    void modelsChanged();
    void streamingChanged();
    void mediaStateChanged();
    void statusChanged();
    void errorChanged();
    void voiceTranscriptionReady(const QString &text);

private:
    void reloadAll();
    void loadOwnerChats(const QString &ownerId, bool isGroup);
    void startGenerationForCharacter(const Character &speaker, bool appendNewSwipe);
    QString applyPlaceholders(QString text, const Character &c) const;
    Character pickNextGroupSpeaker() const;
    void setStatus(const QString &msg);
    void setError(const QString &msg);

    Storage m_storage;
    LorebookEngine m_lore;
    RagEngine m_rag;
    MediaBridge m_media;
    LlmClient m_llm;
    FilePicker *m_picker = nullptr;

    QJsonObject m_config;
    QList<Character> m_characters;
    QList<GroupChat> m_groups;
    QList<ChatSession> m_chats;
    QList<Lorebook> m_lorebooks;
    QList<QJsonObject> m_presets;

    QString m_activeOwnerId;
    bool m_isGroupActive = false;
    ChatSession m_activeChat;
    QStringList m_lastLoreHits;
    QStringList m_availableModels;
    int m_streamingMsgIndex = -1;
    int m_groupTurnCursor = 0;
    QString m_statusMessage;
    QString m_errorMessage;
};
