#pragma once

#include <QObject>
#include <QString>
#include <QStringList>
#include <functional>

class FilePicker : public QObject {
    Q_OBJECT
public:
    explicit FilePicker(QObject *parent = nullptr) : QObject(parent) {}
    ~FilePicker() override = default;

    using Callback = std::function<void(const QString &path)>;

    virtual void pickOpenFile(const QString &title,
                              const QString &filterName,
                              const QStringList &patterns,
                              Callback cb) = 0;

    virtual void pickSaveFile(const QString &title,
                              const QString &suggestedName,
                              const QString &filterName,
                              const QStringList &patterns,
                              Callback cb) = 0;

    virtual void pickDirectory(const QString &title, Callback cb) = 0;
};
