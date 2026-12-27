#include "settingstest.h"

#include <QSettings>
#include <QTemporaryDir>
#include <SDL.h>

// The groups "Sound and microphone", "Mouse and keyboard" and "Controller"

// SDL reads its audio driver when audio starts. Back to the dummy one when this goes. Only
// drivers that know no real device: "disk" records from a file, an unknown one doesn't start.
struct AudioDriver
{
    explicit AudioDriver(const char* name) { qputenv("SDL_AUDIODRIVER", name); }
    ~AudioDriver()
    {
        qputenv("SDL_AUDIODRIVER", "dummy");
        qunsetenv("SDL_DISKAUDIOFILEIN");
    }
};

// What the dummy driver calls its one capture device
static const char* const DUMMY_MICROPHONE = "System audio capture device";

class TestA : public SettingsTest
{
    Q_OBJECT

    static QString help(const Stage& stage, const char* row)
    {
        const QQuickItem* item = stage.item(row);
        return item ? item->property("help").toString() : QString("no such row");
    }

    // As a user: a switch or an option with a click or Space, a list with its line
    static void press(Stage& stage, const QString& name, const QString& label, bool byKey)
    {
        QQuickItem* control = stage.item(name);
        QVERIFY2(control && control->isVisible(), qPrintable(name));
        const bool isList = control->property("currentIndex").isValid();
        QQuickItem* target = label.isEmpty() || isList ? control : stage.control(label, control);
        QVERIFY2(target, qPrintable(label));
        if (byKey) {
            stage.focus(target);
            stage.key(Qt::Key_Space);
        } else {
            stage.click(target);
        }
        if (isList) {
            stage.settle();
            QQuickItem* line = stage.find([&](QQuickItem* item) { return item->property("text").toString() == label; },
                                          stage.item("selectList"));
            QVERIFY2(line, qPrintable(label));
            stage.click(line);
        }
        stage.settle();
    }

private slots:
    void eachRowWritesItsValue_data()
    {
        QTest::addColumn<QString>("group");
        // Of the control, and of the preference
        QTest::addColumn<QString>("name");
        QTest::addColumn<QString>("key");
        QTest::addColumn<QString>("title");
        QTest::addColumn<QString>("help");
        // What is pressed, in turn: an option's label, or "" for a switch
        QTest::addColumn<QStringList>("presses");
        // What each press stores
        QTest::addColumn<QVariantList>("values");

        const QStringList twice{"", ""};
        // A switch that shows the stored value, off at first; one that starts on; one that shows the opposite
        const QVariantList onOff{true, false};
        const QVariantList offOn{false, true};

        QTest::newRow("speakers") << "sound" << "audioConfig" << "audiocfg" << "Speakers" << ""
            << QStringList{"5.1", "7.1", "Stereo"}
            << QVariantList{int(StreamingPreferences::AC_51_SURROUND), int(StreamingPreferences::AC_71_SURROUND),
                            int(StreamingPreferences::AC_STEREO)};
        // Not playAudioOnHost: on at first, the first press lets the PC play
        QTest::newRow("silence the PC") << "sound" << "playAudioOnHost" << "hostaudio"
            << "Silence the PC's own speakers" << "Restart the game for this to take effect." << twice << onOff;
        QTest::newRow("mute") << "sound" << "muteOnFocusLoss" << "muteonfocusloss"
            << "Mute when another window is in front" << "" << twice << onOff;
        QTest::newRow("send microphone") << "sound" << "enableMicrophone" << "enablemicrophone" << "Send my microphone"
            << "The PC needs an Apollo version that supports it. Ctrl+Alt+Shift+K turns it off and on while you play."
            << twice << onOff;
        QTest::newRow("microphone") << "sound" << "microphoneDevice" << "microphonedevice" << "Microphone" << ""
            << QStringList{DUMMY_MICROPHONE, "System default"} << QVariantList{DUMMY_MICROPHONE, ""};
        QTest::newRow("mouse is for") << "input" << "absoluteMouseMode" << "mouseacceleration" << "Mouse is for"
            << "Desktop leaves your cursor free, without locking it to the game. Ctrl+Alt+Shift+M switches while you play."
            << QStringList{"Desktop", "Games"} << onOff;
        QTest::newRow("shortcuts") << "input" << "captureSysKeysMode" << "capturesyskeys"
            << "Send shortcuts like Alt+Tab to the PC" << ""
            << QStringList{"In full screen", "Always", "Never"}
            << QVariantList{int(StreamingPreferences::CSK_FULLSCREEN), int(StreamingPreferences::CSK_ALWAYS),
                            int(StreamingPreferences::CSK_OFF)};
        QTest::newRow("swap buttons") << "input" << "swapMouseButtons" << "swapmousebuttons"
            << "Swap left and right buttons" << "" << twice << onOff;
        QTest::newRow("reverse scrolling") << "input" << "reverseScrollDirection" << "reversescroll"
            << "Reverse scrolling" << "" << twice << onOff;
        // Not absoluteTouchMode: on at first
        QTest::newRow("trackpad") << "input" << "absoluteTouchMode" << "abstouchmode"
            << "Use the touchscreen as a trackpad" << "" << twice << offOn;
        QTest::newRow("swap A/B") << "controller" << "swapFaceButtons" << "swapfacebuttons" << "Swap A/B and X/Y"
            << "For Nintendo-style controllers." << twice << onOff;
        QTest::newRow("hold Start") << "controller" << "gamepadMouse" << "gamepadmouse"
            << "Hold Start to move the mouse" << "" << twice << offOn;
        QTest::newRow("in the background") << "controller" << "backgroundGamepad" << "backgroundgamepad"
            << "Keep working when another window is in front" << "" << twice << onOff;
        // Not multiController: off at first
        QTest::newRow("one controller") << "controller" << "multiController" << "multicontroller"
            << "Always show one controller to the PC" << "For games that need one before they start." << twice << offOn;
    }

    void eachRowWritesItsValue()
    {
        QFETCH(QString, group);
        QFETCH(QString, name);
        QFETCH(QString, key);
        QFETCH(QString, title);
        QFETCH(QString, help);
        QFETCH(QStringList, presses);
        QFETCH(QVariantList, values);

        // The switches that show the opposite of what is stored
        const bool inverted = name == "playAudioOnHost" || name == "absoluteTouchMode" || name == "multiController";
        if (name == "microphoneDevice") {
            prefs()->enableMicrophone = true;
            prefs()->save();
        }

        for (int i = 0; i < presses.size(); i++) {
            const QVariant expected = values[i];
            {
                Stage stage(group);
                QVERIFY2(stage.ready(), qPrintable(stage.error()));
                QQuickItem* row = stage.item(name + "Row");
                QVERIFY(row);
                QCOMPARE(row->property("title").toString(), title);
                QCOMPARE(row->property("help").toString(), help);

                // By mouse and by key in turn
                press(stage, name, presses[i], i % 2 == 1);
                if (QTest::currentTestFailed()) {
                    return;
                }

                QVariant actual = prefs()->property(name.toLatin1());
                QVERIFY(actual.convert(expected.userType()));
                QCOMPARE(actual, expected);
                if (presses[i].isEmpty()) {
                    QCOMPARE(stage.item(name)->property("checked").toBool(), expected.toBool() != inverted);
                }
            }
            // Left: what comes back is what was stored
            QVariant stored = QSettings().value(key);
            QVERIFY(stored.isValid());
            QVERIFY(stored.convert(expected.userType()));
            QCOMPARE(stored, expected);
            prefs()->reload();
        }
    }

    void microphoneRowsOnlyWhenOn()
    {
        Stage stage("sound");
        QVERIFY2(stage.ready(), qPrintable(stage.error()));
        QVERIFY(stage.item("microphoneDeviceRow") && stage.item("microphoneMonitorLevelRow"));
        QVERIFY(!stage.item("microphoneDeviceRow")->isVisible());
        QVERIFY(!stage.item("microphoneMonitorLevelRow")->isVisible());
        QVERIFY(!microphoneIsOpen());

        press(stage, "enableMicrophone", QString(), false);
        QVERIFY(stage.item("microphoneDeviceRow")->isVisible());
        QVERIFY(stage.item("microphoneMonitorLevelRow")->isVisible());
        QVERIFY(microphoneIsOpen());
        QCOMPARE(stage.item("microphoneMonitorLevelRow")->property("title").toString(), QString("Level"));
        QCOMPARE(help(stage, "microphoneMonitorLevelRow"),
                 QString("Showing the system default microphone. Say something: the bar should move."));
        QVERIFY(!stage.item("microphoneMonitorLevel")->property("active").toBool());

        // The preview follows the choice
        press(stage, "microphoneDevice", DUMMY_MICROPHONE, false);
        QCOMPARE(help(stage, "microphoneMonitorLevelRow"),
                 QString("Showing the selected microphone. Say something: the bar should move."));

        press(stage, "enableMicrophone", QString(), false);
        QVERIFY(!stage.item("microphoneDeviceRow")->isVisible());
        QVERIFY(!stage.item("microphoneMonitorLevelRow")->isVisible());
        QVERIFY(!microphoneIsOpen());
    }

    void missingMicrophoneKept()
    {
        prefs()->enableMicrophone = true;
        prefs()->save();
        // Not in the list yet: the group asks for it when it opens
        prefs()->microphoneDevice = "Ghost mic";
        QVERIFY(!prefs()->microphoneDevices().contains("Ghost mic"));
        {
            Stage stage("sound");
            QVERIFY2(stage.ready(), qPrintable(stage.error()));
            QQuickItem* select = stage.item("microphoneDevice");
            QVERIFY(select);
            QCOMPARE(select->property("text").toString(), QString("Ghost mic (not connected)"));
            QCOMPARE(help(stage, "microphoneMonitorLevelRow"),
                     QString("The selected microphone could not be opened. The stream would use the system default "
                             "microphone."));
            stage.savePicture("sound-missing");
        }
        QCOMPARE(prefs()->microphoneDevice, QString("Ghost mic"));
        QCOMPARE(QSettings().value("microphonedevice").toString(), QString("Ghost mic"));

        // The list changes while the group is open
        Stage stage("sound");
        QVERIFY2(stage.ready(), qPrintable(stage.error()));
        QQuickItem* select = stage.item("microphoneDevice");
        prefs()->setProperty("microphoneDevice", "Other ghost");
        prefs()->refreshMicrophoneDevices();
        prefs()->refreshMicrophoneMonitor();
        QCOMPARE(select->property("text").toString(), QString("Other ghost (not connected)"));

        // Another one is chosen: the missing one is no longer offered
        press(stage, "microphoneDevice", DUMMY_MICROPHONE, false);
        QCOMPARE(select->property("text").toString(), QString(DUMMY_MICROPHONE));
        QCOMPARE(prefs()->microphoneDevices(), QStringList{DUMMY_MICROPHONE});
    }

    // The only microphone, unplugged: there is no default to fall back on
    void missingMicrophoneWithoutADefault()
    {
        const AudioDriver driver("disk");
        qputenv("SDL_DISKAUDIOFILEIN", "no-such-folder/input.raw");
        prefs()->enableMicrophone = true;
        prefs()->microphoneDevice = "Ghost mic";
        Stage stage("sound");
        QVERIFY2(stage.ready(), qPrintable(stage.error()));
        QCOMPARE(stage.item("microphoneDevice")->property("text").toString(), QString("Ghost mic (not connected)"));
        QCOMPARE(help(stage, "microphoneMonitorLevelRow"),
                 QString("Microphone preview unavailable: the microphone could not be opened."));
    }

    void presentMicrophoneThatDoesNotOpen()
    {
        const AudioDriver driver("disk");
        qputenv("SDL_DISKAUDIOFILEIN", "no-such-folder/input.raw");
        prefs()->enableMicrophone = true;
        prefs()->microphoneDevice = DUMMY_MICROPHONE;
        Stage stage("sound");
        QVERIFY2(stage.ready(), qPrintable(stage.error()));
        QCOMPARE(stage.item("microphoneDevice")->property("text").toString(), QString(DUMMY_MICROPHONE));
        QCOMPARE(help(stage, "microphoneMonitorLevelRow"),
                 QString("Microphone preview unavailable: the microphone could not be opened."));
    }

    void missingMicrophoneComesBack()
    {
        prefs()->enableMicrophone = true;
        prefs()->microphoneDevice = "USB mic";
        Stage stage("sound");
        QVERIFY2(stage.ready(), qPrintable(stage.error()));
        QQuickItem* select = stage.item("microphoneDevice");
        QCOMPARE(select->property("text").toString(), QString("USB mic (not connected)"));
        prefs()->setConnectedMicrophones({"USB mic"});
        QCOMPARE(select->property("text").toString(), QString("USB mic"));
        prefs()->setConnectedMicrophones({});
        QCOMPARE(select->property("text").toString(), QString("USB mic (not connected)"));
    }

    void levelShowsASignal()
    {
        // A loud square wave, ten seconds of it
        const QTemporaryDir folder;
        QVERIFY(folder.isValid());
        QByteArray samples;
        for (int i = 0; i < 480000; i++) {
            const qint16 sample = (i / 48) % 2 ? 16000 : -16000;
            samples.append(reinterpret_cast<const char*>(&sample), sizeof(sample));
        }
        QFile input(folder.filePath("input.raw"));
        QVERIFY(input.open(QIODevice::WriteOnly));
        input.write(samples);
        input.close();

        prefs()->enableMicrophone = true;
        {
            const AudioDriver driver("disk");
            qputenv("SDL_DISKAUDIOFILEIN", QFile::encodeName(input.fileName()));
            Stage stage("sound", {1280, 760});
            QVERIFY2(stage.ready(), qPrintable(stage.error()));
            QQuickItem* meter = stage.item("microphoneMonitorLevel");
            QVERIFY(meter);
            QTRY_VERIFY(meter->property("active").toBool());
            QVERIFY(meter->property("level").toReal() > 0.4);
            QCOMPARE(help(stage, "microphoneMonitorLevelRow"),
                     QString("Showing the system default microphone. I can hear you."));
            stage.savePicture("sound");
        }
    }

    void problemInPlaceOfSaySomething()
    {
        prefs()->enableMicrophone = true;
        Stage stage("sound");
        QVERIFY2(stage.ready(), qPrintable(stage.error()));
        const AudioDriver driver("no-such-driver");
        prefs()->refreshMicrophoneMonitor();
        QCOMPARE(help(stage, "microphoneMonitorLevelRow"),
                 QString("Microphone preview unavailable: audio initialization failed."));
    }

    void withoutADesktop()
    {
        fakeSystem().hasDesktopEnvironment = false;
        prefs()->captureSysKeysMode = StreamingPreferences::CSK_OFF;
        {
            Stage stage("sound");
            QVERIFY2(stage.ready(), qPrintable(stage.error()));
            QVERIFY(stage.item("muteOnFocusLossRow"));
            QVERIFY(!stage.item("muteOnFocusLossRow")->isVisible());

            stage.open("controller");
            QVERIFY(stage.item("backgroundGamepadRow"));
            QVERIFY(!stage.item("backgroundGamepadRow")->isVisible());

            stage.open("input");
            QQuickItem* shortcuts = stage.item("captureSysKeysMode");
            QVERIFY(shortcuts);
            QVERIFY(!shortcuts->isEnabled());
            QCOMPARE(shortcuts->property("value").toInt(), int(StreamingPreferences::CSK_ALWAYS));
            stage.click(stage.control("In full screen", shortcuts));
        }
        QCOMPARE(prefs()->captureSysKeysMode, StreamingPreferences::CSK_OFF);
        QCOMPARE(QSettings().value("capturesyskeys").toInt(), int(StreamingPreferences::CSK_OFF));
    }

    void pictures()
    {
        for (const char* group : {"input", "controller"}) {
            Stage stage(group, {1280, 720});
            QVERIFY2(stage.ready(), qPrintable(stage.error()));
            stage.savePicture(group);
        }
    }
};

SETTINGS_TEST_MAIN(TestA)
#include "tst_a.moc"
