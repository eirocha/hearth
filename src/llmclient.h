#pragma once

#include <QJsonArray>
#include <QJsonObject>
#include <QNetworkAccessManager>
#include <QNetworkReply>
#include <QObject>
#include <QStringList>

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
    void fetchModels(const QString &provider, const QString &baseUrl, const QString &apiKey);
    void abort();

signals:
    void tokenReceived(const QString &delta);
    void completed(const QString &fullText);
    void failed(const QString &errorMessage);
    void modelsFetched(const QStringList &models);

private slots:
    void onReadyRead();
    void onFinished();

private:
    QString normalizeBaseUrl(const QString &provider, const QString &baseUrl) const;
    void parseSseLine(const QByteArray &line);
    void parseOllamaLine(const QByteArray &line);

    QNetworkAccessManager m_nam;
    QNetworkReply *m_reply = nullptr;
    QString m_activeProvider;
    QByteArray m_buffer;
    QString m_accumulated;
    bool m_aborted = false;
};
