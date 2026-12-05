#pragma once

#include <QJsonArray>
#include <QJsonObject>
#include <QNetworkAccessManager>
#include <QNetworkReply>
#include <QObject>
#include <QStringList>
#include <functional>

struct LlmRequest {
    QString provider; // "ollama", "openai", "llamacpp", "openrouter", "anthropic", "gemini"
    QString baseUrl;
    QString apiKey;
    QString model;
    QString systemPrompt;
    QJsonArray messages; // [{role, content}]
    QJsonObject sampling; // temperature, topP, topK, minP, repeatPenalty, maxTokens, stopSequences
};

class LlmClient : public QObject {
    Q_OBJECT
public:
    explicit LlmClient(QObject *parent = nullptr);

    bool isStreaming() const { return m_reply != nullptr; }
    void streamChat(const LlmRequest &req);
    void oneShotChat(const LlmRequest &req, std::function<void(const QString &text, const QString &err)> cb);
    void fetchModels(const QString &provider, const QString &baseUrl, const QString &apiKey);
    void abort();

signals:
    void tokenReceived(const QString &delta);
    void reasoningReceived(const QString &delta);
    void completed(const QString &fullText, const QString &fullReasoning);
    void failed(const QString &errorMessage);
    void modelsFetched(const QStringList &models);

private slots:
    void onReadyRead();
    void onFinished();

private:
    QString normalizeBaseUrl(const QString &provider, const QString &baseUrl) const;
    void prepareRequest(const LlmRequest &req, bool stream, QNetworkRequest &netReq, QJsonObject &body) const;
    void parseSseLine(const QByteArray &line);
    void parseOllamaLine(const QByteArray &line);
    void emitContentDelta(const QString &delta);
    void emitReasoningDelta(const QString &delta);
    void flushTagBuffer();

    QNetworkAccessManager m_nam;
    QNetworkReply *m_reply = nullptr;
    QString m_activeProvider;
    QByteArray m_buffer;
    QString m_accumulated;
    QString m_accumulatedReasoning;
    QString m_pendingTag;
    bool m_inThinkTag = false;
    bool m_aborted = false;
};
