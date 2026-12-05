#include "backend.h"

#include <QDateTime>
#include <QDir>
#include <QFileInfo>
#include <QJsonArray>
#include <QRandomGenerator>
#include <QRegularExpression>
#include <QUrl>

Backend::Backend(const QString &dataDir, FilePicker *picker, QObject *parent)
    : QObject(parent),
      m_storage(dataDir),
      m_lore(m_storage.lorebooksDir()),
      m_rag(m_storage.vectorsDir()),
      m_media(m_storage.mediaDir()),
      m_picker(picker) {
    connect(&m_llm, &LlmClient::tokenReceived, this, [this](const QString &delta) {
        if (m_streamingMsgIndex >= 0 && m_streamingMsgIndex < m_activeChat.messages.size()) {
            auto &msg = m_activeChat.messages[m_streamingMsgIndex];
            if (!msg.swipes.isEmpty()) {
                const int idx = qBound(0, msg.swipeIndex, msg.swipes.size() - 1);
                msg.swipes[idx] += delta;
                emit streamingChunkChanged();
            }
        }
    });

    connect(&m_llm, &LlmClient::reasoningReceived, this, [this](const QString &delta) {
        if (m_streamingMsgIndex >= 0 && m_streamingMsgIndex < m_activeChat.messages.size()) {
            auto &msg = m_activeChat.messages[m_streamingMsgIndex];
            if (!msg.swipes.isEmpty()) {
                const int idx = qBound(0, msg.swipeIndex, msg.swipes.size() - 1);
                while (msg.reasoningSwipes.size() < msg.swipes.size())
                    msg.reasoningSwipes.append(QString());
                msg.reasoningSwipes[idx] += delta;
                emit streamingChunkChanged();
            }
        }
    });

    connect(&m_llm, &LlmClient::completed, this, [this](const QString &fullText, const QString &fullReasoning) {
        int completedIdx = m_streamingMsgIndex;
        if (m_streamingMsgIndex >= 0 && m_streamingMsgIndex < m_activeChat.messages.size()) {
            auto &msg = m_activeChat.messages[m_streamingMsgIndex];
            if (!msg.swipes.isEmpty()) {
                const int idx = qBound(0, msg.swipeIndex, msg.swipes.size() - 1);
                if (!m_continuing && !fullText.isEmpty())
                    msg.swipes[idx] = applyRegexRules(fullText, "output");
                else if (!msg.swipes[idx].isEmpty())
                    msg.swipes[idx] = applyRegexRules(msg.swipes[idx], "output");
                if (!fullReasoning.isEmpty()) {
                    while (msg.reasoningSwipes.size() < msg.swipes.size())
                        msg.reasoningSwipes.append(QString());
                    msg.reasoningSwipes[idx] = m_continuing
                                                   ? (msg.reasoningSwipes[idx] + "\n" + fullReasoning).trimmed()
                                                   : fullReasoning;
                }
            }
            if (m_config.value("ragEnabled").toBool(true)) {
                m_rag.indexText(m_activeOwnerId,
                                msg.id,
                                msg.name + ": " + msg.activeText(),
                                m_activeChat.id,
                                m_config.value("provider").toString(),
                                m_config.value("baseUrl").toString(),
                                m_config.value("apiKey").toString(),
                                m_config.value("embeddingModel").toString());
            }
        }
        m_streamingMsgIndex = -1;
        m_continuing = false;
        m_activeChat.updatedAt = QDateTime::currentDateTimeUtc().toString(Qt::ISODate);
        m_storage.saveChat(m_activeChat);
        emit streamingChanged();
        emit streamingChunkChanged();
        emit messagesChanged();
        setStatus(tr("Ready"));
        maybeAutoFold();

        const QString targetLang = m_config.value("autoTranslateLang").toString().trimmed();
        if (!targetLang.isEmpty() && completedIdx >= 0 && completedIdx < m_activeChat.messages.size()) {
            const QString orig = m_activeChat.messages.at(completedIdx).activeText();
            if (!orig.isEmpty()) {
                const LlmRequest trReq = buildAuxRequest(
                    QString("Translate the following roleplay text into %1, preserving formatting, italics (*action*), and character voice. Output only the translation.").arg(targetLang),
                    QJsonArray{QJsonObject{{"role", "user"}, {"content", orig}}},
                    QJsonObject{{"temperature", 0.2}, {"maxTokens", 2048}, {"enableThinking", false}});
                m_llm.oneShotChat(trReq, [this, completedIdx](const QString &translated, const QString &err) {
                    if (err.isEmpty() && !translated.isEmpty() && completedIdx < m_activeChat.messages.size()) {
                        auto &m = m_activeChat.messages[completedIdx];
                        if (!m.swipes.isEmpty()) {
                            m.swipes[qBound(0, m.swipeIndex, m.swipes.size() - 1)] = translated;
                            m_storage.saveChat(m_activeChat);
                            emit messagesChanged();
                        }
                    }
                });
            }
        }
    });

    connect(&m_llm, &LlmClient::failed, this, [this](const QString &err) {
        if (m_streamingMsgIndex >= 0 && m_streamingMsgIndex < m_activeChat.messages.size()) {
            auto &msg = m_activeChat.messages[m_streamingMsgIndex];
            if (msg.activeText().isEmpty() && msg.activeReasoning().isEmpty()) {
                if (msg.swipes.size() > 1) {
                    if (msg.swipeIndex >= 0 && msg.swipeIndex < msg.reasoningSwipes.size())
                        msg.reasoningSwipes.removeAt(msg.swipeIndex);
                    msg.swipes.removeAt(msg.swipeIndex);
                    msg.swipeIndex = qMax(0, msg.swipeIndex - 1);
                } else {
                    m_activeChat.messages.removeAt(m_streamingMsgIndex);
                }
            }
        }
        m_streamingMsgIndex = -1;
        emit streamingChanged();
        emit streamingChunkChanged();
        emit messagesChanged();
        setError(err);
    });

    connect(&m_llm, &LlmClient::modelsFetched, this, [this](const QStringList &models) {
        m_availableModels = models;
        emit modelsChanged();
        if (!models.isEmpty())
            setStatus(tr("Loaded %n models", "", models.size()));
    });

    connect(&m_media, &MediaBridge::stateChanged, this, &Backend::mediaStateChanged);
    connect(&m_media, &MediaBridge::mediaError, this, &Backend::setError);
    connect(&m_media, &MediaBridge::transcriptionReady, this, &Backend::voiceTranscriptionReady);
    connect(&m_media, &MediaBridge::imageGenerated, this, [this](const QString &path, const QString &prompt) {
        ChatMessage imgMsg;
        imgMsg.id = Storage::makeId("msg");
        imgMsg.role = "assistant";
        imgMsg.name = tr("Scene");
        imgMsg.timestamp = QDateTime::currentDateTimeUtc().toString(Qt::ISODate);
        imgMsg.swipes = {prompt};
        imgMsg.imagePath = path;
        m_activeChat.messages.append(imgMsg);
        m_storage.saveChat(m_activeChat);
        emit messagesChanged();
        setStatus(tr("Scene image generated"));
    });

    reloadAll();
    if (!m_characters.isEmpty())
        selectCharacter(m_characters.first().id);
}

void Backend::reloadAll() {
    m_config = m_storage.loadConfig();
    m_characters = m_storage.listCharacters();
    m_groups = m_storage.listGroups();
    m_lorebooks = m_lore.listLorebooks();
    m_presets = m_storage.listPresets();
    emit configChanged();
    emit charactersChanged();
    emit groupsChanged();
    emit lorebooksChanged();
    emit presetsChanged();
}

bool Backend::sillyTavernDetected() const {
    return QDir(QDir::homePath() + "/SillyTavern/data/default-user").exists();
}

QVariantList Backend::characters() const {
    QVariantList out;
    for (const auto &c : m_characters) {
        QVariantMap m = c.toJson().toVariantMap();
        m["avatarUrl"] = c.avatarPath.isEmpty() ? QString() : QUrl::fromLocalFile(c.avatarPath).toString();
        out.append(m);
    }
    return out;
}

QVariantList Backend::groups() const {
    QVariantList out;
    for (const auto &g : m_groups)
        out.append(g.toJson().toVariantMap());
    return out;
}

QVariantMap Backend::activeCharacter() const {
    for (const auto &c : m_characters) {
        if (c.id == m_activeOwnerId) {
            QVariantMap m = c.toJson().toVariantMap();
            m["avatarUrl"] = c.avatarPath.isEmpty() ? QString() : QUrl::fromLocalFile(c.avatarPath).toString();
            return m;
        }
    }
    return {};
}

QVariantList Backend::chats() const {
    QVariantList out;
    for (const auto &s : m_chats) {
        QVariantMap m;
        m["id"] = s.id;
        m["title"] = s.title.isEmpty() ? tr("Untitled Chat") : s.title;
        m["updatedAt"] = s.updatedAt;
        m["messageCount"] = s.messages.size();
        m["parentChatId"] = s.parentChatId;
        m["forkMessageIndex"] = s.forkMessageIndex;
        out.append(m);
    }
    return out;
}

QVariantList Backend::messages() const {
    QVariantList out;
    for (int i = 0; i < m_activeChat.messages.size(); ++i) {
        const auto &msg = m_activeChat.messages.at(i);
        QVariantMap m;
        m["index"] = i;
        m["id"] = msg.id;
        m["role"] = msg.role;
        m["name"] = msg.name;
        m["timestamp"] = msg.timestamp;
        m["text"] = msg.activeText();
        m["reasoning"] = msg.activeReasoning();
        m["swipeIndex"] = msg.swipeIndex;
        m["swipeCount"] = msg.swipes.size();
        m["imageUrl"] = msg.imagePath.isEmpty() ? QString() : QUrl::fromLocalFile(msg.imagePath).toString();
        out.append(m);
    }
    return out;
}

QVariantList Backend::lorebooks() const {
    QVariantList out;
    for (const auto &b : m_lorebooks)
        out.append(b.toJson().toVariantMap());
    return out;
}

QVariantList Backend::presets() const {
    QVariantList out;
    for (const auto &p : m_presets)
        out.append(p.toVariantMap());
    return out;
}

void Backend::selectCharacter(const QString &id) {
    loadOwnerChats(id, false);
}

void Backend::selectGroup(const QString &id) {
    loadOwnerChats(id, true);
}

void Backend::loadOwnerChats(const QString &ownerId, bool isGroup) {
    if (ownerId.isEmpty())
        return;
    m_activeOwnerId = ownerId;
    m_isGroupActive = isGroup;
    m_chats = m_storage.listChats(ownerId);
    if (m_chats.isEmpty()) {
        newChat();
    } else {
        m_activeChat = m_chats.first();
        emit chatsChanged();
        emit activeChatChanged();
        emit messagesChanged();
    }
    emit charactersChanged();
}

void Backend::newChat() {
    if (m_activeOwnerId.isEmpty())
        return;
    ChatSession session;
    session.id = Storage::makeId("chat");
    session.characterId = m_activeOwnerId;
    session.isGroup = m_isGroupActive;
    session.title = QDateTime::currentDateTime().toString("MMM d, HH:mm");
    session.updatedAt = QDateTime::currentDateTimeUtc().toString(Qt::ISODate);

    if (!m_isGroupActive) {
        const Character c = m_storage.loadCharacter(m_activeOwnerId);
        if (!c.firstMessage.trimmed().isEmpty()) {
            ChatMessage greeting;
            greeting.id = Storage::makeId("msg");
            greeting.role = "assistant";
            greeting.name = c.name;
            greeting.timestamp = session.updatedAt;
            greeting.swipes = {applyPlaceholders(c.firstMessage, c)};
            for (const auto &alt : c.alternateGreetings)
                greeting.swipes.append(applyPlaceholders(alt, c));
            session.messages.append(greeting);
        }
    } else {
        for (const auto &g : m_groups) {
            if (g.id == m_activeOwnerId && !g.memberIds.isEmpty()) {
                const Character first = m_storage.loadCharacter(g.memberIds.first());
                if (!first.firstMessage.trimmed().isEmpty()) {
                    ChatMessage greeting;
                    greeting.id = Storage::makeId("msg");
                    greeting.role = "assistant";
                    greeting.name = first.name;
                    greeting.timestamp = session.updatedAt;
                    greeting.swipes = {applyPlaceholders(first.firstMessage, first)};
                    session.messages.append(greeting);
                }
                break;
            }
        }
    }

    m_storage.saveChat(session);
    m_chats = m_storage.listChats(m_activeOwnerId);
    m_activeChat = session;
    emit chatsChanged();
    emit activeChatChanged();
    emit messagesChanged();
}

void Backend::selectChat(const QString &chatId) {
    const ChatSession loaded = m_storage.loadChat(m_activeOwnerId, chatId);
    if (loaded.id.isEmpty())
        return;
    m_activeChat = loaded;
    emit activeChatChanged();
    emit messagesChanged();
}

void Backend::deleteChat(const QString &chatId) {
    m_storage.deleteChat(m_activeOwnerId, chatId);
    m_rag.removeBySource(m_activeOwnerId, chatId);
    m_chats = m_storage.listChats(m_activeOwnerId);
    if (m_chats.isEmpty()) {
        newChat();
    } else {
        m_activeChat = m_chats.first();
        emit chatsChanged();
        emit activeChatChanged();
        emit messagesChanged();
    }
}

void Backend::createCharacter(const QString &name, const QString &description,
                              const QString &personality, const QString &scenario,
                              const QString &firstMessage, const QString &systemPrompt) {
    Character c;
    c.id = Storage::slugify(name);
    if (c.id.isEmpty())
        c.id = Storage::makeId("char");
    if (QFileInfo::exists(m_storage.charactersDir() + "/" + c.id + ".json"))
        c.id += "-" + Storage::makeId().left(4);
    c.name = name.trimmed().isEmpty() ? tr("Unnamed") : name.trimmed();
    c.description = description;
    c.personality = personality;
    c.scenario = scenario;
    c.firstMessage = firstMessage;
    c.systemPrompt = systemPrompt;
    m_storage.saveCharacter(c);
    m_characters = m_storage.listCharacters();
    emit charactersChanged();
    selectCharacter(c.id);
}

void Backend::updateCharacter(const QString &id, const QVariantMap &fields) {
    Character c = m_storage.loadCharacter(id);
    if (c.id.isEmpty())
        return;
    if (fields.contains("name")) c.name = fields.value("name").toString();
    if (fields.contains("description")) c.description = fields.value("description").toString();
    if (fields.contains("personality")) c.personality = fields.value("personality").toString();
    if (fields.contains("scenario")) c.scenario = fields.value("scenario").toString();
    if (fields.contains("firstMessage")) c.firstMessage = fields.value("firstMessage").toString();
    if (fields.contains("systemPrompt")) c.systemPrompt = fields.value("systemPrompt").toString();
    if (fields.contains("linkedLorebookId")) c.linkedLorebookId = fields.value("linkedLorebookId").toString();
    m_storage.saveCharacter(c);
    m_characters = m_storage.listCharacters();
    emit charactersChanged();
}

void Backend::deleteCharacter(const QString &id) {
    m_storage.deleteCharacter(id);
    m_characters = m_storage.listCharacters();
    emit charactersChanged();
    if (m_activeOwnerId == id && !m_characters.isEmpty())
        selectCharacter(m_characters.first().id);
}

void Backend::importCharacterDialog() {
    if (!m_picker)
        return;
    m_picker->pickOpenFile(tr("Import Character Card"), tr("Character Cards"), {"*.png", "*.json"},
                           [this](const QString &path) {
                               if (!path.isEmpty())
                                   importCharacterFile(path);
                           });
}

void Backend::exportCharacterDialog(const QString &id) {
    if (!m_picker)
        return;
    const Character c = m_storage.loadCharacter(id);
    const QString suggested = (Storage::slugify(c.name).isEmpty() ? id : Storage::slugify(c.name)) + ".png";
    m_picker->pickSaveFile(tr("Export Character Card"), suggested, tr("PNG Character Card"), {"*.png", "*.json"},
                           [this, id](const QString &path) {
                               if (!path.isEmpty()) {
                                   if (m_storage.exportCharacterFile(id, path))
                                       setStatus(tr("Exported character to %1").arg(QFileInfo(path).fileName()));
                                   else
                                       setError(tr("Failed to export character"));
                               }
                           });
}

bool Backend::importCharacterFile(const QString &path) {
    Character imported;
    QJsonObject book;
    if (!m_storage.importCharacterFile(path, &imported, &book)) {
        setError(tr("Could not read character card: %1").arg(QFileInfo(path).fileName()));
        return false;
    }
    if (!book.isEmpty()) {
        book["id"] = "lb-" + imported.id;
        book["name"] = imported.name + " Lore";
        m_lore.saveLorebook(Lorebook::fromJson(book, book.value("id").toString()));
        imported.linkedLorebookId = book.value("id").toString();
        m_storage.saveCharacter(imported);
    }
    reloadAll();
    selectCharacter(imported.id);
    setStatus(tr("Imported %1").arg(imported.name));
    return true;
}

void Backend::importFromSillyTavern(const QString &stUserDir) {
    const QString dir = stUserDir.isEmpty() ? QDir::homePath() + "/SillyTavern/data/default-user" : stUserDir;
    const auto stats = m_storage.importFromSillyTavern(dir);
    reloadAll();
    if (!m_characters.isEmpty())
        selectCharacter(m_characters.first().id);
    setStatus(tr("Imported %1 characters, %2 chats, %3 lorebooks, %4 presets")
                  .arg(stats.characters)
                  .arg(stats.chats)
                  .arg(stats.lorebooks)
                  .arg(stats.presets));
}

void Backend::createGroup(const QString &name, const QStringList &memberIds, const QString &mode) {
    GroupChat g;
    g.id = Storage::makeId("grp");
    g.name = name.trimmed().isEmpty() ? tr("New Group") : name.trimmed();
    g.memberIds = memberIds;
    g.activationMode = mode;
    m_storage.saveGroup(g);
    m_groups = m_storage.listGroups();
    emit groupsChanged();
    selectGroup(g.id);
}

void Backend::deleteGroup(const QString &id) {
    m_storage.deleteGroup(id);
    m_groups = m_storage.listGroups();
    emit groupsChanged();
    if (m_activeOwnerId == id && !m_characters.isEmpty())
        selectCharacter(m_characters.first().id);
}

void Backend::triggerGroupTurn(const QString &characterId) {
    if (m_llm.isStreaming())
        return;
    const Character c = m_storage.loadCharacter(characterId);
    if (!c.id.isEmpty())
        startGenerationForCharacter(c, false);
}

void Backend::sendMessage(const QString &text) {
    const QString trimmed = text.trimmed();
    if (trimmed.isEmpty() || m_llm.isStreaming())
        return;

    // Built-in slash commands.
    if (trimmed.startsWith("/imagine ", Qt::CaseInsensitive)) {
        generateSceneImage(trimmed.mid(9).trimmed());
        return;
    }
    if (trimmed.compare("/continue", Qt::CaseInsensitive) == 0) {
        continueLast();
        return;
    }
    if (trimmed.compare("/impersonate", Qt::CaseInsensitive) == 0) {
        impersonateUser();
        return;
    }
    if (trimmed.startsWith("/web ", Qt::CaseInsensitive)) {
        webSearchAndSend(trimmed.mid(5).trimmed());
        return;
    }
    if (trimmed.compare("/bg clear", Qt::CaseInsensitive) == 0) {
        clearChatBackground();
        return;
    }
    if (trimmed.compare("/summarize", Qt::CaseInsensitive) == 0) {
        summarizeChat();
        return;
    }
    if (trimmed.compare("/new", Qt::CaseInsensitive) == 0) {
        newChat();
        return;
    }
    if (trimmed.compare("/regen", Qt::CaseInsensitive) == 0) {
        regenerateLast();
        return;
    }
    if (trimmed.startsWith("/sys ", Qt::CaseInsensitive)) {
        ChatMessage sysMsg;
        sysMsg.id = Storage::makeId("msg");
        sysMsg.role = "system";
        sysMsg.name = tr("Narrator");
        sysMsg.timestamp = QDateTime::currentDateTimeUtc().toString(Qt::ISODate);
        sysMsg.swipes = {trimmed.mid(5).trimmed()};
        m_activeChat.messages.append(sysMsg);
        m_storage.saveChat(m_activeChat);
        emit messagesChanged();
        return;
    }
    if (trimmed.startsWith("/persona ", Qt::CaseInsensitive)) {
        const QString target = trimmed.mid(9).trimmed();
        for (const auto &v : m_config.value("personas").toArray()) {
            const QJsonObject p = v.toObject();
            if (p.value("name").toString().compare(target, Qt::CaseInsensitive) == 0) {
                selectPersona(p.value("id").toString());
                setStatus(tr("Persona: %1").arg(p.value("name").toString()));
                return;
            }
        }
        setError(tr("Persona not found: %1").arg(target));
        return;
    }
    if (trimmed.compare("/help", Qt::CaseInsensitive) == 0) {
        ChatMessage helpMsg;
        helpMsg.id = Storage::makeId("msg");
        helpMsg.role = "system";
        helpMsg.name = "Hearth";
        helpMsg.timestamp = QDateTime::currentDateTimeUtc().toString(Qt::ISODate);
        helpMsg.swipes = {tr("Commands: /imagine <prompt>, /web <query>, /sys <note>, /continue, /impersonate, /summarize, /new, /regen, /persona <name>, /bg clear, /help")};
        m_activeChat.messages.append(helpMsg);
        emit messagesChanged();
        return;
    }

    const QString processedInput = applyRegexRules(trimmed, "input");

    ChatMessage userMsg;
    userMsg.id = Storage::makeId("msg");
    userMsg.role = "user";
    userMsg.name = m_config.value("userName").toString("User");
    userMsg.timestamp = QDateTime::currentDateTimeUtc().toString(Qt::ISODate);
    userMsg.swipes = {processedInput};
    if (!m_pendingAttachment.isEmpty()) {
        userMsg.imagePath = m_pendingAttachment;
        m_pendingAttachment.clear();
        emit pendingAttachmentChanged();
    }
    m_activeChat.messages.append(userMsg);
    m_storage.saveChat(m_activeChat);
    emit messagesChanged();

    if (m_config.value("ragEnabled").toBool(true)) {
        m_rag.indexText(m_activeOwnerId,
                        userMsg.id,
                        userMsg.name + ": " + processedInput,
                        m_activeChat.id,
                        m_config.value("provider").toString(),
                        m_config.value("baseUrl").toString(),
                        m_config.value("apiKey").toString(),
                        m_config.value("embeddingModel").toString());
    }

    const Character speaker = m_isGroupActive ? pickNextGroupSpeaker() : m_storage.loadCharacter(m_activeOwnerId);
    if (!speaker.id.isEmpty())
        startGenerationForCharacter(speaker, false);
}

void Backend::regenerateLast() {
    if (m_llm.isStreaming() || m_activeChat.messages.isEmpty())
        return;
    if (m_activeChat.messages.last().role != "assistant")
        return;
    const Character speaker = m_isGroupActive ? pickNextGroupSpeaker() : m_storage.loadCharacter(m_activeOwnerId);
    if (!speaker.id.isEmpty())
        startGenerationForCharacter(speaker, true);
}

void Backend::stopGeneration() {
    m_llm.abort();
}

void Backend::swipeMessage(int index, int delta) {
    if (index < 0 || index >= m_activeChat.messages.size())
        return;
    auto &msg = m_activeChat.messages[index];
    if (msg.swipes.size() <= 1)
        return;
    const int next = msg.swipeIndex + delta;
    if (next >= 0 && next < msg.swipes.size()) {
        msg.swipeIndex = next;
        m_storage.saveChat(m_activeChat);
        emit messagesChanged();
    } else if (delta > 0 && index == m_activeChat.messages.size() - 1 && msg.role == "assistant") {
        regenerateLast();
    }
}

void Backend::editMessage(int index, const QString &newText) {
    if (index < 0 || index >= m_activeChat.messages.size())
        return;
    auto &msg = m_activeChat.messages[index];
    if (msg.swipes.isEmpty())
        msg.swipes.append(newText);
    else
        msg.swipes[qBound(0, msg.swipeIndex, msg.swipes.size() - 1)] = newText;
    m_storage.saveChat(m_activeChat);
    if (m_config.value("ragEnabled").toBool(true) && msg.role != "system") {
        m_rag.indexText(m_activeOwnerId,
                        msg.id,
                        msg.name + ": " + newText,
                        m_activeChat.id,
                        m_config.value("provider").toString(),
                        m_config.value("baseUrl").toString(),
                        m_config.value("apiKey").toString(),
                        m_config.value("embeddingModel").toString());
    }
    emit messagesChanged();
}

void Backend::deleteMessage(int index) {
    if (index < 0 || index >= m_activeChat.messages.size())
        return;
    const QString msgId = m_activeChat.messages.at(index).id;
    m_activeChat.messages.removeAt(index);
    m_rag.removeChunk(m_activeOwnerId, msgId);
    m_storage.saveChat(m_activeChat);
    emit messagesChanged();
}

void Backend::forkChatFrom(int index) {
    if (index < 0 || index >= m_activeChat.messages.size())
        return;
    ChatSession branch = m_activeChat;
    branch.id = Storage::makeId("chat");
    branch.title = (m_activeChat.title.isEmpty() ? tr("Chat") : m_activeChat.title) + tr(" (Branch)");
    branch.updatedAt = QDateTime::currentDateTimeUtc().toString(Qt::ISODate);
    branch.parentChatId = m_activeChat.id;
    branch.forkMessageIndex = index;
    branch.messages = m_activeChat.messages.mid(0, index + 1);
    m_storage.saveChat(branch);
    m_chats = m_storage.listChats(m_activeOwnerId);
    m_activeChat = branch;
    emit chatsChanged();
    emit activeChatChanged();
    emit messagesChanged();
    setStatus(tr("Created chat branch"));
}

Character Backend::pickNextGroupSpeaker() const {
    for (const auto &g : m_groups) {
        if (g.id == m_activeOwnerId && !g.memberIds.isEmpty()) {
            QStringList activeMembers;
            for (const auto &mid : g.memberIds) {
                if (!g.mutedIds.contains(mid))
                    activeMembers.append(mid);
            }
            if (activeMembers.isEmpty())
                activeMembers = g.memberIds;

            // Natural mode: check if the last user message mentions a member by name.
            if (g.activationMode == "natural" && !m_activeChat.messages.isEmpty()) {
                const QString lastText = m_activeChat.messages.last().activeText();
                for (const auto &mid : activeMembers) {
                    const Character c = m_storage.loadCharacter(mid);
                    if (!c.name.isEmpty() && lastText.contains(c.name, Qt::CaseInsensitive))
                        return c;
                }
            }
            const QString id = activeMembers.at(m_groupTurnCursor % activeMembers.size());
            return m_storage.loadCharacter(id);
        }
    }
    return {};
}

void Backend::startGenerationForCharacter(const Character &speaker, bool appendNewSwipe, bool continueExisting) {
    QStringList recentTexts;
    for (const auto &m : m_activeChat.messages)
        recentTexts.append(m.activeText());

    const QString embModel = m_config.value("embeddingModel").toString().trimmed();
    if (m_config.value("ragEnabled").toBool(true) && !recentTexts.isEmpty()) {
        if (!embModel.isEmpty()) {
            setStatus(tr("Querying RAG (%1)...").arg(embModel));
            m_rag.query(m_activeOwnerId,
                        recentTexts.last(),
                        m_config.value("ragTopK").toInt(4),
                        m_activeChat.id,
                        m_config.value("provider").toString(),
                        m_config.value("baseUrl").toString(),
                        m_config.value("apiKey").toString(),
                        embModel,
                        [this, speaker, appendNewSwipe, continueExisting](QStringList hits) {
                            continueGenerationWithRag(speaker, appendNewSwipe, continueExisting, hits);
                        });
            return;
        }
        const QStringList hits = m_rag.queryLocal(m_activeOwnerId, recentTexts.last(),
                                                  m_config.value("ragTopK").toInt(4),
                                                  m_activeChat.id);
        continueGenerationWithRag(speaker, appendNewSwipe, continueExisting, hits);
        return;
    }
    continueGenerationWithRag(speaker, appendNewSwipe, continueExisting, {});
}

void Backend::continueGenerationWithRag(const Character &speaker, bool appendNewSwipe, bool continueExisting, const QStringList &ragMemories) {
    // Prepare preset
    QJsonObject preset;
    const QString presetId = activePresetId();
    for (const auto &p : m_presets) {
        if (p.value("id").toString() == presetId) {
            preset = p;
            break;
        }
    }

    // Collect recent message texts for Lorebook
    QStringList recentTexts;
    for (const auto &m : m_activeChat.messages)
        recentTexts.append(m.activeText());

    QList<Lorebook> activeBooks;
    if (!speaker.linkedLorebookId.isEmpty()) {
        const Lorebook b = m_lore.loadLorebook(speaker.linkedLorebookId);
        if (!b.id.isEmpty())
            activeBooks.append(b);
    }
    const auto loreResult = LorebookEngine::evaluate(activeBooks, recentTexts);
    m_lastLoreHits = loreResult.matchedComments;

    // Build rich system prompt respecting promptOrder
    const QStringList order = preset.value("promptOrder")
                                  .toString("system,persona,world,char,summary,rag,examples,post")
                                  .split(',', Qt::SkipEmptyParts);
    QMap<QString, QString> blocks;
    {
        QStringList s;
        if (!preset.value("systemPrompt").toString().isEmpty())
            s.append(applyPlaceholders(preset.value("systemPrompt").toString(), speaker));
        if (!speaker.systemPrompt.isEmpty())
            s.append(applyPlaceholders(speaker.systemPrompt, speaker));
        blocks["system"] = s.join("\n\n");
    }
    {
        const QString personaDesc = activePersonaObject().value("description").toString().trimmed();
        if (!personaDesc.isEmpty())
            blocks["persona"] = "User Persona ({{user}}):\n" + applyPlaceholders(personaDesc, speaker);
    }
    {
        QStringList w;
        if (!loreResult.beforeChar.isEmpty())
            w.append("[World Info]\n" + applyPlaceholders(loreResult.beforeChar, speaker));
        if (!loreResult.afterChar.isEmpty())
            w.append("[World Info]\n" + applyPlaceholders(loreResult.afterChar, speaker));
        blocks["world"] = w.join("\n\n");
    }
    {
        QStringList c;
        if (!speaker.description.isEmpty())
            c.append(speaker.name + "'s Description:\n" + applyPlaceholders(speaker.description, speaker));
        if (!speaker.personality.isEmpty())
            c.append(speaker.name + "'s Personality:\n" + applyPlaceholders(speaker.personality, speaker));
        if (!speaker.scenario.isEmpty())
            c.append("Scenario:\n" + applyPlaceholders(speaker.scenario, speaker));
        blocks["char"] = c.join("\n\n");
    }
    {
        QStringList sumParts;
        if (!m_activeChat.summary.trimmed().isEmpty())
            sumParts.append("[Conversation Summary]\n" + applyPlaceholders(m_activeChat.summary, speaker));
        if (!m_activeChat.foldedBlocks.isEmpty()) {
            QStringList folds;
            for (const auto &fb : m_activeChat.foldedBlocks)
                folds.append(QString("- [Turns %1–%2]: %3").arg(fb.fromIndex + 1).arg(fb.toIndex).arg(fb.summary));
            sumParts.append("[Folded Scenes (chronological)]\n" + applyPlaceholders(folds.join("\n"), speaker));
        }
        if (!sumParts.isEmpty())
            blocks["summary"] = sumParts.join("\n\n");
    }
    if (!ragMemories.isEmpty())
        blocks["rag"] = "[Recalled Memories (background context from past sessions, not the current turn)]\n- " + ragMemories.join("\n- ");
    if (!speaker.exampleDialogue.isEmpty())
        blocks["examples"] = "Example Dialogue:\n" + applyPlaceholders(speaker.exampleDialogue, speaker);
    if (!speaker.postHistoryInstructions.isEmpty())
        blocks["post"] = applyPlaceholders(speaker.postHistoryInstructions, speaker);

    QStringList sysParts;
    for (const QString &key : order) {
        const QString val = blocks.value(key.trimmed());
        if (!val.isEmpty())
            sysParts.append(val);
    }
    if (!m_pendingWebContext.isEmpty()) {
        sysParts.append("[Web Search Results]\n" + m_pendingWebContext);
        m_pendingWebContext.clear();
    }

    const QString finalSystem = applyRegexRules(sysParts.join("\n\n"), "prompt");

    // Convert chat messages (excluding the swipe placeholder we are about to add) and fit within token budget
    const int contextLimit = qMax(512, preset.value("contextLimit").toInt(8192));
    const int maxTokens = qBound(64, preset.value("maxTokens").toInt(4096), contextLimit / 2);
    const int budget = qMax(256, contextLimit - maxTokens - estimateTokens(finalSystem));

    QList<QJsonObject> rawMsgs;
    const int historyCount = appendNewSwipe ? m_activeChat.messages.size() - 1 : m_activeChat.messages.size();
    const int startIdx = qBound(0, m_activeChat.foldedUpTo(), historyCount);
    for (int i = startIdx; i < historyCount; ++i) {
        const auto &m = m_activeChat.messages.at(i);
        QString content = m.activeText();
        if (m_isGroupActive && m.role == "assistant" && !m.name.isEmpty())
            content = m.name + ": " + content;
        QJsonObject msgObj{{"role", m.role}, {"content", content}};
        if (!m.imagePath.isEmpty())
            msgObj["imagePath"] = m.imagePath;
        rawMsgs.append(msgObj);
    }

    // Inject Author's Note at configured depth from the end
    const QString authorsNote = applyPlaceholders(preset.value("authorsNote").toString(), speaker).trimmed();
    if (!authorsNote.isEmpty()) {
        const int depth = qBound(0, preset.value("authorsNoteDepth").toInt(2), rawMsgs.size());
        rawMsgs.insert(rawMsgs.size() - depth, QJsonObject{
            {"role", "system"},
            {"content", "[Author's Note: " + authorsNote + "]"}
        });
    }

    QList<QJsonObject> trimmedMsgs;
    int usedTokens = 0;
    for (int i = rawMsgs.size() - 1; i >= 0; --i) {
        const int t = estimateTokens(rawMsgs.at(i).value("content").toString()) + 6;
        if (!trimmedMsgs.isEmpty() && usedTokens + t > budget)
            break;
        usedTokens += t;
        trimmedMsgs.prepend(rawMsgs.at(i));
    }
    QJsonArray llmMessages;
    for (const auto &obj : trimmedMsgs)
        llmMessages.append(obj);

    const QString prefill = preset.value("assistantPrefill").toString();
    if (!continueExisting && !prefill.isEmpty())
        llmMessages.append(QJsonObject{{"role", "assistant"}, {"content", applyPlaceholders(prefill, speaker)}});

    m_continuing = continueExisting;
    if (continueExisting && !m_activeChat.messages.isEmpty()) {
        m_streamingMsgIndex = m_activeChat.messages.size() - 1;
    } else if (appendNewSwipe && !m_activeChat.messages.isEmpty()) {
        auto &last = m_activeChat.messages.last();
        while (last.reasoningSwipes.size() < last.swipes.size())
            last.reasoningSwipes.append(QString());
        last.swipes.append(QString());
        last.reasoningSwipes.append(QString());
        last.swipeIndex = last.swipes.size() - 1;
        m_streamingMsgIndex = m_activeChat.messages.size() - 1;
    } else {
        ChatMessage assistantMsg;
        assistantMsg.id = Storage::makeId("msg");
        assistantMsg.role = "assistant";
        assistantMsg.name = speaker.name;
        assistantMsg.timestamp = QDateTime::currentDateTimeUtc().toString(Qt::ISODate);
        assistantMsg.swipes = {QString()};
        assistantMsg.reasoningSwipes = {QString()};
        assistantMsg.swipeIndex = 0;
        m_activeChat.messages.append(assistantMsg);
        m_streamingMsgIndex = m_activeChat.messages.size() - 1;
    }
    if (m_isGroupActive)
        ++m_groupTurnCursor;

    emit messagesChanged();

    LlmRequest req;
    req.provider = m_config.value("provider").toString("ollama");
    req.baseUrl = m_config.value("baseUrl").toString("http://127.0.0.1:11434");
    req.apiKey = m_config.value("apiKey").toString();
    req.model = m_config.value("model").toString("llama3.2");
    req.systemPrompt = finalSystem;
    req.messages = llmMessages;
    req.sampling = preset;

    setStatus(tr("Generating (%1)...").arg(req.model));
    emit streamingChanged();
    emit streamingChunkChanged();
    m_llm.streamChat(req);
}

QString Backend::streamingText() const {
    if (m_streamingMsgIndex < 0 || m_streamingMsgIndex >= m_activeChat.messages.size())
        return {};
    return m_activeChat.messages.at(m_streamingMsgIndex).activeText();
}

QString Backend::streamingReasoning() const {
    if (m_streamingMsgIndex < 0 || m_streamingMsgIndex >= m_activeChat.messages.size())
        return {};
    return m_activeChat.messages.at(m_streamingMsgIndex).activeReasoning();
}

QString Backend::applyPlaceholders(QString text, const Character &c) const {
    const QString user = m_config.value("userName").toString("User");
    const QDateTime now = QDateTime::currentDateTime();
    text.replace("{{char}}", c.name, Qt::CaseInsensitive);
    text.replace("{{user}}", user, Qt::CaseInsensitive);
    text.replace("{{time}}", now.toString("HH:mm"), Qt::CaseInsensitive);
    text.replace("{{date}}", now.toString("yyyy-MM-dd"), Qt::CaseInsensitive);
    text.replace("{{weekday}}", now.toString("dddd"), Qt::CaseInsensitive);
    text.replace("{{isotime}}", now.toString(Qt::ISODate), Qt::CaseInsensitive);

    QString lastUser;
    QString lastChar;
    for (int i = m_activeChat.messages.size() - 1; i >= 0; --i) {
        const auto &m = m_activeChat.messages.at(i);
        if (lastUser.isEmpty() && m.role == "user")
            lastUser = m.activeText();
        else if (lastChar.isEmpty() && m.role == "assistant")
            lastChar = m.activeText();
        if (!lastUser.isEmpty() && !lastChar.isEmpty())
            break;
    }
    text.replace("{{lastUserMessage}}", lastUser, Qt::CaseInsensitive);
    text.replace("{{lastCharMessage}}", lastChar, Qt::CaseInsensitive);

    static const QRegularExpression randRe(R"(\{\{(?:random|pick):([^}]+)\}\})",
                                           QRegularExpression::CaseInsensitiveOption);
    while (true) {
        const QRegularExpressionMatch m = randRe.match(text);
        if (!m.hasMatch())
            break;
        const QStringList opts = m.captured(1).split(',', Qt::SkipEmptyParts);
        const QString chosen = opts.isEmpty()
                                   ? QString()
                                   : opts.at(QRandomGenerator::global()->bounded(opts.size())).trimmed();
        text.replace(m.capturedStart(), m.capturedLength(), chosen);
    }
    return text;
}

QString Backend::applyRegexRules(QString text, const QString &placement) const {
    for (const auto &v : m_config.value("regexRules").toArray()) {
        const QJsonObject r = v.toObject();
        if (!r.value("enabled").toBool(true))
            continue;
        if (r.value("placement").toString("output") != placement)
            continue;
        const QString pattern = r.value("pattern").toString();
        if (pattern.isEmpty())
            continue;
        const QRegularExpression re(pattern);
        if (re.isValid())
            text.replace(re, r.value("replacement").toString());
    }
    return text;
}

int Backend::estimateTokens(const QString &text) {
    if (text.isEmpty())
        return 0;
    return qMax(1, (text.size() + 3) / 4);
}

void Backend::createLorebook(const QString &name) {
    Lorebook b;
    b.id = Storage::makeId("lb");
    b.name = name.trimmed().isEmpty() ? tr("New Lorebook") : name.trimmed();
    m_lore.saveLorebook(b);
    m_lorebooks = m_lore.listLorebooks();
    emit lorebooksChanged();
}

void Backend::saveLoreEntry(const QString &bookId, const QVariantMap &entry) {
    Lorebook b = m_lore.loadLorebook(bookId);
    if (b.id.isEmpty())
        return;
    LoreEntry e = LoreEntry::fromJson(QJsonObject::fromVariantMap(entry));
    if (e.id.isEmpty())
        e.id = Storage::makeId("entry");
    bool replaced = false;
    for (auto &existing : b.entries) {
        if (existing.id == e.id) {
            existing = e;
            replaced = true;
            break;
        }
    }
    if (!replaced)
        b.entries.append(e);
    m_lore.saveLorebook(b);
    m_lorebooks = m_lore.listLorebooks();
    emit lorebooksChanged();
}

void Backend::deleteLoreEntry(const QString &bookId, const QString &entryId) {
    Lorebook b = m_lore.loadLorebook(bookId);
    for (int i = 0; i < b.entries.size(); ++i) {
        if (b.entries.at(i).id == entryId) {
            b.entries.removeAt(i);
            break;
        }
    }
    m_lore.saveLorebook(b);
    m_lorebooks = m_lore.listLorebooks();
    emit lorebooksChanged();
}

void Backend::deleteLorebook(const QString &bookId) {
    m_lore.deleteLorebook(bookId);
    m_lorebooks = m_lore.listLorebooks();
    emit lorebooksChanged();
}

void Backend::linkLorebookToCharacter(const QString &bookId) {
    if (m_isGroupActive || m_activeOwnerId.isEmpty())
        return;
    updateCharacter(m_activeOwnerId, {{"linkedLorebookId", bookId}});
}

void Backend::saveConfig(const QVariantMap &cfg) {
    QJsonObject merged = m_config;
    const QJsonObject incoming = QJsonObject::fromVariantMap(cfg);
    for (auto it = incoming.begin(); it != incoming.end(); ++it)
        merged.insert(it.key(), it.value());
    m_config = merged;
    m_storage.saveConfig(m_config);
    emit configChanged();
    setStatus(tr("Settings saved"));
}

void Backend::refreshModels() {
    m_llm.fetchModels(m_config.value("provider").toString("ollama"),
                      m_config.value("baseUrl").toString(),
                      m_config.value("apiKey").toString());
}

void Backend::selectPreset(const QString &id) {
    saveConfig({{"activePresetId", id}});
}

void Backend::savePreset(const QVariantMap &preset) {
    QJsonObject obj = QJsonObject::fromVariantMap(preset);
    if (obj.value("id").toString().isEmpty())
        obj["id"] = Storage::makeId("preset");
    m_storage.savePreset(obj);
    m_presets = m_storage.listPresets();
    emit presetsChanged();
    selectPreset(obj.value("id").toString());
}

void Backend::deletePreset(const QString &id) {
    if (id == "default")
        return;
    m_storage.deletePreset(id);
    m_presets = m_storage.listPresets();
    emit presetsChanged();
    if (activePresetId() == id)
        selectPreset("default");
}

void Backend::reindexActiveMemory() {
    const int n = m_rag.reindexOwner(m_activeOwnerId,
                                     m_config.value("provider").toString(),
                                     m_config.value("baseUrl").toString(),
                                     m_config.value("apiKey").toString(),
                                     m_config.value("embeddingModel").toString());
    setStatus(tr("Reindexed %n RAG chunks", "", n));
}

void Backend::purgeActiveMemory() {
    m_rag.purgeOwner(m_activeOwnerId);
    emit messagesChanged();
    setStatus(tr("Cleared RAG memory"));
}

void Backend::speakMessage(int index) {
    if (index < 0 || index >= m_activeChat.messages.size())
        return;
    const QString text = m_activeChat.messages.at(index).activeText();
    m_media.speak(text,
                  m_config.value("ttsProvider").toString("local"),
                  m_config.value("ttsUrl").toString(),
                  m_config.value("apiKey").toString(),
                  m_config.value("ttsVoice").toString("alloy"));
}

void Backend::stopSpeaking() {
    m_media.stopSpeaking();
}

void Backend::toggleVoiceInput() {
    m_media.toggleRecording(m_config.value("sttProvider").toString("local"),
                            m_config.value("sttUrl").toString(),
                            m_config.value("apiKey").toString());
}

void Backend::generateSceneImage(const QString &prompt) {
    m_media.generateImage(prompt,
                          m_config.value("imageProvider").toString("ovms"),
                          m_config.value("imageUrl").toString("http://127.0.0.1:9000/v3/images/generations"),
                          m_config.value("apiKey").toString(),
                          m_config.value("imageModel").toString("Juggernaut-XL-v9"));
}

void Backend::clearError() {
    if (!m_errorMessage.isEmpty()) {
        m_errorMessage.clear();
        emit errorChanged();
    }
}

void Backend::setStatus(const QString &msg) {
    m_statusMessage = msg;
    emit statusChanged();
}

void Backend::setError(const QString &msg) {
    m_errorMessage = msg;
    emit errorChanged();
}

QVariantList Backend::personas() const {
    QVariantList out;
    const QJsonArray arr = m_config.value("personas").toArray();
    if (arr.isEmpty()) {
        QVariantMap def;
        def["id"] = "default";
        def["name"] = m_config.value("userName").toString("User");
        def["description"] = "";
        out.append(def);
        return out;
    }
    for (const auto &v : arr)
        out.append(v.toObject().toVariantMap());
    return out;
}

QString Backend::activePersonaId() const {
    return m_config.value("activePersonaId").toString("default");
}

QJsonObject Backend::activePersonaObject() const {
    const QString activeId = activePersonaId();
    for (const auto &v : m_config.value("personas").toArray()) {
        const QJsonObject p = v.toObject();
        if (p.value("id").toString() == activeId)
            return p;
    }
    return QJsonObject{
        {"id", "default"},
        {"name", m_config.value("userName").toString("User")},
        {"description", ""}
    };
}

void Backend::selectPersona(const QString &id) {
    for (const auto &v : m_config.value("personas").toArray()) {
        const QJsonObject p = v.toObject();
        if (p.value("id").toString() == id) {
            m_config["activePersonaId"] = id;
            m_config["userName"] = p.value("name").toString("User");
            m_storage.saveConfig(m_config);
            emit configChanged();
            return;
        }
    }
}

void Backend::savePersona(const QVariantMap &persona) {
    QJsonObject obj = QJsonObject::fromVariantMap(persona);
    QString id = obj.value("id").toString();
    if (id.isEmpty()) {
        id = Storage::makeId("persona");
        obj["id"] = id;
    }
    QJsonArray arr = m_config.value("personas").toArray();
    bool replaced = false;
    for (int i = 0; i < arr.size(); ++i) {
        if (arr.at(i).toObject().value("id").toString() == id) {
            arr[i] = obj;
            replaced = true;
            break;
        }
    }
    if (!replaced)
        arr.append(obj);
    m_config["personas"] = arr;
    m_config["activePersonaId"] = id;
    m_config["userName"] = obj.value("name").toString("User");
    m_storage.saveConfig(m_config);
    emit configChanged();
}

void Backend::deletePersona(const QString &id) {
    if (id == "default")
        return;
    QJsonArray arr = m_config.value("personas").toArray();
    QJsonArray next;
    for (const auto &v : arr) {
        if (v.toObject().value("id").toString() != id)
            next.append(v);
    }
    m_config["personas"] = next;
    if (activePersonaId() == id) {
        m_config["activePersonaId"] = "default";
        if (!next.isEmpty())
            m_config["userName"] = next.first().toObject().value("name").toString("User");
    }
    m_storage.saveConfig(m_config);
    emit configChanged();
}

QVariantList Backend::regexRules() const {
    QVariantList out;
    for (const auto &v : m_config.value("regexRules").toArray())
        out.append(v.toObject().toVariantMap());
    return out;
}

void Backend::saveRegexRule(const QVariantMap &rule) {
    QJsonObject obj = QJsonObject::fromVariantMap(rule);
    QString id = obj.value("id").toString();
    if (id.isEmpty()) {
        id = Storage::makeId("rx");
        obj["id"] = id;
    }
    QJsonArray arr = m_config.value("regexRules").toArray();
    bool replaced = false;
    for (int i = 0; i < arr.size(); ++i) {
        if (arr.at(i).toObject().value("id").toString() == id) {
            arr[i] = obj;
            replaced = true;
            break;
        }
    }
    if (!replaced)
        arr.append(obj);
    m_config["regexRules"] = arr;
    m_storage.saveConfig(m_config);
    emit configChanged();
}

void Backend::deleteRegexRule(const QString &id) {
    QJsonArray next;
    for (const auto &v : m_config.value("regexRules").toArray()) {
        if (v.toObject().value("id").toString() != id)
            next.append(v);
    }
    m_config["regexRules"] = next;
    m_storage.saveConfig(m_config);
    emit configChanged();
}

void Backend::setChatSummary(const QString &summary) {
    m_activeChat.summary = summary.trimmed();
    m_storage.saveChat(m_activeChat);
    emit messagesChanged();
}

void Backend::summarizeChat() {
    if (m_activeChat.messages.isEmpty())
        return;

    QStringList transcript;
    if (!m_activeChat.summary.isEmpty())
        transcript.append("Previous summary: " + m_activeChat.summary);
    for (const auto &m : m_activeChat.messages) {
        if (m.role == "system")
            continue;
        transcript.append(m.name + ": " + m.activeText());
    }

    const LlmRequest req = buildAuxRequest(
        "Summarize the following roleplay conversation concisely in 4-6 bullet points, preserving key facts, locations, character states, and promises. Reply in the same language as the conversation.",
        QJsonArray{QJsonObject{{"role", "user"}, {"content", transcript.join("\n")}}},
        QJsonObject{{"temperature", 0.3}, {"maxTokens", 512}, {"enableThinking", false}});

    setStatus(tr("Summarizing conversation..."));
    m_llm.oneShotChat(req, [this](const QString &summary, const QString &err) {
        if (!err.isEmpty()) {
            setError(err);
            return;
        }
        if (!summary.isEmpty()) {
            m_activeChat.summary = summary;
            m_storage.saveChat(m_activeChat);
            if (m_config.value("ragEnabled").toBool(true)) {
                m_rag.indexText(m_activeOwnerId,
                                "summary:" + m_activeChat.id,
                                "[Summary] " + summary,
                                m_activeChat.id,
                                m_config.value("provider").toString(),
                                m_config.value("baseUrl").toString(),
                                m_config.value("apiKey").toString(),
                                m_config.value("embeddingModel").toString());
            }
            emit messagesChanged();
            setStatus(tr("Conversation summarized"));
        }
    });
}

void Backend::importRagDocument() {
    if (!m_picker || m_activeOwnerId.isEmpty())
        return;
    m_picker->pickOpenFile(tr("Import Document to RAG"),
                           QDir::homePath(),
                           {tr("Documents (*.txt *.md *.pdf *.json *.csv)")},
                           [this](const QString &path) {
                               if (path.isEmpty())
                                   return;
                               const int count = m_rag.indexDocument(m_activeOwnerId,
                                                                     path,
                                                                     m_config.value("provider").toString(),
                                                                     m_config.value("baseUrl").toString(),
                                                                     m_config.value("apiKey").toString(),
                                                                     m_config.value("embeddingModel").toString());
                               emit messagesChanged();
                               setStatus(tr("Indexed %n document chunks", "", count));
                           });
}

int Backend::estimatedContextTokens() const {
    int total = estimateTokens(m_activeChat.summary);
    for (const auto &fb : m_activeChat.foldedBlocks)
        total += estimateTokens(fb.summary) + 6;
    const int startIdx = qBound(0, m_activeChat.foldedUpTo(), m_activeChat.messages.size());
    for (int i = startIdx; i < m_activeChat.messages.size(); ++i)
        total += estimateTokens(m_activeChat.messages.at(i).activeText()) + 6;
    return total;
}

void Backend::maybeAutoFold() {
    if (m_foldingInProgress || m_activeChat.messages.size() < 10)
        return;

    QJsonObject preset;
    const QString presetId = activePresetId();
    for (const auto &p : m_presets) {
        if (p.value("id").toString() == presetId) {
            preset = p;
            break;
        }
    }
    const int contextLimit = qMax(512, preset.value("contextLimit").toInt(8192));
    const int maxTokens = qBound(64, preset.value("maxTokens").toInt(4096), contextLimit / 2);
    const int threshold = qMax(512, static_cast<int>(contextLimit * 0.70) - maxTokens);

    const int fromIdx = qBound(0, m_activeChat.foldedUpTo(), m_activeChat.messages.size());
    const int keepRecent = 4;
    const int toIdx = m_activeChat.messages.size() - keepRecent;
    if (toIdx - fromIdx < 4)
        return;

    int unfoldedTokens = 0;
    for (int i = fromIdx; i < m_activeChat.messages.size(); ++i)
        unfoldedTokens += estimateTokens(m_activeChat.messages.at(i).activeText()) + 6;
    if (unfoldedTokens <= threshold)
        return;

    QStringList transcript;
    for (int i = fromIdx; i < toIdx; ++i) {
        const auto &m = m_activeChat.messages.at(i);
        if (m.role == "system")
            continue;
        transcript.append(m.name + ": " + m.activeText());
    }
    if (transcript.isEmpty())
        return;

    m_foldingInProgress = true;
    const QString chatId = m_activeChat.id;
    const LlmRequest req = buildAuxRequest(
        "Fold this completed scene segment into 2-4 crisp chronological sentences preserving character states, locations, items, and promises. Reply in the same language as the conversation.",
        QJsonArray{QJsonObject{{"role", "user"}, {"content", transcript.join("\n")}}},
        QJsonObject{{"temperature", 0.2}, {"maxTokens", 256}, {"enableThinking", false}});

    m_llm.oneShotChat(req, [this, chatId, fromIdx, toIdx](const QString &summary, const QString &err) {
        m_foldingInProgress = false;
        if (!err.isEmpty() || summary.isEmpty() || m_activeChat.id != chatId)
            return;
        m_activeChat.foldedBlocks.append({fromIdx, toIdx, summary});
        m_storage.saveChat(m_activeChat);
        if (m_config.value("ragEnabled").toBool(true)) {
            m_rag.indexText(m_activeOwnerId,
                            QString("fold:%1:%2").arg(chatId).arg(fromIdx),
                            QString("[Scene %1-%2] %3").arg(fromIdx + 1).arg(toIdx).arg(summary),
                            chatId,
                            m_config.value("provider").toString(),
                            m_config.value("baseUrl").toString(),
                            m_config.value("apiKey").toString(),
                            m_config.value("embeddingModel").toString());
        }
        emit messagesChanged();
        setStatus(tr("Auto-folded turns %1–%2").arg(fromIdx + 1).arg(toIdx));
    });
}

LlmRequest Backend::buildAuxRequest(const QString &systemPrompt, const QJsonArray &messages, const QJsonObject &sampling) const {
    const QString auxUrl = m_config.value("auxBaseUrl").toString().trimmed();
    const QString auxModel = m_config.value("auxModel").toString().trimmed();
    const bool useAux = !auxUrl.isEmpty() || !auxModel.isEmpty();

    LlmRequest req;
    req.provider = useAux ? m_config.value("auxProvider").toString("llamacpp")
                          : m_config.value("provider").toString("ollama");
    req.baseUrl = !auxUrl.isEmpty() ? auxUrl
                                    : m_config.value("baseUrl").toString("http://127.0.0.1:11434");
    req.apiKey = (!auxUrl.isEmpty() && auxUrl != m_config.value("baseUrl").toString().trimmed())
                     ? m_config.value("auxApiKey").toString()
                     : m_config.value("apiKey").toString();
    req.model = !auxModel.isEmpty() ? auxModel
                                    : m_config.value("model").toString("llama3.2");
    req.systemPrompt = systemPrompt;
    req.messages = messages;
    req.sampling = sampling;
    return req;
}

QString Backend::detectedMoodKey() const {
    for (int i = m_activeChat.messages.size() - 1; i >= 0; --i) {
        const auto &m = m_activeChat.messages.at(i);
        if (m.role != "assistant")
            continue;
        const QString t = m.activeText().toLower();
        if (t.contains("sorri") || t.contains("ri ") || t.contains("alegre") || t.contains("smile") || t.contains("laugh"))
            return QStringLiteral("joy");
        if (t.contains("lágrima") || t.contains("chora") || t.contains("triste") || t.contains("cry") || t.contains("sad"))
            return QStringLiteral("sad");
        if (t.contains("raiva") || t.contains("fúria") || t.contains("rosn") || t.contains("angry") || t.contains("glare"))
            return QStringLiteral("anger");
        if (t.contains("surpres") || t.contains("arregal") || t.contains("espant") || t.contains("gasp") || t.contains("shock"))
            return QStringLiteral("surprise");
        if (t.contains("provoc") || t.contains("pisc") || t.contains("malici") || t.contains("smirk") || t.contains("wink"))
            return QStringLiteral("smirk");
        if (t.contains("pens") || t.contains("observ") || t.contains("inclin") || t.contains("ponder") || t.contains("curios"))
            return QStringLiteral("thinking");
        break;
    }
    return {};
}

QString Backend::detectedMood() const {
    const QString key = detectedMoodKey();
    if (key == "joy") return QStringLiteral("😊");
    if (key == "sad") return QStringLiteral("😢");
    if (key == "anger") return QStringLiteral("😠");
    if (key == "surprise") return QStringLiteral("😮");
    if (key == "smirk") return QStringLiteral("😏");
    if (key == "thinking") return QStringLiteral("🤔");
    return {};
}

QString Backend::detectedSpriteUrl() const {
    if (m_isGroupActive || m_activeOwnerId.isEmpty())
        return {};
    const QString key = detectedMoodKey();
    const QString base = m_storage.rootDir() + "/sprites/" + m_activeOwnerId;
    if (!key.isEmpty()) {
        const QString moodPath = base + "/" + key + ".png";
        if (QFileInfo::exists(moodPath))
            return QUrl::fromLocalFile(moodPath).toString();
    }
    const QString neutralPath = base + "/neutral.png";
    return QFileInfo::exists(neutralPath) ? QUrl::fromLocalFile(neutralPath).toString() : QString();
}

void Backend::continueLast() {
    if (m_llm.isStreaming() || m_activeChat.messages.isEmpty())
        return;
    if (m_activeChat.messages.last().role != "assistant")
        return;
    const Character speaker = m_isGroupActive ? pickNextGroupSpeaker() : m_storage.loadCharacter(m_activeOwnerId);
    if (!speaker.id.isEmpty())
        startGenerationForCharacter(speaker, false, true);
}

void Backend::impersonateUser() {
    if (m_llm.isStreaming())
        return;
    const Character speaker = m_isGroupActive ? pickNextGroupSpeaker() : m_storage.loadCharacter(m_activeOwnerId);
    const QString user = m_config.value("userName").toString("User");

    QJsonArray msgs;
    for (const auto &m : m_activeChat.messages)
        msgs.append(QJsonObject{{"role", m.role}, {"content", m.activeText()}});

    LlmRequest req;
    req.provider = m_config.value("provider").toString("ollama");
    req.baseUrl = m_config.value("baseUrl").toString("http://127.0.0.1:11434");
    req.apiKey = m_config.value("apiKey").toString();
    req.model = m_config.value("model").toString("llama3.2");
    req.systemPrompt = QString("Write the next short roleplay reply from %1's perspective responding to %2. Stay in character, output only %1's message.")
                           .arg(user, speaker.name.isEmpty() ? QStringLiteral("the character") : speaker.name);
    req.messages = msgs;
    req.sampling = QJsonObject{{"temperature", 0.8}, {"maxTokens", 256}, {"enableThinking", false}};

    setStatus(tr("Impersonating %1...").arg(user));
    m_llm.oneShotChat(req, [this](const QString &text, const QString &err) {
        if (!err.isEmpty()) {
            setError(err);
            return;
        }
        emit impersonationReady(text);
        setStatus(tr("Ready"));
    });
}

void Backend::pickAttachment() {
    if (!m_picker)
        return;
    m_picker->pickOpenFile(tr("Attach Image"),
                           QDir::homePath(),
                           {tr("Images (*.png *.jpg *.jpeg *.webp *.gif)")},
                           [this](const QString &path) {
                               if (!path.isEmpty()) {
                                   m_pendingAttachment = path;
                                   emit pendingAttachmentChanged();
                               }
                           });
}

void Backend::clearAttachment() {
    if (!m_pendingAttachment.isEmpty()) {
        m_pendingAttachment.clear();
        emit pendingAttachmentChanged();
    }
}

QVariantList Backend::quickReplies() const {
    QVariantList out;
    for (const auto &v : m_config.value("quickReplies").toArray())
        out.append(v.toObject().toVariantMap());
    return out;
}

void Backend::saveQuickReply(const QVariantMap &qr) {
    QJsonObject obj = QJsonObject::fromVariantMap(qr);
    QString id = obj.value("id").toString();
    if (id.isEmpty()) {
        id = Storage::makeId("qr");
        obj["id"] = id;
    }
    QJsonArray arr = m_config.value("quickReplies").toArray();
    bool replaced = false;
    for (int i = 0; i < arr.size(); ++i) {
        if (arr.at(i).toObject().value("id").toString() == id) {
            arr[i] = obj;
            replaced = true;
            break;
        }
    }
    if (!replaced)
        arr.append(obj);
    m_config["quickReplies"] = arr;
    m_storage.saveConfig(m_config);
    emit configChanged();
}

void Backend::deleteQuickReply(const QString &id) {
    QJsonArray next;
    for (const auto &v : m_config.value("quickReplies").toArray()) {
        if (v.toObject().value("id").toString() != id)
            next.append(v);
    }
    m_config["quickReplies"] = next;
    m_storage.saveConfig(m_config);
    emit configChanged();
}

void Backend::runQuickReply(const QString &script) {
    for (const QString &step : script.split('|', Qt::SkipEmptyParts)) {
        const QString s = step.trimmed();
        if (!s.isEmpty())
            sendMessage(s);
    }
}

QString Backend::chatBackgroundUrl() const {
    const QString path = m_config.value("chatBackground").toString();
    return path.isEmpty() ? QString() : QUrl::fromLocalFile(path).toString();
}

void Backend::pickChatBackground() {
    if (!m_picker)
        return;
    m_picker->pickOpenFile(tr("Choose Chat Background"),
                           QDir::homePath(),
                           {tr("Images (*.png *.jpg *.jpeg *.webp)")},
                           [this](const QString &path) {
                               if (!path.isEmpty()) {
                                   m_config["chatBackground"] = path;
                                   m_storage.saveConfig(m_config);
                                   emit configChanged();
                               }
                           });
}

void Backend::clearChatBackground() {
    m_config.remove("chatBackground");
    m_storage.saveConfig(m_config);
    emit configChanged();
}

QVariantList Backend::activeGroupMembers() const {
    QVariantList out;
    if (!m_isGroupActive)
        return out;
    for (const auto &g : m_groups) {
        if (g.id == m_activeOwnerId) {
            for (const auto &mid : g.memberIds) {
                const Character c = m_storage.loadCharacter(mid);
                QVariantMap m;
                m["id"] = mid;
                m["name"] = c.name.isEmpty() ? mid : c.name;
                m["muted"] = g.mutedIds.contains(mid);
                out.append(m);
            }
            break;
        }
    }
    return out;
}

void Backend::toggleGroupMemberMute(const QString &charId) {
    for (auto &g : m_groups) {
        if (g.id == m_activeOwnerId) {
            if (g.mutedIds.contains(charId))
                g.mutedIds.removeAll(charId);
            else
                g.mutedIds.append(charId);
            m_storage.saveGroup(g);
            emit groupsChanged();
            return;
        }
    }
}

void Backend::webSearchAndSend(const QString &query) {
    const QString q = query.trimmed();
    if (q.isEmpty())
        return;
    setStatus(tr("Searching web: %1...").arg(q));
    const QUrl url(QString("https://api.duckduckgo.com/?q=%1&format=json&no_html=1&skip_disambig=1")
                       .arg(QString::fromUtf8(QUrl::toPercentEncoding(q))));
    QNetworkReply *reply = m_webNam.get(QNetworkRequest(url));
    connect(reply, &QNetworkReply::finished, this, [this, reply, q]() {
        reply->deleteLater();
        QStringList snippets;
        if (reply->error() == QNetworkReply::NoError) {
            const QJsonObject obj = QJsonDocument::fromJson(reply->readAll()).object();
            const QString abs = obj.value("AbstractText").toString().trimmed();
            if (!abs.isEmpty())
                snippets.append(abs);
            for (const auto &v : obj.value("RelatedTopics").toArray()) {
                const QString t = v.toObject().value("Text").toString().trimmed();
                if (!t.isEmpty() && snippets.size() < 4)
                    snippets.append(t);
            }
        }
        m_pendingWebContext = snippets.isEmpty()
                                  ? QString("Query: %1 (no instant answer found)").arg(q)
                                  : snippets.join("\n- ");
        sendMessage(q);
    });
}
