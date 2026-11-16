#include "lorebook.h"
#include "storage.h"

#include <QDir>
#include <QFile>
#include <QJsonArray>
#include <QRegularExpression>
#include <algorithm>

QJsonObject LoreEntry::toJson() const {
    QJsonObject obj;
    obj["id"] = id;
    obj["key"] = QJsonArray::fromStringList(keys);
    obj["keysecondary"] = QJsonArray::fromStringList(secondaryKeys);
    obj["content"] = content;
    obj["comment"] = comment;
    obj["disable"] = !enabled;
    obj["constant"] = constant;
    obj["caseSensitive"] = caseSensitive;
    obj["selective"] = selective;
    obj["order"] = order;
    obj["position"] = position;
    return obj;
}

LoreEntry LoreEntry::fromJson(const QJsonObject &obj, const QString &idFallback) {
    LoreEntry e;
    e.id = obj.value("id").toString(idFallback);
    if (e.id.isEmpty())
        e.id = QString::number(obj.value("uid").toInt(0));
    const auto readList = [](const QJsonValue &v) {
        QStringList out;
        if (v.isArray()) {
            for (const auto &item : v.toArray()) {
                const QString s = item.toString().trimmed();
                if (!s.isEmpty()) out.append(s);
            }
        } else if (v.isString()) {
            for (const auto &part : v.toString().split(',', Qt::SkipEmptyParts)) {
                const QString s = part.trimmed();
                if (!s.isEmpty()) out.append(s);
            }
        }
        return out;
    };
    e.keys = readList(obj.contains("key") ? obj.value("key") : obj.value("keys"));
    e.secondaryKeys = readList(obj.contains("keysecondary") ? obj.value("keysecondary") : obj.value("secondary_keys"));
    e.content = obj.value("content").toString();
    e.comment = obj.value("comment").toString(obj.value("name").toString());
    if (obj.contains("enabled"))
        e.enabled = obj.value("enabled").toBool(true);
    else
        e.enabled = !obj.value("disable").toBool(false);
    e.constant = obj.value("constant").toBool(false);
    e.caseSensitive = obj.value("caseSensitive").toBool(obj.value("case_sensitive").toBool(false));
    e.selective = obj.value("selective").toBool(false);
    e.order = obj.value("order").toInt(obj.value("insertion_order").toInt(100));
    e.position = obj.value("position").toInt(0);
    return e;
}

QJsonObject Lorebook::toJson() const {
    QJsonObject obj;
    obj["id"] = id;
    obj["name"] = name;
    obj["scanDepth"] = scanDepth;
    obj["tokenBudget"] = tokenBudget;
    QJsonArray arr;
    for (const auto &e : entries)
        arr.append(e.toJson());
    obj["entries"] = arr;
    return obj;
}

Lorebook Lorebook::fromJson(const QJsonObject &obj, const QString &idFallback) {
    Lorebook b;
    b.id = obj.value("id").toString(idFallback);
    b.name = obj.value("name").toString(b.id);
    b.scanDepth = obj.value("scanDepth").toInt(4);
    b.tokenBudget = obj.value("tokenBudget").toInt(1500);
    const QJsonValue entriesVal = obj.value("entries");
    if (entriesVal.isArray()) {
        int i = 0;
        for (const auto &v : entriesVal.toArray())
            b.entries.append(LoreEntry::fromJson(v.toObject(), QString::number(i++)));
    } else if (entriesVal.isObject()) {
        const QJsonObject eo = entriesVal.toObject();
        for (auto it = eo.begin(); it != eo.end(); ++it)
            b.entries.append(LoreEntry::fromJson(it.value().toObject(), it.key()));
    }
    return b;
}

LorebookEngine::LorebookEngine(const QString &lorebooksDir) : m_dir(lorebooksDir) {
    QDir().mkpath(m_dir);
}

QList<Lorebook> LorebookEngine::listLorebooks() const {
    QList<Lorebook> out;
    const QDir dir(m_dir);
    for (const auto &fi : dir.entryInfoList({"*.json"}, QDir::Files, QDir::Name)) {
        const QJsonObject obj = Storage::readJsonObject(fi.absoluteFilePath());
        if (!obj.isEmpty())
            out.append(Lorebook::fromJson(obj, fi.completeBaseName()));
    }
    return out;
}

Lorebook LorebookEngine::loadLorebook(const QString &id) const {
    return Lorebook::fromJson(Storage::readJsonObject(m_dir + "/" + id + ".json"), id);
}

bool LorebookEngine::saveLorebook(const Lorebook &book) const {
    if (book.id.isEmpty())
        return false;
    return Storage::writeJsonObject(m_dir + "/" + book.id + ".json", book.toJson());
}

bool LorebookEngine::deleteLorebook(const QString &id) const {
    return QFile::remove(m_dir + "/" + id + ".json");
}

int LorebookEngine::estimateTokens(const QString &text) {
    return qMax(1, text.size() / 4);
}

bool LorebookEngine::matchesKey(const QString &haystack, const QString &key, bool caseSensitive) {
    if (key.isEmpty())
        return false;
    // Support JS-style /pattern/flags regex keys just like SillyTavern.
    if (key.startsWith('/') && key.lastIndexOf('/') > 0) {
        const int lastSlash = key.lastIndexOf('/');
        const QString pattern = key.mid(1, lastSlash - 1);
        const QString flags = key.mid(lastSlash + 1);
        QRegularExpression::PatternOptions opts = QRegularExpression::NoPatternOption;
        if (flags.contains('i') || !caseSensitive)
            opts |= QRegularExpression::CaseInsensitiveOption;
        QRegularExpression re(pattern, opts);
        if (re.isValid())
            return re.match(haystack).hasMatch();
    }
    return haystack.contains(key, caseSensitive ? Qt::CaseSensitive : Qt::CaseInsensitive);
}

LorebookEngine::MatchResult LorebookEngine::evaluate(const QList<Lorebook> &books,
                                                     const QStringList &recentMessages) {
    MatchResult res;
    struct Candidate {
        LoreEntry entry;
    };
    QList<Candidate> matched;
    int totalBudget = 0;

    for (const auto &book : books) {
        totalBudget = qMax(totalBudget, book.tokenBudget);
        const int depth = qMax(1, book.scanDepth);
        const int start = qMax(0, recentMessages.size() - depth);
        const QString haystack = recentMessages.mid(start).join("\n");

        for (const auto &entry : book.entries) {
            if (!entry.enabled || entry.content.trimmed().isEmpty())
                continue;
            bool hit = entry.constant;
            if (!hit) {
                for (const auto &k : entry.keys) {
                    if (matchesKey(haystack, k, entry.caseSensitive)) {
                        hit = true;
                        break;
                    }
                }
            }
            if (hit && entry.selective && !entry.secondaryKeys.isEmpty()) {
                bool secHit = false;
                for (const auto &sk : entry.secondaryKeys) {
                    if (matchesKey(haystack, sk, entry.caseSensitive)) {
                        secHit = true;
                        break;
                    }
                }
                hit = secHit;
            }
            if (hit)
                matched.append({entry});
        }
    }

    std::sort(matched.begin(), matched.end(), [](const Candidate &a, const Candidate &b) {
        return a.entry.order < b.entry.order;
    });

    int usedTokens = 0;
    const int budget = totalBudget > 0 ? totalBudget : 1500;
    QStringList beforeParts, afterParts;
    for (const auto &c : matched) {
        const int tokens = estimateTokens(c.entry.content);
        if (usedTokens + tokens > budget)
            continue;
        usedTokens += tokens;
        if (!c.entry.comment.isEmpty())
            res.matchedComments.append(c.entry.comment);
        if (c.entry.position == 1)
            afterParts.append(c.entry.content);
        else
            beforeParts.append(c.entry.content);
    }

    res.beforeChar = beforeParts.join("\n\n");
    res.afterChar = afterParts.join("\n\n");
    return res;
}
