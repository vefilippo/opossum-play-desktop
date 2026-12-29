#include "settingstest.h"

#include <QDirIterator>
#include <QFile>
#include <QLocale>
#include <QQmlContext>
#include <QQmlExpression>
#include <QRegularExpression>
#include <QTranslator>
#include <QXmlStreamReader>

#include "longerlanguage.h"
#include "nothingcut.h"

// The app's texts: whether they are there in Italian and name the app right.
// Whether those of Settings fit; tst_texts of oui-home does the same for the home screen.
class TestTexts : public SettingsTest
{
    Q_OBJECT

    using Prefs = StreamingPreferences;

    Longer m_Longer;
    inline static bool s_Retranslated = false;

    static void speak(Prefs::Language language)
    {
        s_Retranslated = true;
        prefs()->language = language;
        QVERIFY(prefs()->retranslate());
    }

    // With the ids of the file that this item is the root of
    static void run(QObject* scope, const QString& code)
    {
        QVERIFY2(scope, qPrintable(code));
        QQmlExpression expression(qmlContext(scope), scope, code);
        expression.evaluate();
        QVERIFY2(!expression.hasError(), qPrintable(expression.error().toString()));
    }

    // Each control lies in its row, beside its words and beside the other controls
    static void verifyRows(QQuickItem* root, int* rows)
    {
        const QList<QQuickItem*> children = root->childItems();
        if (root->property("isKitRow").toBool() && root->isVisible()) {
            (*rows)++;
            const QByteArray title = root->property("title").toString().toUtf8();
            const QRectF row = Stage::rect(root).adjusted(-1, -1, 1, 1);
            QList<QRectF> taken;
            // The words are in one part of the row, the controls in the other
            for (QQuickItem* part : children) {
                const QList<QQuickItem*> items = part->childItems();
                for (QQuickItem* item : items) {
                    if (!item->isVisible() || item->width() <= 0) {
                        continue;
                    }
                    const QRectF place = Stage::rect(item);
                    QVERIFY2(row.contains(place), title);
                    for (const QRectF& other : taken) {
                        QVERIFY2(!other.intersects(place), title);
                    }
                    // Less than a pixel is rounding
                    taken += place.adjusted(0.5, 0.5, -0.5, -0.5);
                }
            }
            QVERIFY2(taken.size() > 1, title);
        }
        for (QQuickItem* child : children) {
            verifyRows(child, rows);
            if (QTest::currentTestFailed()) {
                return;
            }
        }
    }

    static void verifyFits(Stage& stage, const QString& picture, bool popupOpen, int fewestRows = 0)
    {
        stage.settle();
        stage.savePicture(picture);
        QQuickItem* window = stage.window->contentItem();
        verifyNothingCut(window);
        int rows = 0;
        verifyRows(window, &rows);
        QVERIFY(rows >= fewestRows);
        const QList<QQuickItem*> layers = window->childItems();
        int pages = 0;
        for (QQuickItem* layer : layers) {
            if (!layer->inherits("QQuickOverlay")) {
                verifyApart(layer, 15);
                pages++;
                continue;
            }
            // Dialogs and lists lie over the page
            const QList<QQuickItem*> popups = layer->childItems();
            for (QQuickItem* popup : popups) {
                if (popup->isVisible() && popup->inherits("QQuickPopupItem")) {
                    verifyApart(popup, 2);
                    pages++;
                }
            }
        }
        QCOMPARE(pages, popupOpen ? 2 : 1);
    }

    static QString text(const Stage& stage, const char* name) { return stage.item(name)->property("text").toString(); }

    static QString source(const QString& path)
    {
        QFile file(QFINDTESTDATA("../../app/" + path));
        return file.open(QIODevice::ReadOnly) ? QString::fromUtf8(file.readAll()) : QString();
    }

    struct Text { QByteArray context; QString english; QByteArray comment; };

    // A text in quotes, also one over several quoted lines: "a " "b" in C++, "a " + "b" in QML
    static QString literal() { return "\"(?:[^\"\\\\]|\\\\.)*\"(?:[\\s+]*\"(?:[^\"\\\\]|\\\\.)*\")*"; }

    static QString joined(const QString& literals)
    {
        QString text = literals.mid(1, literals.size() - 2);
        return text.remove(QRegularExpression("(?<!\\\\)\"[\\s+]*\"")).replace("\\n", "\n").replace("\\\"", "\"");
    }

    // What stands between the quotes after this
    static void collect(QList<Text>& texts, const QByteArray& context, const QString& code, const QString& call)
    {
        // Moved or renamed
        QVERIFY2(!code.isEmpty(), context);
        const QRegularExpression pattern("\\b" + call + "\\s*(" + literal() + ")(?:, \"([^\"]*)\")?\\s*[,)]");
        QRegularExpressionMatchIterator matches = pattern.globalMatch(code);
        const int before = texts.size();
        while (matches.hasNext()) {
            const QRegularExpressionMatch match = matches.next();
            texts += {context, joined(match.captured(1)), match.captured(2).toUtf8()};
        }
        // One that isn't a text in quotes would be missed
        QCOMPARE(texts.size() - before, code.count(QRegularExpression("\\b" + call + "(?!\\))")));
    }

    // From here to the next one of these, or to the end
    static QString part(const QString& code, const QString& from, const QString& to = QString())
    {
        const int start = code.indexOf(from);
        const int end = to.isEmpty() ? -1 : code.indexOf(to, start + from.size());
        return start < 0 || (!to.isEmpty() && end < 0) ? QString() : code.mid(start, end < 0 ? -1 : end - start);
    }

    // Everything the app shows
    static QList<Text> allTexts()
    {
        QList<Text> texts;
        for (const char* folder : {"gui/kit", "gui/settings", "gui/home", "gui/streammenu"}) {
            QDirIterator files(QFINDTESTDATA(QString("../../app/") + folder), {"*.qml"});
            while (files.hasNext()) {
                files.next();
                collect(texts, files.fileInfo().baseName().toUtf8(), source(folder + ("/" + files.fileName())), "qsTr\\(");
            }
        }
        collect(texts, "SpeedTestDialog", source("gui/SpeedTestDialog.qml"), "qsTr\\(");
        collect(texts, "StreamChoices", source("settings/streamchoices.cpp"), "tr\\(");
        collect(texts, "StreamingPreferences", source("settings/streamingpreferences.cpp"), "tr\\(");
        collect(texts, "CredentialFile", source("backend/credentialfile.cpp"), "translate\\(\"CredentialFile\", ");
        const QString manager = source("backend/computermanager.cpp");
        collect(texts, "ComputerManager", part(manager, "ComputerManager::exportCredentialFile"), "tr\\(");
        // What can go wrong when pairing
        collect(texts, "ComputerManager", manager, "ComputerManager::tr\\(");
        collect(texts, "PendingPairingTask", part(manager, "class PendingPairingTask", "\nclass "), "tr\\(");
        collect(texts, "PendingOTPPairingTask", part(manager, "class PendingOTPPairingTask", "\nclass "), "tr\\(");
        // The details of a PC
        collect(texts, "ComputerModel", source("gui/computermodel.cpp"), "tr\\(");
        collect(texts, "ServerPermissions", source("backend/serverpermissions.cpp"), "tr\\(");
        // Starting and quitting, also from the command line, and what can go wrong then
        for (const char* page : {"StreamSegue", "QuitSegue", "CliPair", "CliQuitStreamSegue", "CliStartStreamSegue"}) {
            collect(texts, page, source(QString("gui/%1.qml").arg(page)), "qsTr\\(");
        }
        for (const char* file : {"listapps", "pair", "quitstream", "startstream"}) {
            collect(texts, "QObject", source(QString("cli/%1.cpp").arg(file)), "QObject::tr\\(");
        }
        collect(texts, "NvHTTP", source("backend/nvhttp.cpp"), "tr\\(");
        collect(texts, "PendingQuitTask", part(manager, "class PendingQuitTask", "\nvoid "), "tr\\(");
        // What can go wrong in the speed test
        collect(texts, "SpeedTest", source("backend/speedtest.cpp"), "tr\\(");
        collect(texts, "SpeedTestClient", source("backend/speedtestclient.cpp"), "tr\\(");
        // Notices over the stream, warnings before it and errors after it
        collect(texts, "Session", source("streaming/session.cpp"), "tr\\(");
        collect(texts, "main", source("gui/main.qml"), "qsTr\\(");
        return texts;
    }

    // What the app was called, but not the name of another program or the end of a file's name
    static bool hasOldName(const QString& text)
    {
        return QRegularExpression("(?<!\\*\\.)\\b(Pheme|Artemis|Moonlight(?! Internet Hosting Tool))\\b", QRegularExpression::CaseInsensitiveOption)
            .match(text).hasMatch();
    }

    // %1, %L1, %n and the like, but no "100%"
    static QStringList placeholders(const QString& text)
    {
        QStringList found;
        QRegularExpressionMatchIterator matches = QRegularExpression("%L?([0-9]{1,2}|n)").globalMatch(text);
        while (matches.hasNext()) {
            found += matches.next().captured();
        }
        found.sort();
        return found;
    }

private slots:
    void cleanup()
    {
        QCoreApplication::removeTranslator(&m_Longer);
        if (s_Retranslated) {
            speak(Prefs::LANG_EN);
            s_Retranslated = false;
        }
        SettingsTest::cleanup();
    }

    // The program, its window, its installer and the Mac's own questions carry the new name.
    // What finds the settings and replaces the installed Pheme must stay as it was.
    void programName()
    {
        const QString session = source("streaming/session.cpp");
        QVERIFY(session.contains("m_Computer->name + \" - Opossum Play\""));

        QString plist = source("Info.plist");
        QVERIFY(plist.contains("<string>io.github.vefilippo.Pheme</string>"));
        plist.remove("io.github.vefilippo.Pheme");
        QVERIFY(!hasOldName(plist));
        QVERIFY(plist.contains("<key>CFBundleName</key>"));

        const QString product = source("../wix/Artemis/Product.wxs");
        QVERIFY(product.contains("<?define ShortName = \"Opossum Play\" ?>"));
        QVERIFY(product.contains("<?define InstallFolder = \"Opossum Play\" ?>"));
        QVERIFY(product.contains("UpgradeCode=\"676635af-be7c-4232-9911-cc4c4b793916\""));
        QVERIFY(product.contains("Key=\"Software\\Pheme\""));
        QVERIFY(product.contains("%LOCALAPPDATA%\\Pheme"));
        // An upgrade must not throw the settings folder away
        QVERIFY(product.contains("Condition=\"NOT UPGRADINGPRODUCTCODE\""));

        const QString bundle = source("../wix/ArtemisSetup/Bundle.wxs");
        QVERIFY(bundle.contains("<Bundle Name=\"Opossum Play\""));
        QVERIFY(bundle.contains("UpgradeCode=\"271c88dc-d258-4f1a-9a7b-419370743f54\""));
        QVERIFY(!hasOldName(source("../wix/ArtemisSetup/RtfTheme.wxl")));

        const QString program = source("main.cpp");
        QCOMPARE(program.count("setApplicationName(\"Pheme\")"), 2);
        QCOMPARE(program.count("setOrganizationName(\"Pheme\")"), 2);
        QVERIFY(source("cli/commandlineparser.cpp").contains("showInfo(\"Opossum Play \""));
        QVERIFY(product.contains("AllowSameVersionUpgrades=\"yes\""));
        // Also the title of the main window
        QVERIFY(program.contains("setApplicationDisplayName(\"Opossum Play\")"));
    }

    void italianComplete()
    {
        QTranslator italian;
        QVERIFY(italian.load(":/languages/qml_it.qm"));
        // The same word in both languages
        const QStringList same = {"OK", "Mbps", "MB", "%", "V-Sync", "HDR", "H.264", "HEVC", "AV1", "Vulkan", "OpenGL",
                                  "Stereo", "5.1", "7.1", "Hardware", "Software", "Bitrate", "Controller", "App",
                                  "720p", "1080p", "1440p", "4K", "Desktop", "Passphrase", "Renderer", "Online", "Offline", "PIN", "Menu", "UUID: ",
                                  "Touch", "Mouse", "touch", "mouse", "controller", "No", "ID: ", "IPv6: ",
                                  // Keys, as they are written on a keyboard
                                  "Ctrl+Alt+Shift+", "Control+Option+Shift+", "Select+L1+R1+Y", "Start+Select+L1+R1"};
        const QList<Text> texts = allTexts();
        if (QTest::currentTestFailed()) {
            return;
        }
        QVERIFY(texts.size() > 380);
        for (const char* context : {"HomePage", "ConsoleDialogs", "ComputerModel", "PendingPairingTask", "PendingOTPPairingTask", "main",
                                    "ServerPermissions", "QuitSegue", "PendingQuitTask", "SpeedTest", "SpeedTestClient",
                                    "StreamMenu", "Session", "StreamSegue", "CliPair", "CliQuitStreamSegue", "CliStartStreamSegue",
                                    "QObject", "NvHTTP"}) {
            QVERIFY2(std::any_of(texts.begin(), texts.end(), [&](const Text& text) { return text.context == context; }), context);
        }
        QStringList wrong;
        for (const Text& text : texts) {
            const QString words = italian.translate(text.context, text.english.toUtf8(), text.comment);
            const QString plain = QString(text.english).remove(QRegularExpression("%[0-9] ?"));
            if (words.isEmpty() || placeholders(words) != placeholders(text.english)
                || (words == text.english && !same.contains(plain) && plain.contains(QRegularExpression("[A-Za-z]")))
                || QRegularExpression("\\bhost\\b").match(words).hasMatch() || hasOldName(words)) {
                wrong += QString("%1: \"%2\" is \"%3\"").arg(QString(text.context), text.english, words);
            }
        }
        QVERIFY2(wrong.isEmpty(), qPrintable('\n' + wrong.join('\n')));

        // In the whole file: nothing unfinished, the same placeholders, no old name, and the .qm is made from it
        QXmlStreamReader file(source("languages/qml_it.ts"));
        QByteArray context;
        QString english;
        QByteArray comment;
        QSet<QString> known;
        for (const Text& text : texts) {
            known += text.context + '\n' + text.english + '\n' + text.comment;
        }
        int finished = 0;
        while (!file.atEnd()) {
            if (file.readNext() != QXmlStreamReader::StartElement) {
                continue;
            }
            if (file.name() == QLatin1String("name")) {
                context = file.readElementText().toUtf8();
            } else if (file.name() == QLatin1String("source")) {
                english = file.readElementText();
                comment.clear();
            } else if (file.name() == QLatin1String("comment")) {
                comment = file.readElementText().toUtf8();
            } else if (file.name() == QLatin1String("translation")) {
                QVERIFY2(!file.attributes().hasAttribute("type"), qPrintable(context + ": " + english));
                const QString words = file.readElementText();
                QCOMPARE(italian.translate(context, english.toUtf8(), comment), words);
                if (placeholders(words) != placeholders(english) || hasOldName(words) || hasOldName(english)) {
                    wrong += QString("%1: \"%2\" is \"%3\"").arg(QString(context), english, words);
                }
                finished++;
            }
        }
        QVERIFY2(!file.hasError(), qPrintable(file.errorString()));
        QVERIFY(finished > known.size());
        QVERIFY2(wrong.isEmpty(), qPrintable('\n' + wrong.join('\n')));
    }

    void noOldNames()
    {
        // Every text that can be translated, with its context and comment
        const QRegularExpression calls("\\b(?:qsTr|qsTranslate|tr|translate|QT_TR_NOOP|QT_TRANSLATE_NOOP)\\(\\s*((?:" + literal() + "[\\s,]*)+)");
        QStringList wrong;
        int found = 0;
        QDirIterator files(QFINDTESTDATA("../../app/"), {"*.qml", "*.cpp", "*.h", "*.mm"}, QDir::Files, QDirIterator::Subdirectories);
        while (files.hasNext()) {
            files.next();
            QFile file(files.filePath());
            QVERIFY2(file.open(QIODevice::ReadOnly), qPrintable(files.filePath()));
            const QString code = QString::fromUtf8(file.readAll());
            // What --help says isn't translated
            const bool all = files.fileName() == "commandlineparser.cpp";
            QRegularExpressionMatchIterator matches = (all ? QRegularExpression('(' + literal() + ')') : calls).globalMatch(code);
            while (matches.hasNext()) {
                const QString text = joined(matches.next().captured(1));
                if (hasOldName(text)) {
                    wrong += files.fileName() + ": " + text;
                }
                found++;
            }
        }
        QVERIFY(found > 500);
        QVERIFY2(wrong.isEmpty(), qPrintable('\n' + wrong.join('\n')));
    }

    void italianNumbers()
    {
        speak(Prefs::LANG_IT);
        prefs()->setBitrateByHand(10500);
        prefs()->setCustomFrameRate(59.94);
        Stage stage("picture");
        QVERIFY2(stage.ready(), qPrintable(stage.error()));
        QCOMPARE(text(stage, "bitrateText"), QString("10,5 Mbps"));
        QQuickItem* custom = stage.find([](QQuickItem* item) { return item->property("text").toString().contains("59,94"); },
                                        stage.item("frameRate"));
        QVERIFY(custom);
        stage.click(custom);
        stage.settle();
        QCOMPARE(text(stage, "customHz"), QString("59,94"));
        QVERIFY(stage.item("customHzRow")->property("help").toString().contains("59,94"));
    }

    void optionOnTheMac_data()
    {
        QTest::addColumn<int>("language");
        QTest::addColumn<QString>("group");
        QTest::addColumn<QString>("row");
        QTest::addColumn<QString>("shortcut");
        for (const bool italian : {false, true}) {
            const auto add = [&](const char* group, const char* row, const char* shortcut) {
                QTest::addRow("%s-%s", italian ? "it" : "en", row) << int(italian ? Prefs::LANG_IT : Prefs::LANG_EN) << group << row << shortcut;
            };
            add("sound", "enableMicrophoneRow", "Ctrl+%1+Shift+K");
            add("input", "absoluteMouseModeRow", "Ctrl+%1+Shift+M");
            add("input", "captureSysKeysModeRow", "%1+Tab");
            add("app", "showPerformanceOverlayRow", "Ctrl+%1+Shift+S");
        }
    }

    void optionOnTheMac()
    {
        QFETCH(int, language);
        QFETCH(QString, group);
        QFETCH(QString, row);
        QFETCH(QString, shortcut);
        speak(Prefs::Language(language));
        Stage stage(group);
        QVERIFY2(stage.ready(), qPrintable(stage.error()));
#ifdef Q_OS_MACOS
        QVERIFY(stage.group()->property("isMac").toBool());
#else
        QVERIFY(!stage.group()->property("isMac").toBool());
#endif
        const auto words = [&] { return stage.item(row)->property("title").toString() + '\n' + stage.item(row)->property("help").toString(); };
        for (const bool mac : {false, true}) {
            QVERIFY(stage.group()->setProperty("isMac", mac));
            QVERIFY2(words().contains(shortcut.arg(mac ? "Option" : "Alt")), qPrintable(words()));
            QCOMPARE(words().contains("Option"), mac);
            QCOMPARE(words().contains("Alt+"), !mac);
        }
        verifyFits(stage, QString("mac-%1-%2").arg(language == Prefs::LANG_IT ? "it" : "en", group), false, 4);
        // No other text of the group names the key
        QVERIFY(!stage.find([](QQuickItem* item) { return item->isVisible() && item->property("text").toString().contains("Alt+"); }));
    }

    void fitsAt1280x600_data()
    {
        QTest::addColumn<QString>("language");
        QTest::addColumn<QString>("group");
        for (const char* language : {"en", "it", "longer"}) {
            for (const char* group : {"picture", "sound", "input", "controller", "sharing", "app", "advanced"}) {
                QTest::addRow("%s-%s", language, group) << language << group;
            }
        }
    }

    // With every row shown and the longest values
    void fitsAt1280x600()
    {
        QFETCH(QString, language);
        QFETCH(QString, group);
        speak(language == "it" ? Prefs::LANG_IT : Prefs::LANG_EN);
        if (language == "longer") {
            QCoreApplication::installTranslator(&m_Longer);
            sharedEngine()->retranslate();
        }

        fakeSystem().supportsHdr = false;
        fakeSystem().screens = {{QRect(0, 0, 3024, 1964), QRect(0, 0, 3024, 1890), 120}};
        prefs()->width = 1600;
        prefs()->height = 900;
        prefs()->setCustomFrameRate(59.94);
        prefs()->setUnlockBitrate(true);
        prefs()->setBitrateByHand(488500);
        prefs()->enableResolutionScaling = true;
        prefs()->enableMicrophone = true;
        prefs()->microphoneDevice = "Microphone Array (Realtek High Definition Audio)";
        fakeClipboard().isEnabled = true;

        Stage stage(Stage::Qml{"SettingsPage { anchors.fill: parent; focus: true; group: \"" + group.toUtf8() + "\"\n"
                               "selectedPc: ({ uuid: \"u\", name: \"DESKTOP-4F7Q2LK\", index: 0, online: true, paired: false, model: null }) }"});
        QVERIFY2(stage.ready(), qPrintable(stage.error()));
        const QString name = language + "-" + group;
        verifyFits(stage, name, false, 4);
        QQuickItem* scroller = stage.item("scroller");
        const qreal rest = scroller->property("contentHeight").toReal() - scroller->height();
        if (rest > 0) {
            scroller->setProperty("contentY", rest);
            stage.settle();
            stage.savePicture(name + "-end");
            scroller->setProperty("contentY", 0);
        }

        // Its lists
        for (const char* list : {"microphoneDevice", "maxContentSizeMB", "language", "rendererBackend"}) {
            if (stage.item(list)) {
                stage.focus(stage.item(list));
                stage.key(Qt::Key_Return);
                stage.settle();
                QVERIFY(stage.item("selectList"));
                verifyFits(stage, name + "-list-" + list, true);
                stage.key(Qt::Key_Escape);
                stage.settle();
            }
        }

        // Its dialogs, which are only found by the ids of their file
        const auto dialog = [&](QObject* scope, const QString& id, const QString& before = QString()) {
            if (QTest::currentTestFailed()) {
                return;
            }
            run(scope, before + ";" + id + ".open()");
            verifyFits(stage, name + "-" + id + (before.contains("false") ? "-import" : ""), true);
            run(scope, id + ".close()");
            stage.settle();
        };
        if (group == "picture") {
            dialog(stage.group(), "resolutionDialog");
            dialog(stage.group(), "frameRateDialog");
        }
        if (group == "sharing") {
            QObject* scope = stage.item("credentialDialogs")->findChild<QObject*>("passphraseDialog");
            for (const char* exporting : {"dialogs.exporting = true", "dialogs.exporting = false"}) {
                dialog(scope, "passphraseDialog", exporting);
                dialog(scope, "errorDialog", QString(exporting) + "; errorDialog.message = qsTranslate(\"CredentialFile\", "
                       "\"This credential file was made by a newer version of Opossum Play. Update the app, then try again.\")");
            }
            for (const char* id : {"importWarning", "doneDialog", "restartDialog"}) {
                dialog(scope, id);
            }
        }
    }
};

SETTINGS_TEST_MAIN(TestTexts)
#include "tst_texts.moc"
