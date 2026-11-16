#include "mediabridge.h"
#include "storage.h"

#include <QDir>
#include <QFile>
#include <QHttpMultiPart>
#include <QJsonArray>
#include <QJsonDocument>
#include <QJsonObject>
#include <QNetworkReply>
#include <QNetworkRequest>
#include <QRandomGenerator>
#include <QStandardPaths>
#include <QTimer>
#include <QUrl>

MediaBridge::MediaBridge(const QString &mediaDir, QObject *parent)
    : QObject(parent), m_mediaDir(mediaDir) {
    QDir().mkpath(m_mediaDir);
    m_player.setAudioOutput(&m_audioOut);
    m_audioOut.setVolume(1.0);

    connect(&m_player, &QMediaPlayer::playbackStateChanged, this, [this](QMediaPlayer::PlaybackState st) {
        const bool active = (st == QMediaPlayer::PlayingState);
        if (m_speaking != active) {
            m_speaking = active;
            emit stateChanged();
        }
    });

    connect(&m_ttsProcess, &QProcess::finished, this, [this](int, QProcess::ExitStatus) {
        if (m_speaking) {
            m_speaking = false;
            emit stateChanged();
        }
    });
}

MediaBridge::~MediaBridge() {
    stopSpeaking();
    if (m_recProcess.state() != QProcess::NotRunning) {
        m_recProcess.kill();
        m_recProcess.waitForFinished(1000);
    }
}

void MediaBridge::stopSpeaking() {
    m_player.stop();
    if (m_ttsProcess.state() != QProcess::NotRunning)
        m_ttsProcess.kill();
    if (m_speaking) {
        m_speaking = false;
        emit stateChanged();
    }
}

void MediaBridge::speak(const QString &text, const QString &provider, const QString &url,
                        const QString &apiKey, const QString &voice) {
    stopSpeaking();
    const QString clean = text.trimmed();
    if (clean.isEmpty())
        return;

    if (provider == "openai" && !url.isEmpty()) {
        QJsonObject body;
        body["model"] = "tts-1";
        body["input"] = clean;
        body["voice"] = voice.isEmpty() ? "alloy" : voice;

        QNetworkRequest req{QUrl(url)};
        req.setHeader(QNetworkRequest::ContentTypeHeader, "application/json");
        if (!apiKey.isEmpty())
            req.setRawHeader("Authorization", "Bearer " + apiKey.toUtf8());

        m_speaking = true;
        emit stateChanged();
        QNetworkReply *reply = m_nam.post(req, QJsonDocument(body).toJson(QJsonDocument::Compact));
        connect(reply, &QNetworkReply::finished, this, [this, reply]() {
            reply->deleteLater();
            if (reply->error() != QNetworkReply::NoError) {
                m_speaking = false;
                emit stateChanged();
                emit mediaError(tr("TTS failed: %1").arg(reply->errorString()));
                return;
            }
            const QString outPath = m_mediaDir + "/tts_" + Storage::makeId() + ".mp3";
            if (Storage::writeAtomic(outPath, reply->readAll())) {
                m_player.setSource(QUrl::fromLocalFile(outPath));
                m_player.play();
            } else {
                m_speaking = false;
                emit stateChanged();
            }
        });
        return;
    }

    // Local TTS fallback: espeak-ng or spd-say
    QString exe = QStandardPaths::findExecutable("espeak-ng");
    QStringList args;
    if (!exe.isEmpty()) {
        args = {clean};
    } else {
        exe = QStandardPaths::findExecutable("spd-say");
        if (!exe.isEmpty())
            args = {"-w", clean};
    }
    if (exe.isEmpty()) {
        emit mediaError(tr("No local TTS found (install espeak-ng or configure an OpenAI TTS endpoint)."));
        return;
    }
    m_speaking = true;
    emit stateChanged();
    m_ttsProcess.start(exe, args);
}

void MediaBridge::toggleRecording(const QString &sttProvider, const QString &sttUrl, const QString &apiKey) {
    if (m_recording) {
        m_recording = false;
        emit stateChanged();
        if (m_recProcess.state() != QProcess::NotRunning) {
            m_recProcess.terminate();
            m_recProcess.waitForFinished(2000);
        }
        transcribeAudioFile(m_pendingWav, m_pendingSttProvider, m_pendingSttUrl, m_pendingSttKey);
        return;
    }

    const QString ffmpeg = QStandardPaths::findExecutable("ffmpeg");
    if (ffmpeg.isEmpty()) {
        emit mediaError(tr("ffmpeg is required for voice recording."));
        return;
    }

    m_pendingWav = m_mediaDir + "/rec_" + Storage::makeId() + ".wav";
    m_pendingSttProvider = sttProvider;
    m_pendingSttUrl = sttUrl;
    m_pendingSttKey = apiKey;
    m_recording = true;
    emit stateChanged();

    m_recProcess.start(ffmpeg, {"-y", "-f", "pulse", "-i", "default", "-ar", "16000", "-ac", "1", m_pendingWav});
}

void MediaBridge::transcribeAudioFile(const QString &wavPath, const QString &provider,
                                      const QString &url, const QString &apiKey) {
    if (!QFile::exists(wavPath))
        return;

    if (provider == "openai" && !url.isEmpty()) {
        auto *multi = new QHttpMultiPart(QHttpMultiPart::FormDataType);
        QHttpPart modelPart;
        modelPart.setHeader(QNetworkRequest::ContentDispositionHeader, "form-data; name=\"model\"");
        modelPart.setBody("whisper-1");
        multi->append(modelPart);

        auto *file = new QFile(wavPath, multi);
        if (file->open(QIODevice::ReadOnly)) {
            QHttpPart filePart;
            filePart.setHeader(QNetworkRequest::ContentDispositionHeader,
                               "form-data; name=\"file\"; filename=\"audio.wav\"");
            filePart.setHeader(QNetworkRequest::ContentTypeHeader, "audio/wav");
            filePart.setBodyDevice(file);
            multi->append(filePart);
        }

        QNetworkRequest req{QUrl(url)};
        if (!apiKey.isEmpty())
            req.setRawHeader("Authorization", "Bearer " + apiKey.toUtf8());

        QNetworkReply *reply = m_nam.post(req, multi);
        multi->setParent(reply);
        connect(reply, &QNetworkReply::finished, this, [this, reply]() {
            reply->deleteLater();
            if (reply->error() != QNetworkReply::NoError) {
                emit mediaError(tr("STT failed: %1").arg(reply->errorString()));
                return;
            }
            const QString text = QJsonDocument::fromJson(reply->readAll()).object().value("text").toString().trimmed();
            if (!text.isEmpty())
                emit transcriptionReady(text);
        });
        return;
    }

    const QString whisper = QStandardPaths::findExecutable("whisper-cli");
    if (whisper.isEmpty()) {
        emit mediaError(tr("No local whisper-cli found and no STT endpoint configured."));
        return;
    }
    auto *proc = new QProcess(this);
    connect(proc, &QProcess::finished, this, [this, proc](int code, QProcess::ExitStatus) {
        proc->deleteLater();
        if (code == 0) {
            const QString text = QString::fromUtf8(proc->readAllStandardOutput()).trimmed();
            if (!text.isEmpty())
                emit transcriptionReady(text);
        }
    });
    proc->start(whisper, {"-nt", "-f", wavPath});
}

void MediaBridge::generateImage(const QString &prompt, const QString &provider, const QString &url,
                                const QString &apiKey, const QString &model) {
    if (prompt.trimmed().isEmpty())
        return;
    m_generatingImage = true;
    emit stateChanged();

    const QString p = provider.toLower();
    if (p == "comfyui") {
        QString base = url.isEmpty() ? "http://127.0.0.1:49000" : url;
        while (base.endsWith('/'))
            base.chop(1);

        // Minimal txt2img ComfyUI API graph
        QJsonObject graph{
            {"3", QJsonObject{{"class_type", "KSampler"}, {"inputs", QJsonObject{
                {"seed", static_cast<qint64>(QRandomGenerator::global()->bounded(1, 999999999))},
                {"steps", 20}, {"cfg", 7.0}, {"sampler_name", "euler"}, {"scheduler", "normal"}, {"denoise", 1.0},
                {"model", QJsonArray{"4", 0}}, {"positive", QJsonArray{"6", 0}},
                {"negative", QJsonArray{"7", 0}}, {"latent_image", QJsonArray{"5", 0}}
            }}}},
            {"4", QJsonObject{{"class_type", "CheckpointLoaderSimple"}, {"inputs", QJsonObject{{"ckpt_name", model}}}}},
            {"5", QJsonObject{{"class_type", "EmptyLatentImage"}, {"inputs", QJsonObject{{"width", 768}, {"height", 768}, {"batch_size", 1}}}}},
            {"6", QJsonObject{{"class_type", "CLIPTextEncode"}, {"inputs", QJsonObject{{"text", prompt}, {"clip", QJsonArray{"4", 1}}}}}},
            {"7", QJsonObject{{"class_type", "CLIPTextEncode"}, {"inputs", QJsonObject{{"text", "blurry, low quality"}, {"clip", QJsonArray{"4", 1}}}}}},
            {"8", QJsonObject{{"class_type", "VAEDecode"}, {"inputs", QJsonObject{{"samples", QJsonArray{"3", 0}}, {"vae", QJsonArray{"4", 2}}}}}},
            {"9", QJsonObject{{"class_type", "SaveImage"}, {"inputs", QJsonObject{{"filename_prefix", "hearth"}, {"images", QJsonArray{"8", 0}}}}}}
        };

        QNetworkRequest req{QUrl(base + "/prompt")};
        req.setHeader(QNetworkRequest::ContentTypeHeader, "application/json");
        QNetworkReply *reply = m_nam.post(req, QJsonDocument(QJsonObject{{"prompt", graph}}).toJson(QJsonDocument::Compact));
        connect(reply, &QNetworkReply::finished, this, [this, reply, base, prompt]() {
            reply->deleteLater();
            if (reply->error() != QNetworkReply::NoError) {
                m_generatingImage = false;
                emit stateChanged();
                emit mediaError(tr("ComfyUI error: %1").arg(reply->errorString()));
                return;
            }
            const QString promptId = QJsonDocument::fromJson(reply->readAll()).object().value("prompt_id").toString();
            if (promptId.isEmpty()) {
                m_generatingImage = false;
                emit stateChanged();
                return;
            }
            QTimer::singleShot(1500, this, [this, base, promptId, prompt]() {
                pollComfyHistory(base, promptId, prompt, 0);
            });
        });
        return;
    }

    // OVMS (/v3/images/generations) or OpenAI (/v1/images/generations)
    QString endpoint = url.isEmpty() ? "http://127.0.0.1:9000/v3/images/generations" : url;
    QJsonObject body;
    body["prompt"] = prompt;
    if (!model.isEmpty())
        body["model"] = model;
    body["n"] = 1;
    body["size"] = "768x768";
    body["response_format"] = "b64_json";

    QNetworkRequest req{QUrl(endpoint)};
    req.setHeader(QNetworkRequest::ContentTypeHeader, "application/json");
    if (!apiKey.isEmpty())
        req.setRawHeader("Authorization", "Bearer " + apiKey.toUtf8());

    QNetworkReply *reply = m_nam.post(req, QJsonDocument(body).toJson(QJsonDocument::Compact));
    connect(reply, &QNetworkReply::finished, this, [this, reply, prompt]() {
        reply->deleteLater();
        m_generatingImage = false;
        emit stateChanged();
        if (reply->error() != QNetworkReply::NoError) {
            emit mediaError(tr("Image generation failed: %1").arg(reply->errorString()));
            return;
        }
        const QJsonObject obj = QJsonDocument::fromJson(reply->readAll()).object();
        const QString b64 = obj.value("data").toArray().first().toObject().value("b64_json").toString();
        if (b64.isEmpty()) {
            emit mediaError(tr("Image endpoint returned no image data."));
            return;
        }
        const QString outPath = m_mediaDir + "/img_" + Storage::makeId() + ".png";
        if (Storage::writeAtomic(outPath, QByteArray::fromBase64(b64.toUtf8())))
            emit imageGenerated(outPath, prompt);
    });
}

void MediaBridge::pollComfyHistory(const QString &baseUrl, const QString &promptId, const QString &promptText, int attempt) {
    if (attempt > 45) {
        m_generatingImage = false;
        emit stateChanged();
        emit mediaError(tr("ComfyUI generation timed out."));
        return;
    }
    QNetworkReply *reply = m_nam.get(QNetworkRequest(QUrl(baseUrl + "/history/" + promptId)));
    connect(reply, &QNetworkReply::finished, this, [this, reply, baseUrl, promptId, promptText, attempt]() {
        reply->deleteLater();
        if (reply->error() == QNetworkReply::NoError) {
            const QJsonObject root = QJsonDocument::fromJson(reply->readAll()).object();
            const QJsonObject item = root.value(promptId).toObject();
            const QJsonObject outputs = item.value("outputs").toObject();
            for (auto it = outputs.begin(); it != outputs.end(); ++it) {
                const QJsonArray imgs = it.value().toObject().value("images").toArray();
                if (!imgs.isEmpty()) {
                    const QJsonObject im = imgs.first().toObject();
                    const QString viewUrl = QString("%1/view?filename=%2&subfolder=%3&type=%4")
                                                .arg(baseUrl,
                                                     im.value("filename").toString(),
                                                     im.value("subfolder").toString(),
                                                     im.value("type").toString("output"));
                    QNetworkReply *dl = m_nam.get(QNetworkRequest(QUrl(viewUrl)));
                    connect(dl, &QNetworkReply::finished, this, [this, dl, promptText]() {
                        dl->deleteLater();
                        m_generatingImage = false;
                        emit stateChanged();
                        if (dl->error() == QNetworkReply::NoError) {
                            const QString outPath = m_mediaDir + "/img_" + Storage::makeId() + ".png";
                            if (Storage::writeAtomic(outPath, dl->readAll()))
                                emit imageGenerated(outPath, promptText);
                        }
                    });
                    return;
                }
            }
        }
        QTimer::singleShot(1500, this, [this, baseUrl, promptId, promptText, attempt]() {
            pollComfyHistory(baseUrl, promptId, promptText, attempt + 1);
        });
    });
}
