#include "settingstest.h"

#include <QAccessible>
#include <QPointer>
#include <QSettings>
#include <QSignalSpy>

// The group "Consoles and sharing". No test may open the real file dialog: useFakeFileDialog().
// Passphrases are never printed, so they are compared with QVERIFY.
class TestB : public SettingsTest
{
    Q_OBJECT

    // Everything fits without scrolling
    static constexpr QSize Tall{1280, 900};

    static QObject* useFakeFileDialog(const Stage& stage)
    {
        QQuickItem* loader = stage.item("fileDialog");
        if (!loader) {
            return nullptr;
        }
        loader->setProperty("source", QUrl::fromLocalFile(QFINDTESTDATA("FakeFileDialog.qml")));
        QObject* fake = loader->property("item").value<QObject*>();
        return fake && fake->property("opened").isValid() ? fake : nullptr;
    }

    static QObject* dialog(const Stage& stage, const QString& name)
    {
        return stage.item("credentialDialogs")->findChild<QObject*>(name);
    }

    static bool isOpen(const Stage& stage, const QString& name)
    {
        QObject* found = dialog(stage, name);
        return found && found->property("visible").toBool();
    }

    static QString words(const Stage& stage, const QString& name, const char* property)
    {
        return dialog(stage, name)->property(property).toString();
    }

    static void type(Stage& stage, const QString& field, const QString& text)
    {
        QQuickItem* item = stage.item(field);
        QVERIFY(item && item->isVisible());
        stage.focus(item);
        for (QChar letter : text) {
            QTest::keyClick(stage.window, letter.toLatin1());
        }
    }

    static bool canAccept(const Stage& stage)
    {
        return dialog(stage, "passphraseDialog")->property("acceptEnabled").toBool();
    }

    // The native dialog takes the focus from the window, and it isn't back yet when the answer comes
    static void answerFileDialog(Stage& stage, QObject* fake, const char* answer)
    {
        QFocusEvent out(QEvent::FocusOut, Qt::ActiveWindowFocusReason);
        QCoreApplication::sendEvent(stage.window, &out);
        QVERIFY(!stage.focused());
        fake->setProperty("file", File);
        QVERIFY(QMetaObject::invokeMethod(fake, answer));
        QFocusEvent in(QEvent::FocusIn, Qt::ActiveWindowFocusReason);
        QCoreApplication::sendEvent(stage.window, &in);
        stage.settle();
    }

    // Up to the question for the passphrase
    static void startExport(Stage& stage, QObject* fake)
    {
        stage.click(stage.item("exportFile"));
        answerFileDialog(stage, fake, "accepted");
        QVERIFY(isOpen(stage, "passphraseDialog"));
    }

    static void startImport(Stage& stage, QObject* fake)
    {
        stage.click(stage.item("importFile"));
        stage.settle();
        stage.click(stage.control("Choose a file"));
        answerFileDialog(stage, fake, "accepted");
        QVERIFY(isOpen(stage, "passphraseDialog"));
    }

    static const QUrl File;

private slots:
    void eachRowWritesItsValue_data()
    {
        QTest::addColumn<QString>("name");
        QTest::addColumn<QString>("key");
        QTest::addColumn<QString>("title");
        QTest::newRow("find PCs") << "enableMdns" << "mdns" << "Find PCs on this network";
        QTest::newRow("game settings") << "gameOptimizations" << "gameopts" << "Adjust game settings for streaming";
        QTest::newRow("close the game") << "quitAppAfter" << "quitAppAfter" << "Close the game when I leave";
        QTest::newRow("blocked network") << "detectNetworkBlocking" << "detectnetblocking" << "Warn me if the network blocks streaming";
        QTest::newRow("clipboard") << "isEnabled" << "" << "Share the clipboard";
        QTest::newRow("notifications") << "showNotifications" << "" << "Tell me when something is copied";
    }

    void eachRowWritesItsValue()
    {
        QFETCH(QString, name);
        QFETCH(QString, key);
        QFETCH(QString, title);
        const QByteArray property = name.toLatin1();
        QObject* store = key.isEmpty() ? static_cast<QObject*>(&fakeClipboard()) : prefs();
        fakeClipboard().isEnabled = true;
        const bool before = store->property(property).toBool();

        Stage stage("sharing", Tall);
        QVERIFY2(stage.ready(), qPrintable(stage.error()));
        QVERIFY(stage.item(name + "Row"));
        QCOMPARE(stage.item(name + "Row")->property("title").toString(), title);
        QCOMPARE(stage.item(name)->property("checked").toBool(), before);

        for (bool wanted : {!before, before}) {
            fakeClipboard().writes.clear();
            stage.click(stage.item(name));
            QCOMPARE(store->property(property).toBool(), wanted);
            QCOMPARE(stage.item(name)->property("checked").toBool(), wanted);
            if (key.isEmpty()) {
                QCOMPARE(fakeClipboard().writes, QStringList(QString("%1 %2").arg(name).arg(wanted)));
            } else {
                QCOMPARE(fakeClipboard().writes, QStringList());
                stage.open("app");
                QVERIFY(QSettings().contains(key));
                QCOMPARE(QSettings().value(key).toBool(), wanted);
                stage.open("sharing");
            }
        }
    }

    void viewingWritesNothing()
    {
        fakeClipboard().isEnabled = true;
        fakeClipboard().maxContentSizeMB = 37;
        prefs()->save();
        const auto stored = [] {
            QVariantMap all;
            const QStringList keys = QSettings().allKeys();
            for (const QString& key : keys) {
                all[key] = QSettings().value(key);
            }
            return all;
        };
        const QVariantMap before = stored();
        {
            Stage stage("sharing");
            QVERIFY2(stage.ready(), qPrintable(stage.error()));
            QVERIFY(stage.item("enableMdns"));
            stage.open("app");
        }
        QCOMPARE(stored(), before);
        QCOMPARE(fakeClipboard().writes, QStringList());
        QCOMPARE(fakeComputers().calls, QStringList());
    }

    void searchRestartsWhenPolling()
    {
        Stage stage("sharing", Tall);
        QVERIFY2(stage.ready(), qPrintable(stage.error()));
        QQuickItem* control = stage.item("enableMdns");
        stage.click(control);
        QCOMPARE(prefs()->enableMdns, false);
        QCOMPARE(fakeComputers().calls, QStringList());

        stage.host->setProperty("pollingActive", true);
        stage.click(control);
        QCOMPARE(prefs()->enableMdns, true);
        QCOMPARE(fakeComputers().calls, (QStringList{"stopPollingAsync", "startPolling"}));

        // The value it has already
        fakeComputers().calls.clear();
        QVERIFY(QMetaObject::invokeMethod(control, "toggled", Q_ARG(bool, true)));
        QCOMPARE(fakeComputers().calls, QStringList());
    }

    // Not every window has "window.pollingActive"
    void searchWithoutTheAppsWindow()
    {
        Stage stage(Stage::Qml{""});
        QQmlEngine* engine = qmlEngine(stage.host);
        QVERIFY(engine);
        QQmlComponent component(engine, QUrl("qrc:/gui/settings/SharingGroup.qml"));
        const QScopedPointer<QObject> group(component.create());
        QVERIFY2(group, qPrintable(component.errorString()));
        QObject* control = stage.item("enableMdns", qobject_cast<QQuickItem*>(group.data()));
        QVERIFY(control);
        QVERIFY(QMetaObject::invokeMethod(control, "toggled", Q_ARG(bool, false)));
        QCOMPARE(prefs()->enableMdns, false);
        QCOMPARE(fakeComputers().calls, QStringList());
    }

    void clipboardRowsOnlyWhenOn()
    {
        Stage stage("sharing", Tall);
        QVERIFY2(stage.ready(), qPrintable(stage.error()));
        QVERIFY(stage.item("maxContentSizeMBRow") && stage.item("showNotificationsRow"));
        QVERIFY(!stage.item("maxContentSizeMBRow")->isVisible());
        QVERIFY(!stage.item("showNotificationsRow")->isVisible());
        stage.savePicture("sharing-clipboard-off");
        stage.click(stage.item("isEnabled"));
        stage.settle();
        QVERIFY(stage.item("maxContentSizeMBRow")->isVisible());
        QVERIFY(stage.item("showNotificationsRow")->isVisible());
        QCOMPARE(fakeClipboard().writes, QStringList("isEnabled 1"));
        // The knob is on its way
        QTest::qWait(250);
        stage.savePicture("sharing");
    }

    void unusualSizeKept_data()
    {
        QTest::addColumn<int>("saved");
        QTest::addColumn<QList<int>>("sizes");
        QTest::newRow("in the list") << 5 << QList<int>{1, 2, 5, 10, 25, 50, 100};
        QTest::newRow("37") << 37 << QList<int>{1, 2, 5, 10, 25, 37, 50, 100};
        QTest::newRow("larger than all") << 200 << QList<int>{1, 2, 5, 10, 25, 50, 100, 200};
    }

    void unusualSizeKept()
    {
        QFETCH(int, saved);
        QFETCH(QList<int>, sizes);
        fakeClipboard().isEnabled = true;
        fakeClipboard().maxContentSizeMB = saved;

        Stage stage("sharing", Tall);
        QVERIFY2(stage.ready(), qPrintable(stage.error()));
        QQuickItem* select = stage.item("maxContentSizeMB");
        QVERIFY(select);
        QCOMPARE(select->property("text").toString(), QString("%1 MB").arg(saved));
        QVariant options = select->property("options");
        if (options.canConvert<QJSValue>()) {
            options = options.value<QJSValue>().toVariant();
        }
        QList<int> values;
        const QVariantList list = options.toList();
        for (const QVariant& option : list) {
            const QVariantMap entry = option.toMap();
            QCOMPARE(entry["label"].toString(), QString("%1 MB").arg(entry["value"].toInt()));
            values += entry["value"].toInt();
        }
        QCOMPARE(values, sizes);

        // Looked at and left
        stage.click(select);
        stage.settle();
        QVERIFY(stage.item("selectList"));
        stage.key(Qt::Key_Escape);
        stage.open("app");
        stage.open("sharing");
        QCOMPARE(stage.item("maxContentSizeMB")->property("text").toString(), QString("%1 MB").arg(saved));
        QCOMPARE(fakeClipboard().writes, QStringList());

        // Another one
        stage.click(stage.item("maxContentSizeMB"));
        stage.settle();
        stage.key(Qt::Key_Down);
        stage.key(Qt::Key_Up);
        stage.key(Qt::Key_Up);
        stage.key(Qt::Key_Return);
        const int wanted = sizes[sizes.indexOf(saved) - (saved == sizes.last() ? 2 : 1)];
        QCOMPARE(fakeClipboard().writes, QStringList(QString("maxContentSizeMB %1").arg(wanted)));
        QCOMPARE(stage.item("maxContentSizeMB")->property("text").toString(), QString("%1 MB").arg(wanted));
    }

    // Made, but never opened
    void realFileDialog()
    {
        Stage stage("sharing");
        QVERIFY2(stage.ready(), qPrintable(stage.error()));
        QVERIFY(stage.item("fileDialog"));
        QObject* real = stage.item("fileDialog")->property("item").value<QObject*>();
        QVERIFY(real);
        QCOMPARE(real->property("nameFilters").toStringList(), QStringList("Credential file (*.pheme-cred)"));
        QCOMPARE(real->property("defaultSuffix").toString(), QString("pheme-cred"));
        QCOMPARE(real->property("parentWindow").value<QObject*>(), stage.window);
        QCOMPARE(real->property("visible"), QVariant(false));
        // Of Platform.FileDialog: OpenFile 0, SaveFile 2
        real->setProperty("saving", true);
        QCOMPARE(real->property("fileMode").toInt(), 2);
        real->setProperty("saving", false);
        QCOMPARE(real->property("fileMode").toInt(), 0);

        // Some Linux packages have no Qt.labs.platform: only this row is missing then
        QVERIFY(stage.item("credentialFileRow")->isVisible());
        stage.item("fileDialog")->setProperty("source", QUrl());
        QVERIFY(!stage.item("credentialFileRow")->isVisible());
        QVERIFY(stage.item("enableMdnsRow")->isVisible());
    }

    void exportNeedsMatchingPassphrase()
    {
        Stage stage("sharing", Tall);
        QVERIFY2(stage.ready(), qPrintable(stage.error()));
        QObject* fake = useFakeFileDialog(stage);
        QVERIFY(fake);

        stage.click(stage.item("exportFile"));
        QCOMPARE(fake->property("opened").toString(), QString("save "));
        QVERIFY(!isOpen(stage, "passphraseDialog"));
        answerFileDialog(stage, fake, "accepted");
        QVERIFY(isOpen(stage, "passphraseDialog"));
        QCOMPARE(words(stage, "passphraseDialog", "message"),
                 QString("At least 8 characters. Anyone with the file and this passphrase has full access to your PCs. "
                         "You will need it on every device you import the file on."));
        QCOMPARE(stage.focusedName(), QString("passphrase"));
        QVERIFY(!canAccept(stage));

        // One too short
        type(stage, "passphrase", "abcdefg");
        type(stage, "repeatPassphrase", "abcdefg");
        QVERIFY(!canAccept(stage));
        stage.key(Qt::Key_Return);
        QVERIFY(isOpen(stage, "passphraseDialog"));
        // Long enough but not the same
        type(stage, "passphrase", "h");
        QVERIFY(!canAccept(stage));
        type(stage, "repeatPassphrase", "H");
        QVERIFY(!canAccept(stage));
        stage.key(Qt::Key_Return);
        QVERIFY(isOpen(stage, "passphraseDialog"));
        QVERIFY(fakeComputers().calls.isEmpty());
        stage.key(Qt::Key_Backspace);
        type(stage, "repeatPassphrase", "h");
        QVERIFY(canAccept(stage));
        stage.savePicture("sharing-export");

        stage.key(Qt::Key_Return);
        QVERIFY(fakeComputers().calls == QStringList("export " + File.toString() + " abcdefgh"));
        QVERIFY(!isOpen(stage, "passphraseDialog"));
        QVERIFY(isOpen(stage, "doneDialog"));
        QCOMPARE(words(stage, "doneDialog", "title"), QString("Credential file saved"));
        QCOMPARE(words(stage, "doneDialog", "message"), QString("Keep it private."));
        stage.settle();
        stage.savePicture("sharing-done");
        stage.key(Qt::Key_Return);
        QVERIFY(!isOpen(stage, "doneDialog"));
        QCOMPARE(stage.focusedName(), QString("exportFile"));
    }

    void importWarnsFirst()
    {
        Stage stage("sharing", Tall);
        QVERIFY2(stage.ready(), qPrintable(stage.error()));
        QObject* fake = useFakeFileDialog(stage);
        QVERIFY(fake);
        // Someone must listen, and the test goes on
        QSignalSpy quits(qmlEngine(stage.host), &QQmlEngine::quit);

        // Nothing happens after a no, and that is the answer Return gives
        stage.click(stage.item("importFile"));
        stage.settle();
        QVERIFY(isOpen(stage, "importWarning"));
        QCOMPARE(words(stage, "importWarning", "message"),
                 QString("Importing replaces this device's identity. PCs you paired only from this device will need pairing again."));
        QCOMPARE(stage.focused(), stage.control("Cancel"));
        stage.savePicture("sharing-import-warning");
        stage.key(Qt::Key_Return);
        QVERIFY(!isOpen(stage, "importWarning"));
        QCOMPARE(fake->property("opened").toString(), QString());
        QCOMPARE(stage.focusedName(), QString("importFile"));

        stage.click(stage.item("importFile"));
        stage.settle();
        stage.click(stage.control("Choose a file"));
        QCOMPARE(fake->property("opened").toString(), QString("open "));
        QVERIFY(fakeComputers().calls.isEmpty());
        answerFileDialog(stage, fake, "accepted");
        QVERIFY(isOpen(stage, "passphraseDialog"));
        QVERIFY(!stage.item("repeatPassphrase") || !stage.item("repeatPassphrase")->isVisible());
        QVERIFY(!canAccept(stage));
        stage.key(Qt::Key_Return);
        QVERIFY(isOpen(stage, "passphraseDialog"));
        // Any will do
        type(stage, "passphrase", "x");
        QVERIFY(canAccept(stage));
        stage.savePicture("sharing-import");
        stage.key(Qt::Key_Return);
        QVERIFY(fakeComputers().calls == QStringList("import " + File.toString() + " x"));

        QVERIFY(isOpen(stage, "restartDialog"));
        QCOMPARE(words(stage, "restartDialog", "message"),
                 QString("The credential file was imported. Restart Opossum Play to use it. Quit now?"));
        stage.settle();
        stage.savePicture("sharing-restart");
        stage.key(Qt::Key_Escape);
        QCOMPARE(quits.count(), 0);
        QCOMPARE(stage.focusedName(), QString("importFile"));

        startImport(stage, fake);
        type(stage, "passphrase", "x");
        stage.key(Qt::Key_Return);
        stage.settle();
        stage.click(stage.control("Quit now"));
        QCOMPARE(quits.count(), 1);
    }

    // Where the native dialog doesn't block its window, the buttons can still be pressed
    void oneAtATime_data()
    {
        QTest::addColumn<bool>("exporting");
        QTest::newRow("import during an export") << true;
        QTest::newRow("export during an import") << false;
    }

    void oneAtATime()
    {
        QFETCH(bool, exporting);
        Stage stage("sharing", Tall);
        QVERIFY2(stage.ready(), qPrintable(stage.error()));
        QObject* fake = useFakeFileDialog(stage);
        QVERIFY(fake);
        stage.click(stage.item(exporting ? "exportFile" : "importFile"));
        if (!exporting) {
            stage.settle();
            stage.click(stage.control("Choose a file"));
        }
        const QString opened = exporting ? "save " : "open ";
        QCOMPARE(fake->property("opened").toString(), opened);

        for (const char* button : {"exportFile", "importFile"}) {
            stage.click(stage.item(button));
            stage.settle();
            QVERIFY(!isOpen(stage, "importWarning"));
            QCOMPARE(fake->property("opened").toString(), opened);
            QCOMPARE(fake->property("saving").toBool(), exporting);
        }

        answerFileDialog(stage, fake, "accepted");
        type(stage, "passphrase", "abcdefgh");
        if (exporting) {
            type(stage, "repeatPassphrase", "abcdefgh");
        }
        stage.key(Qt::Key_Return);
        QVERIFY(fakeComputers().calls == QStringList((exporting ? "export " : "import ") + File.toString() + " abcdefgh"));
        stage.key(Qt::Key_Escape);
        QCOMPARE(stage.focusedName(), QString(exporting ? "exportFile" : "importFile"));

        // The next one can start
        stage.click(stage.item("exportFile"));
        QCOMPARE(fake->property("opened").toString(), opened + "save ");
    }

    void errorsAreShown_data()
    {
        QTest::addColumn<bool>("exporting");
        QTest::newRow("export") << true;
        QTest::newRow("import") << false;
    }

    void errorsAreShown()
    {
        QFETCH(bool, exporting);
        fakeComputers().credentialError = "Could not write the file: <b>disk</b> full";
        Stage stage("sharing", Tall);
        QVERIFY2(stage.ready(), qPrintable(stage.error()));
        QObject* fake = useFakeFileDialog(stage);
        QVERIFY(fake);
        exporting ? startExport(stage, fake) : startImport(stage, fake);
        type(stage, "passphrase", "abcdefgh");
        if (exporting) {
            type(stage, "repeatPassphrase", "abcdefgh");
        }
        stage.key(Qt::Key_Return);
        QVERIFY(isOpen(stage, "errorDialog"));
        QCOMPARE(words(stage, "errorDialog", "message"), fakeComputers().credentialError);
        QVERIFY(!isOpen(stage, "doneDialog"));
        QVERIFY(!isOpen(stage, "restartDialog"));
        stage.key(Qt::Key_Escape);
        QVERIFY(!isOpen(stage, "errorDialog"));
        QCOMPARE(stage.focusedName(), QString(exporting ? "exportFile" : "importFile"));
    }

    void focusAfterFileDialog_data()
    {
        QTest::addColumn<bool>("exporting");
        QTest::addColumn<bool>("keyboard");
        QTest::newRow("export, mouse") << true << false;
        QTest::newRow("export, keyboard") << true << true;
        QTest::newRow("import, mouse") << false << false;
        QTest::newRow("import, keyboard") << false << true;
    }

    void focusAfterFileDialog()
    {
        QFETCH(bool, exporting);
        QFETCH(bool, keyboard);
        const QString name = exporting ? "exportFile" : "importFile";
        Stage stage("sharing", Tall);
        QVERIFY2(stage.ready(), qPrintable(stage.error()));
        QObject* fake = useFakeFileDialog(stage);
        QVERIFY(fake);

        const auto start = [&] {
            if (keyboard) {
                stage.focus(stage.item(name));
                stage.key(Qt::Key_Return);
            } else {
                stage.click(stage.item(name));
            }
            stage.settle();
            if (!exporting) {
                stage.click(stage.control("Choose a file"));
            }
        };

        start();
        answerFileDialog(stage, fake, "rejected");
        QVERIFY(!isOpen(stage, "passphraseDialog"));
        QCOMPARE(stage.focusedName(), name);
        QCOMPARE(stage.hasRing(stage.focused()), keyboard);
        // Usable: an arrow leads on
        stage.key(exporting ? Qt::Key_Right : Qt::Key_Left);
        QCOMPARE(stage.focusedName(), QString(exporting ? "importFile" : "exportFile"));

        start();
        answerFileDialog(stage, fake, "accepted");
        QCOMPARE(stage.focusedName(), QString("passphrase"));
        stage.key(Qt::Key_Escape);
        QVERIFY(!isOpen(stage, "passphraseDialog"));
        QCOMPARE(stage.focusedName(), name);
        QCOMPARE(stage.hasRing(stage.focused()), keyboard);
        QVERIFY(fakeComputers().calls.isEmpty());
    }

    void passphraseCleared_data()
    {
        QTest::addColumn<QString>("how");
        QTest::newRow("accepted") << "accepted";
        QTest::newRow("failed") << "failed";
        QTest::newRow("Escape") << "Escape";
        QTest::newRow("Cancel") << "Cancel";
        QTest::newRow("closed by code") << "close";
    }

    void passphraseCleared()
    {
        QFETCH(QString, how);
        Stage stage("sharing", Tall);
        QVERIFY2(stage.ready(), qPrintable(stage.error()));
        QObject* fake = useFakeFileDialog(stage);
        QVERIFY(fake);
        if (how == "failed") {
            fakeComputers().credentialError = "No";
        }
        startExport(stage, fake);
        const QPointer<QQuickItem> field = stage.item("passphrase");
        const QPointer<QQuickItem> repeat = stage.item("repeatPassphrase");
        type(stage, "passphrase", "abcdefgh");
        type(stage, "repeatPassphrase", "abcdefgh");
        QVERIFY(field->property("text").toString().size() == 8);
        QVERIFY(repeat->property("text").toString().size() == 8);

        if (how == "Escape") {
            stage.key(Qt::Key_Escape);
        } else if (how == "Cancel") {
            stage.click(stage.control("Cancel"));
        } else if (how == "close") {
            QVERIFY(QMetaObject::invokeMethod(dialog(stage, "passphraseDialog"), "close"));
        } else {
            stage.key(Qt::Key_Return);
            QCOMPARE(fakeComputers().calls.size(), 1);
        }
        QVERIFY(!isOpen(stage, "passphraseDialog"));
        stage.settle();
        QVERIFY(field && field->property("text").toString().isEmpty());
        QVERIFY(repeat && repeat->property("text").toString().isEmpty());

        // Nor does undo bring it back
        if (how == "accepted" || how == "failed") {
            stage.key(Qt::Key_Return);
        }
        startExport(stage, fake);
        for (const char* name : {"passphrase", "repeatPassphrase"}) {
            stage.focus(stage.item(name));
            stage.key(Qt::Key_Z, Qt::ControlModifier);
            QVERIFY(stage.item(name)->property("text").toString().isEmpty());
        }
    }

    void passphraseStaysHidden()
    {
        Stage stage("sharing", Tall);
        QVERIFY2(stage.ready(), qPrintable(stage.error()));
        QObject* fake = useFakeFileDialog(stage);
        QVERIFY(fake);
        startExport(stage, fake);
        const QString names[][2] = {{"passphrase", "Passphrase"}, {"repeatPassphrase", "Repeat the passphrase"}};
        for (const auto& wanted : names) {
            type(stage, wanted[0], "abcdefgh");
            QQuickItem* field = stage.item(wanted[0]);
            QVERIFY(!field->property("displayText").toString().contains('a'));
            QAccessibleInterface* reader = QAccessible::queryAccessibleInterface(field);
            QVERIFY(reader);
            QCOMPARE(reader->text(QAccessible::Name), wanted[1]);
            QVERIFY(!reader->text(QAccessible::Description).contains("abcdefgh"));
#if QT_VERSION >= QT_VERSION_CHECK(6, 0, 0)
            // Qt 5 hands out the text of every field here, also of a password one
            QVERIFY2(!reader->text(QAccessible::Value).contains("abcdefgh"), "A screen reader gets the passphrase");
#endif
            QVERIFY(reader->state().passwordEdit);
        }
    }
};

const QUrl TestB::File("file:///C:/nowhere/my.pheme-cred");

SETTINGS_TEST_MAIN(TestB)
#include "tst_b.moc"
