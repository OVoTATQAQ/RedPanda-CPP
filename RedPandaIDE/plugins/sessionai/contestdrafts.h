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
#ifndef CONTESTDRAFTS_H
#define CONTESTDRAFTS_H

#include "src/addon/fileworkflow.h"
#include <QCoreApplication>
#include <QHash>
#include <QLockFile>
#include <QSharedPointer>
#include <QStringList>

// One owner per shared editor document, irrespective of how many views it has.
class ContestDrafts {
    Q_DECLARE_TR_FUNCTIONS(ContestDrafts)
public:
    void init(const QString &settingsFile);
    void clear();
    void create(const QObject *document, const QString &root, const QString &suffix);
    bool restore(const QObject *document, const QString &path, DraftPosition *position);
    bool contains(const QObject *document) const { return mFiles.contains(document); }
    QString path(const QObject *document) const { return mFiles.value(document).path; }
    bool save(const QObject *document, const DraftPosition &position,
              const FileWorkflow::WriteDraft &write, QString &error);
    void release(const QObject *document, const DraftPosition *position = nullptr);
    QStringList recent(const std::function<bool(const QString &)> &isOpen) const;
    QStringList interrupted() const;
    QString executable(const QObject *document, const QString &regularOutput);
    bool rememberBuild(const QObject *document, const QString &source);
    QString lastBuild(const QString &path) const;

private:
    struct Draft {
        QString path;
        QByteArray digest;
        DraftPosition position;
        QString lastExecutable;
        QSharedPointer<QLockFile> owner;
        QByteArray buildDigest;
    };

    QString nextName(const QString &directory, const QString &suffix) const;
    QString indexFile(const QString &path) const;
    bool claim(Draft &draft) const;
    bool record(const Draft &draft) const;
    Draft readRecord(const QString &file) const;
    QHash<const QObject *, Draft> mFiles;
    QString mIndex;
};

#endif
