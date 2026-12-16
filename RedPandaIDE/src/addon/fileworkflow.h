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
#ifndef FILEWORKFLOW_H
#define FILEWORKFLOW_H

#include <QPointer>
#include <QString>
#include <QStringList>
#include <QtPlugin>
#include <functional>
#include <optional>

class QMainWindow;
class QAction;
class QMenu;
class QFileDevice;

struct StandaloneFile {
    QPointer<QObject> editor;
    QString filename;
    QString text;
};

struct DraftPosition {
    int line = -1;
    int column = -1;
    int top = 0;
    int left = 0;
};

struct FileWorkflowContext {
    QMainWindow *window;
    QMenu *viewMenu;
    QString settingsFile;
    std::function<StandaloneFile()> currentFile;
    std::function<bool(QObject *, const QString &)> saveFileAs;
    std::function<QString()> defaultSuffix;
    QMenu *fileMenu = nullptr;
    std::function<bool(const QString &)> isOpen;
    std::function<bool(const QString &)> reopenDraft;
    QAction *fileMenuAnchor = nullptr;
};

class FileWorkflow {
public:
    virtual ~FileWorkflow() = default;
    virtual void activate(const FileWorkflowContext &context, bool showPanel) = 0;
    virtual void deactivate() = 0;

    // Only newly created standalone documents receive this notification.
    virtual void newFile(QObject *document, const QString &filename, int number) = 0;
    virtual QString suggestedPath(const QObject *document) const = 0;
    // An empty result leaves the editor's regular Save/Save As workflow in charge.
    virtual std::optional<bool> firstSave(const QObject *document, bool force,
            const std::function<bool(const QString &)> &saveAs) = 0;

    // Draft ownership is explicit. Opening an arbitrary source never opts it in.
    virtual bool isDraft(const QObject *document) const = 0;
    virtual QStringList interruptedDrafts() const = 0;
    virtual bool restoreDraft(QObject *document, const QString &path, DraftPosition *position = nullptr) = 0;
    virtual void releaseDraft(const QObject *document, const DraftPosition *position = nullptr) = 0;
    using WriteDraft = std::function<bool(QFileDevice &, QString &)>;
    virtual bool saveDraft(const QObject *document, const DraftPosition &position,
                           const WriteDraft &write, QString &error) = 0;
    virtual QString draftExecutable(const QObject *document, const QString &regularOutput) = 0;
    virtual bool rememberDraftBuild(const QObject *document, const QString &source) = 0;
};

#define FileWorkflow_iid "org.redpanda-cpp.FileWorkflow/2.0"
Q_DECLARE_INTERFACE(FileWorkflow, FileWorkflow_iid)
#endif
