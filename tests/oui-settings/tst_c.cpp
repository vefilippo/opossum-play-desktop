#include "settingstest.h"

#include <QSettings>

// The groups "App" and "Advanced"

using Prefs = StreamingPreferences;

struct Choice
{
    QString label;
    int value;
};
using Choices = QList<Choice>;

// The languages of the old screen
static Choices languages()
{
    return {
        {"Automatic", Prefs::LANG_AUTO}, {"Deutsch", Prefs::LANG_DE}, {"English", Prefs::LANG_EN},
        {QStringLiteral("Français"), Prefs::LANG_FR}, {QStringLiteral("简体中文"), Prefs::LANG_ZH_CN},
        {QStringLiteral("Norwegian Bokmål"), Prefs::LANG_NB_NO}, {QStringLiteral("русский"), Prefs::LANG_RU},
        {QStringLiteral("Español"), Prefs::LANG_ES}, {QStringLiteral("日本語"), Prefs::LANG_JA},
        {QStringLiteral("Tiếng Việt"), Prefs::LANG_VI}, {QStringLiteral("ภาษาไทย"), Prefs::LANG_TH},
        {QStringLiteral("한국어"), Prefs::LANG_KO}, {"Magyar", Prefs::LANG_HU}, {"Nederlands", Prefs::LANG_NL},
        {"Svenska", Prefs::LANG_SV}, {QStringLiteral("Türkçe"), Prefs::LANG_TR},
        {QStringLiteral("繁體中文"), Prefs::LANG_ZH_TW}, {QStringLiteral("Português"), Prefs::LANG_PT},
        {QStringLiteral("Ελληνικά"), Prefs::LANG_EL}, {"Italiano", Prefs::LANG_IT},
        {QStringLiteral("Język polski"), Prefs::LANG_PL}, {QStringLiteral("Čeština"), Prefs::LANG_CS},
        {QStringLiteral("Български"), Prefs::LANG_BG}, {QStringLiteral("தமிழ்"), Prefs::LANG_TA},
    };
}

// Two messages that say nothing about these tests: there is no English file, and Qt 6 names each
// system font that lacks a script before it finds one that has it
static QtMessageHandler g_NextHandler;

static void dropKnownNoise(QtMsgType type, const QMessageLogContext& context, const QString& text)
{
    if (type == QtInfoMsg
        && (text == "No translation available for \"en\""
            || (qstrcmp(context.category, "qt.text.font.db") == 0 && text.startsWith("OpenType support missing for ")))) {
        return;
    }
    g_NextHandler(type, context, text);
}

class TestC : public SettingsTest
{
    Q_OBJECT

    // A test chose a language: its translator stays installed
    inline static bool s_Retranslated = false;

    static Choices optionsOf(const QQuickItem* control)
    {
        Choices choices;
        QVariant options = control->property("options");
        if (options.userType() == qMetaTypeId<QJSValue>()) {
            options = options.value<QJSValue>().toVariant();
        }
        for (const QVariant& option : options.toList()) {
            choices += {option.toMap().value("label").toString(), option.toMap().value("value").toInt()};
        }
        return choices;
    }

    static void compare(const Choices& actual, const Choices& expected)
    {
        QCOMPARE(actual.size(), expected.size());
        for (int i = 0; i < actual.size(); i++) {
            QCOMPARE(actual[i].label, expected[i].label);
            QCOMPARE(actual[i].value, expected[i].value);
        }
    }

    // Chooses, with the keys, the option of a control that has this label
    static void use(Stage& stage, const QString& name, const QString& label)
    {
        s_Retranslated = s_Retranslated || name == "language";
        QQuickItem* control = stage.item(name);
        QVERIFY2(control && control->isVisible(), qPrintable(name));
        if (label.isEmpty()) {
            stage.focus(control);
            stage.key(Qt::Key_Space);
        }
        else if (control->property("currentIndex").isValid()) {
            const Choices choices = optionsOf(control);
            int wanted = -1;
            for (int i = 0; i < choices.size(); i++) {
                if (choices[i].label == label) {
                    wanted = i;
                }
            }
            QVERIFY2(wanted >= 0, qPrintable(label));
            const int from = qMax(0, control->property("currentIndex").toInt());
            stage.focus(control);
            stage.key(Qt::Key_Return);
            stage.settle();
            QVERIFY(stage.item("selectList"));
            for (int i = from; i != wanted; i += wanted > from ? 1 : -1) {
                stage.key(wanted > from ? Qt::Key_Down : Qt::Key_Up);
            }
            stage.key(Qt::Key_Return);
        }
        else {
            QQuickItem* option = stage.control(label, control);
            QVERIFY2(option, qPrintable(label));
            stage.focus(option);
            stage.key(Qt::Key_Space);
        }
        stage.settle();
    }

    static QString help(const Stage& stage, const QString& control)
    {
        return stage.item(control + "Row")->property("help").toString();
    }

    static void changeLanguage(Prefs::Language language)
    {
        s_Retranslated = true;
        prefs()->language = language;
        QVERIFY(prefs()->retranslate());
    }

private slots:
    void initTestCase()
    {
        SettingsTest::initTestCase();
        g_NextHandler = qInstallMessageHandler(dropKnownNoise);
    }

    void cleanup()
    {
        if (s_Retranslated) {
            changeLanguage(Prefs::LANG_EN);
            s_Retranslated = false;
        }
        SettingsTest::cleanup();
    }

    void rowsAndTexts()
    {
        {
            Stage stage("app");
            QVERIFY2(stage.ready(), qPrintable(stage.error()));
            const QList<QPair<QString, QString>> rows = {
                {"language", "Language"},
                {"uiDisplayMode", "Open the app"},
                {"keepAwake", "Keep the screen awake while playing"},
                {"richPresence", "Show the game on Discord"},
                {"connectionWarnings", "Warn me when the connection is poor"},
                {"configurationWarnings", "Warn me about settings that may not work"},
                {"showPerformanceOverlay", "Show stats while playing"},
            };
            qreal above = 0;
            for (const auto& row : rows) {
                QQuickItem* item = stage.item(row.first + "Row");
                QVERIFY2(item, qPrintable(row.first));
                QCOMPARE(item->property("title").toString(), row.second);
                QVERIFY2(Stage::rect(item).top() > above, qPrintable(row.first));
                above = Stage::rect(item).top();
            }
            QVERIFY(help(stage, "showPerformanceOverlay").contains("Ctrl+Alt+Shift+S"));
            QVERIFY(help(stage, "showPerformanceOverlay").contains("Select+L1+R1+X"));
            QCOMPARE(help(stage, "language"), QString());
        }
        Stage stage("advanced");
        QVERIFY2(stage.ready(), qPrintable(stage.error()));
        const QList<QStringList> rows = {
            {"videoDecoderSelection", "Video decoder", ""},
            {"videoCodecConfig", "Video codec", ""},
            {"rendererBackend", "Renderer", ""},
            {"enableYUV444", "Full colour (YUV 4:4:4)", "Sharper text. Experimental."},
            {"unlockBitrate", "Allow very high bitrates",
             "Experimental. With this off, the bitrate is limited to 150 Mbps."},
        };
        qreal above = 0;
        for (const QStringList& row : rows) {
            QQuickItem* item = stage.item(row[0] + "Row");
            QVERIFY2(item, qPrintable(row[0]));
            QCOMPARE(item->property("title").toString(), row[1]);
            QCOMPARE(item->property("help").toString(), row[2]);
            QVERIFY2(Stage::rect(item).top() > above, qPrintable(row[0]));
            above = Stage::rect(item).top();
        }
    }

    void languageListComplete()
    {
        Stage stage("app");
        QVERIFY2(stage.ready(), qPrintable(stage.error()));
        QVERIFY(stage.item("language"));
        compare(optionsOf(stage.item("language")), languages());
    }

    void otherOptions()
    {
        {
            Stage stage("app");
            QVERIFY(stage.item("uiDisplayMode"));
            compare(optionsOf(stage.item("uiDisplayMode")),
                    {{"In a window", Prefs::UI_WINDOWED}, {"Maximised", Prefs::UI_MAXIMIZED},
                     {"Full screen", Prefs::UI_FULLSCREEN}});
        }
        Stage stage("advanced");
        QVERIFY(stage.item("videoDecoderSelection"));
        compare(optionsOf(stage.item("videoDecoderSelection")),
                {{"Automatic", Prefs::VDS_AUTO}, {"Hardware", Prefs::VDS_FORCE_HARDWARE},
                 {"Software", Prefs::VDS_FORCE_SOFTWARE}});
        compare(optionsOf(stage.item("videoCodecConfig")),
                {{"Automatic", Prefs::VCC_AUTO}, {"H.264", Prefs::VCC_FORCE_H264},
                 {"HEVC", Prefs::VCC_FORCE_HEVC}, {"AV1", Prefs::VCC_FORCE_AV1}});
        compare(optionsOf(stage.item("rendererBackend")),
                {{"Automatic", Prefs::RB_AUTO}, {"Vulkan", Prefs::RB_VULKAN}, {"OpenGL", Prefs::RB_OPENGL}});
    }

    // An option label chooses it; an empty one presses a switch
    void eachRowWritesItsValue_data()
    {
        QTest::addColumn<QString>("group");
        QTest::addColumn<QString>("name");
        QTest::addColumn<QString>("key");
        QTest::addColumn<QString>("there");
        QTest::addColumn<QVariant>("thereValue");
        QTest::addColumn<QString>("back");
        QTest::addColumn<QVariant>("backValue");

        const auto choice = [](const char* group, const char* name, const char* key, const QString& there,
                               int thereValue, const QString& back, int backValue) {
            QTest::addRow("%s %s", name, qPrintable(there))
                << group << name << key << there << QVariant(thereValue) << back << QVariant(backValue);
        };
        const auto toggle = [](const char* group, const char* name, const char* key, bool byDefault) {
            QTest::newRow(name) << group << name << key << "" << QVariant(!byDefault) << "" << QVariant(byDefault);
        };

        choice("app", "language", "language", "Deutsch", Prefs::LANG_DE, "Automatic", Prefs::LANG_AUTO);
        choice("app", "language", "language", QStringLiteral("தமிழ்"), Prefs::LANG_TA, "Automatic", Prefs::LANG_AUTO);
        choice("app", "uiDisplayMode", "uidisplaymode", "Maximised", Prefs::UI_MAXIMIZED,
               "In a window", Prefs::UI_WINDOWED);
        choice("app", "uiDisplayMode", "uidisplaymode", "Full screen", Prefs::UI_FULLSCREEN,
               "In a window", Prefs::UI_WINDOWED);
        toggle("app", "keepAwake", "keepawake", true);
        toggle("app", "richPresence", "richpresence", true);
        toggle("app", "connectionWarnings", "connwarnings", true);
        toggle("app", "configurationWarnings", "confwarnings", true);
        toggle("app", "showPerformanceOverlay", "showperfoverlay", false);
        choice("advanced", "videoDecoderSelection", "videodec", "Hardware", Prefs::VDS_FORCE_HARDWARE,
               "Automatic", Prefs::VDS_AUTO);
        choice("advanced", "videoDecoderSelection", "videodec", "Software", Prefs::VDS_FORCE_SOFTWARE,
               "Automatic", Prefs::VDS_AUTO);
        choice("advanced", "videoCodecConfig", "videocfg", "H.264", Prefs::VCC_FORCE_H264,
               "Automatic", Prefs::VCC_AUTO);
        choice("advanced", "videoCodecConfig", "videocfg", "HEVC", Prefs::VCC_FORCE_HEVC,
               "Automatic", Prefs::VCC_AUTO);
        choice("advanced", "videoCodecConfig", "videocfg", "AV1", Prefs::VCC_FORCE_AV1,
               "Automatic", Prefs::VCC_AUTO);
        choice("advanced", "rendererBackend", "rendererbackend", "Vulkan", Prefs::RB_VULKAN,
               "Automatic", Prefs::RB_AUTO);
        choice("advanced", "rendererBackend", "rendererbackend", "OpenGL", Prefs::RB_OPENGL,
               "Automatic", Prefs::RB_AUTO);
        toggle("advanced", "enableYUV444", "yuv444", false);
        toggle("advanced", "unlockBitrate", "unlockbitrate", false);
    }

    void eachRowWritesItsValue()
    {
        QFETCH(QString, group);
        QFETCH(QString, name);
        QFETCH(QString, key);
        QFETCH(QString, there);
        QFETCH(QVariant, thereValue);
        QFETCH(QString, back);
        QFETCH(QVariant, backValue);

        const auto preference = [&] {
            QVariant value = prefs()->property(name.toUtf8());
            return thereValue.userType() == QMetaType::Bool ? QVariant(value.toBool()) : QVariant(value.toInt());
        };
        const auto stored = [&] {
            const QVariant value = QSettings().value(key);
            return thereValue.userType() == QMetaType::Bool ? QVariant(value.toBool()) : QVariant(value.toInt());
        };

        QCOMPARE(preference(), backValue);
        const struct { QString label; QVariant value; } ways[] = {{there, thereValue}, {back, backValue}};
        for (const auto& way : ways) {
            {
                Stage stage(group);
                QVERIFY2(stage.ready(), qPrintable(stage.error()));
                use(stage, name, way.label);
                QCOMPARE(preference(), way.value);
                if (way.label.isEmpty()) {
                    QCOMPARE(stage.item(name)->property("checked").toBool(), way.value.toBool());
                }
            }
            // Left
            QVERIFY(QSettings().contains(key));
            QCOMPARE(stored(), way.value);
            prefs()->reload();
            QCOMPARE(preference(), way.value);
        }
    }

    void yuvAndHighBitratesMoveTheBitrate()
    {
        const int plain = Prefs::getDefaultBitrate(1280, 720, 60, false);
        const int full = Prefs::getDefaultBitrate(1280, 720, 60, true);
        QVERIFY(plain != full);
        QCOMPARE(prefs()->bitrateKbps, plain);

        Stage stage("advanced");
        QVERIFY2(stage.ready(), qPrintable(stage.error()));
        use(stage, "enableYUV444", "");
        QCOMPARE(prefs()->bitrateKbps, full);
        use(stage, "enableYUV444", "");
        QCOMPARE(prefs()->bitrateKbps, plain);

        use(stage, "unlockBitrate", "");
        prefs()->setBitrateByHand(300000);
        QCOMPARE(prefs()->bitrateKbps, 300000);
        use(stage, "unlockBitrate", "");
        QCOMPARE(prefs()->bitrateKbps, 150000);
    }

    void conditionsHideRows()
    {
        {
            Stage stage("app");
            QVERIFY(stage.item("uiDisplayModeRow") && stage.item("uiDisplayModeRow")->isVisible());
            QVERIFY(stage.item("richPresenceRow")->isVisible());
        }
        fakeSystem().hasDesktopEnvironment = false;
        fakeSystem().hasDiscordIntegration = false;
        Stage stage("app");
        QVERIFY(!stage.item("uiDisplayModeRow")->isVisible());
        QVERIFY(!stage.item("richPresenceRow")->isVisible());
        QVERIFY(stage.item("keepAwakeRow")->isVisible());
    }

    void extraLanguageSurvives_data()
    {
        QTest::addColumn<int>("language");
        QTest::addColumn<QString>("label");
        const auto row = [](Prefs::Language language, const QString& label) {
            QTest::newRow(qPrintable(label)) << int(language) << label;
        };
        row(Prefs::LANG_UK, QStringLiteral("Українська"));
        row(Prefs::LANG_PT_BR, QStringLiteral("Português do Brasil"));
        row(Prefs::LANG_HI, QStringLiteral("हिन्दी, हिंदी"));
        row(Prefs::LANG_HE, QStringLiteral("עִבְרִית"));
        row(Prefs::LANG_CKB, QStringLiteral("کرمانجیی خواروو"));
        row(Prefs::LANG_LT, QStringLiteral("Lietuvių kalba"));
        row(Prefs::LANG_ET, "Eesti");
        row(Prefs::LANG_EO, "Esperanto");
    }

    void extraLanguageSurvives()
    {
        QFETCH(int, language);
        QFETCH(QString, label);
        prefs()->language = Prefs::Language(language);
        prefs()->save();
        {
            Stage stage("app");
            QVERIFY2(stage.ready(), qPrintable(stage.error()));
            QQuickItem* select = stage.item("language");
            QVERIFY(select);
            QCOMPARE(select->property("text").toString(), label);
            compare(optionsOf(select), languages() << Choice{label, language});
        }
        QCOMPARE(int(prefs()->language), language);
        QCOMPARE(QSettings().value("language").toInt(), language);
    }

    void valuesWithoutAnOptionSurvive()
    {
        prefs()->videoCodecConfig = Prefs::VideoCodecConfig(9);
        prefs()->videoDecoderSelection = Prefs::VideoDecoderSelection(9);
        prefs()->rendererBackend = Prefs::RendererBackend(9);
        prefs()->language = Prefs::Language(99);
        prefs()->uiDisplayMode = Prefs::UIDisplayMode(9);
        prefs()->save();
        for (const char* group : {"advanced", "app"}) {
            Stage stage(group);
            QVERIFY2(stage.ready(), qPrintable(stage.error()));
            const bool advanced = qstrcmp(group, "advanced") == 0;
            const QStringList choices = advanced ? QStringList{"videoCodecConfig", "videoDecoderSelection"}
                                                 : QStringList{"uiDisplayMode"};
            for (const QString& name : choices) {
                QVERIFY(stage.item(name));
                QVERIFY2(!stage.find([](QQuickItem* item) { return item->property("chosen").toBool(); },
                                     stage.item(name)),
                         qPrintable(name));
            }
            const QString select = advanced ? "rendererBackend" : "language";
            QCOMPARE(stage.item(select)->property("currentIndex").toInt(), -1);
        }
        QCOMPARE(int(prefs()->videoCodecConfig), 9);
        QCOMPARE(int(prefs()->videoDecoderSelection), 9);
        QCOMPARE(int(prefs()->rendererBackend), 9);
        QCOMPARE(int(prefs()->language), 99);
        QCOMPARE(int(prefs()->uiDisplayMode), 9);
        QCOMPARE(QSettings().value("videocfg").toInt(), 9);
        QCOMPARE(QSettings().value("videodec").toInt(), 9);
        QCOMPARE(QSettings().value("language").toInt(), 99);
    }

    void languageKeepsPlace()
    {
        prefs()->language = Prefs::LANG_EN;
        prefs()->uiDisplayMode = Prefs::UI_FULLSCREEN;
        prefs()->keepAwake = false;
        Stage stage("app", QSize(1280, 420));
        QVERIFY2(stage.ready(), qPrintable(stage.error()));
        QQuickItem* page = stage.item("settingsPage");
        QQuickItem* scroller = stage.item("scroller");
        QQuickItem* group = stage.group();
        const auto title = [&] { return stage.item("languageRow")->property("title").toString(); };
        // The chosen one of "Open the app"; the item stays when the options are rebuilt
        QQuickItem* fullScreen = stage.control("Full screen", stage.item("uiDisplayMode"));
        QVERIFY(fullScreen);
        const auto unchanged = [&] {
            return fullScreen->property("chosen").toBool()
                   && page->property("group").toString() == "app" && stage.group() == group
                   && prefs()->uiDisplayMode == Prefs::UI_FULLSCREEN && !prefs()->keepAwake
                   && !stage.item("keepAwake")->property("checked").toBool()
                   && stage.item("connectionWarnings")->property("checked").toBool();
        };

        // Chosen in the list itself
        // The app's own file is loaded
        QTest::ignoreMessage(QtInfoMsg, "Successfully loaded translation for \"it\"");
        use(stage, "language", "Italiano");
        QCOMPARE(int(prefs()->language), int(Prefs::LANG_IT));
        QVERIFY(title() != "Language");
        QCOMPARE(stage.focusedName(), QString("language"));
        QVERIFY(stage.hasRing(stage.focused()));
        QCOMPARE(stage.item("language")->property("text").toString(), QString("Italiano"));
        QVERIFY(unchanged());
        QCOMPARE(help(stage, "language"), QString());

        use(stage, "language", "English");
        QCOMPARE(title(), QString("Language"));
        QCOMPARE(stage.focusedName(), QString("language"));
        QVERIFY(unchanged());

        // Further down, on an option that isn't the chosen one
        QQuickItem* option = stage.control("Maximised", stage.item("uiDisplayMode"));
        QVERIFY(option);
        stage.focus(option);
        stage.settle();
        scroller->setProperty("contentY", 60);
        stage.settle();
        const qreal y = scroller->property("contentY").toReal();
        QVERIFY(y > 0);
        for (Prefs::Language language : {Prefs::LANG_IT, Prefs::LANG_EN}) {
            changeLanguage(language);
            stage.settle();
            QCOMPARE(option->property("text").toString() != "Maximised", language == Prefs::LANG_IT);
            QCOMPARE(stage.focused(), option);
            QVERIFY(stage.hasRing(option));
            QCOMPARE(scroller->property("contentY").toReal(), y);
            QVERIFY(unchanged());
        }
    }

    // Translating everything again is expensive
    void sameLanguageDoesNothing()
    {
        struct Counter : QObject
        {
            int changes = 0;
            bool eventFilter(QObject* object, QEvent* event) override
            {
                changes += object == qApp && event->type() == QEvent::LanguageChange;
                return false;
            }
        } counter;
        changeLanguage(Prefs::LANG_IT);
        Stage stage("app");
        QVERIFY2(stage.ready(), qPrintable(stage.error()));
        qApp->installEventFilter(&counter);
        use(stage, "language", "Italiano");
        QCoreApplication::processEvents();
        QCOMPARE(counter.changes, 0);
        use(stage, "language", "English");
        QCoreApplication::processEvents();
        QVERIFY(counter.changes > 0);
    }

    void pictures()
    {
        for (const char* name : {"app", "advanced"}) {
            Stage stage(name, QSize(1280, 700));
            QVERIFY2(stage.ready(), qPrintable(stage.error()));
            stage.savePicture(name);
        }
        {
            // The list of languages from the top and from the bottom: every name must be readable
            Stage stage("app", QSize(1280, 700));
            stage.focus(stage.item("language"));
            stage.key(Qt::Key_Return);
            stage.savePicture("languages-top");
            for (int i = 0; i < languages().size() - 1; i++) {
                stage.key(Qt::Key_Down);
            }
            stage.savePicture("languages-bottom");
        }
        // A narrow window, and a select showing a name Figtree has no letters for
        prefs()->language = Prefs::LANG_TA;
        {
            Stage stage("app", QSize(900, 600));
            stage.savePicture("app-narrow");
        }
        Stage stage("advanced", QSize(900, 600));
        stage.savePicture("advanced-narrow");
    }
};

SETTINGS_TEST_MAIN(TestC)
#include "tst_c.moc"
