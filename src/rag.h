#pragma once

#include <QList>
#include <QNetworkAccessManager>
#include <QObject>
#include <QString>
#include <QVector>
#include <functional>

struct MemoryChunk {
    QString id;
    QString text;
    QString source;
    QVector<float> embedding;
};

class RagEngine : public QObject {
    Q_OBJECT
public:
    explicit RagEngine(const QString &vectorsDir, QObject *parent = nullptr);

    void indexText(const QString &ownerId,
                   const QString &chunkId,
                   const QString &text,
                   const QString &source,
                   const QString &provider = {},
                   const QString &baseUrl = {},
                   const QString &apiKey = {},
                   const QString &embeddingModel = {});

    int indexDocument(const QString &ownerId,
                      const QString &filePath,
                      const QString &provider = {},
                      const QString &baseUrl = {},
                      const QString &apiKey = {},
                      const QString &embeddingModel = {});

    QStringList queryLocal(const QString &ownerId,
                           const QString &queryText,
                           int topK = 4,
                           const QString &excludeSource = {}) const;
    void query(const QString &ownerId,
               const QString &queryText,
               int topK,
               const QString &excludeSource,
               const QString &provider,
               const QString &baseUrl,
               const QString &apiKey,
               const QString &embeddingModel,
               std::function<void(QStringList)> cb);
    int chunkCount(const QString &ownerId) const;
    void removeChunk(const QString &ownerId, const QString &chunkId);
    void removeBySource(const QString &ownerId, const QString &source);
    int reindexOwner(const QString &ownerId,
                     const QString &provider = {},
                     const QString &baseUrl = {},
                     const QString &apiKey = {},
                     const QString &embeddingModel = {});
    void purgeOwner(const QString &ownerId) const;

    static QStringList chunkText(const QString &text, int chunkSize = 600, int overlap = 100);
    static QVector<float> localHashEmbedding(const QString &text, int dims = 256);
    static float cosineSimilarity(const QVector<float> &a, const QVector<float> &b);

private:
    QList<MemoryChunk> loadChunks(const QString &ownerId) const;
    void saveChunks(const QString &ownerId, const QList<MemoryChunk> &chunks) const;
    void fetchRemoteEmbedding(const QString &provider,
                              const QString &baseUrl,
                              const QString &apiKey,
                              const QString &model,
                              const QString &text,
                              std::function<void(QVector<float>)> cb);

    QString m_dir;
    QNetworkAccessManager m_nam;
};
