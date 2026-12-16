/*
 * Copyright (C) 2020-2022 Roy Qu (royqh1979@gmail.com)
 *
 * This program is free software: you can redistribute it and/or modify
 * it under the terms of the GNU General Public License as published by
 * the Free Software Foundation, either version 3 of the License, or
 * (at your option) any later version.
 *
 * This program is distributed in the hope that it will be useful,
 * but WITHOUT ANY WARRANTY; without even the implied warranty of
 * MERCHANTABILITY or FITNESS FOR A PARTICULAR PURPOSE.  See the
 * GNU General Public License for more details.
 *
 * You should have received a copy of the GNU General Public License
 * along with this program.  If not, see <https://www.gnu.org/licenses/>.
 */
#include "contestdrafts.h"

#include <QCryptographicHash>
#include <QDateTime>
#include <QDir>
#include <QFile>
#include <QFileInfo>
#include <QJsonDocument>
#include <QJsonObject>
#include <QLockFile>
#include <QRegularExpression>
#include <QSaveFile>
#include <QSet>
#include <QTemporaryDir>
#include <QTemporaryFile>

namespace {
QByteArray hashFile(const QString &path)
{
    QFile file(path);
    QCryptographicHash hash(QCryptographicHash::Sha256);
    if (!file.open(QIODevice::ReadOnly) || !hash.addData(&file))
        return {};
    return hash.result().toHex();
}

QString pathKey(const QString &path)
{
    return QString::fromLatin1(QCryptographicHash::hash(path.toUtf8(), QCryptographicHash::Sha256).toHex());
}
}

void ContestDrafts::init(const QString &settingsFile)
{
    mIndex = QFileInfo(settingsFile).absoluteDir().filePath("contest-drafts");
}

void ContestDrafts::clear()
{
    mFiles.clear();
}

QString ContestDrafts::nextName(const QString &directory, const QString &suffix) const
{
    QDir dir(directory);
    QSet<QString> used;
    for (const Draft &draft : mFiles) {
        const QFileInfo info(draft.path);
        if (info.absolutePath() == directory)
            used.insert(info.completeBaseName());
    }
    for (const QString &name : dir.entryList(QDir::AllEntries | QDir::Hidden | QDir::System
                                             | QDir::NoDotAndDotDot, QDir::NoSort))
        used.insert(QFileInfo(name).completeBaseName());
    // A C and a C++ draft should not have the same visible number.
    for (int i = 1; ; ++i) {
        const QString stem = QString::number(i).rightJustified(2, '0');
        if (!used.contains(stem))
            return dir.filePath(stem + "." + suffix);
    }
}

void ContestDrafts::create(const QObject *document, const QString &root, const QString &suffix)
{
    const QString directory = QDir(root).filePath(QDate::currentDate().toString("yyyy-MM-dd"));
    Draft draft;
    draft.path = nextName(directory, suffix);
    mFiles.insert(document, draft);
}

QString ContestDrafts::indexFile(const QString &path) const
{
    return QDir(mIndex).filePath(pathKey(path) + ".json");
}

bool ContestDrafts::claim(Draft &draft) const
{
    if (draft.owner)
        return true;
    auto lock = QSharedPointer<QLockFile>::create(indexFile(draft.path) + ".open");
    // A long contest is not a stale lock. Only a dead owner may be replaced.
    lock->setStaleLockTime(0);
    if (!lock->tryLock(0))
        return false;
    draft.owner = lock;
    return true;
}

bool ContestDrafts::record(const Draft &draft) const
{
    QSaveFile meta(indexFile(draft.path));
    const QByteArray data = QJsonDocument(QJsonObject{
        {"path", draft.path}, {"sha256", QString::fromLatin1(draft.digest)},
        {"buildSha256", QString::fromLatin1(draft.buildDigest)},
        {"line", draft.position.line}, {"column", draft.position.column},
        {"top", draft.position.top}, {"left", draft.position.left}
    }).toJson(QJsonDocument::Compact);
    return meta.open(QIODevice::WriteOnly) && meta.write(data) == data.size() && meta.commit();
}

ContestDrafts::Draft ContestDrafts::readRecord(const QString &file) const
{
    QFile meta(file);
    if (!meta.open(QIODevice::ReadOnly) || meta.size() > 32768)
        return {};
    const auto json = QJsonDocument::fromJson(meta.readAll()).object();
    const QString path = json.value("path").toString();
    const QByteArray digest = json.value("sha256").toString().toLatin1();
    const QFileInfo info(path);
    static const QRegularExpression name(R"(^[0-9]{2,}\.(cpp|c)$)");
    if (!info.isAbsolute() || !info.isFile() || info.isSymLink() || file != indexFile(path)
            || !name.match(info.fileName()).hasMatch() || digest.size() != 64
            || !QDate::fromString(info.dir().dirName(), "yyyy-MM-dd").isValid())
        return {};
    Draft draft;
    draft.path = path;
    draft.digest = digest;
    draft.position = {json.value("line").toInt(-1), json.value("column").toInt(-1),
                      json.value("top").toInt(), json.value("left").toInt()};
    draft.buildDigest = json.value("buildSha256").toString().toLatin1();
    return draft;
}

bool ContestDrafts::restore(const QObject *document, const QString &path, DraftPosition *position)
{
    Draft draft = readRecord(indexFile(path));
    if (draft.path.isEmpty() || draft.path != path || !claim(draft) || hashFile(path) != draft.digest)
        return false;
    mFiles.insert(document, draft);
    if (position)
        *position = draft.position;
    return true;
}

bool ContestDrafts::save(const QObject *document, const DraftPosition &position,
                         const FileWorkflow::WriteDraft &write, QString &error)
{
    auto it = mFiles.find(document);
    if (it == mFiles.end())
        return false;
    Draft &draft = it.value();
    const QDir directory = QFileInfo(draft.path).absoluteDir();
    if (!QDir().mkpath(mIndex) || !directory.mkpath(".")) {
        error = tr("Cannot create the draft or recovery folder. Check the save location.");
        return false;
    }
    // Serialize allocation and updates for instances sharing this portable profile.
    QLockFile lock(QDir(mIndex).filePath("write.lock"));
    if (!lock.tryLock(250)) {
        error = tr("Another window is saving a draft. Please retry.");
        return false;
    }
    if (draft.digest.isEmpty()) {
        // Write and flush the entire new source before publishing its name. A
        // competing window may have occupied the suggested name in the meantime.
        QTemporaryFile temp(directory.filePath(".redpanda-XXXXXX"));
        if (!write(temp, error) || !temp.flush()) {
            if (error.isEmpty()) error = temp.errorString();
            return false;
        }
        temp.close();
        const QString suffix = QFileInfo(draft.path).suffix();
        // Another instance may have used this number with the other language.
        if (!directory.entryList({QFileInfo(draft.path).completeBaseName() + ".*"},
                                 QDir::AllEntries | QDir::Hidden | QDir::System).isEmpty())
            draft.path = nextName(directory.absolutePath(), suffix);
        for (int tries = 0; ; ++tries) {
            if (temp.rename(draft.path)) {
                temp.setAutoRemove(false);
                break;
            }
            if (tries >= 16 || (!QFileInfo::exists(draft.path) && !QFileInfo(draft.path).isSymLink())) {
                error = temp.errorString();
                return false;
            }
            draft.path = nextName(directory.absolutePath(), suffix);
        }
    } else {
        // Refuse a silent overwrite after an external edit, replacement or removal.
        const QFileInfo original(draft.path);
        if (!original.isFile() || original.isSymLink() || hashFile(draft.path) != draft.digest) {
            error = tr("This draft changed on disk or was removed. Use Save As to keep both versions.");
            return false;
        }
        QSaveFile target(draft.path);
        if (!write(target, error) || !target.commit()) {
            if (error.isEmpty()) error = target.errorString();
            return false;
        }
    }
    draft.position = position;
    draft.digest = hashFile(draft.path);
    if (draft.digest.isEmpty() || !claim(draft) || !record(draft)) {
        error = tr("The source was written, but its recovery record could not be saved.");
        return false;
    }
    return true;
}

void ContestDrafts::release(const QObject *document, const DraftPosition *position)
{
    Draft draft = mFiles.take(document);
    if (!position || draft.digest.isEmpty())
        return;
    // Retain the last view's position and close order. A second instance may
    // already own a newer revision, in which case its recovery record wins.
    QLockFile lock(QDir(mIndex).filePath("write.lock"));
    if (lock.tryLock(100) && readRecord(indexFile(draft.path)).digest == draft.digest) {
        draft.position = *position;
        record(draft);
    }
}

QStringList ContestDrafts::interrupted() const
{
    QStringList paths;
    const QDir directory(mIndex);
    const auto markers = directory.entryInfoList({"*.json.open"}, QDir::Files, QDir::Time);
    for (const QFileInfo &marker : markers) {
        // Clean shutdown removes each marker. Never restore another live
        // instance's source, or a file that has since been changed outside.
        QLockFile probe(marker.absoluteFilePath());
        probe.setStaleLockTime(0);
        if (!probe.tryLock(0))
            continue;
        const Draft draft = readRecord(directory.filePath(marker.completeBaseName()));
        if (!draft.path.isEmpty() && hashFile(draft.path) == draft.digest)
            paths.prepend(draft.path);
    }
    return paths;
}

QStringList ContestDrafts::recent(const std::function<bool(const QString &)> &isOpen) const
{
    QStringList files;
    const QDir directory(mIndex);
    const auto entries = directory.entryInfoList({"*.json"}, QDir::Files, QDir::Time);
    for (const QFileInfo &entry : entries) {
        const Draft draft = readRecord(entry.absoluteFilePath());
        if (draft.path.isEmpty() || (isOpen && isOpen(draft.path)))
            continue;
        const QString marker = entry.absoluteFilePath() + ".open";
        if (QFileInfo::exists(marker)) {
            QLockFile probe(marker);
            probe.setStaleLockTime(0);
            if (!probe.tryLock(0))
                continue;
        }
        files.append(draft.path);
        if (files.size() == 20)
            break;
    }
    return files;
}

bool ContestDrafts::rememberBuild(const QObject *document, const QString &source)
{
    auto it = mFiles.find(document);
    if (it == mFiles.end() || !it->owner || it->digest != hashFile(it->path))
        return false;
    const QByteArray bytes = source.toUtf8();
    QSaveFile snapshot(indexFile(it->path) + ".compiled");
    if (!snapshot.open(QIODevice::WriteOnly) || snapshot.write(bytes) != bytes.size() || !snapshot.commit())
        return false;
    it->buildDigest = QCryptographicHash::hash(bytes, QCryptographicHash::Sha256).toHex();
    return record(*it);
}

QString ContestDrafts::lastBuild(const QString &path) const
{
    for (const Draft &draft : mFiles) {
        if (draft.path != path || draft.buildDigest.isEmpty())
            continue;
        QFile snapshot(indexFile(path) + ".compiled");
        if (!snapshot.open(QIODevice::ReadOnly))
            return {};
        const QByteArray bytes = snapshot.readAll();
        if (QCryptographicHash::hash(bytes, QCryptographicHash::Sha256).toHex() == draft.buildDigest)
            return QString::fromUtf8(bytes);
    }
    return {};
}

QString ContestDrafts::executable(const QObject *document, const QString &regularOutput)
{
    auto it = mFiles.find(document);
    if (it == mFiles.end())
        return regularOutput;
    // The process owns this directory. No persisted program is ever reused
    // across launches, and identical basenames from different days stay apart.
    static const QTemporaryDir cache(QDir::tempPath() + "/RedPanda-contest-XXXXXX");
    if (!cache.isValid() || !QDir().mkpath(cache.path()))
        return {};
    const QString suffix = QFileInfo(regularOutput).suffix();
    // Source edits can finish before a previous compilation does. Never let
    // that older binary appear fresh just because its timestamp is newer.
    const QString key = pathKey(it->path + "/" + QString::fromLatin1(it->digest)).left(24);
    const QString output = cache.filePath(key + (suffix.isEmpty() ? QString() : "." + suffix));
    if (!it->lastExecutable.isEmpty() && it->lastExecutable != output)
        QFile::remove(it->lastExecutable);
    it->lastExecutable = output;
    return output;
}
