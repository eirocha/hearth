#include "rag.h"
#include "storage.h"

#include <QDir>
#include <QFile>
#include <QJsonArray>
#include <QJsonDocument>
#include <QJsonObject>
#include <QNetworkReply>
#include <QNetworkRequest>
#include <QRegularExpression>
#include <algorithm>
#include <cmath>

RagEngine::RagEngine(const QString &vectorsDir, QObject *parent)
    : QObject(parent), m_dir(vectorsDir) {
    QDir().mkpath(m_dir);
}

QVector<float> RagEngine::localHashEmbedding(const QString &text, int dims) {
    QVector<float> vec(dims, 0.0f);
    const QString lower = text.toLower();
    const QStringList words = lower.split(QRegularExpression("[^\\p{L}\\p{N}]+"), Qt::SkipEmptyParts);
    for (const auto &w : words) {
        if (w.size() < 2)
            continue;
        const uint h = qHash(w);
        vec[h % dims] += 1.0f;
        // Character trigrams for morphological robustness across languages.
        for (int i = 0; i + 3 <= w.size(); ++i) {
            const uint th = qHash(w.mid(i, 3));
            vec[th % dims] += 0.35f;
        }
    }
    float norm = 0.0f;
    for (float v : vec)
        norm += v * v;
    norm = std::sqrt(norm);
    if (norm > 0.0f) {
        for (float &v : vec)
            v /= norm;
    }
    return vec;
}

float RagEngine::cosineSimilarity(const QVector<float> &a, const QVector<float> &b) {
    if (a.isEmpty() || a.size() != b.size())
        return 0.0f;
    float dot = 0.0f, na = 0.0f, nb = 0.0f;
    for (int i = 0; i < a.size(); ++i) {
        dot += a[i] * b[i];
        na += a[i] * a[i];
        nb += b[i] * b[i];
    }
    const float denom = std::sqrt(na) * std::sqrt(nb);
    return denom > 0.0f ? (dot / denom) : 0.0f;
}

QList<MemoryChunk> RagEngine::loadChunks(const QString &ownerId) const {
    QList<MemoryChunk> out;
    const QJsonObject obj = Storage::readJsonObject(m_dir + "/" + ownerId + ".json");
    for (const auto &v : obj.value("chunks").toArray()) {
        const QJsonObject co = v.toObject();
        MemoryChunk mc;
        mc.id = co.value("id").toString();
        mc.text = co.value("text").toString();
        mc.source = co.value("source").toString();
        for (const auto &ev : co.value("embedding").toArray())
            mc.embedding.append(static_cast<float>(ev.toDouble()));
        if (!mc.text.isEmpty())
            out.append(mc);
    }
    return out;
}

void RagEngine::saveChunks(const QString &ownerId, const QList<MemoryChunk> &chunks) const {
    QJsonArray arr;
    for (const auto &mc : chunks) {
        QJsonObject co;
        co["id"] = mc.id;
        co["text"] = mc.text;
        co["source"] = mc.source;
        QJsonArray earr;
        for (float f : mc.embedding)
            earr.append(static_cast<double>(f));
        co["embedding"] = earr;
        arr.append(co);
    }
    QJsonObject root;
    root["ownerId"] = ownerId;
    root["chunks"] = arr;
    Storage::writeJsonObject(m_dir + "/" + ownerId + ".json", root);
}

void RagEngine::indexText(const QString &ownerId,
                          const QString &chunkId,
                          const QString &text,
                          const QString &source,
                          const QString &provider,
                          const QString &baseUrl,
                          const QString &apiKey,
                          const QString &embeddingModel) {
    if (ownerId.isEmpty() || text.trimmed().size() < 12)
        return;

    auto upsert = [this, ownerId, chunkId, text, source](const QVector<float> &vec) {
        QList<MemoryChunk> chunks = loadChunks(ownerId);
        bool updated = false;
        for (auto &c : chunks) {
            if (c.id == chunkId) {
                c.text = text;
                c.source = source;
                c.embedding = vec;
                updated = true;
                break;
            }
        }
        if (!updated)
            chunks.append({chunkId, text, source, vec});
        // Keep bounded to 500 chunks per character so queries stay instant.
        if (chunks.size() > 500)
            chunks = chunks.mid(chunks.size() - 500);
        saveChunks(ownerId, chunks);
    };

    if (!embeddingModel.isEmpty() && !baseUrl.isEmpty()) {
        fetchRemoteEmbedding(provider, baseUrl, apiKey, embeddingModel, text,
                             [upsert, text](QVector<float> remote) {
                                 upsert(remote.isEmpty() ? localHashEmbedding(text) : remote);
                             });
    } else {
        upsert(localHashEmbedding(text));
    }
}

QStringList RagEngine::queryLocal(const QString &ownerId, const QString &queryText, int topK) const {
    const QList<MemoryChunk> chunks = loadChunks(ownerId);
    if (chunks.isEmpty() || queryText.trimmed().isEmpty())
        return {};

    const QVector<float> qLocal = localHashEmbedding(queryText);
    struct Scored {
        QString text;
        float score;
    };
    QList<Scored> scored;
    for (const auto &c : chunks) {
        // If stored embedding is local 256-dim, compare directly; otherwise re-embed locally for fast sync query.
        const QVector<float> &cVec = (c.embedding.size() == qLocal.size())
                                         ? c.embedding
                                         : localHashEmbedding(c.text);
        const float sim = cosineSimilarity(qLocal, cVec);
        if (sim > 0.12f)
            scored.append({c.text, sim});
    }
    std::sort(scored.begin(), scored.end(), [](const Scored &a, const Scored &b) {
        return a.score > b.score;
    });

    QStringList out;
    for (int i = 0; i < qMin(topK, scored.size()); ++i)
        out.append(scored.at(i).text);
    return out;
}

int RagEngine::chunkCount(const QString &ownerId) const {
    return loadChunks(ownerId).size();
}

void RagEngine::purgeOwner(const QString &ownerId) const {
    QFile::remove(m_dir + "/" + ownerId + ".json");
}

void RagEngine::fetchRemoteEmbedding(const QString &provider,
                                     const QString &baseUrl,
                                     const QString &apiKey,
                                     const QString &model,
                                     const QString &text,
                                     std::function<void(QVector<float>)> cb) {
    QString url = baseUrl;
    while (url.endsWith('/'))
        url.chop(1);

    QJsonObject payload;
    payload["model"] = model;
    if (provider == "ollama") {
        url += "/api/embed";
        payload["input"] = text;
    } else {
        url += "/v1/embeddings";
        payload["input"] = text;
    }

    QNetworkRequest req{QUrl(url)};
    req.setHeader(QNetworkRequest::ContentTypeHeader, "application/json");
    if (!apiKey.isEmpty())
        req.setRawHeader("Authorization", "Bearer " + apiKey.toUtf8());

    QNetworkReply *reply = m_nam.post(req, QJsonDocument(payload).toJson(QJsonDocument::Compact));
    connect(reply, &QNetworkReply::finished, this, [reply, cb]() {
        reply->deleteLater();
        QVector<float> vec;
        if (reply->error() == QNetworkReply::NoError) {
            const QJsonObject obj = QJsonDocument::fromJson(reply->readAll()).object();
            QJsonArray arr;
            if (obj.contains("embeddings"))
                arr = obj.value("embeddings").toArray().first().toArray();
            else if (obj.contains("data"))
                arr = obj.value("data").toArray().first().toObject().value("embedding").toArray();
            for (const auto &v : arr)
                vec.append(static_cast<float>(v.toDouble()));
        }
        if (cb)
            cb(vec);
    });
}
