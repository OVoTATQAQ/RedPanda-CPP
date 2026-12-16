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
#include "sessionaiplugin.h"
#include "aifilenamewidget.h"
#include "editornewfileswidget.h"
#include <QApplication>
#include <QAction>
#include <QClipboard>
#include <QDateTime>
#include <QDialog>
#include <QDialogButtonBox>
#include <QDir>
#include <QDockWidget>
#include <QFile>
#include <QFileInfo>
#include <QFontDatabase>
#include <QMainWindow>
#include <QMenu>
#include <QPlainTextEdit>
#include <QPushButton>
#include <QSettings>
#include <QLocale>
#include <QMessageBox>
#include <QTabWidget>
#include <QStatusBar>
#include <QUuid>
#include <QVariant>
#include <QVBoxLayout>

void SessionAiPlugin::activate(const FileWorkflowContext &context, bool showPanel)
{
#ifdef QT_STATICPLUGIN
    Q_INIT_RESOURCE(sessionai_qmake_qmake_qm_files);
#endif
    QSettings settings(context.settingsFile, QSettings::IniFormat);
    const QString language = settings.value("Environment/language", QLocale::system().name()).toString();
    if (mTranslator.load("sessionai_" + language, ":/i18n/"))
        qApp->installTranslator(&mTranslator);
    mPreferences = CodeNaming::Preferences::load(context.settingsFile);
    mDock = new QDockWidget(tr("Session folders and AI filenames"), context.window);
    mDock->setObjectName("AIFileNameDock");
    auto tabs = new QTabWidget(mDock);
    auto files = new EditorNewFilesWidget(mPreferences, context.settingsFile, context.defaultSuffix, tabs);
    tabs->addTab(files, tr("New File Saving"));
    tabs->addTab(new AiFilenameWidget(context, tabs), tr("AI filename"));
    mDock->setWidget(tabs);
    if (!context.window->restoreDockWidget(mDock)) {
        context.window->addDockWidget(Qt::RightDockWidgetArea, mDock);
        mDock->hide();
    }
    context.viewMenu->addAction(mDock->toggleViewAction());
    if (showPanel)
        mDock->show();
    mDrafts.init(context.settingsFile);
    setupDraftMenu(context);
    connect(files, &EditorNewFilesWidget::preferencesApplied, mDock, [this]() {
        if (mReopen) mReopen->setVisible(mPreferences.contestMode);
        if (mLastBuild) mLastBuild->setVisible(mPreferences.contestMode);
        if (mDraftSeparator) mDraftSeparator->setVisible(mPreferences.contestMode);
        if (mDraftMenu) mDraftMenu->menuAction()->setVisible(mPreferences.contestMode);
    });
}

void SessionAiPlugin::deactivate()
{
    // The dock owns both pages, the view-menu action and the network manager.
    delete mReopen;
    mReopen = nullptr;
    delete mLastBuild;
    mLastBuild = nullptr;
    delete mDraftSeparator;
    mDraftSeparator = nullptr;
    delete mDraftMenu;
    mDraftMenu = nullptr;
    delete mDock;
    mDock = nullptr;
    mPendingFiles.clear();
    mDrafts.clear();
    qApp->removeTranslator(&mTranslator);
#ifdef QT_STATICPLUGIN
    Q_CLEANUP_RESOURCE(sessionai_qmake_qmake_qm_files);
#endif
}

void SessionAiPlugin::setupDraftMenu(const FileWorkflowContext &context)
{
    if (!context.fileMenu || !context.reopenDraft)
        return;
    mReopen = new QAction(tr("Reopen closed contest draft"), mDock);
    mReopen->setObjectName("reopenContestDraft");
    mReopen->setShortcut(QKeySequence("Ctrl+Shift+T"));
    context.fileMenu->insertAction(context.fileMenuAnchor, mReopen);
    mDraftMenu = new QMenu(tr("Recent contest drafts"), mDock);
    mDraftMenu->setObjectName("recentContestDrafts");
    context.fileMenu->insertMenu(context.fileMenuAnchor, mDraftMenu);
    mLastBuild = new QAction(tr("View last successfully compiled source"), mDock);
    mLastBuild->setObjectName("lastContestBuild");
    context.fileMenu->insertAction(context.fileMenuAnchor, mLastBuild);
    if (context.fileMenuAnchor) {
        mDraftSeparator = context.fileMenu->insertSeparator(context.fileMenuAnchor);
        mDraftSeparator->setVisible(mPreferences.contestMode);
    }
    mReopen->setVisible(mPreferences.contestMode);
    mLastBuild->setVisible(mPreferences.contestMode);
    mDraftMenu->menuAction()->setVisible(mPreferences.contestMode);

    connect(mLastBuild, &QAction::triggered, mDock, [this, context]() {
        const QString path = context.currentFile ? context.currentFile().filename : QString();
        const QString text = mDrafts.lastBuild(path);
        if (text.isEmpty()) {
            context.window->statusBar()->showMessage(tr("No successful build saved for this draft yet."), 5000);
            return;
        }
        auto dialog = new QDialog(mDock);
        dialog->setAttribute(Qt::WA_DeleteOnClose);
        dialog->setWindowTitle(tr("Last successful build of %1 (read-only)").arg(QFileInfo(path).fileName()));
        auto layout = new QVBoxLayout(dialog);
        auto preview = new QPlainTextEdit(dialog);
        preview->setObjectName("lastContestBuildSource");
        preview->setReadOnly(true);
        preview->setLineWrapMode(QPlainTextEdit::NoWrap);
        preview->setFont(QFontDatabase::systemFont(QFontDatabase::FixedFont));
        preview->setPlainText(text);
        layout->addWidget(preview);
        auto buttons = new QDialogButtonBox(QDialogButtonBox::Close, dialog);
        auto copy = buttons->addButton(tr("Copy all code"), QDialogButtonBox::ActionRole);
        connect(copy, &QPushButton::clicked, dialog, [text]() { QApplication::clipboard()->setText(text); });
        connect(buttons, &QDialogButtonBox::rejected, dialog, &QDialog::reject);
        layout->addWidget(buttons);
        dialog->resize(780, 540);
        dialog->show();
    });

    connect(mReopen, &QAction::triggered, mDock, [this, context]() {
        const QStringList paths = mDrafts.recent(context.isOpen);
        if (paths.isEmpty()) {
            context.window->statusBar()->showMessage(tr("No closed contest drafts."), 4000);
            return;
        }
        context.reopenDraft(paths.first());
    });
    connect(mDraftMenu, &QMenu::aboutToShow, mDock, [this, context]() {
        mDraftMenu->clear();
        for (const QString &path : mDrafts.recent(context.isOpen)) {
            const QFileInfo info(path);
            QAction *action = mDraftMenu->addAction(info.dir().dirName() + "  /  " + info.fileName());
            action->setToolTip(QDir::toNativeSeparators(path));
            connect(action, &QAction::triggered, mDock, [context, path]() { context.reopenDraft(path); });
        }
        if (mDraftMenu->isEmpty())
            mDraftMenu->addAction(tr("No closed contest drafts."))->setEnabled(false);
    });
}

QString SessionAiPlugin::proposedDirectory() const
{
    QDir root(mPreferences.root);
    if (mPreferences.folderRule == CodeNaming::FolderRule::Fixed)
        return root.absolutePath();
    if (mPreferences.folderRule == CodeNaming::FolderRule::PerDay)
        return root.filePath(QDate::currentDate().toString("yyyy-MM-dd"));

    // Reuse the same proposal across plugin toggles. Create it only on save.
    static constexpr auto key = "sessionAiLaunchDirectories";
    QVariantMap folders = qApp->property(key).toMap();
    QString directory = folders.value(mPreferences.root).toString();
    if (directory.isEmpty()) {
        directory = root.filePath(QDateTime::currentDateTime().toString("yyyy-MM-dd_HH-mm-ss-zzz")
                + "_" + QUuid::createUuid().toString(QUuid::WithoutBraces).left(8));
        folders.insert(mPreferences.root, directory);
        qApp->setProperty(key, folders);
    }
    return directory;
}

void SessionAiPlugin::watchDocument(QObject *document)
{
    connect(document, &QObject::destroyed, mDock, [this](QObject *doc) {
        mPendingFiles.remove(doc);
        mDrafts.release(doc);
    });
}

bool SessionAiPlugin::restoreDraft(QObject *doc, const QString &path, DraftPosition *position)
{
    if (!mPreferences.contestMode || !mDrafts.restore(doc, path, position))
        return false;
    watchDocument(doc);
    return true;
}

void SessionAiPlugin::newFile(QObject *document, const QString &filename, int number)
{
    const QString suffix = QFileInfo(filename).suffix();
    watchDocument(document);
    if (mPreferences.contestMode && (suffix == "cpp" || suffix == "c")) {
        mDrafts.create(document, mPreferences.root, suffix);
        return;
    }
    QString stem = CodeNaming::defaultFileStem(mPreferences.filenameRule, number);
    if (!suffix.isEmpty())
        stem += "." + suffix;
    mPendingFiles.insert(document, {QDir(proposedDirectory()).filePath(stem), mPreferences.directSave});
}

QString SessionAiPlugin::suggestedPath(const QObject *document) const
{
    if (mDrafts.contains(document))
        return mDrafts.path(document);
    return mPendingFiles.value(document).path;
}

std::optional<bool> SessionAiPlugin::firstSave(const QObject *document, bool force,
        const std::function<bool(const QString &)> &saveAs)
{
    auto it = mPendingFiles.constFind(document);
    if (it == mPendingFiles.constEnd() || (!it->direct && !force))
        return std::nullopt;

    const QDir folder = QFileInfo(it->path).absoluteDir();
    if (!folder.mkpath(".")) {
        QMessageBox::warning(mDock, tr("Code folder"),
                             tr("Cannot create the code folder in %1. New files will use Save As.").arg(folder.path()));
        if (force)
            return false;
        return std::nullopt;
    }
    QString error;
    const QString destination = CodeNaming::reserveFile(it->path, &error);
    if (destination.isEmpty()) {
        QMessageBox::warning(mDock, tr("Save Error"), error);
        return false;
    }
    if (saveAs(destination))
        return true;
    QFile::remove(destination);
    return false;
}
