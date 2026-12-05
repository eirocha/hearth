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
    Q_PROPERTY(QVariantList configPresets READ presets NOTIFY presetsChanged)
    Q_PROPERTY(QVariantList personas READ personas NOTIFY configChanged)
    Q_PROPERTY(QString activePersonaId READ activePersonaId NOTIFY configChanged)
    Q_PROPERTY(QVariantList regexRules READ regexRules NOTIFY configChanged)
    Q_PROPERTY(QString chatSummary READ chatSummary NOTIFY messagesChanged)
    Q_PROPERTY(int foldedBlockCount READ foldedBlockCount NOTIFY messagesChanged)
    Q_PROPERTY(int estimatedContextTokens READ estimatedContextTokens NOTIFY messagesChanged)
    Q_PROPERTY(QString detectedMood READ detectedMood NOTIFY messagesChanged)
    Q_PROPERTY(QString detectedSpriteUrl READ detectedSpriteUrl NOTIFY messagesChanged)
    Q_PROPERTY(QString pendingAttachment READ pendingAttachment NOTIFY pendingAttachmentChanged)
    Q_PROPERTY(QVariantList quickReplies READ quickReplies NOTIFY configChanged)
    Q_PROPERTY(QString chatBackgroundUrl READ chatBackgroundUrl NOTIFY configChanged)
    Q_PROPERTY(QVariantList activeGroupMembers READ activeGroupMembers NOTIFY groupsChanged)
    Q_PROPERTY(QVariantMap config READ config NOTIFY configChanged)
    Q_PROPERTY(QStringList availableModels READ availableModels NOTIFY modelsChanged)
    Q_PROPERTY(bool streaming READ streaming NOTIFY streamingChanged)
    Q_PROPERTY(int streamingIndex READ streamingIndex NOTIFY streamingChanged)
    Q_PROPERTY(QString streamingText READ streamingText NOTIFY streamingChunkChanged)
    Q_PROPERTY(QString streamingReasoning READ streamingReasoning NOTIFY streamingChunkChanged)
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
    int streamingIndex() const { return m_streamingMsgIndex; }
    QString streamingText() const;
    QString streamingReasoning() const;
    QVariantList personas() const;
    QString activePersonaId() const;
    QVariantList regexRules() const;
    QString chatSummary() const { return m_activeChat.summary; }
    int foldedBlockCount() const { return m_activeChat.foldedBlocks.size(); }
    int estimatedContextTokens() const;
    QString detectedMood() const;
    QString detectedSpriteUrl() const;
    QString pendingAttachment() const { return m_pendingAttachment; }
    QVariantList quickReplies() const;
    QString chatBackgroundUrl() const;
    QVariantList activeGroupMembers() const;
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
    Q_INVOKABLE void selectPersona(const QString &id);
    Q_INVOKABLE void savePersona(const QVariantMap &persona);
    Q_INVOKABLE void deletePersona(const QString &id);
    Q_INVOKABLE void saveRegexRule(const QVariantMap &rule);
    Q_INVOKABLE void deleteRegexRule(const QString &id);
    Q_INVOKABLE void summarizeChat();
    Q_INVOKABLE void setChatSummary(const QString &summary);
    Q_INVOKABLE void continueLast();
    Q_INVOKABLE void impersonateUser();
    Q_INVOKABLE void pickAttachment();
    Q_INVOKABLE void clearAttachment();
    Q_INVOKABLE void saveQuickReply(const QVariantMap &qr);
    Q_INVOKABLE void deleteQuickReply(const QString &id);
    Q_INVOKABLE void runQuickReply(const QString &script);
    Q_INVOKABLE void pickChatBackground();
    Q_INVOKABLE void clearChatBackground();
    Q_INVOKABLE void toggleGroupMemberMute(const QString &charId);
    Q_INVOKABLE void webSearchAndSend(const QString &query);

    // RAG & Media
    Q_INVOKABLE void importRagDocument();
    Q_INVOKABLE void reindexActiveMemory();
    Q_INVOKABLE void purgeActiveMemory();
    Q_INVOKABLE void speakMessage(int index);
    Q_INVOKABLE void stopSpeaking();
    Q_INVOKABLE void toggleVoiceInput();
    Q_INVOKABLE void generateSceneImage(const QString &prompt);
    Q_INVOKABLE void clearError();
    Q_INVOKABLE void notify(const QString &msg) { setStatus(msg); }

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
    void streamingChunkChanged();
    void mediaStateChanged();
    void statusChanged();
    void errorChanged();
    void voiceTranscriptionReady(const QString &text);
    void pendingAttachmentChanged();
    void impersonationReady(const QString &text);

private:
    void reloadAll();
    void loadOwnerChats(const QString &ownerId, bool isGroup);
    void startGenerationForCharacter(const Character &speaker, bool appendNewSwipe, bool continueExisting = false);
    void continueGenerationWithRag(const Character &speaker, bool appendNewSwipe, bool continueExisting, const QStringList &ragMemories);
    void maybeAutoFold();
    LlmRequest buildAuxRequest(const QString &systemPrompt, const QJsonArray &messages, const QJsonObject &sampling) const;
    QString applyPlaceholders(QString text, const Character &c) const;
    QString applyRegexRules(QString text, const QString &placement) const;
    QJsonObject activePersonaObject() const;
    static int estimateTokens(const QString &text);
    QString detectedMoodKey() const;
    Character pickNextGroupSpeaker() const;
    void setStatus(const QString &msg);
    void setError(const QString &msg);

    QString m_pendingAttachment;
    QString m_pendingWebContext;
    QNetworkAccessManager m_webNam;
    bool m_continuing = false;
    bool m_foldingInProgress = false;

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
