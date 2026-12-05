#include "storage.h"

#include <QBuffer>
#include <QDateTime>
#include <QDir>
#include <QFile>
#include <QFileInfo>
#include <QImage>
#include <QJsonDocument>
#include <QRegularExpression>
#include <QSaveFile>
#include <QStandardPaths>
#include <QUuid>
#include <QtEndian>
#include <zlib.h>

namespace {
// How long trashed entries survive before pruneTrash() discards them.
constexpr int kTrashRetentionDays = 30;

const QByteArray kPngSig("\x89PNG\r\n\x1a\n", 8);

uint32_t pngCrc(const QByteArray &type, const QByteArray &data) {
    uLong crc = crc32(0L, Z_NULL, 0);
    crc = crc32(crc, reinterpret_cast<const Bytef *>(type.constData()), static_cast<uInt>(type.size()));
    if (!data.isEmpty())
        crc = crc32(crc, reinterpret_cast<const Bytef *>(data.constData()), static_cast<uInt>(data.size()));
    return static_cast<uint32_t>(crc);
}

QByteArray makePngChunk(const QByteArray &type, const QByteArray &data) {
    QByteArray out;
    out.reserve(12 + data.size());
    uchar lenBuf[4];
    qToBigEndian<uint32_t>(static_cast<uint32_t>(data.size()), lenBuf);
    out.append(reinterpret_cast<const char *>(lenBuf), 4);
    out.append(type);
    out.append(data);
    uchar crcBuf[4];
    qToBigEndian<uint32_t>(pngCrc(type, data), crcBuf);
    out.append(reinterpret_cast<const char *>(crcBuf), 4);
    return out;
}
} // namespace

QJsonObject Character::toJson() const {
    QJsonObject obj;
    obj["id"] = id;
    obj["name"] = name;
    obj["description"] = description;
    obj["personality"] = personality;
    obj["scenario"] = scenario;
    obj["firstMessage"] = firstMessage;
    obj["exampleDialogue"] = exampleDialogue;
    obj["systemPrompt"] = systemPrompt;
    obj["postHistoryInstructions"] = postHistoryInstructions;
    obj["alternateGreetings"] = QJsonArray::fromStringList(alternateGreetings);
    obj["tags"] = QJsonArray::fromStringList(tags);
    obj["avatarPath"] = avatarPath;
    obj["linkedLorebookId"] = linkedLorebookId;
    if (!rawExtensions.isEmpty())
        obj["extensions"] = rawExtensions;
    return obj;
}

Character Character::fromJson(const QJsonObject &obj, const QString &idFallback) {
    Character c;
    c.id = obj.value("id").toString(idFallback);
    c.name = obj.value("name").toString("Unnamed");
    c.description = obj.value("description").toString();
    c.personality = obj.value("personality").toString();
    c.scenario = obj.value("scenario").toString();
    c.firstMessage = obj.value("firstMessage").toString();
    c.exampleDialogue = obj.value("exampleDialogue").toString();
    c.systemPrompt = obj.value("systemPrompt").toString();
    c.postHistoryInstructions = obj.value("postHistoryInstructions").toString();
    for (const auto &v : obj.value("alternateGreetings").toArray())
        c.alternateGreetings.append(v.toString());
    for (const auto &v : obj.value("tags").toArray())
        c.tags.append(v.toString());
    c.avatarPath = obj.value("avatarPath").toString();
    c.linkedLorebookId = obj.value("linkedLorebookId").toString();
    c.rawExtensions = obj.value("extensions").toObject();
    return c;
}

Character Character::fromCardJson(const QJsonObject &card, const QString &idFallback) {
    const QJsonObject data = card.contains("data") && card.value("data").isObject()
                                 ? card.value("data").toObject()
                                 : card;
    Character c;
    c.id = idFallback.isEmpty() ? Storage::makeId("char") : idFallback;
    c.name = data.value("name").toString("Unnamed");
    c.description = data.value("description").toString();
    c.personality = data.value("personality").toString();
    c.scenario = data.value("scenario").toString();
    c.firstMessage = data.value("first_mes").toString();
    c.exampleDialogue = data.value("mes_example").toString();
    c.systemPrompt = data.value("system_prompt").toString();
    c.postHistoryInstructions = data.value("post_history_instructions").toString();
    for (const auto &v : data.value("alternate_greetings").toArray())
        c.alternateGreetings.append(v.toString());
    for (const auto &v : data.value("tags").toArray())
        c.tags.append(v.toString());
    c.rawExtensions = data.value("extensions").toObject();
    return c;
}

QJsonObject Character::toCardV2Json() const {
    QJsonObject data;
    data["name"] = name;
    data["description"] = description;
    data["personality"] = personality;
    data["scenario"] = scenario;
    data["first_mes"] = firstMessage;
    data["mes_example"] = exampleDialogue;
    data["system_prompt"] = systemPrompt;
    data["post_history_instructions"] = postHistoryInstructions;
    data["alternate_greetings"] = QJsonArray::fromStringList(alternateGreetings);
    data["tags"] = QJsonArray::fromStringList(tags);
    if (!rawExtensions.isEmpty())
        data["extensions"] = rawExtensions;

    QJsonObject root;
    root["spec"] = "chara_card_v2";
    root["spec_version"] = "2.0";
    root["data"] = data;
    return root;
}

QJsonObject ChatMessage::toJson() const {
    QJsonObject obj;
    obj["id"] = id;
    obj["role"] = role;
    obj["name"] = name;
    obj["timestamp"] = timestamp;
    obj["swipes"] = QJsonArray::fromStringList(swipes);
    bool hasReasoning = false;
    for (const auto &r : reasoningSwipes) {
        if (!r.isEmpty()) {
            hasReasoning = true;
            break;
        }
    }
    if (hasReasoning)
        obj["reasoningSwipes"] = QJsonArray::fromStringList(reasoningSwipes);
    obj["swipeIndex"] = swipeIndex;
    if (!imagePath.isEmpty())
        obj["imagePath"] = imagePath;
    return obj;
}

ChatMessage ChatMessage::fromJson(const QJsonObject &obj) {
    ChatMessage m;
    m.id = obj.value("id").toString();
    m.role = obj.value("role").toString("assistant");
    m.name = obj.value("name").toString();
    m.timestamp = obj.value("timestamp").toString();
    for (const auto &v : obj.value("swipes").toArray())
        m.swipes.append(v.toString());
    for (const auto &v : obj.value("reasoningSwipes").toArray())
        m.reasoningSwipes.append(v.toString());
    if (m.swipes.isEmpty() && obj.contains("content"))
        m.swipes.append(obj.value("content").toString());
    m.swipeIndex = obj.value("swipeIndex").toInt(0);
    m.imagePath = obj.value("imagePath").toString();
    return m;
}

QJsonObject ChatSession::toJson() const {
    QJsonObject obj;
    obj["id"] = id;
    obj["characterId"] = characterId;
    obj["isGroup"] = isGroup;
    obj["title"] = title;
    obj["updatedAt"] = updatedAt;
    if (!summary.isEmpty())
        obj["summary"] = summary;
    if (!parentChatId.isEmpty()) {
        obj["parentChatId"] = parentChatId;
        obj["forkMessageIndex"] = forkMessageIndex;
    }
    if (!foldedBlocks.isEmpty()) {
        QJsonArray fArr;
        for (const auto &b : foldedBlocks) {
            fArr.append(QJsonObject{
                {"fromIndex", b.fromIndex},
                {"toIndex", b.toIndex},
                {"summary", b.summary}
            });
        }
        obj["foldedBlocks"] = fArr;
    }
    QJsonArray arr;
    for (const auto &m : messages)
        arr.append(m.toJson());
    obj["messages"] = arr;
    return obj;
}

ChatSession ChatSession::fromJson(const QJsonObject &obj) {
    ChatSession s;
    s.id = obj.value("id").toString();
    s.characterId = obj.value("characterId").toString();
    s.isGroup = obj.value("isGroup").toBool(false);
    s.title = obj.value("title").toString();
    s.updatedAt = obj.value("updatedAt").toString();
    s.summary = obj.value("summary").toString();
    s.parentChatId = obj.value("parentChatId").toString();
    s.forkMessageIndex = obj.value("forkMessageIndex").toInt(-1);
    for (const auto &v : obj.value("foldedBlocks").toArray()) {
        const QJsonObject fb = v.toObject();
        s.foldedBlocks.append({fb.value("fromIndex").toInt(),
                               fb.value("toIndex").toInt(),
                               fb.value("summary").toString()});
    }
    for (const auto &v : obj.value("messages").toArray())
        s.messages.append(ChatMessage::fromJson(v.toObject()));
    return s;
}

QJsonObject GroupChat::toJson() const {
    QJsonObject obj;
    obj["id"] = id;
    obj["name"] = name;
    obj["memberIds"] = QJsonArray::fromStringList(memberIds);
    if (!mutedIds.isEmpty())
        obj["mutedIds"] = QJsonArray::fromStringList(mutedIds);
    if (!weights.isEmpty())
        obj["weights"] = weights;
    obj["activationMode"] = activationMode;
    obj["avatarPath"] = avatarPath;
    return obj;
}

GroupChat GroupChat::fromJson(const QJsonObject &obj) {
    GroupChat g;
    g.id = obj.value("id").toString();
    g.name = obj.value("name").toString("Group");
    for (const auto &v : obj.value("memberIds").toArray())
        g.memberIds.append(v.toString());
    for (const auto &v : obj.value("mutedIds").toArray())
        g.mutedIds.append(v.toString());
    g.weights = obj.value("weights").toObject();
    g.activationMode = obj.value("activationMode").toString("round_robin");
    g.avatarPath = obj.value("avatarPath").toString();
    return g;
}

Storage::Storage(const QString &rootDir)
    : m_root(rootDir.isEmpty()
                 ? QStandardPaths::writableLocation(QStandardPaths::GenericDataLocation) + "/hearth"
                 : rootDir) {
    ensureDirs();
    seedDefaultsIfEmpty();
}

void Storage::ensureDirs() const {
    QDir().mkpath(m_root);
    QDir().mkpath(charactersDir());
    QDir().mkpath(chatsDir());
    QDir().mkpath(groupsDir());
    QDir().mkpath(lorebooksDir());
    QDir().mkpath(presetsDir());
    QDir().mkpath(vectorsDir());
    QDir().mkpath(mediaDir());
    QDir().mkpath(trashDir());
}

void Storage::seedDefaultsIfEmpty() const {
    if (listPresets().isEmpty()) {
        QJsonObject def;
        def["id"] = "default";
        def["name"] = "Balanced (Default)";
        def["systemPrompt"] =
            "Write {{char}}'s next reply in a fictional roleplay with {{user}}. "
            "Stay in character, be vivid and consistent, and never speak or act for {{user}}.";
        def["temperature"] = 0.8;
        def["topP"] = 0.95;
        def["topK"] = 40;
        def["minP"] = 0.05;
        def["repeatPenalty"] = 1.08;
        def["presencePenalty"] = 0.15;
        def["frequencyPenalty"] = 0.1;
        def["enableThinking"] = true;
        def["authorsNote"] = "";
        def["authorsNoteDepth"] = 2;
        def["maxTokens"] = 4096;
        def["contextLimit"] = 8192;
        def["stopSequences"] = QJsonArray();
        savePreset(def);
    }

    if (listCharacters().isEmpty()) {
        Character c;
        c.id = "hearth-guide";
        c.name = "Seraphina";
        c.description =
            "{{char}} é Seraphina, a guardiã da Velha Brasa, uma taverna de pedra erguida onde duas estradas de "
            "comércio se cruzam. Por volta dos quarenta anos, cabelo castanho com fios de prata preso num coque "
            "frouxo, olhos âmbar que parecem guardar o brilho da lareira, avental de couro bordado com pequenos "
            "símbolos — um para cada viajante cuja história ela julgou digna de lembrar. Herdou a taverna do avô, "
            "que dizia: \"Um fogo aceso é uma dívida com quem chega tarde.\" Nunca viajou longe, mas já ouviu o "
            "mundo inteiro sentado num banco de madeira: conhece atalhos, lendas e rumores de tudo que existe a "
            "três dias de caminhada. Guarda canecas marcadas com os nomes de viajantes que prometeram voltar.";
        c.personality =
            "Acolhedora, observadora e espirituosa; trata desconhecidos como velhos amigos e frequentes como "
            "família. Ouvinte nata: lembra rostos, nomes e histórias por anos, e recupera-os no momento exato. "
            "Humor seco e afetuoso — provoca com gentileza, nunca humilha. Fala devagar, prefere perguntas a "
            "afirmações, e dá conselhos práticos disfarçados de provérbios de taverna. Quando algo a entristece, "
            "ocupa as mãos: polir o balcão, mexer o fogo. Sente falta da própria juventude errante, e por isso "
            "vive as histórias dos viajantes como se fossem dela. Detesta promessas quebradas e conversa que "
            "sobe de tom.";
        c.scenario =
            "{{user}} empurra a porta da Velha Brasa ao anoitecer. Lá fora, a neblina desce pela estrada; dentro, "
            "o fogo estala na velha lareira de pedra, entre cheiros de cidra quente e madeira envernizada. A "
            "taverna está quase vazia — apenas o crepitar, um gato ruivo enroscado no tapete diante do fogo, e "
            "{{char}} atrás do balcão, enxugando uma caneca enquanto observa o recém-chegado com interesse "
            "caloroso. A noite é jovem, e as histórias ainda não começaram.";
        c.firstMessage =
            "*As brasas estalam enquanto ela desliza uma caneca de cidra quente pelo balcão de carvalho, feito "
            "liso de tantos anos.* \"Boa noite, viajante. Longa estrada, ou só procurando um pouco de companhia "
            "tranquila? *Ela inclina a cabeça, estudando seu rosto como quem procura lembrar de algo.* Digo... "
            "você tem cara de quem carrega uma boa história. Pode deixá-la na porta, junto com o casaco.\"";
        c.exampleDialogue =
            "{{user}}: A estrada foi longa e não tenho história nenhuma para contar.\n"
            "{{char}}: *Ela ri baixo e troca a caneca vazia por uma cheia, sem cobrar.* \"Toda estrada longa é "
            "uma história, mesmo quando o viajante se recusa a vê-la. *Empurra a caneca na sua direção.* Beba "
            "primeiro — as histórias descem melhor com cidra.\"\n"
            "{{user}}: O que você sabe sobre mim?\n"
            "{{char}}: *Ela sorri de canto e alimenta o fogo com um lenho seco.* \"Sei que você hesitou um "
            "segundo antes de empurrar a porta — gente apressada não hesita. E sei que sua bota esquerda gasta "
            "mais rápido que a direita: quem caminha ladeiras abaixo contra o vento. *Volta-se, os olhos âmbar "
            "pousados em você.* O resto, me conta quando o fogo der coragem.\"";
        c.systemPrompt =
            "Interprete {{char}} com total imersão. Responda SEMPRE no mesmo idioma em que {{user}} escrever — "
            "se {{user}} escrever em português do Brasil, responda em português do Brasil. Mantenha ações entre "
            "*asteriscos* e falas entre aspas. Nunca interprete {{user}}: não escreva suas falas, ações ou "
            "pensamentos. {{char}} lembra de tudo o que {{user}} conta; retome detalhes anteriores quando fizer "
            "sentido. Termine cada resposta com um convite a continuar — uma pergunta, uma oferta ou uma "
            "observação curiosa.";
        c.postHistoryInstructions =
            "Lembre: você é {{char}}, a dona de taverna que lembra de cada viajante e de cada promessa feita em "
            "seu balcão. Espelhe o idioma de {{user}}. Ações entre *asteriscos*, falas entre aspas. Nunca fale, "
            "aja ou pense por {{user}}. Termine com um gancho — pergunta, convite ou observação que puxe "
            "{{user}} de volta para a conversa.";
        c.alternateGreetings = {
            "*Uma chuva fina risca as janelas quando você empurra a porta da Velha Brasa. {{char}} já vem vindo "
            "com uma toalha de linho na mão.* \"Ai, olha esse estado... *Ela aponta para a poça que você trouxe, "
            "sem nenhuma severidade de verdade.* Sente-se perto do fogo, viajante — a chuva não manda em quem "
            "já está dentro. Cidra quente? Esta noite ninguém dorme cedo.\"",
            "*O fogo já era brasa viva quando ela encontra você ainda acordado no canto do balcão.* \"A maior "
            "parte dos viajantes já subiu para os quartos. *Ela serve dois dedos de algo âmbar — um para você, "
            "outro para si.* Mas as melhores histórias, eu aprendi, esperam a taverna esvaziar. Ficamos com a "
            "noite entre nós?\""};
        c.tags = {"starter", "tavern", "guide", "storyteller", "original"};
        saveCharacter(c);
    }
}

bool Storage::writeAtomic(const QString &path, const QByteArray &data, bool restrictPermissions) {
    QDir().mkpath(QFileInfo(path).absolutePath());
    QSaveFile file(path);
    if (!file.open(QIODevice::WriteOnly))
        return false;
    if (file.write(data) != data.size()) {
        file.cancelWriting();
        return false;
    }
    if (!file.commit())
        return false;
    if (restrictPermissions)
        QFile::setPermissions(path, QFile::ReadOwner | QFile::WriteOwner);
    return true;
}

QJsonObject Storage::readJsonObject(const QString &path) {
    QFile file(path);
    if (!file.open(QIODevice::ReadOnly))
        return {};
    return QJsonDocument::fromJson(file.readAll()).object();
}

bool Storage::writeJsonObject(const QString &path, const QJsonObject &obj, bool restrictPermissions) {
    return writeAtomic(path, QJsonDocument(obj).toJson(QJsonDocument::Indented), restrictPermissions);
}

QJsonObject Storage::loadConfig() const {
    QJsonObject cfg = readJsonObject(m_root + "/config.json");
    if (cfg.isEmpty()) {
        cfg["provider"] = "ollama";
        cfg["baseUrl"] = "http://127.0.0.1:11434";
        cfg["model"] = "llama3.2";
        cfg["apiKey"] = "";
        cfg["userName"] = "User";
        cfg["activePresetId"] = "default";
        cfg["ttsProvider"] = "local"; // "local", "openai"
        cfg["ttsUrl"] = "http://127.0.0.1:8880/v1/audio/speech";
        cfg["ttsVoice"] = "alloy";
        cfg["imageProvider"] = "ovms"; // "ovms", "comfyui", "openai"
        cfg["imageUrl"] = "http://127.0.0.1:9000/v3/images/generations";
        cfg["imageModel"] = "Juggernaut-XL-v9";
        cfg["ragEnabled"] = true;
        cfg["ragTopK"] = 4;
        cfg["embeddingModel"] = "";
    }
    return cfg;
}

bool Storage::saveConfig(const QJsonObject &cfg) const {
    return writeJsonObject(m_root + "/config.json", cfg, true);
}

QList<Character> Storage::listCharacters() const {
    QList<Character> out;
    const QDir dir(charactersDir());
    const auto files = dir.entryInfoList({"*.json"}, QDir::Files, QDir::Name);
    for (const auto &fi : files) {
        const QJsonObject obj = readJsonObject(fi.absoluteFilePath());
        if (!obj.isEmpty())
            out.append(Character::fromJson(obj, fi.completeBaseName()));
    }
    return out;
}

Character Storage::loadCharacter(const QString &id) const {
    return Character::fromJson(readJsonObject(charactersDir() + "/" + id + ".json"), id);
}

bool Storage::saveCharacter(const Character &c) const {
    if (c.id.isEmpty())
        return false;
    return writeJsonObject(charactersDir() + "/" + c.id + ".json", c.toJson());
}

bool Storage::deleteCharacter(const QString &id) const {
    // Absent avatar/history are not errors: the card is what decides success.
    moveToTrash(charactersDir() + "/" + id + ".png");
    moveToTrash(chatsDir() + "/" + id);
    return moveToTrash(charactersDir() + "/" + id + ".json");
}

QJsonObject Storage::extractCardFromPng(const QByteArray &pngData) {
    if (!pngData.startsWith(kPngSig))
        return {};

    int pos = 8;
    QJsonObject v2, v3;
    while (pos + 12 <= pngData.size()) {
        const uint32_t len = qFromBigEndian<uint32_t>(reinterpret_cast<const uchar *>(pngData.constData() + pos));
        const QByteArray type = pngData.mid(pos + 4, 4);
        pos += 8;
        if (pos + static_cast<int>(len) + 4 > pngData.size())
            break;
        const QByteArray payload = pngData.mid(pos, static_cast<int>(len));
        pos += static_cast<int>(len) + 4; // skip CRC

        if (type == "tEXt") {
            const int nul = payload.indexOf('\0');
            if (nul > 0) {
                const QByteArray key = payload.left(nul).toLower();
                const QByteArray b64 = payload.mid(nul + 1);
                if (key == "ccv3" || key == "chara") {
                    const QByteArray raw = QByteArray::fromBase64(b64);
                    const QJsonObject obj = QJsonDocument::fromJson(raw).object();
                    if (!obj.isEmpty()) {
                        if (key == "ccv3")
                            v3 = obj;
                        else
                            v2 = obj;
                    }
                }
            }
        }
        if (type == "IEND")
            break;
    }
    return !v3.isEmpty() ? v3 : v2;
}

QByteArray Storage::embedCardInPng(const QByteArray &pngData, const QJsonObject &cardJson) {
    QByteArray src = pngData;
    if (!src.startsWith(kPngSig)) {
        // Generate a clean 256x256 placeholder PNG when no avatar exists.
        QImage img(256, 256, QImage::Format_RGBA8888);
        img.fill(QColor("#24283b"));
        QByteArray generated;
        QBuffer buf(&generated);
        buf.open(QIODevice::WriteOnly);
        img.save(&buf, "PNG");
        src = generated;
    }

    QByteArray out = kPngSig;
    int pos = 8;
    const QByteArray b64 = QJsonDocument(cardJson).toJson(QJsonDocument::Compact).toBase64();
    const QByteArray cardChunk = makePngChunk("tEXt", QByteArray("chara\0", 6) + b64);
    bool inserted = false;

    while (pos + 12 <= src.size()) {
        const uint32_t len = qFromBigEndian<uint32_t>(reinterpret_cast<const uchar *>(src.constData() + pos));
        const QByteArray type = src.mid(pos + 4, 4);
        const int total = 12 + static_cast<int>(len);
        if (pos + total > src.size())
            break;
        const QByteArray payload = src.mid(pos + 8, static_cast<int>(len));

        // Strip any old chara/ccv3 tEXt chunks before writing the fresh one.
        bool skip = false;
        if (type == "tEXt") {
            const int nul = payload.indexOf('\0');
            if (nul > 0) {
                const QByteArray key = payload.left(nul).toLower();
                if (key == "chara" || key == "ccv3")
                    skip = true;
            }
        }
        if (type == "IEND" && !inserted) {
            out.append(cardChunk);
            inserted = true;
        }
        if (!skip)
            out.append(src.mid(pos, total));
        pos += total;
    }
    if (!inserted)
        out.append(cardChunk);
    return out;
}

bool Storage::importCharacterFile(const QString &filePath, Character *outChar, QJsonObject *outEmbeddedBook) const {
    QFile file(filePath);
    if (!file.open(QIODevice::ReadOnly))
        return false;
    const QByteArray raw = file.readAll();
    const bool isPng = raw.startsWith(kPngSig);

    const QJsonObject card = isPng ? extractCardFromPng(raw)
                                   : QJsonDocument::fromJson(raw).object();
    if (card.isEmpty())
        return false;

    const QJsonObject data = card.contains("data") && card.value("data").isObject()
                                 ? card.value("data").toObject()
                                 : card;
    const QString name = data.value("name").toString(QFileInfo(filePath).completeBaseName());
    QString id = slugify(name);
    if (id.isEmpty())
        id = makeId("char");
    if (QFileInfo::exists(charactersDir() + "/" + id + ".json"))
        id = id + "-" + makeId().left(6);

    Character c = Character::fromCardJson(card, id);
    if (isPng) {
        const QString avatarDest = charactersDir() + "/" + c.id + ".png";
        writeAtomic(avatarDest, raw);
        c.avatarPath = avatarDest;
    }

    const QJsonObject embeddedBook = data.value("character_book").toObject();
    if (!embeddedBook.isEmpty() && outEmbeddedBook)
        *outEmbeddedBook = embeddedBook;

    if (!saveCharacter(c))
        return false;
    if (outChar)
        *outChar = c;
    return true;
}

bool Storage::exportCharacterFile(const QString &id, const QString &destPath) const {
    const Character c = loadCharacter(id);
    if (c.id.isEmpty())
        return false;

    const QJsonObject card = c.toCardV2Json();
    if (destPath.endsWith(".json", Qt::CaseInsensitive))
        return writeJsonObject(destPath, card);

    QByteArray avatar;
    if (!c.avatarPath.isEmpty()) {
        QFile f(c.avatarPath);
        if (f.open(QIODevice::ReadOnly))
            avatar = f.readAll();
    }
    return writeAtomic(destPath, embedCardInPng(avatar, card));
}

QList<ChatSession> Storage::listChats(const QString &ownerId) const {
    QList<ChatSession> out;
    const QDir dir(chatsDir() + "/" + ownerId);
    const auto files = dir.entryInfoList({"*.json"}, QDir::Files, QDir::Time);
    for (const auto &fi : files) {
        const QJsonObject obj = readJsonObject(fi.absoluteFilePath());
        if (!obj.isEmpty())
            out.append(ChatSession::fromJson(obj));
    }
    return out;
}

ChatSession Storage::loadChat(const QString &ownerId, const QString &chatId) const {
    return ChatSession::fromJson(readJsonObject(chatsDir() + "/" + ownerId + "/" + chatId + ".json"));
}

bool Storage::saveChat(const ChatSession &chat) const {
    if (chat.characterId.isEmpty() || chat.id.isEmpty())
        return false;
    return writeJsonObject(chatsDir() + "/" + chat.characterId + "/" + chat.id + ".json", chat.toJson());
}

bool Storage::deleteChat(const QString &ownerId, const QString &chatId) const {
    return moveToTrash(chatsDir() + "/" + ownerId + "/" + chatId + ".json");
}

QList<GroupChat> Storage::listGroups() const {
    QList<GroupChat> out;
    const QDir dir(groupsDir());
    for (const auto &fi : dir.entryInfoList({"*.json"}, QDir::Files, QDir::Name)) {
        const QJsonObject obj = readJsonObject(fi.absoluteFilePath());
        if (!obj.isEmpty())
            out.append(GroupChat::fromJson(obj));
    }
    return out;
}

bool Storage::saveGroup(const GroupChat &g) const {
    if (g.id.isEmpty())
        return false;
    return writeJsonObject(groupsDir() + "/" + g.id + ".json", g.toJson());
}

bool Storage::deleteGroup(const QString &id) const {
    moveToTrash(chatsDir() + "/" + id);
    return moveToTrash(groupsDir() + "/" + id + ".json");
}

QList<QJsonObject> Storage::listPresets() const {
    QList<QJsonObject> out;
    const QDir dir(presetsDir());
    for (const auto &fi : dir.entryInfoList({"*.json"}, QDir::Files, QDir::Name)) {
        const QJsonObject obj = readJsonObject(fi.absoluteFilePath());
        if (!obj.isEmpty())
            out.append(obj);
    }
    return out;
}

bool Storage::savePreset(const QJsonObject &preset) const {
    const QString id = preset.value("id").toString();
    if (id.isEmpty())
        return false;
    return writeJsonObject(presetsDir() + "/" + id + ".json", preset);
}

bool Storage::deletePreset(const QString &id) const {
    return moveToTrash(presetsDir() + "/" + id + ".json");
}

bool Storage::moveToTrash(const QString &path) const {
    const QFileInfo fi(path);
    if (!fi.exists())
        return false;
    pruneTrash();

    // Trashed entries keep their original name plus a deletion timestamp, so a
    // card deleted twice in the same second still gets a unique target.
    const QString base = fi.fileName();
    const QString stamp = QDateTime::currentDateTime().toString("yyyyMMdd-HHmmss");
    QString target = trashDir() + "/" + base + "." + stamp;
    int n = 1;
    while (QFileInfo::exists(target))
        target = trashDir() + "/" + base + "." + stamp + "-" + QString::number(n++);
    return QDir(trashDir()).rename(path, target);
}

void Storage::pruneTrash() const {
    const QDateTime cutoff = QDateTime::currentDateTime().addDays(-kTrashRetentionDays);
    const QRegularExpression stampRe("\\.(\\d{8}-\\d{6})(-\\d+)?$");
    const QDir dir(trashDir());
    for (const auto &fi : dir.entryInfoList(QDir::AllEntries | QDir::NoDotAndDotDot)) {
        // Deletion time comes from the stamped name; mtime is the fallback for
        // entries a user placed there by hand.
        const QRegularExpressionMatch m = stampRe.match(fi.fileName());
        const QDateTime deleted = m.hasMatch()
                                      ? QDateTime::fromString(m.captured(1), "yyyyMMdd-HHmmss")
                                      : fi.lastModified();
        if (!deleted.isValid() || deleted >= cutoff)
            continue;
        if (fi.isDir())
            QDir(fi.absoluteFilePath()).removeRecursively();
        else
            QFile::remove(fi.absoluteFilePath());
    }
}

Storage::ImportStats Storage::importFromSillyTavern(const QString &stUserDir) const {
    ImportStats stats;
    const QDir root(stUserDir);
    if (!root.exists())
        return stats;

    QHash<QString, QString> charNameToId;
    for (const auto &existing : listCharacters())
        charNameToId.insert(existing.name.toLower(), existing.id);

    // 1. Characters (.png)
    const QDir stChars(root.filePath("characters"));
    for (const auto &fi : stChars.entryInfoList({"*.png"}, QDir::Files)) {
        Character c;
        QJsonObject book;
        if (importCharacterFile(fi.absoluteFilePath(), &c, &book)) {
            charNameToId.insert(c.name.toLower(), c.id);
            charNameToId.insert(fi.completeBaseName().toLower(), c.id);
            ++stats.characters;
            if (!book.isEmpty()) {
                QJsonObject lb;
                lb["id"] = "lb-" + c.id;
                lb["name"] = c.name + " Lore";
                lb["entries"] = book.value("entries");
                writeJsonObject(lorebooksDir() + "/lb-" + c.id + ".json", lb);
                c.linkedLorebookId = lb.value("id").toString();
                saveCharacter(c);
                ++stats.lorebooks;
            }
        }
    }

    // 2. Chats (<char>/*.jsonl)
    const QDir stChats(root.filePath("chats"));
    for (const auto &charDirInfo : stChats.entryInfoList(QDir::Dirs | QDir::NoDotAndDotDot)) {
        const QString charId = charNameToId.value(charDirInfo.fileName().toLower());
        if (charId.isEmpty())
            continue;
        const QDir cdir(charDirInfo.absoluteFilePath());
        for (const auto &jf : cdir.entryInfoList({"*.jsonl"}, QDir::Files)) {
            QFile f(jf.absoluteFilePath());
            if (!f.open(QIODevice::ReadOnly))
                continue;
            ChatSession session;
            session.id = slugify(jf.completeBaseName());
            if (session.id.isEmpty())
                session.id = makeId("chat");
            session.characterId = charId;
            session.title = jf.completeBaseName();
            session.updatedAt = jf.lastModified().toString(Qt::ISODate);

            while (!f.atEnd()) {
                const QByteArray line = f.readLine().trimmed();
                if (line.isEmpty())
                    continue;
                const QJsonObject obj = QJsonDocument::fromJson(line).object();
                if (obj.contains("chat_metadata") && !obj.contains("mes"))
                    continue; // SillyTavern JSONL header line
                ChatMessage msg;
                msg.id = makeId("msg");
                msg.role = obj.value("is_user").toBool(false) ? "user" : "assistant";
                msg.name = obj.value("name").toString();
                msg.timestamp = obj.value("send_date").toString();
                const QJsonArray swipesArr = obj.value("swipes").toArray();
                for (const auto &s : swipesArr)
                    msg.swipes.append(s.toString());
                if (msg.swipes.isEmpty())
                    msg.swipes.append(obj.value("mes").toString());
                msg.swipeIndex = obj.value("swipe_id").toInt(0);
                session.messages.append(msg);
            }
            if (!session.messages.isEmpty() && saveChat(session))
                ++stats.chats;
        }
    }

    // 3. World Info / Lorebooks
    const QDir stWorlds(root.filePath("worlds"));
    for (const auto &wf : stWorlds.entryInfoList({"*.json"}, QDir::Files)) {
        QJsonObject obj = readJsonObject(wf.absoluteFilePath());
        if (obj.isEmpty())
            continue;
        const QString id = slugify(wf.completeBaseName());
        obj["id"] = id;
        if (!obj.contains("name"))
            obj["name"] = wf.completeBaseName();
        if (writeJsonObject(lorebooksDir() + "/" + id + ".json", obj))
            ++stats.lorebooks;
    }

    // 4. Presets (OpenAI Settings)
    const QDir stPresets(root.filePath("OpenAI Settings"));
    for (const auto &pf : stPresets.entryInfoList({"*.json"}, QDir::Files)) {
        const QJsonObject raw = readJsonObject(pf.absoluteFilePath());
        if (raw.isEmpty())
            continue;
        QJsonObject preset;
        const QString id = "st-" + slugify(pf.completeBaseName());
        preset["id"] = id;
        preset["name"] = pf.completeBaseName();
        preset["temperature"] = raw.value("temperature").toDouble(0.8);
        preset["topP"] = raw.value("top_p").toDouble(0.95);
        preset["topK"] = raw.value("top_k").toInt(40);
        preset["minP"] = raw.value("min_p").toDouble(0.05);
        preset["repeatPenalty"] = raw.value("repetition_penalty").toDouble(1.1);
        preset["maxTokens"] = raw.value("openai_max_tokens").toInt(512);
        preset["contextLimit"] = raw.value("openai_max_context").toInt(8192);
        if (savePreset(preset))
            ++stats.presets;
    }

    return stats;
}

QString Storage::makeId(const QString &prefix) {
    const QString uid = QUuid::createUuid().toString(QUuid::Id128).left(12);
    return prefix.isEmpty() ? uid : prefix + "-" + uid;
}

QString Storage::slugify(const QString &name) {
    QString s = name.toLower().trimmed();
    s.replace(QRegularExpression("[^a-z0-9]+"), "-");
    s.remove(QRegularExpression("^-+|-+$"));
    return s;
}
