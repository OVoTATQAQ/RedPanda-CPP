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
#include "test_editor_session_save.h"
#include "fileworkflowfixture.h"
#include "src/systemconsts.h"
#include "src/settings/editorsettings.h"
#include <QtTest>
#include <QCheckBox>
#include <QComboBox>
#include <QCryptographicHash>
#include <QDockWidget>
#include <QFileDialog>
#include <QLineEdit>
#include <QMessageBox>
#include <QPlainTextEdit>
#include <QPushButton>
#include <QScopeGuard>
#include <QTimer>

static void enableContest(const QTemporaryDir &root)
{
    QSettings settings(root.filePath("settings.ini"), QSettings::IniFormat);
    settings.setValue("Plugins/sessionAI", true);
    settings.setValue("Editor/contest_drafts", true);
    settings.setValue("Editor/new_file_save_root", root.filePath("code"));
}

static QByteArray readDraft(const QString &path)
{
    QFile file(path);
    return file.open(QIODevice::ReadOnly) ? file.readAll() : QByteArray();
}

void TestEditorSessionSave::draftIdleSaveAndRecovery()
{
    QTemporaryDir root;
    enableContest(root);
    QString path;
    {
        init_editor();
        FileWorkflowFixture host(root, mEditor.get());
        QVERIFY(host.loader.active());
        host.newFile(mEditor.get());
        QVERIFY(mEditor->isContestDraft());
        path = mEditor->suggestedSaveName();
        QCOMPARE(path, root.filePath("code/" + QDate::currentDate().toString("yyyy-MM-dd") + "/01.cpp"));
        QVERIFY(!QDir(root.filePath("code")).exists());
        QTest::qWait(2150);
        QVERIFY(!QFileInfo::exists(path));
        mEditor->setSelText(QString::fromUtf8("// 草稿\nint main() { return 42; }"));
        QVERIFY(mEditor->modified());
        QVERIFY(!QFileInfo::exists(path));
        QTRY_VERIFY_WITH_TIMEOUT(!mEditor->modified(), 5000);
        QVERIFY(!mEditor->isNew());
        QCOMPARE(mEditor->filename(), path);
        QVERIFY(readDraft(path).contains(QString::fromUtf8("草稿").toUtf8()));
        mEditor->selectAll();
        mEditor->setSelText("int x;");
        QVERIFY(mEditor->save(false, false));
        QCOMPARE(readDraft(path).trimmed(), QByteArray("int x;"));
        QVERIFY(!QFileInfo::exists(QFileInfo(path).absoluteDir().filePath("02.cpp")));
        mEditor->undo();
        QVERIFY(mEditor->text().contains("42"));
        mEditor->redo();
        QVERIFY(!mEditor->text().contains("42"));
    }
    init_editor();
    FileWorkflowFixture restored(root, mEditor.get());
    mEditor->setFilename(path);
    mEditor->setIsNew(false);
    QVERIFY(!mEditor->isContestDraft());
    QVERIFY(mEditor->restoreContestDraft());
    QVERIFY(mEditor->isContestDraft());
    QVERIFY(!mEditor->canAutoSave());
}

void TestEditorSessionSave::draftCollisionAndCache()
{
    QTemporaryDir root;
    enableContest(root);
    init_editor();
    FileWorkflowFixture host(root, mEditor.get());
    host.newFile(mEditor.get());
    auto workflow = host.loader.active();
    QObject other;
    workflow->newFile(&other, "untitled2.c", 2);
    QVERIFY(workflow->suggestedPath(&other).endsWith("/02.c"));
    const QString taken = mEditor->suggestedSaveName();
    QVERIFY(QDir().mkpath(QFileInfo(taken).absolutePath()));
    QFile file(taken);
    QVERIFY(file.open(QIODevice::NewOnly | QIODevice::WriteOnly));
    file.write("other solution");
    file.close();
    mEditor->loadContent(QString("int main() {}"));
    QVERIFY(mEditor->saveContestDraft(false));
    QVERIFY(mEditor->filename().endsWith("/03.cpp"));
    QCOMPARE(readDraft(taken), QByteArray("other solution"));
    const QString output = mEditor->executablePath(root.filePath("03.exe"));
    QVERIFY(output.endsWith(".exe"));
    QVERIFY(QFileInfo(output).absoluteDir().exists());
    QVERIFY(!output.startsWith(root.path()));
    QCOMPARE(mEditor->executablePath(root.filePath("03.exe")), output);
    QVERIFY(workflow->draftExecutable(&other, root.filePath("02.exe")) != output);
    QFile previous(output);
    QVERIFY(previous.open(QIODevice::NewOnly | QIODevice::WriteOnly));
    previous.close();
    mEditor->setSelText("// newer version");
    QVERIFY(mEditor->saveContestDraft(false));
    const QString next = mEditor->executablePath(root.filePath("03.exe"));
    QVERIFY(next != output);
    QVERIFY(!QFileInfo::exists(output));
    QVERIFY(!QFileInfo::exists(next));
}

void TestEditorSessionSave::draftRefusesExternalChanges()
{
    QTemporaryDir root;
    enableContest(root);
    init_editor();
    FileWorkflowFixture host(root, mEditor.get());
    host.newFile(mEditor.get());
    mEditor->setSelText("int first;");
    QVERIFY(mEditor->saveContestDraft(false));
    QFile file(mEditor->filename());
    QVERIFY(file.open(QIODevice::WriteOnly | QIODevice::Truncate));
    file.write("external edit");
    file.close();
    mEditor->setSelText(" int second;");
    QSignalSpy failures(mEditor.get(), &Editor::fileSaveError);
    QVERIFY(!mEditor->saveContestDraft(false));
    QCOMPARE(failures.size(), 1);
    QVERIFY(mEditor->modified());
    QVERIFY(mEditor->text().contains("second"));
    QCOMPARE(readDraft(file.fileName()), QByteArray("external edit"));
    QObject other;
    QVERIFY(!host.loader.active()->restoreDraft(&other, file.fileName()));
}

void TestEditorSessionSave::draftSaveAsAndDisable()
{
    QTemporaryDir root;
    enableContest(root);
    init_editor();
    FileWorkflowFixture host(root, mEditor.get());
    host.newFile(mEditor.get());
    mEditor->setSelText("int x;");
    const QString named = root.filePath("solution.cpp");
    QVERIFY(mEditor->saveAs(named, false));
    QVERIFY(!mEditor->isContestDraft());
    QCOMPARE(mEditor->executablePath("solution.exe"), QString("solution.exe"));
    mEditor->setSelText("int y;");
    QTest::qWait(2200);
    QVERIFY(!readDraft(named).contains("int y;"));
    QVERIFY(mEditor->modified());
    host.newFile(mEditor.get(), 2);
    mEditor->setSelText("int z;");
    host.disable();
    QVERIFY(!mEditor->isContestDraft());
    QCOMPARE(mEditor->suggestedSaveName(), QString("untitled2.cpp"));
    QVERIFY(mEditor->modified());
    QVERIFY(!QDir(root.filePath("code")).exists());
}

void TestEditorSessionSave::draftFolderFailure()
{
    QTemporaryDir root;
    enableContest(root);
    init_editor();
    FileWorkflowFixture host(root, mEditor.get());
    host.newFile(mEditor.get());
    QFile blocker(root.filePath("code"));
    QVERIFY(blocker.open(QIODevice::NewOnly | QIODevice::WriteOnly));
    blocker.close();
    mEditor->setSelText("int keep_me;");
    QVERIFY(!mEditor->saveContestDraft(false));
    QVERIFY(mEditor->modified() && mEditor->isNew());
    QVERIFY(mEditor->text().contains("keep_me"));
    QVERIFY(blocker.remove());
    QVERIFY(mEditor->saveContestDraft(false));
    QVERIFY(readDraft(mEditor->filename()).contains("keep_me"));
}

void TestEditorSessionSave::draftReopenAction()
{
    QTemporaryDir root;
    enableContest(root);
    init_editor();
    QMenu menu, view;
    QMainWindow window;
    QString reopened;
    bool alreadyOpen = true;
    FileWorkflowLoader loader({&window, &view, root.filePath("settings.ini"), {}, {},
            []() -> QString { return "cpp"; }, &menu,
            [&](const QString &) { return alreadyOpen; },
            [&](const QString &path) { reopened = path; return true; }}, nullptr, SESSION_AI_PLUGIN_FILE);
    connect(&loader, &FileWorkflowLoader::activeChanged, mEditor.get(), &Editor::setFileWorkflow);
    loader.restore();
    QVERIFY(loader.active());
    mEditor->setFilename("untitled1.cpp");
    mEditor->setIsNew(true);
    loader.active()->newFile(mEditor->document().get(), "untitled1.cpp", 1);
    mEditor->setSelText("int main() {}");
    QVERIFY(mEditor->saveContestDraft(false));
    QAction *reopen = window.findChild<QAction *>("reopenContestDraft");
    QVERIFY(reopen);
    QCOMPARE(reopen->shortcut(), QKeySequence("Ctrl+Shift+T"));
    reopen->trigger();
    QVERIFY(reopened.isEmpty());
    mEditor->releaseContestDraft(true);
    reopen->trigger();
    QVERIFY(reopened.isEmpty());
    alreadyOpen = false;
    reopen->trigger();
    QCOMPARE(reopened, mEditor->filename());
    loader.toggleAction()->setChecked(false);
    QVERIFY(menu.actions().isEmpty());
}

void TestEditorSessionSave::draftCaretAndOwnership()
{
    QTemporaryDir root;
    enableContest(root);
    init_editor();
    FileWorkflowFixture host(root, mEditor.get());
    host.newFile(mEditor.get());
    mEditor->setSelText("int main() {\n    return 0;\n}");
    QVERIFY(mEditor->saveContestDraft(false));
    const QString path = mEditor->filename();
    mEditor->setCaretPos({5, 1});
    mEditor->releaseContestDraft(true);
    QVERIFY(!mEditor->isContestDraft());
    mEditor->setCaretPos({0, 0});
    QVERIFY(mEditor->restoreContestDraft());
    QCOMPARE(mEditor->caretLine(), 1);
    QCOMPARE(mEditor->caretCh(), 5);
    mEditor->setGetOpennedFunc([this](const QString &) { return mEditor.get(); });
    mEditor->rename(root.filePath("already-open.cpp"));
    QCOMPARE(mEditor->filename(), path);
    QVERIFY(mEditor->isContestDraft());
    mEditor->setInProject(true, false);
    mEditor->setInProject(false, false);
    QVERIFY(!mEditor->isContestDraft());
    QCOMPARE(mEditor->executablePath("file.exe"), QString("file.exe"));
}

void TestEditorSessionSave::draftSharedDocumentDebounce()
{
    QTemporaryDir root;
    enableContest(root);
    init_editor();
    FileWorkflowFixture host(root, mEditor.get());
    host.newFile(mEditor.get());
    Editor other;
    other.setEditorSettings(mEditorSettings.get());
    other.setColorManager(mColorManager.get());
    other.setFilename(mEditor->filename());
    other.setIsNew(true);
    other.setDocument(mEditor->document());
    other.setFileWorkflow(host.loader.active());
    QVERIFY(other.isContestDraft());
    QSignalSpy first(mEditor.get(), &Editor::fileSaved);
    QSignalSpy second(&other, &Editor::fileSaved);
    const QString path = mEditor->suggestedSaveName();
    mEditor->setSelText("int x;");
    QTest::qWait(1250);
    other.setSelText("int y;");
    QTest::qWait(1000);
    QVERIFY(!QFileInfo::exists(path));
    QTRY_VERIFY_WITH_TIMEOUT(!other.modified(), 4000);
    QCOMPARE(first.count() + second.count(), 1);
    QVERIFY(readDraft(path).contains("int x;"));
    QVERIFY(readDraft(path).contains("int y;"));
}

void TestEditorSessionSave::draftRecoveryRecordFailure()
{
    QTemporaryDir root;
    enableContest(root);
    init_editor();
    FileWorkflowFixture host(root, mEditor.get());
    host.newFile(mEditor.get());
    const QString path = mEditor->suggestedSaveName();
    const QString meta = root.filePath("contest-drafts/" + QString::fromLatin1(
            QCryptographicHash::hash(path.toUtf8(), QCryptographicHash::Sha256).toHex()) + ".json");
    QVERIFY(QDir().mkpath(meta));
    mEditor->setSelText("int keep;");
    QVERIFY(!mEditor->saveContestDraft(false));
    QVERIFY(readDraft(path).contains("int keep;"));
    QVERIFY(mEditor->isNew() && mEditor->modified());
    QVERIFY(QDir().rmdir(meta));
    QVERIFY(mEditor->saveContestDraft(false));
    QCOMPARE(mEditor->filename(), path);
    QCOMPARE(QFileInfo(path).dir().entryList({"*.cpp"}, QDir::Files).count(), 1);
    QVERIFY(QFileInfo(meta).isFile());
}

void TestEditorSessionSave::draftInteractiveRetryAndCancel()
{
    QTemporaryDir root;
    enableContest(root);
    init_editor();
    FileWorkflowFixture host(root, mEditor.get());
    host.newFile(mEditor.get());
    QFile blocker(root.filePath("code"));
    QVERIFY(blocker.open(QIODevice::NewOnly | QIODevice::WriteOnly));
    blocker.close();
    mEditor->setSelText("int pending;");
    QTimer::singleShot(0, []() {
        if (auto box = qobject_cast<QMessageBox *>(QApplication::activeModalWidget()))
            box->button(QMessageBox::Cancel)->click();
    });
    QVERIFY(!mEditor->saveContestDraft(true));
    QVERIFY(mEditor->isNew() && mEditor->modified());
    QVERIFY(mEditor->text().contains("pending"));
    QTimer::singleShot(0, [&blocker]() {
        if (auto box = qobject_cast<QMessageBox *>(QApplication::activeModalWidget())) {
            const bool cleared = blocker.remove();
            box->button(cleared ? QMessageBox::Retry : QMessageBox::Cancel)->click();
        }
    });
    QVERIFY(mEditor->saveContestDraft(true));
    QVERIFY(readDraft(mEditor->filename()).contains("pending"));
}

void TestEditorSessionSave::draftBuildPreview()
{
    QTemporaryDir root;
    enableContest(root);
    init_editor();
    QMenu menu, view;
    QMainWindow window;
    FileWorkflowLoader loader({&window, &view, root.filePath("settings.ini"),
            [this]() -> StandaloneFile { return {mEditor.get(), mEditor->filename(), mEditor->text()}; },
            {}, []() -> QString { return "cpp"; }, &menu, {},
            [](const QString &) { return false; }}, nullptr, SESSION_AI_PLUGIN_FILE);
    connect(&loader, &FileWorkflowLoader::activeChanged, mEditor.get(), &Editor::setFileWorkflow);
    loader.restore();
    QVERIFY(loader.active());
    mEditor->setFilename("untitled1.cpp");
    mEditor->setIsNew(true);
    loader.active()->newFile(mEditor->document().get(), mEditor->filename(), 1);
    mEditor->setSelText(QString::fromUtf8("// 答案\nint main() { return 7; }"));
    QVERIFY(mEditor->saveContestDraft(false));
    QVERIFY(loader.active()->rememberDraftBuild(mEditor->document().get(), mEditor->text()));
    mEditor->selectAll();
    mEditor->setSelText("broken source");
    QVERIFY(mEditor->saveContestDraft(false));
    mEditor->releaseContestDraft(true);
    QVERIFY(mEditor->restoreContestDraft());
    QAction *action = window.findChild<QAction *>("lastContestBuild");
    QVERIFY(action);
    action->trigger();
    auto preview = window.findChild<QPlainTextEdit *>("lastContestBuildSource");
    QVERIFY(preview && preview->isReadOnly());
    QVERIFY(preview->toPlainText().contains(QString::fromUtf8("答案")));
    QVERIFY(preview->toPlainText().contains("return 7"));
    QVERIFY(mEditor->text().contains("broken source"));
    QCOMPARE(readDraft(mEditor->filename()).trimmed(), QByteArray("broken source"));
}

void TestEditorSessionSave::backupShorterContents()
{
    QTemporaryDir root;
    init_editor();
    mEditorSettings->setEnableEditTempBackup(true);
    mEditor->setFilename(root.filePath("test.cpp"));
    mEditor->setIsNew(false);
    mEditor->loadContent(QString("long initial content"));
    mEditor->setAutoBackupEnabled(true);
    const auto files = QDir(root.path()).entryList({"*.editbackup"}, QDir::Files);
    QCOMPARE(files.size(), 1);
    const QString backup = root.filePath(files.first());
    QVERIFY(readDraft(backup).contains("long initial content"));
    mEditor->selectAll();
    mEditor->setSelText("abc");
    QTRY_COMPARE_WITH_TIMEOUT(readDraft(backup).trimmed(), QByteArray("abc"), 7500);
    mEditor->setAutoBackupEnabled(false);
    QVERIFY(!QFileInfo::exists(backup));
}

static void useFixedFolder(const QTemporaryDir &root, bool direct = true)
{
    QSettings settings(root.filePath("settings.ini"), QSettings::IniFormat);
    settings.setValue("Editor/new_file_save_root", root.path());
    settings.setValue("Editor/new_file_folder_rule", 2);
    settings.setValue("Editor/new_file_auto_save", direct);
}

void TestEditorSessionSave::saveNewAndUpdate()
{
    init_editor();
    QTemporaryDir root;
    useFixedFolder(root);
    FileWorkflowFixture host(root, mEditor.get());
    host.enable();
    QVERIFY(host.loader.active());
    host.newFile(mEditor.get());
    QString name = root.filePath("untitled1.cpp");
    QCOMPARE(mEditor->suggestedSaveName(), name);
    mEditor->loadContent(QString("int main() { return 0; }"));
    QVERIFY(mEditor->save(false, false));
    QVERIFY(!mEditor->isNew());
    QCOMPARE(mEditor->filename(), name);
    host.disable();
    mEditor->loadContent(QString("int main() { return 1; }"));
    QVERIFY(mEditor->save(false, false));
    QFile result(name);
    QVERIFY(result.open(QIODevice::ReadOnly));
    QVERIFY(result.readAll().contains("return 1"));
    QVERIFY(!QFile::exists(root.filePath("untitled1_1.cpp")));
}

void TestEditorSessionSave::collisionKeepsOriginal()
{
    init_editor();
    QTemporaryDir root;
    useFixedFolder(root);
    FileWorkflowFixture host(root, mEditor.get());
    host.enable();
    QVERIFY(host.loader.active());
    host.newFile(mEditor.get());
    QFile original(root.filePath("untitled1.cpp"));
    QVERIFY(original.open(QIODevice::WriteOnly));
    original.write("previous code");
    original.close();
    mEditor->loadContent(QString("int main() {}"));
    QVERIFY(mEditor->save(false, false));
    QCOMPARE(mEditor->filename(), root.filePath("untitled1_1.cpp"));
    QVERIFY(original.open(QIODevice::ReadOnly));
    QCOMPARE(original.readAll(), QByteArray("previous code"));
}

void TestEditorSessionSave::settingsRoundTrip()
{
    init_editor();
    QTemporaryDir root;
    {
        FileWorkflowFixture host(root, mEditor.get());
        host.enable();
        QVERIFY(host.loader.active());
        host.window.findChild<QLineEdit *>("newFileSaveRoot")->setText(root.filePath("daily"));
        host.window.findChild<QComboBox *>("newFileFolderRule")->setCurrentIndex(1);
        host.window.findChild<QComboBox *>("newFileNameRule")->setCurrentIndex(1);
        host.window.findChild<QCheckBox *>("newFileAutoSave")->setChecked(false);
        host.window.findChild<QPushButton *>("applyNewFilePreferences")->click();
    }
    FileWorkflowFixture restored(root, mEditor.get());
    QVERIFY(restored.loader.active());
    QVERIFY(restored.loader.toggleAction()->isChecked());
    restored.newFile(mEditor.get(), 41);
    QFileInfo example(mEditor->suggestedSaveName());
    QCOMPARE(example.absolutePath(), root.filePath("daily/" + QDate::currentDate().toString("yyyy-MM-dd")));
    QVERIFY(example.fileName().startsWith("code_"));
    QVERIFY(example.fileName().endsWith("_41.cpp"));
    QVERIFY(!restored.window.findChild<QCheckBox *>("newFileAutoSave")->isChecked());
}

void TestEditorSessionSave::invalidRulesUseDefaults()
{
    QTemporaryDir root;
    QSettings settings(root.filePath("settings.ini"), QSettings::IniFormat);
    settings.setValue("Editor/new_file_save_root", root.path());
    settings.setValue("Editor/new_file_folder_rule", 99);
    settings.setValue("Editor/new_file_name_rule", -1);
    FileWorkflowFixture host(root);
    host.enable();
    QVERIFY(host.loader.active());
    QCOMPARE(host.window.findChild<QComboBox *>("newFileFolderRule")->currentIndex(), 0);
    QCOMPARE(host.window.findChild<QComboBox *>("newFileNameRule")->currentIndex(), 0);
    QVERIFY(host.window.findChild<QCheckBox *>("newFileAutoSave")->isChecked());
}

void TestEditorSessionSave::manualFirstSaveCanBeCancelled_data()
{
    QTest::addColumn<bool>("direct");
    QTest::addColumn<bool>("disableBeforeSave");
    QTest::newRow("manual first save") << false << false;
    QTest::newRow("disabled after creating a direct-save file") << true << true;
}

void TestEditorSessionSave::manualFirstSaveCanBeCancelled()
{
    QFETCH(bool, direct);
    QFETCH(bool, disableBeforeSave);
    SystemConsts systemConsts;
    auto originalConsts = pSystemConsts;
    pSystemConsts = &systemConsts;
    auto restoreConsts = qScopeGuard([originalConsts]() { pSystemConsts = originalConsts; });
    init_editor();
    QTemporaryDir root;
    useFixedFolder(root, direct);
    FileWorkflowFixture host(root, mEditor.get());
    host.enable();
    QVERIFY(host.loader.active());
    host.newFile(mEditor.get());
    mEditor->loadContent(QString("int main() {}"));
    if (disableBeforeSave)
        host.disable();
    const QString suggestion = disableBeforeSave ? QString("untitled1.cpp") : root.filePath("untitled1.cpp");
    QCOMPARE(mEditor->suggestedSaveName(), suggestion);
    QApplication::setAttribute(Qt::AA_DontUseNativeDialogs);
    QString shownPath;
    QTimer::singleShot(0, [&shownPath]() {
        if (auto dialog = qobject_cast<QFileDialog *>(QApplication::activeModalWidget())) {
            shownPath = dialog->selectedFiles().value(0);
            dialog->reject();
        }
    });
    QVERIFY(!mEditor->save(false, false));
    QCOMPARE(shownPath, QFileInfo(suggestion).absoluteFilePath());
    QVERIFY(mEditor->isNew());
    QVERIFY(!QFile::exists(root.filePath("untitled1.cpp")));
    QVERIFY(mEditor->text().contains("int main()"));
}

void TestEditorSessionSave::toggleLifecycle()
{
    init_editor();
    QTemporaryDir root;
    const QString codeRoot = root.filePath("code");
    {
        FileWorkflowFixture host(root, mEditor.get());
        QVERIFY(!host.loader.active());
        QVERIFY(!host.loader.toggleAction()->isChecked());
        QVERIFY(host.viewMenu.actions().isEmpty());
        host.newFile(mEditor.get());
        QVERIFY(!QFileInfo::exists(codeRoot));
        host.enable();
        QVERIFY(host.loader.active());
        QCOMPARE(mEditor->suggestedSaveName(), mEditor->filename());
        host.newFile(mEditor.get(), 2);
        const QString firstFolder = QFileInfo(mEditor->suggestedSaveName()).absolutePath();
        QVERIFY(!QDir(codeRoot).exists());
        QPointer<QDockWidget> panel = host.window.findChild<QDockWidget *>("AIFileNameDock");
        QVERIFY(panel);
        QCOMPARE(host.viewMenu.actions().size(), 1);
        host.disable();
        QVERIFY(panel.isNull());
        QVERIFY(host.viewMenu.actions().isEmpty());
        QCOMPARE(mEditor->suggestedSaveName(), QString("untitled2.cpp"));
        host.enable();
        QVERIFY(host.loader.active());
        QCOMPARE(mEditor->suggestedSaveName(), QString("untitled2.cpp"));
        host.newFile(mEditor.get(), 3);
        QCOMPARE(QFileInfo(mEditor->suggestedSaveName()).absolutePath(), firstFolder);
        QCOMPARE(host.viewMenu.actions().size(), 1);
        host.disable();
    }
    FileWorkflowFixture restored(root);
    QVERIFY(!restored.loader.active());
    QVERIFY(restored.viewMenu.actions().isEmpty());
    QVERIFY(!QDir(codeRoot).exists());
}

#ifndef REDPANDA_STATIC_FILE_PLUGIN
void TestEditorSessionSave::missingPluginRestoresStock()
{
    QTemporaryDir root;
    const QString config = root.filePath("settings.ini");
    QSettings settings(config, QSettings::IniFormat);
    settings.setValue("Plugins/sessionAI", true);
    QMainWindow window;
    QMenu viewMenu;
    FileWorkflowLoader loader({&window, &viewMenu, config, {}, {}, {}}, nullptr, root.filePath("missing"));
    QSignalSpy errors(&loader, &FileWorkflowLoader::loadFailed);
    loader.restore();
    QCOMPARE(errors.count(), 1);
    QVERIFY(!loader.active());
    QVERIFY(!loader.toggleAction()->isChecked());
    QVERIFY(viewMenu.actions().isEmpty());
    QVERIFY(!settings.value("Plugins/sessionAI").toBool());
}
#endif
