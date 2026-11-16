// PortalFilePicker follows Omacut's xdg-desktop-portal pattern (MIT, David Heinemeier Hansson).
#pragma once

#include "filepicker.h"

class PortalFilePicker : public FilePicker {
    Q_OBJECT
public:
    explicit PortalFilePicker(QObject *parent = nullptr);

    void pickOpenFile(const QString &title,
                      const QString &filterName,
                      const QStringList &patterns,
                      Callback cb) override;

    void pickSaveFile(const QString &title,
                      const QString &suggestedName,
                      const QString &filterName,
                      const QStringList &patterns,
                      Callback cb) override;

    void pickDirectory(const QString &title, Callback cb) override;

private slots:
    void onPortalResponse(uint code, const QVariantMap &results);

private:
    void callPortal(const QString &method,
                    const QString &title,
                    const QVariantMap &options,
                    Callback cb);

    Callback m_pendingCallback;
    QString m_pendingHandle;
    int m_counter = 0;
};
