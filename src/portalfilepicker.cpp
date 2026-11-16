// PortalFilePicker follows Omacut's xdg-desktop-portal pattern (MIT, David Heinemeier Hansson).
#include "portalfilepicker.h"

#include <QDBusArgument>
#include <QDBusConnection>
#include <QDBusMessage>
#include <QDBusMetaType>
#include <QDBusObjectPath>
#include <QDBusReply>
#include <QUrl>
#include <QVariantMap>

struct PortalFilterPattern {
    uint type = 0; // 0 = glob
    QString pattern;
};

struct PortalFilter {
    QString name;
    QList<PortalFilterPattern> patterns;
};

Q_DECLARE_METATYPE(PortalFilterPattern)
Q_DECLARE_METATYPE(QList<PortalFilterPattern>)
Q_DECLARE_METATYPE(PortalFilter)
Q_DECLARE_METATYPE(QList<PortalFilter>)

static QDBusArgument &operator<<(QDBusArgument &arg, const PortalFilterPattern &p) {
    arg.beginStructure();
    arg << p.type << p.pattern;
    arg.endStructure();
    return arg;
}

static const QDBusArgument &operator>>(const QDBusArgument &arg, PortalFilterPattern &p) {
    arg.beginStructure();
    arg >> p.type >> p.pattern;
    arg.endStructure();
    return arg;
}

static QDBusArgument &operator<<(QDBusArgument &arg, const PortalFilter &f) {
    arg.beginStructure();
    arg << f.name << f.patterns;
    arg.endStructure();
    return arg;
}

static const QDBusArgument &operator>>(const QDBusArgument &arg, PortalFilter &f) {
    arg.beginStructure();
    arg >> f.name >> f.patterns;
    arg.endStructure();
    return arg;
}

PortalFilePicker::PortalFilePicker(QObject *parent) : FilePicker(parent) {
    qDBusRegisterMetaType<PortalFilterPattern>();
    qDBusRegisterMetaType<QList<PortalFilterPattern>>();
    qDBusRegisterMetaType<PortalFilter>();
    qDBusRegisterMetaType<QList<PortalFilter>>();
}

void PortalFilePicker::pickOpenFile(const QString &title,
                                    const QString &filterName,
                                    const QStringList &patterns,
                                    Callback cb) {
    QVariantMap opts;
    if (!patterns.isEmpty()) {
        PortalFilter filter;
        filter.name = filterName;
        for (const auto &pat : patterns)
            filter.patterns.append({0, pat});
        opts.insert("filters", QVariant::fromValue(QList<PortalFilter>{filter}));
    }
    callPortal("OpenFile", title, opts, std::move(cb));
}

void PortalFilePicker::pickSaveFile(const QString &title,
                                    const QString &suggestedName,
                                    const QString &filterName,
                                    const QStringList &patterns,
                                    Callback cb) {
    QVariantMap opts;
    if (!suggestedName.isEmpty())
        opts.insert("current_name", suggestedName);
    if (!patterns.isEmpty()) {
        PortalFilter filter;
        filter.name = filterName;
        for (const auto &pat : patterns)
            filter.patterns.append({0, pat});
        opts.insert("filters", QVariant::fromValue(QList<PortalFilter>{filter}));
    }
    callPortal("SaveFile", title, opts, std::move(cb));
}

void PortalFilePicker::pickDirectory(const QString &title, Callback cb) {
    QVariantMap opts;
    opts.insert("directory", true);
    callPortal("OpenFile", title, opts, std::move(cb));
}

void PortalFilePicker::callPortal(const QString &method,
                                  const QString &title,
                                  const QVariantMap &options,
                                  Callback cb) {
    auto bus = QDBusConnection::sessionBus();
    if (!bus.isConnected()) {
        if (cb) cb({});
        return;
    }

    const QString token = QString("hearth_%1").arg(++m_counter);
    QVariantMap fullOpts = options;
    fullOpts.insert("handle_token", token);

    QDBusMessage msg = QDBusMessage::createMethodCall(
        "org.freedesktop.portal.Desktop",
        "/org/freedesktop/portal/desktop",
        "org.freedesktop.portal.FileChooser",
        method);
    msg << QString("") << title << fullOpts;

    m_pendingCallback = std::move(cb);
    QDBusReply<QDBusObjectPath> reply = bus.call(msg);
    if (!reply.isValid()) {
        auto fn = std::move(m_pendingCallback);
        m_pendingCallback = nullptr;
        if (fn) fn({});
        return;
    }

    m_pendingHandle = reply.value().path();
    bus.connect("org.freedesktop.portal.Desktop",
                m_pendingHandle,
                "org.freedesktop.portal.Request",
                "Response",
                this,
                SLOT(onPortalResponse(uint, QVariantMap)));
}

void PortalFilePicker::onPortalResponse(uint code, const QVariantMap &results) {
    auto bus = QDBusConnection::sessionBus();
    if (!m_pendingHandle.isEmpty()) {
        bus.disconnect("org.freedesktop.portal.Desktop",
                       m_pendingHandle,
                       "org.freedesktop.portal.Request",
                       "Response",
                       this,
                       SLOT(onPortalResponse(uint, QVariantMap)));
        m_pendingHandle.clear();
    }

    auto cb = std::move(m_pendingCallback);
    m_pendingCallback = nullptr;
    if (!cb)
        return;

    if (code != 0) {
        cb({});
        return;
    }

    const QStringList uris = results.value("uris").toStringList();
    if (uris.isEmpty()) {
        cb({});
        return;
    }
    cb(QUrl(uris.first()).toLocalFile());
}
