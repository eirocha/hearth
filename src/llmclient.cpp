#include "llmclient.h"

#include <QFile>
#include <QFileInfo>
#include <QJsonDocument>
#include <QNetworkRequest>
#include <QUrl>

namespace {
QByteArray readImageBase64(const QString &path, QString &mimeOut) {
    QFile f(path);
    if (path.isEmpty() || !f.open(QIODevice::ReadOnly))
        return {};
    const QString ext = QFileInfo(path).suffix().toLower();
    if (ext == "png") mimeOut = "image/png";
    else if (ext == "webp") mimeOut = "image/webp";
    else if (ext == "gif") mimeOut = "image/gif";
    else mimeOut = "image/jpeg";
    return f.readAll().toBase64();
}

QJsonObject parseLogitBias(const QString &raw) {
    QJsonObject obj;
    for (const QString &part : raw.split(',', Qt::SkipEmptyParts)) {
        const QStringList kv = part.split(':');
        if (kv.size() != 2)
            continue;
        bool ok = false;
        const double val = kv.at(1).trimmed().toDouble(&ok);
        if (ok && !kv.at(0).trimmed().isEmpty())
            obj[kv.at(0).trimmed()] = val;
    }
    return obj;
}

QString formatInstructPrompt(const QString &tmpl, const QString &sys, const QJsonArray &messages) {
    QString out;
    if (tmpl == "chatml") {
        if (!sys.trimmed().isEmpty())
            out += "<|im_start|>system\n" + sys + "<|im_end|>\n";
        for (const auto &v : messages) {
            const auto m = v.toObject();
            out += "<|im_start|>" + m.value("role").toString() + "\n" + m.value("content").toString() + "<|im_end|>\n";
        }
        out += "<|im_start|>assistant\n";
    } else if (tmpl == "llama3") {
        out += "<|begin_of_text|>";
        if (!sys.trimmed().isEmpty())
            out += "<|start_header_id|>system<|end_header_id|>\n\n" + sys + "<|eot_id|>";
        for (const auto &v : messages) {
            const auto m = v.toObject();
            out += "<|start_header_id|>" + m.value("role").toString() + "<|end_header_id|>\n\n" + m.value("content").toString() + "<|eot_id|>";
        }
        out += "<|start_header_id|>assistant<|end_header_id|>\n\n";
    } else if (tmpl == "gemma") {
        if (!sys.trimmed().isEmpty())
            out += "<start_of_turn>user\n" + sys + "<end_of_turn>\n";
        for (const auto &v : messages) {
            const auto m = v.toObject();
            const QString role = m.value("role").toString() == "assistant" ? "model" : "user";
            out += "<start_of_turn>" + role + "\n" + m.value("content").toString() + "<end_of_turn>\n";
        }
        out += "<start_of_turn>model\n";
    } else { // alpaca
        if (!sys.trimmed().isEmpty())
            out += sys + "\n\n";
        for (const auto &v : messages) {
            const auto m = v.toObject();
            const QString role = m.value("role").toString();
            out += (role == "assistant" ? "### Response:\n" : "### Instruction:\n") + m.value("content").toString() + "\n\n";
        }
        out += "### Response:\n";
    }
    return out;
}
} // namespace

LlmClient::LlmClient(QObject *parent) : QObject(parent) {}

QString LlmClient::normalizeBaseUrl(const QString &provider, const QString &baseUrl) const {
    QString u = baseUrl.trimmed();
    if (u.isEmpty()) {
        if (provider == "ollama") u = "http://127.0.0.1:11434";
        else if (provider == "llamacpp") u = "http://127.0.0.1:8080";
        else if (provider == "openrouter") u = "https://openrouter.ai/api";
        else if (provider == "anthropic") u = "https://api.anthropic.com";
        else if (provider == "gemini") u = "https://generativelanguage.googleapis.com";
        else u = "https://api.openai.com";
    }
    while (u.endsWith('/'))
        u.chop(1);
    return u;
}

void LlmClient::abort() {
    if (m_reply) {
        m_aborted = true;
        m_reply->abort();
    }
}

void LlmClient::prepareRequest(const LlmRequest &req, bool stream, QNetworkRequest &netReq, QJsonObject &body) const {
    const QString provider = req.provider.toLower();
    const QString base = normalizeBaseUrl(provider, req.baseUrl);
    QString endpoint;
    netReq.setHeader(QNetworkRequest::ContentTypeHeader, "application/json");

    const double temp = req.sampling.value("temperature").toDouble(0.8);
    const double topP = req.sampling.value("topP").toDouble(0.95);
    const int topK = req.sampling.value("topK").toInt(40);
    const double repeatPenalty = req.sampling.value("repeatPenalty").toDouble(1.1);
    const int maxTokens = req.sampling.value("maxTokens").toInt(4096);
    const bool enableThinking = req.sampling.value("enableThinking").toBool(true);
    const QJsonArray stops = req.sampling.value("stopSequences").toArray();
    const QString instruct = req.sampling.value("instructTemplate").toString("none").toLower();
    const QJsonObject logitBias = parseLogitBias(req.sampling.value("logitBias").toString());

    if (provider == "ollama") {
        if (instruct != "none" && !instruct.isEmpty()) {
            endpoint = base + "/api/generate";
            body["model"] = req.model;
            body["prompt"] = formatInstructPrompt(instruct, req.systemPrompt, req.messages);
            body["raw"] = true;
            body["stream"] = stream;
        } else {
            endpoint = base + "/api/chat";
            QJsonArray msgs;
            if (!req.systemPrompt.trimmed().isEmpty())
                msgs.append(QJsonObject{{"role", "system"}, {"content", req.systemPrompt}});
            for (const auto &v : req.messages) {
                QJsonObject m = v.toObject();
                const QString imgPath = m.take("imagePath").toString();
                QString mime;
                const QByteArray b64 = readImageBase64(imgPath, mime);
                if (!b64.isEmpty())
                    m["images"] = QJsonArray{QString::fromLatin1(b64)};
                msgs.append(m);
            }
            body["model"] = req.model;
            body["messages"] = msgs;
            body["stream"] = stream;
        }
        if (!enableThinking)
            body["think"] = false;
        QJsonObject opts;
        opts["temperature"] = temp;
        opts["top_p"] = topP;
        opts["top_k"] = topK;
        opts["repeat_penalty"] = repeatPenalty;
        opts["num_predict"] = maxTokens;
        if (req.sampling.contains("contextLimit"))
            opts["num_ctx"] = req.sampling.value("contextLimit").toInt(8192);
        if (!stops.isEmpty())
            opts["stop"] = stops;
        body["options"] = opts;
    } else if (provider == "anthropic") {
        endpoint = base + "/v1/messages";
        netReq.setRawHeader("x-api-key", req.apiKey.toUtf8());
        netReq.setRawHeader("anthropic-version", "2023-06-01");
        body["model"] = req.model;
        body["max_tokens"] = maxTokens;
        body["temperature"] = temp;
        body["stream"] = stream;
        if (!req.systemPrompt.trimmed().isEmpty())
            body["system"] = req.systemPrompt;
        if (!stops.isEmpty())
            body["stop_sequences"] = stops;
        QJsonArray msgs;
        for (const auto &v : req.messages) {
            const QJsonObject m = v.toObject();
            const QString role = m.value("role").toString() == "assistant" ? "assistant" : "user";
            const QString txt = m.value("content").toString();
            QString mime;
            const QByteArray b64 = readImageBase64(m.value("imagePath").toString(), mime);
            if (!b64.isEmpty()) {
                msgs.append(QJsonObject{
                    {"role", role},
                    {"content", QJsonArray{
                        QJsonObject{{"type", "image"}, {"source", QJsonObject{{"type", "base64"}, {"media_type", mime}, {"data", QString::fromLatin1(b64)}}}},
                        QJsonObject{{"type", "text"}, {"text", txt}}
                    }}
                });
            } else {
                msgs.append(QJsonObject{{"role", role}, {"content", txt}});
            }
        }
        body["messages"] = msgs;
    } else if (provider == "gemini") {
        endpoint = stream
                       ? QString("%1/v1beta/models/%2:streamGenerateContent?alt=sse&key=%3")
                             .arg(base, req.model, req.apiKey)
                       : QString("%1/v1beta/models/%2:generateContent?key=%3")
                             .arg(base, req.model, req.apiKey);
        if (!req.systemPrompt.trimmed().isEmpty()) {
            body["systemInstruction"] = QJsonObject{
                {"parts", QJsonArray{QJsonObject{{"text", req.systemPrompt}}}}
            };
        }
        QJsonArray contents;
        for (const auto &v : req.messages) {
            const QJsonObject m = v.toObject();
            const QString role = m.value("role").toString() == "assistant" ? "model" : "user";
            QJsonArray parts{QJsonObject{{"text", m.value("content").toString()}}};
            QString mime;
            const QByteArray b64 = readImageBase64(m.value("imagePath").toString(), mime);
            if (!b64.isEmpty())
                parts.append(QJsonObject{{"inline_data", QJsonObject{{"mime_type", mime}, {"data", QString::fromLatin1(b64)}}}});
            contents.append(QJsonObject{{"role", role}, {"parts", parts}});
        }
        body["contents"] = contents;
        QJsonObject genCfg{
            {"temperature", temp},
            {"topP", topP},
            {"topK", topK},
            {"maxOutputTokens", maxTokens}
        };
        if (!stops.isEmpty())
            genCfg["stopSequences"] = stops;
        body["generationConfig"] = genCfg;
    } else {
        const bool useInstruct = (instruct != "none" && !instruct.isEmpty());
        endpoint = base + (base.endsWith("/v1") ? "" : "/v1") + (useInstruct ? "/completions" : "/chat/completions");
        if (!req.apiKey.isEmpty())
            netReq.setRawHeader("Authorization", "Bearer " + req.apiKey.toUtf8());
        if (useInstruct) {
            body["prompt"] = formatInstructPrompt(instruct, req.systemPrompt, req.messages);
        } else {
            QJsonArray msgs;
            if (!req.systemPrompt.trimmed().isEmpty())
                msgs.append(QJsonObject{{"role", "system"}, {"content", req.systemPrompt}});
            for (const auto &v : req.messages) {
                QJsonObject m = v.toObject();
                const QString imgPath = m.take("imagePath").toString();
                QString mime;
                const QByteArray b64 = readImageBase64(imgPath, mime);
                if (!b64.isEmpty()) {
                    m["content"] = QJsonArray{
                        QJsonObject{{"type", "text"}, {"text", m.value("content").toString()}},
                        QJsonObject{{"type", "image_url"}, {"image_url", QJsonObject{{"url", QString("data:%1;base64,%2").arg(mime, QString::fromLatin1(b64))}}}}
                    };
                }
                msgs.append(m);
            }
            body["messages"] = msgs;
        }

        body["model"] = req.model;
        body["stream"] = stream;
        body["temperature"] = temp;
        body["top_p"] = topP;
        body["max_tokens"] = maxTokens;
        if (!stops.isEmpty())
            body["stop"] = stops;
        if (!logitBias.isEmpty())
            body["logit_bias"] = logitBias;
        if (req.sampling.contains("presencePenalty"))
            body["presence_penalty"] = req.sampling.value("presencePenalty").toDouble();
        if (req.sampling.contains("frequencyPenalty"))
            body["frequency_penalty"] = req.sampling.value("frequencyPenalty").toDouble();
        if (provider == "llamacpp") {
            body["top_k"] = topK;
            body["repeat_penalty"] = repeatPenalty;
            if (req.sampling.contains("minP"))
                body["min_p"] = req.sampling.value("minP").toDouble(0.05);
            if (!enableThinking)
                body["chat_template_kwargs"] = QJsonObject{{"enable_thinking", false}};
        }
    }

    netReq.setUrl(QUrl(endpoint));
}

void LlmClient::streamChat(const LlmRequest &req) {
    if (m_reply)
        abort();

    m_activeProvider = req.provider.toLower();
    m_buffer.clear();
    m_accumulated.clear();
    m_accumulatedReasoning.clear();
    m_pendingTag.clear();
    m_inThinkTag = false;
    m_aborted = false;

    QNetworkRequest netReq;
    QJsonObject body;
    prepareRequest(req, true, netReq, body);
    m_reply = m_nam.post(netReq, QJsonDocument(body).toJson(QJsonDocument::Compact));
    connect(m_reply, &QNetworkReply::readyRead, this, &LlmClient::onReadyRead);
    connect(m_reply, &QNetworkReply::finished, this, &LlmClient::onFinished);
}

void LlmClient::oneShotChat(const LlmRequest &req, std::function<void(const QString &text, const QString &err)> cb) {
    const QString provider = req.provider.toLower();
    QNetworkRequest netReq;
    QJsonObject body;
    prepareRequest(req, false, netReq, body);
    QNetworkReply *reply = m_nam.post(netReq, QJsonDocument(body).toJson(QJsonDocument::Compact));
    connect(reply, &QNetworkReply::finished, this, [reply, provider, cb]() {
        reply->deleteLater();
        if (reply->error() != QNetworkReply::NoError) {
            cb({}, reply->errorString() + ": " + QString::fromUtf8(reply->readAll().left(240)));
            return;
        }
        const QJsonObject obj = QJsonDocument::fromJson(reply->readAll()).object();
        QString text;
        if (provider == "ollama") {
            text = obj.value("message").toObject().value("content").toString();
        } else if (provider == "anthropic") {
            for (const auto &v : obj.value("content").toArray()) {
                if (v.toObject().value("type").toString() == "text")
                    text += v.toObject().value("text").toString();
            }
        } else if (provider == "gemini") {
            const auto cands = obj.value("candidates").toArray();
            if (!cands.isEmpty()) {
                for (const auto &v : cands.first().toObject().value("content").toObject().value("parts").toArray()) {
                    if (!v.toObject().value("thought").toBool())
                        text += v.toObject().value("text").toString();
                }
            }
        } else {
            const auto choices = obj.value("choices").toArray();
            if (!choices.isEmpty())
                text = choices.first().toObject().value("message").toObject().value("content").toString();
        }
        cb(text.trimmed(), {});
    });
}

void LlmClient::onReadyRead() {
    if (!m_reply)
        return;
    m_buffer.append(m_reply->readAll());
    while (true) {
        const int nl = m_buffer.indexOf('\n');
        if (nl < 0)
            break;
        const QByteArray line = m_buffer.left(nl).trimmed();
        m_buffer.remove(0, nl + 1);
        if (line.isEmpty())
            continue;
        if (m_activeProvider == "ollama")
            parseOllamaLine(line);
        else
            parseSseLine(line);
    }
}

void LlmClient::emitReasoningDelta(const QString &delta) {
    if (delta.isEmpty())
        return;
    m_accumulatedReasoning += delta;
    emit reasoningReceived(delta);
}

void LlmClient::emitContentDelta(const QString &rawDelta) {
    if (rawDelta.isEmpty())
        return;
    m_pendingTag += rawDelta;

    while (!m_pendingTag.isEmpty()) {
        const QString tag = m_inThinkTag ? QStringLiteral("</think>") : QStringLiteral("<think>");
        const int idx = m_pendingTag.indexOf(tag);
        if (idx >= 0) {
            const QString head = m_pendingTag.left(idx);
            if (!head.isEmpty()) {
                if (m_inThinkTag)
                    emitReasoningDelta(head);
                else {
                    m_accumulated += head;
                    emit tokenReceived(head);
                }
            }
            m_pendingTag.remove(0, idx + tag.size());
            m_inThinkTag = !m_inThinkTag;
            continue;
        }

        // Keep any trailing partial prefix of `tag` for the next chunk.
        int keep = 0;
        const int maxCheck = qMin(m_pendingTag.size(), tag.size() - 1);
        for (int len = maxCheck; len >= 1; --len) {
            if (tag.startsWith(m_pendingTag.right(len))) {
                keep = len;
                break;
            }
        }
        const QString ready = m_pendingTag.left(m_pendingTag.size() - keep);
        m_pendingTag = m_pendingTag.right(keep);
        if (!ready.isEmpty()) {
            if (m_inThinkTag)
                emitReasoningDelta(ready);
            else {
                m_accumulated += ready;
                emit tokenReceived(ready);
            }
        }
        break;
    }
}

void LlmClient::flushTagBuffer() {
    if (m_pendingTag.isEmpty())
        return;
    if (m_inThinkTag)
        emitReasoningDelta(m_pendingTag);
    else {
        m_accumulated += m_pendingTag;
        emit tokenReceived(m_pendingTag);
    }
    m_pendingTag.clear();
}

void LlmClient::parseOllamaLine(const QByteArray &line) {
    const QJsonObject root = QJsonDocument::fromJson(line).object();
    const QJsonObject msg = root.value("message").toObject();
    emitReasoningDelta(msg.value("thinking").toString());
    QString content = msg.value("content").toString();
    if (content.isEmpty())
        content = root.value("response").toString();
    emitContentDelta(content);
}

void LlmClient::parseSseLine(const QByteArray &line) {
    if (!line.startsWith("data:"))
        return;
    const QByteArray payload = line.mid(5).trimmed();
    if (payload == "[DONE]")
        return;

    const QJsonObject obj = QJsonDocument::fromJson(payload).object();
    QString delta;
    QString reasoning;
    if (m_activeProvider == "anthropic") {
        if (obj.value("type").toString() == "content_block_delta") {
            const QJsonObject d = obj.value("delta").toObject();
            if (d.value("type").toString() == "thinking_delta")
                reasoning = d.value("thinking").toString();
            else
                delta = d.value("text").toString();
        }
    } else if (m_activeProvider == "gemini") {
        const auto cands = obj.value("candidates").toArray();
        if (!cands.isEmpty()) {
            const auto parts = cands.first().toObject().value("content").toObject().value("parts").toArray();
            for (const auto &v : parts) {
                const QJsonObject p = v.toObject();
                if (p.value("thought").toBool())
                    reasoning += p.value("text").toString();
                else
                    delta += p.value("text").toString();
            }
        }
    } else {
        const auto choices = obj.value("choices").toArray();
        if (!choices.isEmpty()) {
            const QJsonObject c = choices.first().toObject();
            const QJsonObject d = c.value("delta").toObject();
            reasoning = d.value("reasoning_content").toString();
            if (reasoning.isEmpty())
                reasoning = d.value("reasoning").toString();
            delta = d.value("content").toString();
            if (delta.isEmpty())
                delta = c.value("text").toString();
        }
    }

    emitReasoningDelta(reasoning);
    emitContentDelta(delta);
}

void LlmClient::onFinished() {
    if (!m_reply)
        return;
    QNetworkReply *reply = m_reply;
    m_reply = nullptr;
    reply->deleteLater();

    // Flush any remaining partial buffer line.
    if (!m_buffer.trimmed().isEmpty()) {
        if (m_activeProvider == "ollama")
            parseOllamaLine(m_buffer.trimmed());
        else
            parseSseLine(m_buffer.trimmed());
        m_buffer.clear();
    }
    flushTagBuffer();

    if (m_aborted) {
        emit completed(m_accumulated, m_accumulatedReasoning);
        return;
    }

    if (reply->error() != QNetworkReply::NoError) {
        const QByteArray rawErr = reply->readAll();
        QString msg = reply->errorString();
        if (!rawErr.isEmpty())
            msg += ": " + QString::fromUtf8(rawErr.left(240));
        emit failed(msg);
        return;
    }

    emit completed(m_accumulated, m_accumulatedReasoning);
}

void LlmClient::fetchModels(const QString &provider, const QString &baseUrl, const QString &apiKey) {
    const QString p = provider.toLower();
    const QString base = normalizeBaseUrl(p, baseUrl);
    QNetworkRequest req;
    if (p == "ollama") {
        req.setUrl(QUrl(base + "/api/tags"));
    } else if (p == "gemini") {
        req.setUrl(QUrl(base + "/v1beta/models?key=" + apiKey));
    } else if (p == "anthropic") {
        emit modelsFetched({"claude-sonnet-4-20250514", "claude-3-7-sonnet-latest", "claude-3-5-haiku-latest"});
        return;
    } else {
        req.setUrl(QUrl(base + (base.endsWith("/v1") ? "/models" : "/v1/models")));
        if (!apiKey.isEmpty())
            req.setRawHeader("Authorization", "Bearer " + apiKey.toUtf8());
    }

    QNetworkReply *reply = m_nam.get(req);
    connect(reply, &QNetworkReply::finished, this, [this, reply, p]() {
        reply->deleteLater();
        QStringList models;
        if (reply->error() == QNetworkReply::NoError) {
            const QJsonObject obj = QJsonDocument::fromJson(reply->readAll()).object();
            if (p == "ollama") {
                for (const auto &v : obj.value("models").toArray())
                    models.append(v.toObject().value("name").toString());
            } else if (p == "gemini") {
                for (const auto &v : obj.value("models").toArray()) {
                    QString name = v.toObject().value("name").toString();
                    name.remove("models/");
                    models.append(name);
                }
            } else {
                for (const auto &v : obj.value("data").toArray())
                    models.append(v.toObject().value("id").toString());
            }
        }
        emit modelsFetched(models);
    });
}
