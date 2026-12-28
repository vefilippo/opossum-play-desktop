// The menu over a stream, StreamMenu.qml, with a real StreamMenuState and no stream: what it shows,
// in English and Italian, and how keys and the mouse move and choose in it.
#include <QtTest>

#include <QGuiApplication>
#include <QSignalSpy>
#include <QTranslator>

#include <algorithm>

#include "appfonts.h"
#include "longerlanguage.h"
#include "menutest.h"

static QStringList s_Warnings;
static QtMessageHandler s_TestLibHandler;

static void collectWarnings(QtMsgType type, const QMessageLogContext& context, const QString& message)
{
    if (type != QtDebugMsg && type != QtInfoMsg) {
        s_Warnings += message;
    }
    s_TestLibHandler(type, context, message);
}

class TestScreen : public QObject
{
    Q_OBJECT

    QTranslator m_Italian;
    Longer m_Longer;
    QTranslator* m_Speaking = nullptr;

    void speak(const QString& language)
    {
        if (language == "it") {
            m_Speaking = &m_Italian;
        } else if (language == "longer") {
            m_Speaking = &m_Longer;
        } else {
            return;
        }
        QVERIFY(QCoreApplication::installTranslator(m_Speaking));
    }

    static QString detailOf(MenuStage& stage, const QString& name)
    {
        QQuickItem* tile = stage.item(name);
        return tile ? tile->property("detail").toString() : QString("no " + name);
    }

    // Every item the keys can reach now
    static QStringList reachable(MenuStage& stage)
    {
        QStringList names;
        stage.find([&](QQuickItem* item) {
            if (item->isVisible() && item->property("isMenuItem").toBool()) {
                names += item->objectName();
            }
            return false;
        });
        names.sort();
        return names;
    }

private slots:
    void initTestCase()
    {
        s_TestLibHandler = qInstallMessageHandler(collectWarnings);
        // As in the app
        qputenv("QSG_RENDER_LOOP", "basic");
        // Direct3D waits up to a second for each frame that is grabbed but not shown
        qputenv("QT_D3D_MAX_FRAME_LATENCY", "0");
        connect(qGuiApp, &QGuiApplication::focusWindowChanged, this, [](QWindow* window) {
            if (window && QGuiApplication::platformName() != "offscreen") {
                s_Warnings += "A test window became the active one";
            }
        });
        QVERIFY(loadAppFonts());
        // As Task 4 does in the app
        qmlRegisterUncreatableType<StreamMenuState>("StreamMenuState", 1, 0, "StreamMenuState", "Made by the session");
        QVERIFY(m_Italian.load(":/languages/qml_it.qm"));
    }

    void cleanup()
    {
        if (m_Speaking) {
            QCoreApplication::removeTranslator(m_Speaking);
            m_Speaking = nullptr;
        }
        const QStringList warnings = s_Warnings;
        s_Warnings.clear();
        QVERIFY2(warnings.isEmpty(), qPrintable(warnings.join('\n')));
    }

    void opensAsOneRow()
    {
        MenuStage stage;
        QVERIFY2(stage.ready(), qPrintable(stage.error()));
        QVERIFY(!stage.expanded());
        QCOMPARE(stage.current(), QString("tile-microphone"));
        QVERIFY(stage.hasRing("tile-microphone"));
        for (const char* name : {"tile-microphone", "tile-mouse", "tile-fullscreen", "tile-stats", "tile-more", "leave"}) {
            QVERIFY2(stage.shows(name), name);
        }
        for (const char* name : {"quit", "copy", "send", "command-0"}) {
            QVERIFY2(!stage.shows(name), name);
        }
        // All five on one row
        const qreal top = MenuStage::rect(stage.item("tile-microphone")).top();
        for (const char* name : {"tile-mouse", "tile-fullscreen", "tile-stats", "tile-more"}) {
            QCOMPARE(MenuStage::rect(stage.item(name)).top(), top);
        }

        stage.expand();
        stage.setCurrent("send");
        QMetaObject::invokeMethod(stage.menu, "reset");
        stage.settle();
        QVERIFY(!stage.expanded());
        QCOMPARE(stage.current(), QString("tile-microphone"));
        QVERIFY(!stage.shows("quit"));
    }

    void statesInWords_data()
    {
        QTest::addColumn<QString>("language");
        QTest::addColumn<QString>("tile");
        QTest::addColumn<int>("value");
        QTest::addColumn<QString>("words");

        const struct {
            const char* tile;
            int value;
            const char* english;
            const char* italian;
        } rows[] = {
            {"tile-microphone", StreamMenuState::MicOn, "On", "Attivo"},
            {"tile-microphone", StreamMenuState::MicMuted, "Muted", "Muto"},
            {"tile-microphone", StreamMenuState::MicOffInSettings, "Off in Settings", "Disattivato nelle Impostazioni"},
            {"tile-microphone", StreamMenuState::MicNotAccepted, "Not accepted by the PC", "Non accettato dal PC"},
            {"tile-mouse", 0, "For games", "Per i giochi"},
            {"tile-mouse", 1, "For the desktop", "Per il desktop"},
            {"tile-fullscreen", 1, "On", "Attivo"},
            {"tile-fullscreen", 0, "Off", "Disattivato"},
            {"tile-stats", 1, "On", "Visibili"},
            {"tile-stats", 0, "Off", "Nascoste"},
            {"copy", StreamMenuState::ClipAllowed, "", ""},
            {"copy", StreamMenuState::ClipNotAllowed, "Not allowed by this PC", "Non consentito da questo PC"},
            {"copy", StreamMenuState::ClipOffInSettings, "Off in Settings", "Disattivato nelle Impostazioni"},
            {"send", StreamMenuState::ClipAllowed, "", ""},
            {"send", StreamMenuState::ClipNotAllowed, "Not allowed by this PC", "Non consentito da questo PC"},
            {"send", StreamMenuState::ClipOffInSettings, "Off in Settings", "Disattivato nelle Impostazioni"},
        };
        for (const auto& row : rows) {
            for (const char* language : {"en", "it"}) {
                QTest::addRow("%s %d %s", row.tile, row.value, language)
                    << QString(language) << QString(row.tile) << row.value
                    << QString::fromUtf8(QByteArray(language) == "en" ? row.english : row.italian);
            }
        }
    }

    void statesInWords()
    {
        QFETCH(QString, language);
        QFETCH(QString, tile);
        QFETCH(int, value);
        QFETCH(QString, words);
        speak(language);
        MenuStage stage;
        QVERIFY2(stage.ready(), qPrintable(stage.error()));
        stage.expand();

        // From a different value, so that the change itself shows
        const auto set = [&](int to) {
            const auto mic = StreamMenuState::Microphone(tile == "tile-microphone" ? to : StreamMenuState::MicOn);
            stage.state.setTiles(mic, tile == "tile-mouse" ? to : false, tile == "tile-fullscreen" ? to : true,
                                 tile == "tile-stats" ? to : false);
            const auto clip = [&](const char* name) { return StreamMenuState::Clipboard(tile == name ? to : StreamMenuState::ClipAllowed); };
            stage.state.setClipboard(clip("copy"), clip("send"));
        };
        set(value == 0 ? 1 : 0);
        set(value);
        QCOMPARE(detailOf(stage, tile), words);
        if (!words.isEmpty()) {
            QVERIFY(stage.text(words));
        }
    }

    void cantActSaysWhy()
    {
        MenuStage stage;
        QVERIFY2(stage.ready(), qPrintable(stage.error()));
        stage.state.setTiles(StreamMenuState::MicOffInSettings, false, true, false);
        stage.state.setClipboard(StreamMenuState::ClipNotAllowed, StreamMenuState::ClipOffInSettings);
        QSignalSpy chosen(&stage.state, &StreamMenuState::actionChosen);
        QSignalSpy closing(stage.menu, SIGNAL(closeRequested()));

        QCOMPARE(detailOf(stage, "tile-microphone"), QString("Off in Settings"));
        stage.key(Qt::Key_Return);
        stage.click(stage.item("tile-microphone"));
        stage.expand();
        stage.choose("copy");
        stage.choose("send");
        stage.click(stage.item("copy"));
        QCOMPARE(chosen.count(), 0);
        QCOMPARE(closing.count(), 0);
        QCOMPARE(detailOf(stage, "copy"), QString("Not allowed by this PC"));
        QCOMPARE(detailOf(stage, "send"), QString("Off in Settings"));
    }

    void moreExpandsUpwards()
    {
        MenuStage stage;
        QVERIFY2(stage.ready(), qPrintable(stage.error()));
        const QRectF before = MenuStage::rect(stage.menu);
        stage.choose("tile-more");
        QVERIFY(stage.expanded());
        const QRectF after = MenuStage::rect(stage.menu);
        QCOMPARE(after.bottom(), before.bottom());
        QVERIFY(after.top() < before.top() - 100);
        QCOMPARE(after.width(), before.width());
        for (const char* name : {"quit", "copy", "send", "command-0", "command-1"}) {
            QVERIFY2(stage.shows(name), name);
            QVERIFY2(after.contains(MenuStage::rect(stage.item(name))), name);
        }
        // Still on the tile, which now says Less
        QCOMPARE(stage.current(), QString("tile-more"));
        QCOMPARE(stage.item("tile-more")->property("title").toString(), QString("Less"));
        stage.choose("tile-more");
        QVERIFY(!stage.expanded());
        QCOMPARE(MenuStage::rect(stage.menu), before);
    }

    void arrowsReachEverything()
    {
        MenuStage stage;
        QVERIFY2(stage.ready(), qPrintable(stage.error()));
        stage.expand();
        const QStringList expected = reachable(stage);
        QCOMPARE(expected, (QStringList{"command-0", "command-1", "copy", "leave", "quit", "send", "tile-fullscreen",
                                        "tile-microphone", "tile-more", "tile-mouse", "tile-stats"}));

        QStringList seen{"tile-microphone"};
        for (int i = 0; i < seen.size(); i++) {
            for (Qt::Key key : {Qt::Key_Left, Qt::Key_Right, Qt::Key_Up, Qt::Key_Down}) {
                stage.setCurrent(seen[i]);
                stage.key(key);
                if (!seen.contains(stage.current())) {
                    seen += stage.current();
                }
            }
        }
        seen.sort();
        QCOMPARE(seen, expected);

        // By position: right goes along the row, up from a tile to the buttons
        stage.setCurrent("tile-microphone");
        stage.key(Qt::Key_Right);
        QCOMPARE(stage.current(), QString("tile-mouse"));
        stage.setCurrent("tile-more");
        stage.key(Qt::Key_Up);
        QCOMPARE(stage.current(), QString("leave"));
        stage.key(Qt::Key_Left);
        QCOMPARE(stage.current(), QString("quit"));
        stage.setCurrent("tile-microphone");
        stage.key(Qt::Key_Down);
        QCOMPARE(stage.current(), QString("copy"));
    }

    void actsOnRelease()
    {
        MenuStage stage;
        QVERIFY2(stage.ready(), qPrintable(stage.error()));
        QSignalSpy chosen(&stage.state, &StreamMenuState::actionChosen);
        for (Qt::Key key : {Qt::Key_Return, Qt::Key_Enter, Qt::Key_Space}) {
            stage.press(key);
            QCOMPARE(chosen.count(), 0);
            stage.release(key);
            QCOMPARE(chosen.count(), 1);
            QCOMPARE(chosen.takeFirst(), (QVariantList{"microphone", -1}));
        }
        // Escape too
        QSignalSpy closing(stage.menu, SIGNAL(closeRequested()));
        stage.press(Qt::Key_Escape);
        QCOMPARE(closing.count(), 0);
        stage.release(Qt::Key_Escape);
        QCOMPARE(closing.count(), 1);
    }

    void releaseWithoutPress()
    {
        MenuStage stage;
        QVERIFY2(stage.ready(), qPrintable(stage.error()));
        QSignalSpy chosen(&stage.state, &StreamMenuState::actionChosen);
        QSignalSpy closing(stage.menu, SIGNAL(closeRequested()));
        for (Qt::Key key : {Qt::Key_Return, Qt::Key_Enter, Qt::Key_Space, Qt::Key_Escape}) {
            stage.release(key);
        }
        // Pressed, then moved away: the release no longer acts
        stage.press(Qt::Key_Return);
        stage.key(Qt::Key_Right);
        stage.release(Qt::Key_Return);
        QCOMPARE(chosen.count(), 0);
        QCOMPARE(closing.count(), 0);
        QVERIFY(!stage.expanded());
    }

    void escapeGoesBackOneLevel()
    {
        MenuStage stage;
        QVERIFY2(stage.ready(), qPrintable(stage.error()));
        QSignalSpy closing(stage.menu, SIGNAL(closeRequested()));
        stage.expand();
        stage.choose("quit");
        QVERIFY(stage.shows("question"));

        stage.key(Qt::Key_Escape);
        QVERIFY(!stage.shows("question"));
        QVERIFY(stage.expanded());
        QCOMPARE(stage.current(), QString("quit"));

        stage.key(Qt::Key_Escape);
        QVERIFY(!stage.expanded());
        QCOMPARE(stage.current(), QString("tile-more"));
        QCOMPARE(closing.count(), 0);

        stage.key(Qt::Key_Escape);
        QCOMPARE(closing.count(), 1);
    }

    void quitAsksFirst()
    {
        MenuStage stage;
        QVERIFY2(stage.ready(), qPrintable(stage.error()));
        QSignalSpy chosen(&stage.state, &StreamMenuState::actionChosen);
        stage.expand();
        stage.choose("quit");
        QCOMPARE(chosen.count(), 0);
        QVERIFY(stage.shows("question"));
        QVERIFY(stage.text("Quit Star Courier?"));
        QVERIFY(stage.text("Unsaved progress is lost."));
        QCOMPARE(stage.item("question-yes")->property("text").toString(), QString("Quit game"));
        QCOMPARE(stage.item("question-no")->property("text").toString(), QString("Cancel"));
        QCOMPARE(stage.current(), QString("question-no"));
        QVERIFY(stage.hasRing("question-no"));
        // In place of the expanded part
        QVERIFY(!stage.shows("copy"));
        // Neither the keys nor the mouse leave it
        for (Qt::Key key : {Qt::Key_Left, Qt::Key_Right, Qt::Key_Up, Qt::Key_Down}) {
            stage.setCurrent("question-no");
            stage.key(key);
            QVERIFY2(stage.current().startsWith("question-"), qPrintable(stage.current()));
        }
        stage.setCurrent("question-no");
        stage.click(stage.item("tile-stats"));
        QCOMPARE(stage.current(), QString("question-no"));
        QCOMPARE(chosen.count(), 0);

        // Cancel
        stage.key(Qt::Key_Return);
        QVERIFY(!stage.shows("question"));
        QCOMPARE(stage.current(), QString("quit"));
        QCOMPARE(chosen.count(), 0);

        stage.key(Qt::Key_Return);
        stage.key(Qt::Key_Left);
        QCOMPARE(stage.current(), QString("question-yes"));
        stage.key(Qt::Key_Return);
        QCOMPARE(chosen.count(), 1);
        QCOMPARE(chosen.takeFirst(), (QVariantList{"quit", -1}));
    }

    void commandAsksFirst()
    {
        MenuStage stage;
        QVERIFY2(stage.ready(), qPrintable(stage.error()));
        QSignalSpy chosen(&stage.state, &StreamMenuState::actionChosen);
        stage.expand();
        QCOMPARE(stage.item("command-1")->property("title").toString(), QString("Night mode"));
        stage.choose("command-1");
        QCOMPARE(chosen.count(), 0);
        QVERIFY(stage.text("Run Night mode on Living-room PC?"));
        QVERIFY(stage.text("This PC decides what it does."));
        QCOMPARE(stage.item("question-yes")->property("text").toString(), QString("Run"));
        QCOMPARE(stage.current(), QString("question-no"));
        stage.choose("question-yes");
        QCOMPARE(chosen.count(), 1);
        QCOMPARE(chosen.takeFirst(), (QVariantList{"command", 1}));
    }

    // The PC's list got shorter while a command that went was current or asked about: More is current
    void commandGoneWhileCurrent()
    {
        MenuStage stage;
        QVERIFY2(stage.ready(), qPrintable(stage.error()));
        QSignalSpy chosen(&stage.state, &StreamMenuState::actionChosen);
        stage.expand();

        stage.setCurrent("command-1");
        stage.state.setCommands({"Restart the PC"});
        stage.settle();
        QCOMPARE(stage.current(), QString("tile-more"));
        QVERIFY(stage.hasRing("tile-more"));

        // One that is still there stays current
        stage.setCurrent("command-0");
        stage.state.setCommands({"Night mode"});
        stage.settle();
        QCOMPARE(stage.current(), QString("command-0"));

        stage.state.setCommands({"Restart the PC", "Night mode"});
        stage.settle();
        stage.choose("command-1");
        QVERIFY(stage.text("Run Night mode on Living-room PC?"));
        stage.state.setCommands({});
        stage.settle();
        QCOMPARE(stage.menu->property("question").toString(), QString());
        QVERIFY(!stage.text("Run Night mode on Living-room PC?"));
        QCOMPARE(stage.current(), QString("tile-more"));
        stage.key(Qt::Key_Return);
        stage.settle();
        // Return on More: one row again, and nothing chosen
        QVERIFY(!stage.expanded());
        QCOMPARE(chosen.count(), 0);
    }

    void noCommandsNoSection()
    {
        MenuStage stage;
        QVERIFY2(stage.ready(), qPrintable(stage.error()));
        stage.expand();
        QVERIFY(stage.text("PC commands"));
        stage.state.setCommands({});
        stage.settle();
        QVERIFY(!stage.text("PC commands"));
        QVERIFY(!stage.shows("command-0"));
        QVERIFY(stage.text("Clipboard"));
        QVERIFY(stage.text("Shortcuts during the game"));
        verifyNothingCut(stage.window->contentItem());
    }

    void switchesKeepItOpen()
    {
        MenuStage stage;
        QVERIFY2(stage.ready(), qPrintable(stage.error()));
        QSignalSpy chosen(&stage.state, &StreamMenuState::actionChosen);
        QSignalSpy closing(stage.menu, SIGNAL(closeRequested()));
        for (const char* name : {"microphone", "mouse", "fullscreen", "stats"}) {
            stage.choose(QString("tile-") + name);
            QCOMPARE(chosen.takeFirst(), (QVariantList{name, -1}));
            QCOMPARE(stage.current(), QString("tile-") + name);
        }
        stage.expand();
        stage.choose("copy");
        QCOMPARE(chosen.takeFirst(), (QVariantList{"copy", -1}));
        stage.choose("send");
        QCOMPARE(chosen.takeFirst(), (QVariantList{"send", -1}));
        stage.choose("leave");
        QCOMPARE(chosen.takeFirst(), (QVariantList{"leave", -1}));
        QCOMPARE(closing.count(), 0);
    }

    void mouseChooses()
    {
        MenuStage stage;
        QVERIFY2(stage.ready(), qPrintable(stage.error()));
        QSignalSpy chosen(&stage.state, &StreamMenuState::actionChosen);
        stage.click(stage.item("tile-stats"));
        QCOMPARE(chosen.count(), 1);
        QCOMPARE(chosen.takeFirst(), (QVariantList{"stats", -1}));
        QCOMPARE(stage.current(), QString("tile-stats"));
        stage.click(stage.item("tile-more"));
        QVERIFY(stage.expanded());
        stage.settle();
        stage.click(stage.item("quit"));
        stage.settle();
        QVERIFY(stage.shows("question"));
        stage.click(stage.item("question-yes"));
        QCOMPARE(chosen.takeFirst(), (QVariantList{"quit", -1}));
    }

    void wrapsWhenNarrow()
    {
        MenuStage stage({448, 600});
        QVERIFY2(stage.ready(), qPrintable(stage.error()));
        QCOMPARE(stage.menu->property("availableWidth").toInt(), 400);
        for (bool more : {false, true}) {
            if (more) {
                stage.expand();
            }
            const QRectF menu = MenuStage::rect(stage.menu);
            QVERIFY(menu.width() <= 400);
            for (const char* name : {"tile-microphone", "tile-mouse", "tile-fullscreen", "tile-stats", "tile-more", "leave"}) {
                QVERIFY2(menu.contains(MenuStage::rect(stage.item(name))), name);
            }
            // On more than one row
            QVERIFY(MenuStage::rect(stage.item("tile-more")).top() > MenuStage::rect(stage.item("tile-microphone")).top());
            verifyNothingCut(stage.window->contentItem());
            verifyApart(stage.menu, 10);
            stage.savePicture(more ? "narrow-expanded" : "narrow");
        }
    }

    void lowStreamScrolls()
    {
        MenuStage stage({1280, 248});
        QVERIFY2(stage.ready(), qPrintable(stage.error()));
        stage.expand();
        QCOMPARE(stage.menu->height(), 200.0);
        const QRectF menu = MenuStage::rect(stage.menu);
        for (const char* name : {"leave", "tile-microphone", "copy", "send", "command-1", "tile-more", "quit"}) {
            stage.setCurrent(name);
            stage.settle();
            QVERIFY2(menu.contains(MenuStage::rect(stage.item(name))), name);
        }
        stage.savePicture("low");
        // With the keys too
        stage.setCurrent("tile-microphone");
        stage.key(Qt::Key_Down);
        stage.key(Qt::Key_Down);
        stage.settle();
        QCOMPARE(stage.current(), QString("send"));
        QVERIFY(menu.contains(MenuStage::rect(stage.item("send"))));
    }

    void fitsInLanguages_data()
    {
        QTest::addColumn<QString>("language");
        QTest::addColumn<QSize>("size");
        for (const char* language : {"en", "it", "longer"}) {
            for (QSize size : {QSize(1280, 720), QSize(800, 600)}) {
                QTest::addRow("%s %dx%d", language, size.width(), size.height()) << QString(language) << size;
            }
        }
    }

    void fitsInLanguages()
    {
        QFETCH(QString, language);
        QFETCH(QSize, size);
        speak(language);
        MenuStage stage(size);
        QVERIFY2(stage.ready(), qPrintable(stage.error()));
        const QString name = QString("%1-%2x%3-").arg(language).arg(size.width()).arg(size.height());
        const auto fits = [&](const QString& picture, int fewest) {
            stage.settle();
            const QRectF window(QPointF(0, 0), stage.window->size());
            QVERIFY(window.contains(MenuStage::rect(stage.menu)));
            verifyNothingCut(stage.window->contentItem());
            verifyApart(stage.menu, fewest);
            stage.savePicture(name + picture);
        };
        fits("row", 12);
        stage.expand();
        fits("expanded", 30);
        stage.choose("quit");
        fits("question", 14);
        stage.key(Qt::Key_Escape);
        stage.choose("command-0");
        fits("command", 14);
    }

    void ringWithoutWindowFocus()
    {
        MenuStage stage;
        QVERIFY2(stage.ready(), qPrintable(stage.error()));
        stage.setActive(false);
        QVERIFY(!stage.menu->hasActiveFocus());
        QVERIFY(stage.hasRing("tile-microphone"));
        stage.setCurrent("leave");
        stage.settle();
        QVERIFY(stage.hasRing("leave"));
        QVERIFY(!stage.hasRing("tile-microphone"));
        stage.setActive(true);
        QVERIFY(stage.hasRing("leave"));
    }

    // As the menu's window does for goBack() and the controller: keys sent to the root item itself,
    // which doesn't have the focus
    void keysSentStraightToTheMenu()
    {
        MenuStage stage;
        QVERIFY2(stage.ready(), qPrintable(stage.error()));
        stage.setActive(false);
        QVERIFY(!stage.menu->hasActiveFocus());
        QSignalSpy chosen(&stage.state, &StreamMenuState::actionChosen);
        QSignalSpy closing(stage.menu, SIGNAL(closeRequested()));
        const auto send = [&](QEvent::Type type, Qt::Key key) {
            QKeyEvent event(type, key, Qt::NoModifier);
            QCoreApplication::sendEvent(stage.menu, &event);
            QVERIFY(event.isAccepted());
        };

        // A release alone does nothing
        send(QEvent::KeyRelease, Qt::Key_Return);
        send(QEvent::KeyRelease, Qt::Key_Escape);
        QCOMPARE(chosen.count(), 0);
        QCOMPARE(closing.count(), 0);

        send(QEvent::KeyPress, Qt::Key_Right);
        send(QEvent::KeyRelease, Qt::Key_Right);
        QCOMPARE(stage.current(), QString("tile-mouse"));
        send(QEvent::KeyPress, Qt::Key_Return);
        QCOMPARE(chosen.count(), 0);
        send(QEvent::KeyRelease, Qt::Key_Return);
        QCOMPARE(chosen.count(), 1);
        QCOMPARE(chosen.takeFirst(), (QVariantList{"mouse", -1}));

        // Expanded, Down goes into it
        stage.setCurrent("tile-more");
        send(QEvent::KeyPress, Qt::Key_Return);
        send(QEvent::KeyRelease, Qt::Key_Return);
        QVERIFY(stage.expanded());
        stage.setCurrent("tile-microphone");
        send(QEvent::KeyPress, Qt::Key_Down);
        send(QEvent::KeyRelease, Qt::Key_Down);
        QCOMPARE(stage.current(), QString("copy"));

        // Escape: back to one row, then closed
        send(QEvent::KeyPress, Qt::Key_Escape);
        QVERIFY(stage.expanded());
        send(QEvent::KeyRelease, Qt::Key_Escape);
        QVERIFY(!stage.expanded());
        QCOMPARE(closing.count(), 0);
        send(QEvent::KeyPress, Qt::Key_Escape);
        send(QEvent::KeyRelease, Qt::Key_Escape);
        QCOMPARE(closing.count(), 1);
        QVERIFY(!stage.menu->hasActiveFocus());
    }
};

QTEST_MAIN(TestScreen)
#include "tst_screen.moc"
