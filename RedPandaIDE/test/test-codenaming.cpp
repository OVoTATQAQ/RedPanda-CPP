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
#include <QtTest>
#include <QTemporaryDir>
#include <QSettings>
#include <QFile>
#include <QDir>
#include <QProcess>
#include <cstdlib>
#include "plugins/sessionai/codenaming.h"
#include "plugins/sessionai/contestdrafts.h"

static bool writeSource(QFileDevice &file, QString &)
{
    const QByteArray source("int main() { return 42; }\n");
    return file.open(QIODevice::WriteOnly) && file.write(source) == source.size();
}

class TestCodeNaming : public QObject {
    Q_OBJECT
private slots:
    void simultaneousDrafts() {
        QTemporaryDir root;
        QVERIFY(root.isValid());
        ContestDrafts a, b;
        a.init(root.filePath("settings.ini"));
        b.init(root.filePath("settings.ini"));
        QObject first, second;
        a.create(&first, root.path(), "c");
        b.create(&second, root.path(), "cpp");
        QVERIFY(a.path(&first).endsWith("/01.c"));
        QVERIFY(b.path(&second).endsWith("/01.cpp"));
        QString error;
        QVERIFY2(a.save(&first, {}, writeSource, error), qPrintable(error));
        QVERIFY2(b.save(&second, {}, writeSource, error), qPrintable(error));
        QVERIFY(b.path(&second).endsWith("/02.cpp"));
        QVERIFY(a.recent({}).isEmpty());
        QVERIFY(b.interrupted().isEmpty());
        QObject third;
        QVERIFY(!b.restore(&third, a.path(&first), nullptr));
        const QString firstPath = a.path(&first);
        a.release(&first);
        QCOMPARE(b.recent({}), QStringList{firstPath});
        QVERIFY(b.restore(&third, firstPath, nullptr));
        b.clear();
        QVERIFY(a.interrupted().isEmpty());
        QCOMPARE(a.recent({}).count(), 2);
    }
    void interruptedDraft() {
        const QString childRoot = qEnvironmentVariable("REDPANDA_TEST_DRAFT_DIRECTORY");
        if (!childRoot.isEmpty()) {
            // Imitate a crash after autosave. Do not run destructors or save
            // the normal session file, and never terminate a user's IDE.
            ContestDrafts drafts;
            QObject document;
            drafts.init(QDir(childRoot).filePath("settings.ini"));
            drafts.create(&document, childRoot, "cpp");
            QString error;
            const bool saved = drafts.save(&document, {0, 6, 0, 0}, writeSource, error);
            std::_Exit(saved ? 0 : 1);
        }
        QTemporaryDir root;
        QVERIFY(root.isValid());
        QProcess child;
        auto env = QProcessEnvironment::systemEnvironment();
        env.insert("REDPANDA_TEST_DRAFT_DIRECTORY", root.path());
        child.setProcessEnvironment(env);
        child.start(QCoreApplication::applicationFilePath(), {"interruptedDraft"});
        QVERIFY(child.waitForFinished(15000));
        QCOMPARE(child.exitStatus(), QProcess::NormalExit);
        QCOMPARE(child.exitCode(), 0);
        ContestDrafts restored;
        restored.init(root.filePath("settings.ini"));
        const auto paths = restored.interrupted();
        QCOMPARE(paths.count(), 1);
        QObject document;
        DraftPosition position;
        QVERIFY(restored.restore(&document, paths.first(), &position));
        QCOMPARE(position.column, 6);
        QFile file(paths.first());
        QVERIFY(file.open(QIODevice::ReadOnly));
        QCOMPARE(file.readAll(), QByteArray("int main() { return 42; }\n"));
        restored.release(&document, &position);
        QVERIFY(restored.interrupted().isEmpty());
        QCOMPARE(restored.recent({}), paths);
    }
    void distinctSessions() {
        QTemporaryDir root;
        QVERIFY(root.isValid());
        QString a = CodeNaming::createSessionDirectory(root.path());
        QString b = CodeNaming::createSessionDirectory(root.path());
        QVERIFY(!a.isEmpty());
        QVERIFY(a != b);
        QVERIFY(QDir(a).exists());
        QVERIFY(QDir(b).exists());
    }
    void occupiedRoot() {
        QTemporaryDir root;
        QFile file(root.filePath("file"));
        QVERIFY(file.open(QIODevice::WriteOnly));
        file.close();
        QString error;
        QVERIFY(CodeNaming::createSessionDirectory(file.fileName(), &error).isEmpty());
        QVERIFY(!error.isEmpty());
    }
    void reserveWithoutOverwrite() {
        QTemporaryDir root;
        QString requested = root.filePath("binary_search.cpp");
        QFile original(requested);
        QVERIFY(original.open(QIODevice::WriteOnly));
        original.write("old code");
        original.close();
        QString second = CodeNaming::reserveFile(requested);
        QString third = CodeNaming::reserveFile(requested);
        QCOMPARE(second, root.filePath("binary_search_1.cpp"));
        QCOMPARE(third, root.filePath("binary_search_2.cpp"));
        QVERIFY(original.open(QIODevice::ReadOnly));
        QCOMPARE(original.readAll(), QByteArray("old code"));
        QVERIFY(CodeNaming::reserveFile(root.filePath("missing/file.cpp")).isEmpty());
    }
    void configurableDirectories() {
        QTemporaryDir root;
        QString daily = CodeNaming::createSaveDirectory(root.path(), CodeNaming::FolderRule::PerDay);
        QCOMPARE(daily, root.filePath(QDate::currentDate().toString("yyyy-MM-dd")));
        QCOMPARE(CodeNaming::createSaveDirectory(root.path(), CodeNaming::FolderRule::PerDay), daily);
        QCOMPARE(CodeNaming::createSaveDirectory(root.path(), CodeNaming::FolderRule::Fixed), root.path());
        QString session = CodeNaming::createSaveDirectory(root.path(), CodeNaming::FolderRule::PerSession);
        QVERIFY(!session.isEmpty());
        QVERIFY(session != daily && session != root.path());
        QVERIFY(QDir(session).exists());
        QString error;
        QVERIFY(CodeNaming::createSaveDirectory("relative/path", CodeNaming::FolderRule::Fixed, &error).isEmpty());
        QVERIFY(!error.isEmpty());
    }
    void invalidLegacyPreferences() {
        QTemporaryDir root;
        const QString config = root.filePath("settings.ini");
        QSettings settings(config, QSettings::IniFormat);
        settings.setValue("Editor/new_file_save_root", "relative/path");
        settings.setValue("Editor/new_file_folder_rule", 99);
        settings.setValue("Editor/new_file_name_rule", -1);
        const auto prefs = CodeNaming::Preferences::load(config);
        QCOMPARE(prefs.root, CodeNaming::defaultSaveRoot());
        QCOMPARE(prefs.folderRule, CodeNaming::FolderRule::PerSession);
        QCOMPARE(prefs.filenameRule, CodeNaming::FilenameRule::Numbered);
        QVERIFY(prefs.directSave);
        QVERIFY(!prefs.contestMode);
        settings.setValue("Editor/new_file_save_root", "~/Desktop/code/Contest");
        settings.setValue("Editor/contest_drafts", true);
        settings.sync();
        const auto portable = CodeNaming::Preferences::load(config);
        QCOMPARE(portable.root, QDir::home().filePath("Desktop/code/Contest"));
        QVERIFY(portable.contestMode);
    }
    void configurableDefaultNames() {
        QCOMPARE(CodeNaming::defaultFileStem(CodeNaming::FilenameRule::Numbered, 17), QString("untitled17"));
        QString timestamp = CodeNaming::defaultFileStem(CodeNaming::FilenameRule::Timestamp, 17);
        QVERIFY(timestamp.startsWith("code_"));
        QVERIFY(timestamp.endsWith("_17"));
        QVERIFY(!timestamp.contains('/') && !timestamp.contains(':'));
    }
    void untrustedNames() {
        QCOMPARE(CodeNaming::safeStem("../../a/b: c?*"), QString("a_b_c"));
        QCOMPARE(CodeNaming::safeStem("CON"), QString("code_CON"));
        QCOMPARE(CodeNaming::safeStem("lpt1"), QString("code_lpt1"));
        QCOMPARE(CodeNaming::safeStem("..."), QString());
        QCOMPARE(CodeNaming::safeStem(QString(200, 'a')).size(), 80);
        QCOMPARE(CodeNaming::safeStem("binary_search"), QString("binary_search"));
    }
};
QTEST_GUILESS_MAIN(TestCodeNaming)
#include "test-codenaming.moc"
