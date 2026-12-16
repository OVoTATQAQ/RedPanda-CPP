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
#ifndef SESSIONAIPLUGIN_H
#define SESSIONAIPLUGIN_H

#include "codenaming.h"
#include "contestdrafts.h"
#include "src/addon/fileworkflow.h"
#include <QHash>
#include <QTranslator>

class QDockWidget;
class QAction;

class SessionAiPlugin : public QObject, public FileWorkflow {
    Q_OBJECT
    Q_PLUGIN_METADATA(IID FileWorkflow_iid)
    Q_INTERFACES(FileWorkflow)
public:
    void activate(const FileWorkflowContext &context, bool showPanel) override;
    void deactivate() override;
    void newFile(QObject *document, const QString &filename, int number) override;
    QString suggestedPath(const QObject *document) const override;
    std::optional<bool> firstSave(const QObject *document, bool force,
            const std::function<bool(const QString &)> &saveAs) override;
    bool isDraft(const QObject *doc) const override { return mDrafts.contains(doc); }
    QStringList interruptedDrafts() const override {
        return mPreferences.contestMode ? mDrafts.interrupted() : QStringList{};
    }
    bool restoreDraft(QObject *doc, const QString &path, DraftPosition *position) override;
    void releaseDraft(const QObject *doc, const DraftPosition *position) override {
        mDrafts.release(doc, position);
    }
    bool saveDraft(const QObject *doc, const DraftPosition &position,
                   const WriteDraft &write, QString &error) override {
        return mDrafts.save(doc, position, write, error);
    }
    QString draftExecutable(const QObject *doc, const QString &regularOutput) override {
        return mDrafts.executable(doc, regularOutput);
    }
    bool rememberDraftBuild(const QObject *doc, const QString &source) override {
        return mDrafts.rememberBuild(doc, source);
    }

private:
    QString proposedDirectory() const;
    void watchDocument(QObject *document);
    void setupDraftMenu(const FileWorkflowContext &context);

    struct PendingFile {
        QString path;
        bool direct = false;
    };
    QHash<const QObject *, PendingFile> mPendingFiles;
    ContestDrafts mDrafts;
    CodeNaming::Preferences mPreferences;
    QTranslator mTranslator;
    QDockWidget *mDock = nullptr;
    QMenu *mDraftMenu = nullptr;
    QAction *mReopen = nullptr;
    QAction *mLastBuild = nullptr;
    QAction *mDraftSeparator = nullptr;
};

#endif
