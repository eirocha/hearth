#include "backend.h"

#include <QDateTime>
#include <QDir>
#include <QFileInfo>
#include <QJsonArray>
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
                emit messagesChanged();
            }
        }
    });

    connect(&m_llm, &LlmClient::completed, this, [this](const QString &fullText) {
        if (m_streamingMsgIndex >= 0 && m_streamingMsgIndex < m_activeChat.messages.size()) {
            auto &msg = m_activeChat.messages[m_streamingMsgIndex];
            if (!msg.swipes.isEmpty()) {
                const int idx = qBound(0, msg.swipeIndex, msg.swipes.size() - 1);
                if (!fullText.isEmpty())
                    msg.swipes[idx] = fullText;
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
        m_activeChat.updatedAt = QDateTime::currentDateTimeUtc().toString(Qt::ISODate);
        m_storage.saveChat(m_activeChat);
        emit streamingChanged();
        emit messagesChanged();
        setStatus(tr("Ready"));
    });

    connect(&m_llm, &LlmClient::failed, this, [this](const QString &err) {
        if (m_streamingMsgIndex >= 0 && m_streamingMsgIndex < m_activeChat.messages.size()) {
            if (m_activeChat.messages[m_streamingMsgIndex].activeText().isEmpty()) {
                auto &msg = m_activeChat.messages[m_streamingMsgIndex];
                if (msg.swipes.size() > 1) {
                    msg.swipes.removeAt(msg.swipeIndex);
                    msg.swipeIndex = qMax(0, msg.swipeIndex - 1);
                } else {
                    m_activeChat.messages.removeAt(m_streamingMsgIndex);
                }
            }
        }
        m_streamingMsgIndex = -1;
        emit streamingChanged();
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

    // Built-in /imagine command for quick scene image generation.
    if (trimmed.startsWith("/imagine ", Qt::CaseInsensitive)) {
        generateSceneImage(trimmed.mid(9).trimmed());
        return;
    }

    ChatMessage userMsg;
    userMsg.id = Storage::makeId("msg");
    userMsg.role = "user";
    userMsg.name = m_config.value("userName").toString("User");
    userMsg.timestamp = QDateTime::currentDateTimeUtc().toString(Qt::ISODate);
    userMsg.swipes = {trimmed};
    m_activeChat.messages.append(userMsg);
    m_storage.saveChat(m_activeChat);
    emit messagesChanged();

    if (m_config.value("ragEnabled").toBool(true)) {
        m_rag.indexText(m_activeOwnerId,
                        userMsg.id,
                        userMsg.name + ": " + trimmed,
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
    emit messagesChanged();
}

void Backend::deleteMessage(int index) {
    if (index < 0 || index >= m_activeChat.messages.size())
        return;
    m_activeChat.messages.removeAt(index);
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
            // Natural mode: check if the last user message mentions a member by name.
            if (g.activationMode == "natural" && !m_activeChat.messages.isEmpty()) {
                const QString lastText = m_activeChat.messages.last().activeText();
                for (const auto &mid : g.memberIds) {
                    const Character c = m_storage.loadCharacter(mid);
                    if (!c.name.isEmpty() && lastText.contains(c.name, Qt::CaseInsensitive))
                        return c;
                }
            }
            const QString id = g.memberIds.at(m_groupTurnCursor % g.memberIds.size());
            return m_storage.loadCharacter(id);
        }
    }
    return {};
}

void Backend::startGenerationForCharacter(const Character &speaker, bool appendNewSwipe) {
    // Prepare preset
    QJsonObject preset;
    const QString presetId = activePresetId();
    for (const auto &p : m_presets) {
        if (p.value("id").toString() == presetId) {
            preset = p;
            break;
        }
    }

    // Collect recent message texts for Lorebook + RAG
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

    QStringList ragMemories;
    if (m_config.value("ragEnabled").toBool(true) && !recentTexts.isEmpty()) {
        ragMemories = m_rag.queryLocal(m_activeOwnerId, recentTexts.last(),
                                       m_config.value("ragTopK").toInt(4));
    }

    // Build rich system prompt
    QStringList sysParts;
    const QString presetSys = preset.value("systemPrompt").toString();
    if (!presetSys.isEmpty())
        sysParts.append(applyPlaceholders(presetSys, speaker));
    if (!speaker.systemPrompt.isEmpty())
        sysParts.append(applyPlaceholders(speaker.systemPrompt, speaker));
    if (!loreResult.beforeChar.isEmpty())
        sysParts.append("[World Info]\n" + applyPlaceholders(loreResult.beforeChar, speaker));
    if (!speaker.description.isEmpty())
        sysParts.append(speaker.name + "'s Description:\n" + applyPlaceholders(speaker.description, speaker));
    if (!speaker.personality.isEmpty())
        sysParts.append(speaker.name + "'s Personality:\n" + applyPlaceholders(speaker.personality, speaker));
    if (!speaker.scenario.isEmpty())
        sysParts.append("Scenario:\n" + applyPlaceholders(speaker.scenario, speaker));
    if (!loreResult.afterChar.isEmpty())
        sysParts.append("[World Info]\n" + applyPlaceholders(loreResult.afterChar, speaker));
    if (!ragMemories.isEmpty())
        sysParts.append("[Recalled Memories]\n" + ragMemories.join("\n"));
    if (!speaker.exampleDialogue.isEmpty())
        sysParts.append("Example Dialogue:\n" + applyPlaceholders(speaker.exampleDialogue, speaker));
    if (!speaker.postHistoryInstructions.isEmpty())
        sysParts.append(applyPlaceholders(speaker.postHistoryInstructions, speaker));

    // Convert chat messages (excluding the swipe placeholder we are about to add)
    QJsonArray llmMessages;
    const int historyCount = appendNewSwipe ? m_activeChat.messages.size() - 1 : m_activeChat.messages.size();
    for (int i = 0; i < historyCount; ++i) {
        const auto &m = m_activeChat.messages.at(i);
        QString content = m.activeText();
        if (m_isGroupActive && m.role == "assistant" && !m.name.isEmpty())
            content = m.name + ": " + content;
        llmMessages.append(QJsonObject{{"role", m.role}, {"content", content}});
    }

    if (appendNewSwipe && !m_activeChat.messages.isEmpty()) {
        auto &last = m_activeChat.messages.last();
        last.swipes.append(QString());
        last.swipeIndex = last.swipes.size() - 1;
        m_streamingMsgIndex = m_activeChat.messages.size() - 1;
    } else {
        ChatMessage assistantMsg;
        assistantMsg.id = Storage::makeId("msg");
        assistantMsg.role = "assistant";
        assistantMsg.name = speaker.name;
        assistantMsg.timestamp = QDateTime::currentDateTimeUtc().toString(Qt::ISODate);
        assistantMsg.swipes = {QString()};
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
    req.systemPrompt = sysParts.join("\n\n");
    req.messages = llmMessages;
    req.sampling = preset;

    setStatus(tr("Generating (%1)...").arg(req.model));
    emit streamingChanged();
    m_llm.streamChat(req);
}

QString Backend::applyPlaceholders(QString text, const Character &c) const {
    const QString user = m_config.value("userName").toString("User");
    text.replace("{{char}}", c.name, Qt::CaseInsensitive);
    text.replace("{{user}}", user, Qt::CaseInsensitive);
    return text;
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
