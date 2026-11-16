#include "llmclient.h"

#include <QJsonDocument>
#include <QNetworkRequest>
#include <QUrl>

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

void LlmClient::streamChat(const LlmRequest &req) {
    if (m_reply)
        abort();

    m_activeProvider = req.provider.toLower();
    m_buffer.clear();
    m_accumulated.clear();
    m_aborted = false;

    const QString base = normalizeBaseUrl(m_activeProvider, req.baseUrl);
    QString endpoint;
    QJsonObject body;
    QNetworkRequest netReq;
    netReq.setHeader(QNetworkRequest::ContentTypeHeader, "application/json");

    const double temp = req.sampling.value("temperature").toDouble(0.8);
    const double topP = req.sampling.value("topP").toDouble(0.95);
    const int topK = req.sampling.value("topK").toInt(40);
    const double repeatPenalty = req.sampling.value("repeatPenalty").toDouble(1.1);
    const int maxTokens = req.sampling.value("maxTokens").toInt(512);

    if (m_activeProvider == "ollama") {
        endpoint = base + "/api/chat";
        QJsonArray msgs;
        if (!req.systemPrompt.trimmed().isEmpty()) {
            msgs.append(QJsonObject{{"role", "system"}, {"content", req.systemPrompt}});
        }
        for (const auto &m : req.messages)
            msgs.append(m);

        body["model"] = req.model;
        body["messages"] = msgs;
        body["stream"] = true;
        QJsonObject opts;
        opts["temperature"] = temp;
        opts["top_p"] = topP;
        opts["top_k"] = topK;
        opts["repeat_penalty"] = repeatPenalty;
        opts["num_predict"] = maxTokens;
        if (req.sampling.contains("contextLimit"))
            opts["num_ctx"] = req.sampling.value("contextLimit").toInt(8192);
        body["options"] = opts;
    } else if (m_activeProvider == "anthropic") {
        endpoint = base + "/v1/messages";
        netReq.setRawHeader("x-api-key", req.apiKey.toUtf8());
        netReq.setRawHeader("anthropic-version", "2023-06-01");
        body["model"] = req.model;
        body["max_tokens"] = maxTokens;
        body["temperature"] = temp;
        body["stream"] = true;
        if (!req.systemPrompt.trimmed().isEmpty())
            body["system"] = req.systemPrompt;
        QJsonArray msgs;
        for (const auto &v : req.messages) {
            const QJsonObject m = v.toObject();
            const QString role = m.value("role").toString() == "assistant" ? "assistant" : "user";
            msgs.append(QJsonObject{{"role", role}, {"content", m.value("content").toString()}});
        }
        body["messages"] = msgs;
    } else if (m_activeProvider == "gemini") {
        endpoint = QString("%1/v1beta/models/%2:streamGenerateContent?alt=sse&key=%3")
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
            contents.append(QJsonObject{
                {"role", role},
                {"parts", QJsonArray{QJsonObject{{"text", m.value("content").toString()}}}}
            });
        }
        body["contents"] = contents;
        body["generationConfig"] = QJsonObject{
            {"temperature", temp},
            {"topP", topP},
            {"topK", topK},
            {"maxOutputTokens", maxTokens}
        };
    } else {
        // OpenAI, llama.cpp, OpenRouter, or any OpenAI-compatible server.
        endpoint = base + (base.endsWith("/v1") ? "/chat/completions" : "/v1/chat/completions");
        if (!req.apiKey.isEmpty())
            netReq.setRawHeader("Authorization", "Bearer " + req.apiKey.toUtf8());
        QJsonArray msgs;
        if (!req.systemPrompt.trimmed().isEmpty())
            msgs.append(QJsonObject{{"role", "system"}, {"content", req.systemPrompt}});
        for (const auto &m : req.messages)
            msgs.append(m);

        body["model"] = req.model;
        body["messages"] = msgs;
        body["stream"] = true;
        body["temperature"] = temp;
        body["top_p"] = topP;
        body["max_tokens"] = maxTokens;
    }

    netReq.setUrl(QUrl(endpoint));
    m_reply = m_nam.post(netReq, QJsonDocument(body).toJson(QJsonDocument::Compact));
    connect(m_reply, &QNetworkReply::readyRead, this, &LlmClient::onReadyRead);
    connect(m_reply, &QNetworkReply::finished, this, &LlmClient::onFinished);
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

void LlmClient::parseOllamaLine(const QByteArray &line) {
    const QJsonObject obj = QJsonDocument::fromJson(line).object();
    const QString delta = obj.value("message").toObject().value("content").toString();
    if (!delta.isEmpty()) {
        m_accumulated += delta;
        emit tokenReceived(delta);
    }
}

void LlmClient::parseSseLine(const QByteArray &line) {
    if (!line.startsWith("data:"))
        return;
    const QByteArray payload = line.mid(5).trimmed();
    if (payload == "[DONE]")
        return;

    const QJsonObject obj = QJsonDocument::fromJson(payload).object();
    QString delta;
    if (m_activeProvider == "anthropic") {
        if (obj.value("type").toString() == "content_block_delta")
            delta = obj.value("delta").toObject().value("text").toString();
    } else if (m_activeProvider == "gemini") {
        const auto cands = obj.value("candidates").toArray();
        if (!cands.isEmpty()) {
            const auto parts = cands.first().toObject().value("content").toObject().value("parts").toArray();
            if (!parts.isEmpty())
                delta = parts.first().toObject().value("text").toString();
        }
    } else {
        const auto choices = obj.value("choices").toArray();
        if (!choices.isEmpty())
            delta = choices.first().toObject().value("delta").toObject().value("content").toString();
    }

    if (!delta.isEmpty()) {
        m_accumulated += delta;
        emit tokenReceived(delta);
    }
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

    if (m_aborted) {
        emit completed(m_accumulated);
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

    emit completed(m_accumulated);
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
