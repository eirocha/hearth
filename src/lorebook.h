#pragma once

#include <QJsonObject>
#include <QList>
#include <QString>
#include <QStringList>

struct LoreEntry {
    QString id;
    QStringList keys;
    QStringList secondaryKeys;
    QString content;
    QString comment;
    bool enabled = true;
    bool constant = false;
    bool caseSensitive = false;
    bool selective = false; // requires both primary & secondary match
    int order = 100;
    int position = 0; // 0 = before char, 1 = after char

    QJsonObject toJson() const;
    static LoreEntry fromJson(const QJsonObject &obj, const QString &idFallback = {});
};

struct Lorebook {
    QString id;
    QString name;
    int scanDepth = 4;
    int tokenBudget = 1500;
    QList<LoreEntry> entries;

    QJsonObject toJson() const;
    static Lorebook fromJson(const QJsonObject &obj, const QString &idFallback = {});
};

class LorebookEngine {
public:
    explicit LorebookEngine(const QString &lorebooksDir);

    QList<Lorebook> listLorebooks() const;
    Lorebook loadLorebook(const QString &id) const;
    bool saveLorebook(const Lorebook &book) const;
    bool deleteLorebook(const QString &id) const;

    struct MatchResult {
        QString beforeChar;
        QString afterChar;
        QStringList matchedComments;
    };

    static MatchResult evaluate(const QList<Lorebook> &books, const QStringList &recentMessages);
    static int estimateTokens(const QString &text);

private:
    static bool matchesKey(const QString &haystack, const QString &key, bool caseSensitive);

    QString m_dir;
};
