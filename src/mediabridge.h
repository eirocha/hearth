#pragma once

#include <QAudioOutput>
#include <QMediaPlayer>
#include <QNetworkAccessManager>
#include <QObject>
#include <QProcess>
#include <QString>

class MediaBridge : public QObject {
    Q_OBJECT
    Q_PROPERTY(bool speaking READ speaking NOTIFY stateChanged)
    Q_PROPERTY(bool recording READ recording NOTIFY stateChanged)
    Q_PROPERTY(bool generatingImage READ generatingImage NOTIFY stateChanged)

public:
    explicit MediaBridge(const QString &mediaDir, QObject *parent = nullptr);
    ~MediaBridge() override;

    bool speaking() const { return m_speaking; }
    bool recording() const { return m_recording; }
    bool generatingImage() const { return m_generatingImage; }

    void speak(const QString &text, const QString &provider, const QString &url,
               const QString &apiKey, const QString &voice);
    void stopSpeaking();

    void toggleRecording(const QString &sttProvider, const QString &sttUrl, const QString &apiKey);
    void generateImage(const QString &prompt, const QString &provider, const QString &url,
                       const QString &apiKey, const QString &model);

signals:
    void stateChanged();
    void transcriptionReady(const QString &text);
    void imageGenerated(const QString &filePath, const QString &prompt);
    void mediaError(const QString &message);

private:
    void transcribeAudioFile(const QString &wavPath, const QString &provider,
                             const QString &url, const QString &apiKey);
    void pollComfyHistory(const QString &baseUrl, const QString &promptId, const QString &promptText, int attempt = 0);

    QString m_mediaDir;
    QNetworkAccessManager m_nam;
    QMediaPlayer m_player;
    QAudioOutput m_audioOut;
    QProcess m_ttsProcess;
    QProcess m_recProcess;
    QString m_pendingWav;
    QString m_pendingSttProvider;
    QString m_pendingSttUrl;
    QString m_pendingSttKey;
    bool m_speaking = false;
    bool m_recording = false;
    bool m_generatingImage = false;
};
