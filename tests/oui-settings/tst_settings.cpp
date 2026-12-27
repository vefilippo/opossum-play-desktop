#include "settingstest.h"

#include <QLocale>
#include <QMap>
#include <QPointer>
#include <QScopeGuard>
#include <QSettings>
#include <QTranslator>

// The frame of the Settings page, and the Picture group. The other groups have their own test files.
class TestSettings : public SettingsTest
{
    Q_OBJECT

    // useTestGroup() puts TestGroup.qml in place of the open group and of those opened later
    static QByteArray testGroupQml()
    {
        const QByteArray file = QUrl::fromLocalFile(QFINDTESTDATA("TestGroup.qml")).toEncoded();
        return "function find(item, name) {\n"
               "    if (item.objectName === name) return item\n"
               "    for (let i = 0; i < item.children.length; i++) {\n"
               "        const found = find(item.children[i], name)\n"
               "        if (found) return found\n"
               "    }\n"
               "    return null\n"
               "}\n"
               "function useTestGroup() {\n"
               "    const loader = find(window, \"group\")\n"
               "    const page = find(window, \"settingsPage\")\n"
               "    const replace = () => {\n"
               "        if (String(loader.source) !== \"" + file + "\") loader.setSource(\"" + file + "\", { page: page })\n"
               "    }\n"
               "    loader.loaded.connect(replace)\n"
               "    if (loader.item) replace()\n"
               "}\n";
    }

    static Stage::Qml pageWithTestRows()
    {
        return {"SettingsPage { anchors.fill: parent; focus: true; onBack: window.log += \"back \" }\n"
                "Component.onCompleted: useTestGroup()\n" + testGroupQml()};
    }

    // As in the app: main.qml goes back on back(), and on an Escape that nobody accepted
    static Stage::Qml appWithSettings()
    {
        return {"property var made: null\n"
                "T.StackView {\n"
                "    id: stack; objectName: \"stack\"; anchors.fill: parent; focus: true\n"
                "    popExit: Transition { NumberAnimation { property: \"opacity\"; to: 0; duration: 150 } }\n"
                "    onCurrentItemChanged: if (currentItem) currentItem.forceActiveFocus()\n"
                "    Keys.onEscapePressed: { window.log += \"escape \"; pop() }\n"
                "    Keys.onMenuPressed: window.log += \"menu \"\n"
                "    Component.onCompleted: { push(home); push(home) }\n"
                "}\n"
                "Component { id: home; Item {} }\n"
                "Component { id: settings; SettingsPage { group: \"sound\"; onBack: { window.log += \"back \"; stack.pop() } } }\n"
                "function openSettings() { stack.push(settings) }\n"
                "function makeInStack() { made = settings.createObject(stack) }\n"
                "function makeAlone() { made = settings.createObject(null) }\n"
                "function openMade() { stack.push(made) }\n"
                "function startStream() { stack.push(home) }\n" + testGroupQml()};
    }

    static int depth(const Stage& stage) { return stage.item("stack")->property("depth").toInt(); }
    static void call(const Stage& stage, const char* function) { QVERIFY(QMetaObject::invokeMethod(stage.host, function)); }

    static QString groupOf(const Stage& stage) { return stage.item("settingsPage")->property("group").toString(); }
    static bool stored() { return !QSettings().allKeys().isEmpty(); }

    // Everything in the settings file, as it is written there
    static QMap<QString, QString> settingsFile()
    {
        QSettings().sync();
        const QSettings file(QSettings().fileName(), QSettings::IniFormat);
        QMap<QString, QString> content;
        const QStringList keys = file.allKeys();
        for (const QString& key : keys) {
            content[key] = file.value(key).toString();
        }
        return content;
    }

    static QString text(const QQuickItem* item) { return item ? item->property("text").toString() : "nothing"; }
    static QString help(const Stage& stage, const QString& row) { return stage.item(row)->property("help").toString(); }

    // What a KitChoice shows as chosen, or nothing
    static QString chosen(const Stage& stage, const QString& choice)
    {
        QQuickItem* option = stage.find([](QQuickItem* item) { return item->property("chosen").toBool(); }, stage.item(choice));
        return option ? text(option) : QString();
    }

    // As a person does: marks what is there and types over it
    static void type(Stage& stage, const QString& field, const QString& text)
    {
        QQuickItem* item = stage.item(field);
        QVERIFY2(item, qPrintable(field));
        stage.focus(item);
        stage.key(Qt::Key_A, Qt::ControlModifier);
        stage.key(Qt::Key_Delete);
        for (const QChar letter : text) {
            QTest::keyClick(stage.window, letter.toLatin1());
        }
    }

    static bool canAccept(const Stage& stage)
    {
        QQuickItem* ok = stage.control("OK");
        return ok && ok->isEnabled();
    }

    // As the app: the speed test dialog uses main.qml's stackView
    static Stage::Qml pictureInAStackView()
    {
        return {"T.StackView {\n"
                "    id: stackView; anchors.fill: parent; focus: true\n"
                "    initialItem: Component { SettingsPage {} }\n"
                "}\n"};
    }

    static QVariantMap pc(bool online, bool paired)
    {
        return {{"uuid", "u"}, {"name", "Den"}, {"index", 3}, {"online", online}, {"paired", paired},
                {"model", QVariant::fromValue<QObject*>(&fakeComputers())}};
    }

private slots:
    void sevenGroupsLoad_data()
    {
        QTest::addColumn<QString>("name");
        QTest::addColumn<QString>("title");
        QTest::addColumn<QString>("subtitle");
        QTest::newRow("picture") << "picture" << "Picture" << "Higher numbers look sharper but need a faster connection.";
        QTest::newRow("sound") << "sound" << "Sound and microphone" << "";
        QTest::newRow("input") << "input" << "Mouse and keyboard" << "";
        QTest::newRow("controller") << "controller" << "Controller" << "";
        QTest::newRow("sharing") << "sharing" << "Consoles and sharing" << "Your PCs, the clipboard, and your other devices.";
        QTest::newRow("app") << "app" << "App" << "";
        QTest::newRow("advanced") << "advanced" << "Advanced" << "Change these only if something goes wrong.";
    }

    void sevenGroupsLoad()
    {
        QFETCH(QString, name);
        QFETCH(QString, title);
        QFETCH(QString, subtitle);

        Stage stage(name);
        QVERIFY2(stage.ready(), qPrintable(stage.error()));
        QQuickItem* group = stage.group();
        QVERIFY(group);
        QCOMPARE(group->property("page").value<QObject*>(), stage.item("settingsPage"));
        QCOMPARE(group->property("title").toString(), title);
        QCOMPARE(group->property("subtitle").toString(), subtitle);
        QCOMPARE(stage.item("nav-" + name)->property("text").toString(), title);
        QVERIFY(stage.item("nav-" + name)->property("current").toBool());
        // Sizes of the mockup: a 230 px sidebar, 28 px beside the group
        QCOMPARE(Stage::rect(group).left(), 258.0);
        QCOMPARE(Stage::rect(group).right(), 1280.0 - 28);
        stage.savePicture(name);
    }

    void sidebarFits()
    {
        Stage stage("picture");
        QVERIFY2(stage.ready(), qPrintable(stage.error()));
        QQuickItem* sidebar = stage.item("sidebarScroller");
        QQuickItem* version = stage.item("version");
        QVERIFY(sidebar && version);
        QCOMPARE(version->property("text").toString(), QString("Version 1.2.3"));
        QVERIFY(Stage::rect(version).bottom() <= 600);
        QVERIFY(Stage::rect(version).top() > Stage::rect(stage.item("nav-advanced")).bottom());
        QCOMPARE(sidebar->property("contentHeight").toReal(), sidebar->height());

        // A shorter window: it scrolls, and the arrows reach the last entry and the version
        stage.window->resize(1280, 300);
        QTRY_COMPARE(stage.host->property("height").toInt(), 300);
        stage.settle();
        QVERIFY(sidebar->property("contentHeight").toReal() > sidebar->height());
        for (int i = 0; i < 8; i++) {
            stage.key(Qt::Key_Down);
        }
        stage.settle();
        QCOMPARE(stage.focusedName(), QString("nav-advanced"));
        QVERIFY(Stage::rect(version).bottom() <= 300);
        stage.savePicture("short");
    }

    void sidebarKeys()
    {
        Stage stage(pageWithTestRows());
        QVERIFY2(stage.ready(), qPrintable(stage.error()));

        // Up and Down only move the focus
        stage.key(Qt::Key_Down);
        QCOMPARE(stage.focusedName(), QString("nav-picture"));
        QVERIFY(stage.hasRing(stage.focused()));
        stage.key(Qt::Key_Down);
        QCOMPARE(stage.focusedName(), QString("nav-sound"));
        QCOMPARE(groupOf(stage), QString("picture"));

        // Space opens and stays
        stage.key(Qt::Key_Space);
        QCOMPARE(groupOf(stage), QString("sound"));
        QCOMPARE(stage.focusedName(), QString("nav-sound"));

        // Return, Enter and Right open and go to the first control
        const struct { Qt::Key key; const char* group; } goesIn[] = {
            {Qt::Key_Return, "input"}, {Qt::Key_Enter, "controller"}, {Qt::Key_Right, "sharing"}};
        for (const auto& wanted : goesIn) {
            stage.key(Qt::Key_Down);
            stage.key(wanted.key);
            QCOMPARE(groupOf(stage), QString(wanted.group));
            QCOMPARE(stage.focused(), stage.control("a"));
            QVERIFY(stage.hasRing(stage.focused()));
            stage.key(Qt::Key_Left);
            QCOMPARE(stage.focusedName(), QString("nav-") + wanted.group);
        }

        // The group that is open already
        stage.key(Qt::Key_Return);
        QCOMPARE(stage.focused(), stage.control("a"));

        // Up goes the other way
        stage.key(Qt::Key_Left);
        stage.key(Qt::Key_Up);
        QCOMPARE(stage.focusedName(), QString("nav-controller"));

        // A click opens
        stage.click(stage.item("nav-app"));
        QCOMPARE(groupOf(stage), QString("app"));
    }

    void leftReturnsToSidebar()
    {
        Stage stage(pageWithTestRows());
        QVERIFY2(stage.ready(), qPrintable(stage.error()));
        stage.key(Qt::Key_Down);
        stage.key(Qt::Key_Return);
        stage.settle();

        // Between the options of a choice first
        stage.key(Qt::Key_Right);
        QCOMPARE(stage.focused(), stage.control("b"));
        stage.key(Qt::Key_Left);
        QCOMPARE(stage.focused(), stage.control("a"));
        stage.key(Qt::Key_Left);
        QCOMPARE(stage.focusedName(), QString("nav-picture"));
        QVERIFY(stage.hasRing(stage.focused()));

        // Not from a slider
        stage.focus(stage.item("slider"));
        stage.key(Qt::Key_Left);
        QCOMPARE(stage.focusedName(), QString("slider"));
        QCOMPARE(stage.takeLog(), QString("moved "));

        // From further down, to the open group
        stage.open("app");
        stage.focus(stage.item("switch4"));
        stage.key(Qt::Key_Left);
        QCOMPARE(stage.focusedName(), QString("nav-app"));
    }

    void escapeLeaves()
    {
        Stage stage(pageWithTestRows());
        QVERIFY2(stage.ready(), qPrintable(stage.error()));

        stage.key(Qt::Key_Escape);
        QCOMPARE(stage.takeLog(), QString("back "));
        stage.key(Qt::Key_Down);
        stage.key(Qt::Key_Escape);
        QCOMPARE(stage.takeLog(), QString("back "));
        stage.focus(stage.item("switch0"));
        stage.key(Qt::Key_Escape);
        QCOMPARE(stage.takeLog(), QString("back "));

        // Once for each press, however long: it can still be down after closing a dialog
        stage.repeatKey(Qt::Key_Escape);
        QCOMPARE(stage.takeLog(), QString());

        stage.click(stage.item("back"));
        QCOMPARE(stage.takeLog(), QString("back "));
    }

    void opensAtTheTop()
    {
        Stage stage(pageWithTestRows());
        QVERIFY2(stage.ready(), qPrintable(stage.error()));
        QQuickItem* scroller = stage.item("scroller");
        QVERIFY(scroller);
        stage.focus(stage.item("switch11"));
        stage.settle();
        QVERIFY(scroller->property("contentY").toReal() > 0);
        stage.open("app");
        QCOMPARE(scroller->property("contentY").toReal(), 0.0);
    }

    void controllerSeesItsPlace()
    {
        {
            Stage stage("picture");
            QVERIFY2(stage.ready(), qPrintable(stage.error()));
            QCOMPARE(fakeGamepads().uiNavMode, 0);
            // Nothing is marked for those who use the mouse
            QVERIFY(!stage.hasRing(stage.item("settingsPage")));
        }
        // Opened in a window that is in use, as in the app
        fakeGamepads().gamepads = 1;
        Stage stage(Stage::Qml{"T.StackView { id: stack; anchors.fill: parent; focus: true; initialItem: Item {}\n"
                               "    onCurrentItemChanged: if (currentItem) currentItem.forceActiveFocus() }\n"
                               "Component { id: settings; SettingsPage { group: \"sound\" } }\n"
                               "function openSettings() { stack.push(settings) }\n"});
        QVERIFY2(stage.ready(), qPrintable(stage.error()));
        QMetaObject::invokeMethod(stage.host, "openSettings");
        QTRY_COMPARE(stage.focusedName(), QString("nav-sound"));
        QVERIFY(stage.hasRing(stage.focused()));
        stage.savePicture("focus");
    }

    void previewOnlyInSound()
    {
        prefs()->enableMicrophone = true;
        {
            Stage stage("picture");
            QVERIFY2(stage.ready(), qPrintable(stage.error()));
            QVERIFY(!microphoneIsOpen());
            stage.open("sound");
            QVERIFY(microphoneIsOpen());
            stage.open("input");
            QVERIFY(!microphoneIsOpen());
            stage.open("sound");
            QVERIFY(microphoneIsOpen());
        }
        QVERIFY(!microphoneIsOpen());
    }

    void savedOnGroupChange()
    {
        const bool before = prefs()->keepAwake;
        const auto saved = [] { return QSettings().value("keepawake").toBool(); };
        {
            Stage stage("picture");
            QVERIFY2(stage.ready(), qPrintable(stage.error()));
            QVERIFY(!stored());

            prefs()->keepAwake = !before;
            // The open group again
            stage.open("picture");
            QVERIFY(!stored());
            stage.open("app");
            QVERIFY(stored());
            QCOMPARE(saved(), !before);

            prefs()->keepAwake = before;
            QCOMPARE(saved(), !before);
        }
        // Destroyed, as when the app is closed
        QCOMPARE(saved(), before);
    }

    void inAStackView()
    {
        prefs()->enableMicrophone = true;

        // Escape
        {
            Stage stage(appWithSettings());
            QVERIFY2(stage.ready(), qPrintable(stage.error()));
            call(stage, "openSettings");
            QTRY_VERIFY(microphoneIsOpen());
            QVERIFY(!stored());

            // Held down since before: nobody goes back, neither the page nor the StackView
            stage.repeatKey(Qt::Key_Escape);
            QCOMPARE(stage.takeLog(), QString());
            QCOMPARE(depth(stage), 3);

            stage.key(Qt::Key_Escape);
            QCOMPARE(stage.takeLog(), QString("back "));
            QCOMPARE(depth(stage), 2);
            // At once, not when it has faded out
            QVERIFY(!microphoneIsOpen());
            QVERIFY(stored());
        }

        // Two quick presses on the back button
        {
            Stage stage(appWithSettings());
            call(stage, "openSettings");
            QTRY_VERIFY(microphoneIsOpen());
            const QPoint place = Stage::rect(stage.item("back")).center().toPoint();
            QTest::mouseClick(stage.window, Qt::LeftButton, Qt::NoModifier, place);
            QTest::mouseClick(stage.window, Qt::LeftButton, Qt::NoModifier, place);
            QCOMPARE(stage.takeLog(), QString("back "));
            QCOMPARE(depth(stage), 2);
        }

        // A stream covers the page
        {
            Stage stage(appWithSettings());
            call(stage, "openSettings");
            QTRY_VERIFY(microphoneIsOpen());
            QSettings().clear();
            call(stage, "startStream");
            QVERIFY(!microphoneIsOpen());
            QVERIFY(stored());
            // Back from the stream
            stage.key(Qt::Key_Escape);
            QTRY_VERIFY(microphoneIsOpen());
        }
    }

    void keysInAStackView()
    {
        Stage stage(appWithSettings());
        QVERIFY2(stage.ready(), qPrintable(stage.error()));
        call(stage, "openSettings");
        QTRY_COMPARE(fakeGamepads().uiNavMode, 0);
        call(stage, "useTestGroup");
        stage.settle();

        // Escape closes an open list and nothing else
        stage.focus(stage.item("select"));
        QCOMPARE(stage.focusedName(), QString("select"));
        stage.key(Qt::Key_Return);
        stage.settle();
        QQuickItem* list = stage.item("selectList");
        QVERIFY(list && list->isVisible());
        stage.key(Qt::Key_Escape);
        stage.settle();
        QVERIFY(!list->isVisible());
        QCOMPARE(stage.focusedName(), QString("select"));
        QCOMPARE(stage.takeLog(), QString());
        QCOMPARE(depth(stage), 3);

        // The app's own key
        stage.key(Qt::Key_Menu);
        QCOMPARE(stage.takeLog(), QString("menu "));
        QCOMPARE(depth(stage), 3);
    }

    // A field may write its preference only when it loses the focus, and that is after the page was left
    void savedWhenAFieldEndsLast()
    {
        Stage stage(appWithSettings());
        QVERIFY2(stage.ready(), qPrintable(stage.error()));
        call(stage, "openSettings");
        QTRY_COMPARE(fakeGamepads().uiNavMode, 0);
        call(stage, "useTestGroup");
        stage.settle();
        stage.focus(stage.item("field"));
        QTest::keyClick(stage.window, 'm');
        QCOMPARE(prefs()->microphoneDevice, QString());

        stage.key(Qt::Key_Escape);
        QCOMPARE(depth(stage), 2);
        QCOMPARE(prefs()->microphoneDevice, QString("m"));
        QTRY_VERIFY(!stage.item("settingsPage"));
        QTRY_COMPARE(QSettings().value("microphonedevice").toString(), QString("m"));
    }

    // Other pages of the app are made first and pushed afterwards
    void shownOnlyWhenPushed_data()
    {
        QTest::addColumn<QByteArray>("make");
        QTest::newRow("in the StackView") << QByteArray("makeInStack");
        QTest::newRow("without a parent") << QByteArray("makeAlone");
    }

    void shownOnlyWhenPushed()
    {
        QFETCH(QByteArray, make);
        prefs()->enableMicrophone = true;
        Stage stage(appWithSettings());
        QVERIFY2(stage.ready(), qPrintable(stage.error()));
        call(stage, make);
        QVERIFY(stage.host->property("made").value<QObject*>());
        QVERIFY(!microphoneIsOpen());
        QCOMPARE(fakeGamepads().uiNavMode, -1);
        call(stage, "openMade");
        QTRY_VERIFY(microphoneIsOpen());
        stage.key(Qt::Key_Escape);
        QVERIFY(!microphoneIsOpen());
    }

    void unknownGroupIsTheFirst()
    {
        Stage stage("nonsense");
        QVERIFY2(stage.ready(), qPrintable(stage.error()));
        QVERIFY(stage.group());
        QCOMPARE(stage.group()->property("title").toString(), QString("Picture"));
        QVERIFY(stage.item("nav-picture")->property("current").toBool());

        stage.open("app");
        stage.item("settingsPage")->setProperty("group", "nonsense");
        QCOMPARE(stage.group()->property("title").toString(), QString("Picture"));
    }

    void neverShownNeverSaved()
    {
        prefs()->enableMicrophone = true;
        {
            // Closed again while it was still sliding in
            Stage stage(Stage::Qml{"T.StackView { id: stack; anchors.fill: parent; focus: true; initialItem: Item {}\n"
                                   "    pushEnter: Transition { NumberAnimation { property: \"x\"; from: 500; to: 0; duration: 60000 } } }\n"
                                   "Component { id: settings; SettingsPage { group: \"sound\" } }\n"
                                   "function openSettings() { stack.push(settings) }\n"});
            QVERIFY2(stage.ready(), qPrintable(stage.error()));
            QMetaObject::invokeMethod(stage.host, "openSettings");
            stage.settle();
            QVERIFY(stage.group());
            QVERIFY(!microphoneIsOpen());
            QCOMPARE(fakeGamepads().uiNavMode, -1);
        }
        QVERIFY(!stored());
    }

    // A page that fades out is destroyed after another one was opened
    void oldPageLeavesTheNewPreview()
    {
        prefs()->enableMicrophone = true;
        Stage stage(appWithSettings());
        QVERIFY2(stage.ready(), qPrintable(stage.error()));
        call(stage, "openSettings");
        QTRY_VERIFY(microphoneIsOpen());
        const QPointer<QQuickItem> old = stage.item("settingsPage");
        stage.key(Qt::Key_Escape);
        QVERIFY(!microphoneIsOpen());
        call(stage, "openSettings");
        QTRY_VERIFY(!old);
        QTRY_VERIFY(microphoneIsOpen());
        QTest::qWait(300);
        QVERIFY(microphoneIsOpen());
        QCOMPARE(depth(stage), 3);
    }

    // What SettingsView.qml, ClipboardSettings.qml and CredentialFileSettings.qml wrote on branch
    // "publish", and the control that writes it now. The credential file has no preference: tst_b.
    void everyOldSettingReachable_data()
    {
        QTest::addColumn<QString>("group");
        QTest::addColumn<QString>("control");
        const auto rows = [](const char* group, const QStringList& names) {
            for (const QString& name : names) {
                QTest::newRow(qPrintable(name)) << group << name;
            }
        };
        QTest::newRow("width") << "picture" << "resolution";
        QTest::newRow("height") << "picture" << "resolution";
        QTest::newRow("fps") << "picture" << "frameRate";
        QTest::newRow("enableFractionalRefreshRate") << "picture" << "custom rate";
        QTest::newRow("customRefreshRate") << "picture" << "custom rate";
        QTest::newRow("autoAdjustBitrate") << "picture" << "bitrateKbps";
        rows("picture", {"bitrateKbps", "windowMode", "enableHdr", "enableVsync", "framePacing", "useVirtualDisplay",
                         "enableResolutionScaling", "resolutionScaleFactor"});
        rows("sound", {"audioConfig", "playAudioOnHost", "muteOnFocusLoss", "enableMicrophone", "microphoneDevice"});
        rows("input", {"absoluteMouseMode", "captureSysKeysMode", "swapMouseButtons", "reverseScrollDirection",
                       "absoluteTouchMode"});
        rows("controller", {"swapFaceButtons", "gamepadMouse", "backgroundGamepad", "multiController"});
        rows("sharing", {"enableMdns", "gameOptimizations", "quitAppAfter", "detectNetworkBlocking",
                         "isEnabled", "maxContentSizeMB", "showNotifications"});
        rows("app", {"language", "uiDisplayMode", "keepAwake", "richPresence", "connectionWarnings",
                     "configurationWarnings", "showPerformanceOverlay"});
        rows("advanced", {"videoDecoderSelection", "videoCodecConfig", "rendererBackend", "enableYUV444",
                          "unlockBitrate"});
        // The only one left out on purpose
        QTest::newRow("textOnlyMode") << "sharing" << "";
    }

    void everyOldSettingReachable()
    {
        QFETCH(QString, group);
        QFETCH(QString, control);
        const QByteArray name = QTest::currentDataTag();
        // So that every row shows
        prefs()->enableResolutionScaling = name != "enableResolutionScaling";
        prefs()->enableMicrophone = name != "enableMicrophone";
        fakeClipboard().isEnabled = name != "isEnabled";
        // Another one to choose
        prefs()->microphoneDevice = "Unplugged";

        Stage stage(group);
        QVERIFY2(stage.ready(), qPrintable(stage.error()));
        if (control.isEmpty()) {
            QVERIFY(!stage.item(name));
            return;
        }
        QObject* store = fakeClipboard().metaObject()->indexOfProperty(name) >= 0 ? static_cast<QObject*>(&fakeClipboard())
                                                                                : prefs();
        const QVariant before = store->property(name);
        QVERIFY(before.isValid());

        if (control == "custom rate") {
            stage.click(stage.control("Custom", stage.item("frameRate")));
            stage.settle();
            type(stage, "customHz", "75.5");
            stage.key(Qt::Key_Return);
        } else {
            QQuickItem* item = stage.item(control);
            QVERIFY(item && item->isVisible() && item->isEnabled());
            QVERIFY(stage.item(control + "Row")->isVisible());
            const QVariant options = item->property("options");
            if (!options.isValid()) {
                // A switch, or a slider
                stage.focus(item);
                stage.key(item->property("checked").isValid() ? Qt::Key_Space : Qt::Key_Right);
            } else if (item->property("currentIndex").isValid()) {
                stage.focus(item);
                stage.key(Qt::Key_Return);
                stage.settle();
                const bool last = item->property("currentIndex").toInt() == options.value<QJSValue>().property("length").toInt() - 1;
                stage.key(last ? Qt::Key_Up : Qt::Key_Down);
                stage.key(Qt::Key_Return);
            } else {
                QQuickItem* other = stage.find([](QQuickItem* option) {
                    return option->activeFocusOnTab() && option->property("chosen").isValid() && !option->property("chosen").toBool()
                           && !text(option).startsWith("Custom");
                }, item);
                QVERIFY(other);
                stage.click(other);
            }
        }
        const QVariant after = store->property(name);
        if (name == "language") {
            prefs()->language = StreamingPreferences::LANG_EN;
            prefs()->retranslate();
        }
        QVERIFY2(after != before, qPrintable(before.toString()));
    }

    void viewingChangesNothing()
    {
        // Values that a control could be tempted to correct
        fakeSystem().supportsHdr = false;
        prefs()->enableHdr = true;
        prefs()->enableVsync = false;
        prefs()->framePacing = true;
        prefs()->bitrateKbps = 12345;
        prefs()->autoAdjustBitrate = true;
        prefs()->width = 1600;
        prefs()->height = 900;
        prefs()->enableFractionalRefreshRate = true;
        prefs()->enableResolutionScaling = true;
        prefs()->resolutionScaleFactor = 37;
        prefs()->windowMode = StreamingPreferences::WM_WINDOWED;
        prefs()->microphoneDevice = "Unplugged";
        prefs()->save();
        const QMap<QString, QString> before = settingsFile();
        QVERIFY(before.size() > 40);
        {
            Stage stage("picture");
            QVERIFY2(stage.ready(), qPrintable(stage.error()));
            QVERIFY(stage.item("resolution"));
            for (const char* group : {"sound", "input", "controller", "sharing", "app", "advanced", "picture"}) {
                stage.open(group);
                QCOMPARE(groupOf(stage), QString(group));
                QCOMPARE(settingsFile(), before);
            }
        }
        QCOMPARE(settingsFile(), before);
        QCOMPARE(fakeClipboard().writes, QStringList());
    }

    void valuesOutsideTheLimitsStay()
    {
        prefs()->width = 200;
        prefs()->height = 200;
        prefs()->fps = 600;
        prefs()->save();
        {
            Stage stage("picture");
            QVERIFY2(stage.ready(), qPrintable(stage.error()));
            QVERIFY(stage.item("resolution"));
            QCOMPARE(chosen(stage, "resolution"), QString("Custom (200x200)"));
            QCOMPARE(chosen(stage, "frameRate"), QString("Custom (600)"));

            // The dialogs show them, but don't take them again
            stage.click(stage.control("Custom (200x200)"));
            stage.settle();
            QCOMPARE(text(stage.item("customWidth")), QString("200"));
            QVERIFY(!canAccept(stage));
            stage.key(Qt::Key_Escape);
            stage.settle();
            stage.click(stage.control("Custom (600)"));
            stage.settle();
            QCOMPARE(text(stage.item("customHz")), QString("600"));
            QVERIFY(!canAccept(stage));
            stage.key(Qt::Key_Escape);
            stage.settle();
            stage.open("app");
        }
        prefs()->reload();
        QCOMPARE(prefs()->width, 200);
        QCOMPARE(prefs()->height, 200);
        QCOMPARE(prefs()->fps, 600);
        QVERIFY(!prefs()->enableFractionalRefreshRate);
    }

    void choicesFollowTheScreens()
    {
        fakeSystem().screens = {{QRect(0, 0, 3024, 1964), QRect(0, 0, 3024, 1890), 120},
                                {QRect(0, 0, 2560, 1440), QRect(0, 0, 2560, 1440), 75}};
        fakeSystem().maximumResolution = QSize(3024, 1964);
        Stage stage("picture");
        QVERIFY2(stage.ready(), qPrintable(stage.error()));
        QVERIFY(fakeSystem().displayRefreshes > 0);
        QQuickItem* resolution = stage.item("resolution");
        QQuickItem* frameRate = stage.item("frameRate");
        QVERIFY(resolution && frameRate);
        for (const char* label : {"720p", "1080p", "1440p (native)", "Below the notch (3024x1890)", "Native (3024x1964)", "Custom"}) {
            QVERIFY2(stage.control(label, resolution), label);
        }
        QVERIFY(!stage.control("4K", resolution));
        for (const char* label : {"30", "60", "Screen's (75)", "Screen's (120)", "Custom"}) {
            QVERIFY2(stage.control(label, frameRate), label);
        }

        QCOMPARE(chosen(stage, "resolution"), QString("720p"));
        stage.click(stage.control("Native (3024x1964)", resolution));
        QCOMPARE(QSize(prefs()->width, prefs()->height), QSize(3024, 1964));
        QCOMPARE(chosen(stage, "resolution"), QString("Native (3024x1964)"));
        // Between two entries, where the list itself stays the same
        stage.click(stage.control("1080p", resolution));
        QCOMPARE(chosen(stage, "resolution"), QString("1080p"));

        QCOMPARE(chosen(stage, "frameRate"), QString("60"));
        stage.click(stage.control("Screen's (120)", frameRate));
        QCOMPARE(prefs()->fps, 120);
        QCOMPARE(chosen(stage, "frameRate"), QString("Screen's (120)"));
        QCOMPARE(prefs()->bitrateKbps, prefs()->recommendedBitrate());
    }

    void screensChangeWhileOpen()
    {
        const auto screen = [](int width, int height, int rate) {
            return SystemValues::Screen{QRect(0, 0, width, height), QRect(0, 0, width, height), rate};
        };
        Stage stage("picture");
        QVERIFY2(stage.ready(), qPrintable(stage.error()));
        const auto lookAgain = [&] {
            stage.open("app");
            stage.open("picture");
        };
        const auto offers = [&](const char* choice, const char* label) {
            return stage.control(label, stage.item(choice)) != nullptr;
        };
        QVERIFY(!offers("frameRate", "Screen's (120)"));

        // One more
        fakeSystem().screens += screen(2560, 1600, 120);
        lookAgain();
        QVERIFY(offers("resolution", "1080p (native)"));
        QVERIFY(offers("resolution", "Native (2560x1600)"));
        QVERIFY(offers("frameRate", "Screen's (120)"));

        // Another in its place
        fakeSystem().screens[1] = screen(3440, 1440, 144);
        lookAgain();
        QVERIFY(offers("resolution", "Native (3440x1440)"));
        QVERIFY(!offers("resolution", "Native (2560x1600)"));
        QVERIFY(offers("frameRate", "Screen's (144)"));
        QVERIFY(!offers("frameRate", "Screen's (120)"));

        // One too large to stream: its rate counts all the same
        fakeSystem().screens += SystemValues::Screen{QRect(), QRect(), 165};
        lookAgain();
        QVERIFY(offers("resolution", "Native (3440x1440)"));
        QVERIFY(offers("frameRate", "Screen's (144)"));
        QVERIFY(offers("frameRate", "Screen's (165)"));
    }

    void customResolution()
    {
        Stage stage("picture");
        QVERIFY2(stage.ready(), qPrintable(stage.error()));
        QVERIFY(stage.item("resolution"));
        stage.focus(stage.control("Custom", stage.item("resolution")));
        stage.key(Qt::Key_Return);
        stage.settle();
        QCOMPARE(stage.focusedName(), QString("customWidth"));
        QCOMPARE(text(stage.item("customWidth")), QString("1280"));
        QCOMPARE(text(stage.item("customHeight")), QString("720"));
        QVERIFY(canAccept(stage));
        stage.savePicture("custom-resolution");

        for (const char* bad : {"", "255", "8193", "0"}) {
            type(stage, "customWidth", bad);
            QVERIFY2(!canAccept(stage), bad);
            type(stage, "customWidth", "1600");
            QVERIFY(canAccept(stage));
            type(stage, "customHeight", bad);
            QVERIFY2(!canAccept(stage), bad);
            // Nor with Return
            stage.key(Qt::Key_Return);
            QVERIFY(stage.control("OK"));
            type(stage, "customHeight", "900");
        }
        type(stage, "customWidth", "8192");
        type(stage, "customHeight", "256");
        QVERIFY(canAccept(stage));
        // Only digits, whatever separates thousands
        type(stage, "customWidth", "1.6,0x0");
        QCOMPARE(text(stage.item("customWidth")), QString("1600"));
        type(stage, "customHeight", "900");
        QCOMPARE(prefs()->width, 1280);
        stage.key(Qt::Key_Return);
        stage.settle();

        QCOMPARE(QSize(prefs()->width, prefs()->height), QSize(1600, 900));
        QCOMPARE(prefs()->bitrateKbps, prefs()->recommendedBitrate());
        QCOMPARE(chosen(stage, "resolution"), QString("Custom (1600x900)"));
        QCOMPARE(stage.focused(), stage.control("Custom (1600x900)"));
        QVERIFY(stage.hasRing(stage.focused()));

        // Again, now that it is chosen
        stage.key(Qt::Key_Return);
        stage.settle();
        QCOMPARE(text(stage.item("customWidth")), QString("1600"));
        // What is there is marked, and goes when typing starts
        for (const char digit : {'1', '7', '0', '0'}) {
            QTest::keyClick(stage.window, digit);
        }
        stage.click(stage.control("OK"));
        stage.settle();
        QCOMPARE(prefs()->width, 1700);
        QCOMPARE(chosen(stage, "resolution"), QString("Custom (1700x900)"));
    }

    // Around the limits: OK can be pressed exactly when the setter would take the value
    void controlsHaveTheLimitsOfTheSetters()
    {
        const auto limit = [](const char* name) {
            const QVariant value = prefs()->property(name);
            return value.isValid() ? value.toInt() : -1;
        };
        const int smallest = limit("minimumDimension");
        const int largest = limit("maximumDimension");
        const int slowest = limit("minimumCustomHz");
        const int fastest = limit("maximumCustomHz");
        QVERIFY(smallest > 0 && largest > smallest && slowest > 0 && fastest > slowest);

        Stage stage("picture");
        QVERIFY2(stage.ready(), qPrintable(stage.error()));
        QVERIFY(stage.item("resolution"));
        stage.click(stage.control("Custom", stage.item("resolution")));
        stage.settle();
        for (int size : {smallest - 1, smallest, largest, largest + 1}) {
            const QByteArray typed = QByteArray::number(size);
            for (const bool wide : {true, false}) {
                prefs()->width = 1280;
                prefs()->height = 720;
                prefs()->setResolution(wide ? size : 1280, wide ? 720 : size);
                const bool taken = QSize(prefs()->width, prefs()->height) != QSize(1280, 720);
                QCOMPARE(taken, size >= smallest && size <= largest);
                type(stage, "customWidth", wide ? typed : QByteArray("1280"));
                type(stage, "customHeight", wide ? QByteArray("720") : typed);
                QVERIFY2(canAccept(stage) == taken, typed);
            }
        }
        stage.key(Qt::Key_Escape);
        stage.settle();

        stage.click(stage.find([](QQuickItem* item) { return item->activeFocusOnTab() && text(item).startsWith("Custom"); },
                               stage.item("frameRate")));
        stage.settle();
        for (double rate : {slowest - 0.01, double(slowest), double(fastest), fastest + 0.01}) {
            prefs()->fps = 60;
            prefs()->setCustomFrameRate(rate);
            const bool taken = prefs()->fps != 60;
            QCOMPARE(taken, rate >= slowest && rate <= fastest);
            const QByteArray typed = QByteArray::number(rate, 'f', 2);
            type(stage, "customHz", typed);
            QVERIFY2(canAccept(stage) == taken, typed);
        }
        stage.key(Qt::Key_Escape);
        stage.settle();

        for (const bool unlocked : {false, true}) {
            prefs()->setUnlockBitrate(unlocked);
            prefs()->setBitrateByHand(INT_MAX);
            QCOMPARE(prefs()->bitrateKbps, limit(unlocked ? "unlockedBitrateLimitKbps" : "bitrateLimitKbps"));
            QCOMPARE(stage.item("bitrateKbps")->property("to").toInt(), prefs()->bitrateKbps);
        }
        stage.open("advanced");
        const QString words = help(stage, "unlockBitrateRow");
        QVERIFY2(words.contains(QString(" %1 Mbps").arg(limit("bitrateLimitKbps") / 1000)), qPrintable(words));
    }

    void customFrameRate_data()
    {
        QTest::addColumn<QString>("language");
        QTest::addColumn<QString>("typed");
        QTest::newRow("comma, Italian") << "it_IT" << "59,94";
        QTest::newRow("point, Italian") << "it_IT" << "59.94";
        QTest::newRow("comma, English") << "en_US" << "59,94";
        QTest::newRow("point, English") << "en_US" << "59.94";
    }

    void customFrameRate()
    {
        QFETCH(QString, language);
        QFETCH(QString, typed);
        QLocale::setDefault(QLocale(language));

        Stage stage("picture");
        QVERIFY2(stage.ready(), qPrintable(stage.error()));
        QVERIFY(stage.item("frameRate"));
        stage.focus(stage.control("Custom", stage.item("frameRate")));
        stage.key(Qt::Key_Return);
        stage.settle();
        QCOMPARE(stage.focusedName(), QString("customHz"));
        QCOMPARE(text(stage.item("customHz")), QString("60"));
        const bool italian = language == "it_IT";
        const QString rate = italian ? "59,94" : "59.94";
        QCOMPARE(help(stage, "customHzRow"), "From 10 to 500.\nDecimals, like " + rate + ", need Apollo on the PC.");
        stage.savePicture("custom-frame-rate");
        for (const char* bad : {"", ",", "9,99", "9.99", "500,01", "500.01", "501"}) {
            type(stage, "customHz", bad);
            QCOMPARE(text(stage.item("customHz")), QString(bad));
            QVERIFY2(!canAccept(stage), bad);
        }
        for (const char* good : {"10", "500", "500,00", "75.5"}) {
            type(stage, "customHz", good);
            QVERIFY2(canAccept(stage), good);
        }
        type(stage, "customHz", typed);
        QVERIFY(canAccept(stage));
        QVERIFY(!prefs()->enableFractionalRefreshRate);
        stage.key(Qt::Key_Return);
        stage.settle();

        QVERIFY(prefs()->enableFractionalRefreshRate);
        QCOMPARE(prefs()->customRefreshRate, 59.94);
        QCOMPARE(prefs()->fps, 60);
        QCOMPARE(chosen(stage, "frameRate"), "Custom (" + rate + ")");
        QCOMPARE(stage.focused(), stage.control("Custom (" + rate + ")"));

        // Another one: the rounded rate stays 60, the label must still follow
        stage.key(Qt::Key_Return);
        stage.settle();
        QCOMPARE(text(stage.item("customHz")), rate);
        type(stage, "customHz", "60.25");
        stage.key(Qt::Key_Return);
        stage.settle();
        QCOMPARE(chosen(stage, "frameRate"), QString(italian ? "Custom (60,25)" : "Custom (60.25)"));

        // And back to a whole one
        stage.click(stage.control("60", stage.item("frameRate")));
        QCOMPARE(chosen(stage, "frameRate"), QString("60"));
        QVERIFY(stage.control("Custom", stage.item("frameRate")));
    }

    // As for sizes: what the list has is chosen there
    void customFrameRateFromTheList()
    {
        fakeSystem().screens[0].refreshRate = 144;
        Stage stage("picture");
        QVERIFY2(stage.ready(), qPrintable(stage.error()));
        const auto accept = [&](const char* typed) {
            stage.focus(stage.find([](QQuickItem* item) { return item->activeFocusOnTab() && text(item).startsWith("Custom"); },
                                   stage.item("frameRate")));
            stage.key(Qt::Key_Return);
            stage.settle();
            if (typed) {
                type(stage, "customHz", typed);
            }
            stage.key(Qt::Key_Return);
            stage.settle();
        };
        accept(nullptr);
        QCOMPARE(chosen(stage, "frameRate"), QString("60"));
        QVERIFY(!prefs()->enableFractionalRefreshRate);
        accept("144,00");
        QCOMPARE(chosen(stage, "frameRate"), QString("Screen's (144)"));
        QCOMPARE(prefs()->fps, 144);
        accept("75");
        QCOMPARE(chosen(stage, "frameRate"), QString("Custom (75)"));
        prefs()->save();
        QCOMPARE(settingsFile().value("fps"), QString("75"));
        QCOMPARE(settingsFile().value("fractionalrefreshrate"), QString("false"));
        accept("59.94");
        QCOMPARE(chosen(stage, "frameRate"), QString("Custom (59.94)"));
        accept("60");
        QCOMPARE(chosen(stage, "frameRate"), QString("60"));
        prefs()->save();
        QCOMPARE(settingsFile().value("fps"), QString("60"));
        QCOMPARE(settingsFile().value("fractionalrefreshrate"), QString("false"));
        QCOMPARE(settingsFile().value("customrefreshrate"), QString("59.94"));
    }

    // Older versions stored every rate of one's own as fractional
    void oldWholeCustomRateStays()
    {
        QSettings().setValue("fractionalrefreshrate", true);
        QSettings().setValue("customrefreshrate", 75);
        QSettings().setValue("fps", 75);
        prefs()->reload();
        prefs()->save();
        const QMap<QString, QString> before = settingsFile();
        Stage stage("picture");
        QVERIFY2(stage.ready(), qPrintable(stage.error()));
        QCOMPARE(chosen(stage, "frameRate"), QString("Custom (75)"));
        stage.click(stage.control("Custom (75)"));
        stage.settle();
        QCOMPARE(text(stage.item("customHz")), QString("75"));
        stage.key(Qt::Key_Escape);
        stage.settle();
        prefs()->save();
        QCOMPARE(settingsFile(), before);

        // Confirmed, it becomes a plain one
        stage.click(stage.control("Custom (75)"));
        stage.settle();
        stage.key(Qt::Key_Return);
        stage.settle();
        QCOMPARE(chosen(stage, "frameRate"), QString("Custom (75)"));
        QVERIFY(!prefs()->enableFractionalRefreshRate);
        QCOMPARE(prefs()->fps, 75);
    }

    void cancelCustomChangesNothing()
    {
        prefs()->save();
        const QMap<QString, QString> before = settingsFile();
        Stage stage("picture");
        QVERIFY2(stage.ready(), qPrintable(stage.error()));
        const struct { const char* choice; const char* field; const char* typed; const char* was; } dialogs[] = {
            {"resolution", "customWidth", "1600", "720p"}, {"frameRate", "customHz", "59.94", "60"}};
        for (const auto& dialog : dialogs) {
            for (const bool escape : {true, false}) {
                QVERIFY(stage.item(dialog.choice));
                QQuickItem* custom = stage.control("Custom", stage.item(dialog.choice));
                QVERIFY(custom);
                stage.focus(custom);
                stage.key(Qt::Key_Space);
                stage.settle();
                type(stage, dialog.field, dialog.typed);
                if (escape) {
                    stage.key(Qt::Key_Escape);
                } else {
                    stage.click(stage.control("Cancel"));
                }
                stage.settle();
                QVERIFY(!stage.control("Cancel"));
                QCOMPARE(stage.focused(), custom);
                QCOMPARE(chosen(stage, dialog.choice), QString(dialog.was));
                prefs()->save();
                QCOMPARE(settingsFile(), before);
            }
        }
        QCOMPARE(stage.takeLog(), QString());
    }

    void bitrateFollowsPreference()
    {
        Stage stage("picture");
        QVERIFY2(stage.ready(), qPrintable(stage.error()));
        QQuickItem* slider = stage.item("bitrateKbps");
        QQuickItem* shown = stage.item("bitrateText");
        QVERIFY(slider && shown);
        QCOMPARE(slider->property("value").toInt(), 10000);
        QCOMPARE(slider->property("from").toInt(), 500);
        QCOMPARE(slider->property("to").toInt(), 150000);
        QCOMPARE(text(shown), QString("10 Mbps"));

        const QPointF place = Stage::rect(slider).topLeft();
        stage.focus(slider);
        stage.key(Qt::Key_Right);
        stage.settle();
        QCOMPARE(prefs()->bitrateKbps, 10500);
        QVERIFY(!prefs()->autoAdjustBitrate);
        QCOMPARE(text(shown), QLocale().toString(10.5, 'f', 1) + " Mbps");
        // It must not slide away under the mouse
        QCOMPARE(Stage::rect(slider).topLeft(), place);

        // As the connection test does
        prefs()->setProperty("bitrateKbps", 142000);
        stage.settle();
        QCOMPARE(slider->property("value").toInt(), 142000);
        QCOMPARE(text(shown), QString("142 Mbps"));
        QCOMPARE(Stage::rect(slider).topLeft(), place);

        prefs()->setUnlockBitrate(true);
        QCOMPARE(slider->property("to").toInt(), 500000);
        // The longest text fits in its box
        prefs()->setBitrateByHand(488500);
        stage.settle();
        QQuickItem* words = stage.find([&](QQuickItem* item) { return item != shown && item->isVisible() && text(item) == text(shown); }, shown);
        QVERIFY(words);
        QVERIFY2(words->width() + 2 * 10 <= shown->width(), qPrintable(QString("%1 in %2").arg(words->width()).arg(shown->width())));
        QCOMPARE(Stage::rect(slider).topLeft(), place);
    }

    void bitrateByMouse()
    {
        Stage stage("picture");
        QVERIFY2(stage.ready(), qPrintable(stage.error()));
        QQuickItem* slider = stage.item("bitrateKbps");
        QVERIFY(slider);
        prefs()->setBitrateByHand(40000);
        stage.settle();
        QQuickItem* recommended = stage.item("useRecommendedBitrate");
        const QRectF place = Stage::rect(slider);
        const qreal thumb = 18;
        const qreal way = place.width() - thumb;
        // Down past the recommended 10 Mbps in single pixels, and up again
        const auto at = [&](int x) { return QPoint(qRound(place.left()) + 9 + x, qRound(place.center().y())); };
        const auto below = [&] { return Stage::rect(stage.item("windowModeRow")).top(); };
        const qreal start = below();
        QTest::mousePress(stage.window, Qt::LeftButton, Qt::NoModifier, at(24));
        bool hidden = false;
        for (int i = 0; i <= 48; i++) {
            const int x = qAbs(24 - i);
            QMouseEvent move(QEvent::MouseMove, at(x), stage.window->mapToGlobal(at(x)), Qt::NoButton, Qt::LeftButton, Qt::NoModifier);
            QCoreApplication::sendEvent(stage.window, &move);
            stage.settle();
            QCOMPARE(Stage::rect(slider), place);
            QCOMPARE(below(), start);
            // Within a step of where the mouse is
            const qreal wanted = 500 + x / way * (150000 - 500);
            QVERIFY2(qAbs(prefs()->bitrateKbps - wanted) <= 500, qPrintable(QString("%1 at %2").arg(prefs()->bitrateKbps).arg(x)));
            hidden = hidden || !recommended->isVisible();
        }
        QTest::mouseRelease(stage.window, Qt::LeftButton, Qt::NoModifier, at(24));
        QVERIFY(hidden);
        QVERIFY(recommended->isVisible());

        // Released on the recommended value the line goes; dragged from there it comes at the end
        prefs()->useRecommendedBitrate();
        stage.settle();
        const qreal without = below();
        QVERIFY(without < start);
        QTest::mousePress(stage.window, Qt::LeftButton, Qt::NoModifier, at(100));
        stage.settle();
        QVERIFY(prefs()->bitrateKbps != prefs()->recommendedBitrate());
        QCOMPARE(below(), without);
        QTest::mouseRelease(stage.window, Qt::LeftButton, Qt::NoModifier, at(100));
        stage.settle();
        QVERIFY(recommended->isVisible());
        QCOMPARE(below(), start);
    }

    void recommendedAppears()
    {
        Stage stage("picture");
        QVERIFY2(stage.ready(), qPrintable(stage.error()));
        QQuickItem* button = stage.item("useRecommendedBitrate");
        QVERIFY(button);
        QVERIFY(!button->isVisible());

        prefs()->setBitrateByHand(20000);
        stage.settle();
        QVERIFY(button->isVisible());
        QCOMPARE(text(button), QString("Use the recommended 10 Mbps"));
        stage.savePicture("recommended");
        // Follows everything it is made from
        stage.click(stage.control("30"));
        QCOMPARE(text(button), QString("Use the recommended 5 Mbps"));
        stage.click(stage.control("1080p (native)"));
        QCOMPARE(text(button), QString("Use the recommended 10 Mbps"));
        prefs()->setYuv444(true);
        stage.settle();
        QVERIFY(!button->isVisible());
        prefs()->setYuv444(false);
        stage.settle();

        stage.focus(button);
        stage.key(Qt::Key_Return);
        stage.settle();
        QCOMPARE(prefs()->bitrateKbps, 10000);
        QVERIFY(prefs()->autoAdjustBitrate);
        QVERIFY(!button->isVisible());
        QCOMPARE(stage.focusedName(), QString("bitrateKbps"));
        QVERIFY(stage.hasRing(stage.focused()));

        // More than the limit without "very high bitrates"
        prefs()->setResolution(3840, 2160);
        prefs()->setFrameRate(120);
        prefs()->setYuv444(true);
        prefs()->setBitrateByHand(1000);
        QCOMPARE(text(button), QString("Use the recommended 150 Mbps"));
        prefs()->setUnlockBitrate(true);
        QVERIFY(prefs()->recommendedBitrate() > 150000);
        QCOMPARE(text(button), QString("Use the recommended %1 Mbps").arg(prefs()->recommendedBitrate() / 1000));
    }

    void testButtonReasons()
    {
        Stage stage("picture");
        QVERIFY2(stage.ready(), qPrintable(stage.error()));
        QQuickItem* button = stage.item("testConnection");
        QVERIFY(button);
        const auto reason = [&] { return help(stage, "bitrateKbpsRow").section('\n', 1); };
        QCOMPARE(help(stage, "bitrateKbpsRow").section('\n', 0, 0), QString("Lower it if the picture stutters."));
        QCOMPARE(reason(), QString("To test the connection, choose a PC on the first screen."));
        QVERIFY(!button->isEnabled());

        QQuickItem* page = stage.item("settingsPage");
        page->setProperty("selectedPc", pc(false, true));
        QCOMPARE(reason(), QString("Den is off, so the connection can't be tested."));
        QVERIFY(!button->isEnabled());
        page->setProperty("selectedPc", pc(true, false));
        QCOMPARE(reason(), QString("Den isn't paired yet, so the connection can't be tested."));
        QVERIFY(!button->isEnabled());
        page->setProperty("selectedPc", pc(true, true));
        QCOMPARE(reason(), QString("Tests Den."));
        QVERIFY(button->isEnabled());
    }

    void testConnection()
    {
        Stage stage(pictureInAStackView());
        QVERIFY2(stage.ready(), qPrintable(stage.error()));
        QTRY_VERIFY(stage.group());
        QQuickItem* button = stage.item("testConnection");
        QVERIFY(button);
        QCOMPARE(stage.group()->property("speedTestDialog").toUrl(), QUrl("qrc:/gui/SpeedTestDialog.qml"));
        stage.group()->setProperty("speedTestDialog", QUrl::fromLocalFile(QFINDTESTDATA("FakeSpeedTestDialog.qml")));
        stage.item("settingsPage")->setProperty("selectedPc", pc(true, true));

        for (const bool byKeyboard : {true, false}) {
            if (byKeyboard) {
                stage.focus(button);
                stage.key(Qt::Key_Return);
            } else {
                stage.click(button);
            }
            stage.settle();
            QCOMPARE(stage.takeLog(), QString("open Den 3 true "));
            QCOMPARE(stage.focusedName(), QString("speedTestContent"));
            // A controller sends the keys of Qt's own buttons meanwhile
            QCOMPARE(fakeGamepads().uiNavMode, 1);
            // Sets 42 Mbps and closes
            stage.key(Qt::Key_U);
            QTRY_COMPARE(stage.focused(), button);
            QCOMPARE(fakeGamepads().uiNavMode, 0);
            QCOMPARE(stage.hasRing(button), byKeyboard);
            QCOMPARE(stage.item("bitrateKbps")->property("value").toInt(), 42000);
            QTRY_COMPARE(stage.host->property("log").toString(), QString("gone "));
            stage.takeLog();
        }

        // The PC went off meanwhile
        stage.focus(button);
        stage.key(Qt::Key_Return);
        stage.settle();
        QCOMPARE(stage.takeLog(), QString("open Den 3 true "));
        stage.item("settingsPage")->setProperty("selectedPc", pc(false, true));
        stage.key(Qt::Key_U);
        QTRY_COMPARE(stage.focusedName(), QString("bitrateKbps"));
        QTRY_COMPARE(stage.host->property("log").toString(), QString("gone "));

        // Closing the app with the dialog open must not complain
        stage.item("settingsPage")->setProperty("selectedPc", pc(true, true));
        stage.click(button);
        stage.settle();
        QCOMPARE(stage.focusedName(), QString("speedTestContent"));
    }

    // The list of PCs is sorted again when one is found, renamed or removed
    void testConnectionKeepsItsPc()
    {
        Stage stage(pictureInAStackView());
        QVERIFY2(stage.ready(), qPrintable(stage.error()));
        QTRY_VERIFY(stage.group());
        QQuickItem* page = stage.item("settingsPage");
        stage.group()->setProperty("speedTestDialog", QUrl::fromLocalFile(QFINDTESTDATA("FakeSpeedTestDialog.qml")));
        page->setProperty("selectedPc", pc(true, true));
        stage.click(stage.item("testConnection"));
        stage.settle();
        QQuickItem* dialog = stage.item("speedTestContent");
        QVERIFY(dialog);
        QCOMPARE(text(dialog), QString("Den 3"));

        QVariantMap moved = pc(true, true);
        moved["index"] = 1;
        page->setProperty("selectedPc", moved);
        QCOMPARE(text(dialog), QString("Den 1"));
        moved["name"] = "Attic";
        moved["index"] = 0;
        page->setProperty("selectedPc", moved);
        QCOMPARE(text(dialog), QString("Attic 0"));
        // Another PC is not the one the dialog was opened for
        QVariantMap other = pc(true, true);
        other["uuid"] = "v";
        other["name"] = "Other";
        page->setProperty("selectedPc", other);
        QCOMPARE(text(dialog), QString("Attic -1"));
        page->setProperty("selectedPc", moved);
        QCOMPARE(text(dialog), QString("Attic 0"));
        page->setProperty("selectedPc", QVariant::fromValue(nullptr));
        QCOMPARE(text(dialog), QString("Attic -1"));
        stage.key(Qt::Key_U);
        QTRY_COMPARE(stage.focusedName(), QString("bitrateKbps"));
    }

    void controllerKeysAfterTheGroupIsGone()
    {
        {
            Stage stage(pictureInAStackView());
            QVERIFY2(stage.ready(), qPrintable(stage.error()));
            QTRY_VERIFY(stage.group());
            stage.group()->setProperty("speedTestDialog", QUrl::fromLocalFile(QFINDTESTDATA("FakeSpeedTestDialog.qml")));
            stage.item("settingsPage")->setProperty("selectedPc", pc(true, true));
            // Without the dialog the group leaves it alone
            fakeGamepads().setUiNavMode(true);
            stage.item("settingsPage")->setProperty("group", "app");
            stage.settle();
            QCOMPARE(fakeGamepads().uiNavMode, 1);
            stage.item("settingsPage")->setProperty("group", "picture");
            stage.settle();
            fakeGamepads().setUiNavMode(false);
            stage.group()->setProperty("speedTestDialog", QUrl::fromLocalFile(QFINDTESTDATA("FakeSpeedTestDialog.qml")));
            stage.click(stage.item("testConnection"));
            stage.settle();
            QCOMPARE(fakeGamepads().uiNavMode, 1);
            stage.item("settingsPage")->setProperty("group", "app");
            QTRY_COMPARE(fakeGamepads().uiNavMode, 0);
        }
        QCOMPARE(fakeGamepads().uiNavMode, 0);
    }

    void windowModeNamesTheBest()
    {
        const auto recommended = prefs()->recommendedFullScreenMode;
        const auto restore = qScopeGuard([&] { prefs()->recommendedFullScreenMode = recommended; });
        const struct { StreamingPreferences::WindowMode mode; const char* help; } modes[] = {
            {StreamingPreferences::WM_FULLSCREEN, "Full screen works best on this computer."},
            {StreamingPreferences::WM_FULLSCREEN_DESKTOP, "Borderless works best on this computer."}};
        for (const auto& wanted : modes) {
            prefs()->recommendedFullScreenMode = wanted.mode;
            Stage stage("picture");
            QVERIFY2(stage.ready(), qPrintable(stage.error()));
            QVERIFY(stage.item("windowModeRow"));
            QCOMPARE(help(stage, "windowModeRow"), QString("How the game opens on this screen. ") + wanted.help);
            QQuickItem* choice = stage.item("windowMode");
            const qreal full = Stage::rect(stage.control("Full screen", choice)).left();
            const qreal borderless = Stage::rect(stage.control("Borderless", choice)).left();
            const qreal window = Stage::rect(stage.control("Window", choice)).left();
            QVERIFY(full < borderless && borderless < window);
            stage.click(stage.control("Window", choice));
            QCOMPARE(prefs()->windowMode, StreamingPreferences::WM_WINDOWED);
            QCOMPARE(chosen(stage, "windowMode"), QString("Window"));
            stage.click(stage.control("Borderless", choice));
            QCOMPARE(prefs()->windowMode, StreamingPreferences::WM_FULLSCREEN_DESKTOP);
            stage.click(stage.control("Full screen", choice));
            QCOMPARE(prefs()->windowMode, StreamingPreferences::WM_FULLSCREEN);
        }
    }

    void hiddenRows()
    {
        {
            Stage stage("picture");
            QVERIFY2(stage.ready(), qPrintable(stage.error()));
            QVERIFY(stage.item("windowModeRow") && stage.item("windowModeRow")->isVisible());
            QVERIFY(stage.item("windowMode")->isEnabled());
            QVERIFY(stage.item("enableHdr")->isEnabled());
            QCOMPARE(help(stage, "enableHdrRow"), QString("Only on HDR screens, with a game that supports it."));
        }
        fakeSystem().rendererAlwaysFullScreen = true;
        fakeSystem().supportsHdr = false;
        prefs()->enableHdr = true;
        {
            Stage stage("picture");
            QVERIFY(stage.item("windowModeRow")->isVisible());
            QVERIFY(!stage.item("windowMode")->isEnabled());
            QVERIFY(!stage.item("enableHdr")->isEnabled());
            QVERIFY(!stage.item("enableHdr")->property("checked").toBool());
            QCOMPARE(help(stage, "enableHdrRow"), QString("This computer can't show HDR."));
            stage.savePicture("disabled");
        }
        QVERIFY(prefs()->enableHdr);
        fakeSystem().hasDesktopEnvironment = false;
        Stage stage("picture");
        QVERIFY(!stage.item("windowModeRow")->isVisible());
    }

    void switchesWrite_data()
    {
        QTest::addColumn<QString>("key");
        QTest::newRow("enableHdr") << "hdr";
        QTest::newRow("enableVsync") << "vsync";
        QTest::newRow("framePacing") << "framepacing";
        QTest::newRow("useVirtualDisplay") << "virtualdisplay";
        QTest::newRow("enableResolutionScaling") << "resolutionscaling";
    }

    void switchesWrite()
    {
        QFETCH(QString, key);
        const char* name = QTest::currentDataTag();
        const bool before = prefs()->property(name).toBool();
        {
            Stage stage("picture");
            QVERIFY2(stage.ready(), qPrintable(stage.error()));
            QQuickItem* control = stage.item(name);
            QVERIFY(control);
            QCOMPARE(control->property("checked").toBool(), before);
            stage.focus(control);
            stage.key(Qt::Key_Space);
            QCOMPARE(control->property("checked").toBool(), !before);
        }
        QVERIFY2(settingsFile().contains(key), qPrintable(settingsFile().keys().join(' ')));
        QCOMPARE(settingsFile().value(key), QString(before ? "false" : "true"));
    }

    void pacingKeepsStoredValue()
    {
        prefs()->framePacing = true;
        {
            Stage stage("picture");
            QVERIFY2(stage.ready(), qPrintable(stage.error()));
            QQuickItem* pacing = stage.item("framePacing");
            QVERIFY(pacing);
            QVERIFY(pacing->isEnabled() && pacing->property("checked").toBool());
            stage.focus(stage.item("enableVsync"));
            stage.key(Qt::Key_Space);
            QVERIFY(!pacing->isEnabled());
            QVERIFY(!pacing->property("checked").toBool());
        }
        QCOMPARE(settingsFile().value("vsync"), QString("false"));
        QCOMPARE(settingsFile().value("framepacing"), QString("true"));
        Stage stage("picture");
        stage.focus(stage.item("enableVsync"));
        stage.key(Qt::Key_Space);
        QVERIFY(stage.item("framePacing")->property("checked").toBool());
    }

    void scaleRowOnlyWhenOn()
    {
        Stage stage("picture");
        QVERIFY2(stage.ready(), qPrintable(stage.error()));
        QQuickItem* row = stage.item("resolutionScaleFactorRow");
        QVERIFY(row);
        QVERIFY(!row->isVisible());
        stage.focus(stage.item("enableResolutionScaling"));
        stage.key(Qt::Key_Space);
        stage.settle();
        QVERIFY(row->isVisible());
        QCOMPARE(row->property("title").toString(), QString("Scale"));

        QQuickItem* slider = stage.item("resolutionScaleFactor");
        QCOMPARE(slider->property("from").toInt(), 50);
        QCOMPARE(slider->property("to").toInt(), 200);
        QCOMPARE(text(stage.item("scaleText")), QString("100%"));
        stage.focus(slider);
        stage.key(Qt::Key_Right);
        QCOMPARE(prefs()->resolutionScaleFactor, 105);
        QCOMPARE(text(stage.item("scaleText")), QString("105%"));
        // The switch has moved by then
        QTest::qWait(250);
        stage.savePicture("scale");
    }

    // Labels that come from C++ too, and without losing the place
    void pictureInAnotherLanguage()
    {
        class Capitals : public QTranslator
        {
            QString translate(const char*, const char* text, const char*, int) const override
            {
                return QString(text).toUpper();
            }
            bool isEmpty() const override { return false; }
        };

        prefs()->width = 1600;
        prefs()->height = 900;
        Stage stage("picture");
        QVERIFY2(stage.ready(), qPrintable(stage.error()));
        QQuickItem* custom = stage.control("Custom (1600x900)");
        QVERIFY(custom);
        stage.focus(custom);
        Capitals capitals;
        QCoreApplication::installTranslator(&capitals);
        sharedEngine()->retranslate();
        stage.settle();
        const QString label = chosen(stage, "resolution");
        const bool rates = stage.control("CUSTOM", stage.item("frameRate"));
        QQuickItem* focused = stage.focused();
        QCoreApplication::removeTranslator(&capitals);
        sharedEngine()->retranslate();
        QCOMPARE(label, QString("CUSTOM (1600X900)"));
        QVERIFY(rates);
        QCOMPARE(focused, custom);
        QCOMPARE(chosen(stage, "resolution"), QString("Custom (1600x900)"));
    }

    // Controls below their words, and all of them within reach of the arrows
    void pictureInANarrowWindow()
    {
        prefs()->enableResolutionScaling = true;
        Stage stage("picture", {800, 600});
        QVERIFY2(stage.ready(), qPrintable(stage.error()));
        prefs()->setBitrateByHand(20000);
        stage.settle();
        stage.key(Qt::Key_Down);
        stage.key(Qt::Key_Return);
        QStringList seen;
        for (int i = 0; i < 16; i++) {
            seen += stage.focusedName();
            stage.key(Qt::Key_Down);
            stage.settle();
            if (i == 3) {
                stage.savePicture("narrow");
            }
        }
        for (const char* name : {"bitrateKbps", "useRecommendedBitrate", "enableHdr", "enableVsync", "framePacing",
                                 "useVirtualDisplay", "enableResolutionScaling", "resolutionScaleFactor"}) {
            QVERIFY2(seen.contains(name), qPrintable(seen.join(' ')));
        }
    }
};

SETTINGS_TEST_MAIN(TestSettings)
#include "tst_settings.moc"
