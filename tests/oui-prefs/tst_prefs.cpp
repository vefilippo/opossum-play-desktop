#include <QtTest>

#include <QClipboard>
#include <QGuiApplication>
#include <QLocale>
#include <QLoggingCategory>
#include <QQmlContext>
#include <QQmlEngine>
#include <QQmlExpression>
#include <QSettings>
#include <QSignalSpy>
#include <QStandardPaths>

#include <SDL.h>

#include "isolatedsettings.h"
#include "backend/clipboardmanager.h"
#include "backend/nvhttp.h"
#include "cli/commandlineparser.h"
#include "settings/artemissettings.h"
#include "settings/streamchoices.h"
#include "settings/streamingpreferences.h"

// ClipboardManager only needs these two symbols from NvHTTP; no test talks to a host.
bool NvHTTP::sendClipboardContent(const QString&) { return false; }
QString NvHTTP::getClipboardContent() { return QString(); }

// Every settings file the tests touch is under here. Set by main().
static QString s_SettingsDir;

static const QSize NO_DECODER_LIMIT(0, 0);

// SDL reads its audio driver when audio starts. These know no real microphone: "dummy" (the one set
// by main), "disk", which records from a file, and a name that doesn't exist, which fails to start.
struct AudioDriver
{
    explicit AudioDriver(const char* name)
    {
        qputenv("SDL_AUDIODRIVER", name);
        // A file that isn't there: "disk" then opens no device, the default one included
        qputenv("SDL_DISKAUDIOFILEIN", "no-such-folder/input.raw");
    }
    ~AudioDriver()
    {
        qputenv("SDL_AUDIODRIVER", "dummy");
        qunsetenv("SDL_DISKAUDIOFILEIN");
    }
};

// What both drivers call their one capture device
static const char* const DUMMY_MICROPHONE = "System audio capture device";

static StreamChoices::Screen screen(int width, int height, int refreshRate = 60)
{
    return { QSize(width, height), QSize(width, height), refreshRate };
}

static QStringList labels(const QVariantList& choices)
{
    QStringList result;
    for (const QVariant& choice : choices) {
        result << choice.toMap().value("label").toString();
    }
    return result;
}

static QStringList values(const QVariantList& choices)
{
    QStringList result;
    for (const QVariant& choice : choices) {
        result << choice.toMap().value("value").toString();
    }
    return result;
}

class TestPrefs : public QObject
{
    Q_OBJECT

    StreamingPreferences* m_Prefs = nullptr;

private slots:
    // The program starts where audio doesn't: the saved microphone is listed, and nobody knows whether
    // it is there. Only here, as the first look that works is remembered.
    void initTestCase()
    {
        const AudioDriver audio("no-such-driver");
        QSettings().setValue("microphonedevice", "Ghost mic");
        QTest::ignoreMessage(QtWarningMsg, QRegularExpression("Failed to initialize SDL audio"));
        m_Prefs = StreamingPreferences::get();
        QCOMPARE(m_Prefs->microphoneDevice, QString("Ghost mic"));
        QCOMPARE(m_Prefs->microphoneDevices(), QStringList{"Ghost mic"});
        QCOMPARE(m_Prefs->property("microphoneDeviceMissing").toBool(), false);
    }

    void init()
    {
        QSettings().clear();
        m_Prefs->reload();
        // As with the app in English, whatever this computer speaks
        QLocale::setDefault(QLocale("en"));
    }

    void cleanup()
    {
        m_Prefs->setMicrophoneMonitorActive(false);
    }

    void microphoneMissing()
    {
        QSignalSpy spy(m_Prefs, SIGNAL(microphoneDeviceMissingChanged()));
        // The system default is never missing
        QCOMPARE(m_Prefs->property("microphoneDeviceMissing").toBool(), false);

        // Right as soon as the saved one changes, before anyone looks again
        m_Prefs->setProperty("microphoneDevice", "Ghost mic");
        QCOMPARE(spy.count(), 1);
        QCOMPARE(m_Prefs->property("microphoneDeviceMissing").toBool(), true);
        m_Prefs->setProperty("microphoneDevice", DUMMY_MICROPHONE);
        QCOMPARE(m_Prefs->property("microphoneDeviceMissing").toBool(), false);
        m_Prefs->setProperty("microphoneDevice", "");
        QCOMPARE(m_Prefs->property("microphoneDeviceMissing").toBool(), false);
    }

    void microphoneGoesAndComesBack()
    {
        m_Prefs->setProperty("microphoneDevice", "USB mic");
        m_Prefs->setConnectedMicrophones({"USB mic"});
        QCOMPARE(m_Prefs->property("microphoneDeviceMissing").toBool(), false);

        // The only one is unplugged: still listed, as it is the saved one
        QSignalSpy spy(m_Prefs, SIGNAL(microphoneDeviceMissingChanged()));
        m_Prefs->setConnectedMicrophones({});
        QCOMPARE(m_Prefs->property("microphoneDeviceMissing").toBool(), true);
        QCOMPARE(m_Prefs->microphoneDevices(), QStringList{"USB mic"});
        QVERIFY(spy.count() > 0);

        // Back: the public list is the same as before, the answer isn't
        spy.clear();
        m_Prefs->setConnectedMicrophones({"USB mic"});
        QCOMPARE(m_Prefs->property("microphoneDeviceMissing").toBool(), false);
        QCOMPARE(m_Prefs->microphoneDevices(), QStringList{"USB mic"});
        QVERIFY(spy.count() > 0);
    }

    // What was found before stays in the list, with the saved one
    void microphoneWhenAudioStops()
    {
        m_Prefs->setConnectedMicrophones({"USB mic"});
        m_Prefs->setProperty("microphoneDevice", "Ghost mic");
        const AudioDriver audio("no-such-driver");
        QTest::ignoreMessage(QtWarningMsg, QRegularExpression("Failed to initialize SDL audio"));
        QSignalSpy spy(m_Prefs, SIGNAL(microphoneDevicesChanged()));
        m_Prefs->refreshMicrophoneDevices();
        QCOMPARE(m_Prefs->microphoneDevices(), (QStringList{"Ghost mic", "USB mic"}));
        QCOMPARE(spy.count(), 1);
        QCOMPARE(m_Prefs->property("microphoneDeviceMissing").toBool(), true);
    }

    void microphonePreviewStatus_data()
    {
        QTest::addColumn<QByteArray>("driver");
        QTest::addColumn<bool>("enabled");
        QTest::addColumn<QString>("device");
        QTest::addColumn<QString>("status");
        QTest::addColumn<bool>("problem");
        QTest::addColumn<bool>("missing");

        const QString couldNotOpen = "Microphone preview unavailable: the microphone could not be opened.";
        QTest::newRow("default") << QByteArray("dummy") << true << ""
            << "Showing the system default microphone." << false << false;
        QTest::newRow("selected") << QByteArray("dummy") << true << DUMMY_MICROPHONE
            << "Showing the selected microphone." << false << false;
        QTest::newRow("missing, default used") << QByteArray("dummy") << true << "Ghost mic"
            << "The selected microphone could not be opened. The stream would use the system default microphone."
            << true << true;
        QTest::newRow("missing, no default") << QByteArray("disk") << true << "Ghost mic" << couldNotOpen << true << true;
        QTest::newRow("there but not opening") << QByteArray("disk") << true << DUMMY_MICROPHONE << couldNotOpen
            << true << false;
        QTest::newRow("no audio") << QByteArray("no-such-driver") << true << ""
            << "Microphone preview unavailable: audio initialization failed." << true << false;
        QTest::newRow("switched off") << QByteArray("dummy") << false << ""
            << "Enable microphone streaming to preview the input level." << true << false;
    }

    void microphonePreviewStatus()
    {
        QFETCH(QByteArray, driver);
        QFETCH(bool, enabled);
        QFETCH(QString, device);
        QFETCH(QString, status);
        QFETCH(bool, problem);
        QFETCH(bool, missing);

        const AudioDriver audio(driver.constData());
        m_Prefs->enableMicrophone = enabled;
        m_Prefs->setProperty("microphoneDevice", device);
        if (driver == "no-such-driver") {
            QTest::ignoreMessage(QtWarningMsg, QRegularExpression("Failed to initialize SDL audio"));
        }
        m_Prefs->refreshMicrophoneDevices();
        m_Prefs->setMicrophoneMonitorActive(true);

        QCOMPARE(m_Prefs->microphoneMonitorStatus(), status);
        QCOMPARE(m_Prefs->property("microphoneMonitorProblem").toBool(), problem);
        QCOMPARE(m_Prefs->property("microphoneDeviceMissing").toBool(), missing);
    }

    void settingsStayInTheTemporaryFolder()
    {
        QSettings settings;
        QCOMPARE(settings.format(), QSettings::IniFormat);
        QVERIFY2(settings.fileName().startsWith(s_SettingsDir), qPrintable(settings.fileName()));

        const QString artemisFile =
            QStandardPaths::writableLocation(QStandardPaths::AppConfigLocation) + "/artemis-settings.ini";
        QVERIFY2(artemisFile.startsWith(s_SettingsDir), qPrintable(artemisFile));
        ArtemisSettings::instance()->save();
        QVERIFY(QFile::exists(artemisFile));
    }

    void presets()
    {
        const QStringList expected = { "720p", "1080p", "1440p", "4K", "Custom" };
        const QStringList expectedValues = { "1280x720", "1920x1080", "2560x1440", "3840x2160", "custom" };
        const QSize saved(1280, 720);

        const QVariantList none = StreamChoices::resolutions({}, NO_DECODER_LIMIT, saved);
        QCOMPARE(labels(none), expected);
        QCOMPARE(values(none), expectedValues);
        QCOMPARE(none[1].toMap().value("width").toInt(), 1920);
        QCOMPARE(none[1].toMap().value("height").toInt(), 1080);
        // The saved value is in the list, so Custom holds no size
        QCOMPARE(none[4].toMap().value("width").toInt(), 0);
        QCOMPARE(none[4].toMap().value("height").toInt(), 0);

        // A screen with no size adds nothing
        QCOMPARE(labels(StreamChoices::resolutions({ screen(0, 0) }, NO_DECODER_LIMIT, saved)), expected);
    }

    void nativeIsAdded()
    {
        const QVariantList choices =
            StreamChoices::resolutions({ screen(2560, 1600) }, NO_DECODER_LIMIT, QSize(1280, 720));
        QCOMPARE(labels(choices),
                 QStringList({ "720p", "1080p", "1440p", "Native (2560x1600)", "4K", "Custom" }));
        QCOMPARE(values(choices)[3], QString("2560x1600"));

        // Two identical screens give one entry
        QCOMPARE(StreamChoices::resolutions({ screen(2560, 1600), screen(2560, 1600) },
                                            NO_DECODER_LIMIT, QSize(1280, 720)),
                 choices);
    }

    void nativeSameAsPreset()
    {
        const QVariantList choices =
            StreamChoices::resolutions({ screen(1920, 1080) }, NO_DECODER_LIMIT, QSize(1280, 720));
        QCOMPARE(labels(choices), QStringList({ "720p", "1080p (native)", "1440p", "4K", "Custom" }));
        QCOMPARE(values(choices)[1], QString("1920x1080"));
    }

    void notchArea()
    {
        const StreamChoices::Screen notched = { QSize(3024, 1964), QSize(3024, 1890), 120 };
        const QVariantList choices =
            StreamChoices::resolutions({ notched }, NO_DECODER_LIMIT, QSize(1280, 720));
        QCOMPARE(labels(choices),
                 QStringList({ "720p", "1080p", "1440p", "Below the notch (3024x1890)",
                               "Native (3024x1964)", "4K", "Custom" }));

        // A safe area that matches a preset doesn't add a second entry or rename the preset
        const StreamChoices::Screen presetSafeArea = { QSize(2560, 1600), QSize(2560, 1440), 60 };
        QCOMPARE(labels(StreamChoices::resolutions({ presetSafeArea }, NO_DECODER_LIMIT, QSize(1280, 720))),
                 QStringList({ "720p", "1080p", "1440p", "Native (2560x1600)", "4K", "Custom" }));
    }

    void tooLargeForDecoder()
    {
        const QSize max(1920, 1080);
        QCOMPARE(labels(StreamChoices::resolutions({ screen(2560, 1600) }, max, QSize(1280, 720))),
                 QStringList({ "720p", "1080p", "Custom" }));

        // Except when it is the saved value, which then shows as Custom
        const QVariantList saved = StreamChoices::resolutions({}, max, QSize(3840, 2160));
        QCOMPARE(labels(saved), QStringList({ "720p", "1080p", "Custom (3840x2160)" }));
        QCOMPARE(values(saved).last(), QString("custom"));
    }

    // A QSize that nobody set is -1 x -1: no decoder told its limit
    void unknownDecoderLimit()
    {
        const QStringList all = { "720p", "1080p", "1440p", "4K", "Custom" };
        QCOMPARE(labels(StreamChoices::resolutions({}, QSize(), QSize(1280, 720))), all);
        QCOMPARE(labels(m_Prefs->resolutionChoices({}, QSize())).mid(0, 4), all.mid(0, 4));
    }

    void savedCustomResolution()
    {
        const QVariantList choices = StreamChoices::resolutions({}, NO_DECODER_LIMIT, QSize(1600, 900));
        QCOMPARE(choices.size(), 5);
        const QVariantMap custom = choices.last().toMap();
        QCOMPARE(custom.value("label").toString(), QString("Custom (1600x900)"));
        QCOMPARE(custom.value("value").toString(), QString("custom"));
        QCOMPARE(custom.value("width").toInt(), 1600);
        QCOMPARE(custom.value("height").toInt(), 900);
    }

    void frameRates()
    {
        const QVariantList choices = StreamChoices::frameRates(
            { screen(1920, 1080, 60), screen(2560, 1440, 144) }, 60, false, 59.94);
        QCOMPARE(labels(choices), QStringList({ "30", "60", "Screen's (144)", "Custom" }));
        QCOMPARE(values(choices), QStringList({ "30", "60", "144", "custom" }));
        QCOMPARE(choices[2].toMap().value("fps").toInt(), 144);
        QCOMPARE(choices[3].toMap().value("fps").toInt(), 0);

        // Ordered by rate, each once; a screen with no rate adds nothing
        QCOMPARE(labels(StreamChoices::frameRates({ screen(1, 1, 144), screen(1, 1, 50),
                                                    screen(1, 1, 144), screen(1, 1, 0) },
                                                  30, false, 59.94)),
                 QStringList({ "30", "Screen's (50)", "60", "Screen's (144)", "Custom" }));
    }

    void savedCustomRate()
    {
        const QVariantMap whole = StreamChoices::frameRates({}, 75, false, 59.94).last().toMap();
        QCOMPARE(whole.value("label").toString(), QString("Custom (75)"));
        QCOMPARE(whole.value("value").toString(), QString("custom"));
        QCOMPARE(whole.value("fps").toInt(), 75);

        const QVariantMap fractional = StreamChoices::frameRates({}, 60, true, 59.94).last().toMap();
        QCOMPARE(fractional.value("label").toString(), QString("Custom (59.94)"));
        QCOMPARE(fractional.value("fps").toInt(), 60);
    }

    // The app's language decides, not the computer's
    void numbersFollowTheLanguage()
    {
        m_Prefs->setCustomFrameRate(59.94);
        const auto label = [&] { return m_Prefs->frameRateChoices({}).last().toMap().value("label").toString(); };
        m_Prefs->language = StreamingPreferences::LANG_IT;
        QVERIFY(m_Prefs->retranslate());
        QCOMPARE(label(), QString("Custom (59,94)"));
        m_Prefs->language = StreamingPreferences::LANG_EN;
        QVERIFY(m_Prefs->retranslate());
        QCOMPARE(label(), QString("Custom (59.94)"));
        m_Prefs->language = StreamingPreferences::LANG_AUTO;
        QVERIFY(m_Prefs->retranslate());
        QCOMPARE(QLocale(), QLocale::system());
    }

    void choicesUseSavedValues()
    {
        m_Prefs->width = 1600;
        m_Prefs->height = 900;
        m_Prefs->fps = 75;

        const QVariantMap native = { { "native", QSize(2560, 1600) },
                                     { "safeArea", QSize(2560, 1600) },
                                     { "refreshRate", 144 } };
        const QVariantList resolutions = m_Prefs->resolutionChoices({ native }, QSize(0, 0));
        QCOMPARE(labels(resolutions),
                 QStringList({ "720p", "1080p", "1440p", "Native (2560x1600)", "4K", "Custom (1600x900)" }));
        QCOMPARE(labels(m_Prefs->frameRateChoices({ native })),
                 QStringList({ "30", "60", "Screen's (144)", "Custom (75)" }));

        m_Prefs->enableFractionalRefreshRate = true;
        m_Prefs->customRefreshRate = 74.97;
        QCOMPARE(labels(m_Prefs->frameRateChoices({})).last(), QString("Custom (74.97)"));
    }

    void screensGivenAsRects()
    {
        const QVariantMap rects = { { "native", QRect(0, 0, 3024, 1964) },
                                    { "safeArea", QRect(0, 0, 3024, 1890) },
                                    { "refreshRate", 120 } };
        const QStringList resolutions = labels(m_Prefs->resolutionChoices({ rects }, QSize(0, 0)));
        QVERIFY(resolutions.contains("Native (3024x1964)"));
        QVERIFY(resolutions.contains("Below the notch (3024x1890)"));
        QVERIFY(labels(m_Prefs->frameRateChoices({ rects })).contains("Screen's (120)"));
    }

    void calledFromQml()
    {
        QQmlEngine engine;
        engine.rootContext()->setContextProperty("prefs", m_Prefs);
        QQmlEngine::setObjectOwnership(m_Prefs, QQmlEngine::CppOwnership);
        QQmlExpression expression(
            engine.rootContext(), nullptr,
            "(function() {"
            "    var screens = [{native: Qt.size(3024, 1964), safeArea: Qt.rect(0, 0, 3024, 1890), refreshRate: 120}];"
            "    var resolutions = prefs.resolutionChoices(screens, Qt.size(0, 0));"
            "    var rates = prefs.frameRateChoices(screens);"
            "    return [resolutions[3].label, resolutions[4].label, rates[2].label,"
            "            prefs.currentResolutionChoice(resolutions), prefs.currentFrameRateChoice(rates)].join('|');"
            "})()");
        const QString result = expression.evaluate().toString();
        QVERIFY2(!expression.hasError(), qPrintable(expression.error().toString()));
        QCOMPARE(result, QString("Below the notch (3024x1890)|Native (3024x1964)|Screen's (120)|1280x720|60"));
    }

    void currentChoices()
    {
        const QVariantList resolutions = m_Prefs->resolutionChoices({}, QSize(0, 0));
        const QVariantList rates = m_Prefs->frameRateChoices({});
        QCOMPARE(m_Prefs->currentResolutionChoice(resolutions), QString("1280x720"));
        QCOMPARE(m_Prefs->currentFrameRateChoice(rates), QString("60"));

        m_Prefs->width = 1600;
        m_Prefs->height = 900;
        m_Prefs->fps = 75;
        QCOMPARE(m_Prefs->currentResolutionChoice(m_Prefs->resolutionChoices({}, QSize(0, 0))), QString("custom"));
        QCOMPARE(m_Prefs->currentFrameRateChoice(m_Prefs->frameRateChoices({})), QString("custom"));

        // A fractional rate is Custom even when it rounds to a listed rate
        m_Prefs->fps = 60;
        m_Prefs->enableFractionalRefreshRate = true;
        QCOMPARE(m_Prefs->currentFrameRateChoice(rates), QString("custom"));
    }

    void presetEndsFractional()
    {
        QSignalSpy mode(m_Prefs, &StreamingPreferences::displayModeChanged);
        QSignalSpy fractional(m_Prefs, &StreamingPreferences::enableFractionalRefreshRateChanged);
        QSignalSpy rate(m_Prefs, &StreamingPreferences::customRefreshRateChanged);

        m_Prefs->setCustomFrameRate(119.88);
        QCOMPARE(m_Prefs->enableFractionalRefreshRate, true);
        QCOMPARE(m_Prefs->customRefreshRate, 119.88);
        QCOMPARE(m_Prefs->fps, 120);
        QCOMPARE(mode.count(), 1);
        QCOMPARE(fractional.count(), 1);
        QCOMPARE(rate.count(), 1);

        m_Prefs->setCustomFrameRate(59.94);
        m_Prefs->setFrameRate(60);
        QCOMPARE(m_Prefs->enableFractionalRefreshRate, false);
        QCOMPARE(m_Prefs->fps, 60);
        QCOMPARE(mode.count(), 2);
        QCOMPARE(fractional.count(), 2);
    }

    // Only Apollo understands a fractional rate
    void wholeCustomRateIsNotFractional()
    {
        m_Prefs->setCustomFrameRate(59.94);
        QCOMPARE(m_Prefs->isFrameRateFractional(), true);

        m_Prefs->setCustomFrameRate(75);
        m_Prefs->save();
        QCOMPARE(QSettings().value("fractionalrefreshrate").toBool(), false);
        QCOMPARE(QSettings().value("fps").toInt(), 75);
        QCOMPARE(m_Prefs->isFrameRateFractional(), false);
        QCOMPARE(m_Prefs->wholeFrameRate(), 75);
        const QVariantList rates = m_Prefs->frameRateChoices({});
        QCOMPARE(labels(rates).last(), QString("Custom (75)"));
        QCOMPARE(m_Prefs->currentFrameRateChoice(rates), QString("custom"));

        m_Prefs->setCustomFrameRate(59.94);
        m_Prefs->save();
        QCOMPARE(QSettings().value("fractionalrefreshrate").toBool(), true);
        QCOMPARE(QSettings().value("customrefreshrate").toDouble(), 59.94);
    }

    // As older versions stored it. With them "fps" could also be another one, chosen in the list later.
    void oldWholeCustomRateStreamsAsWhole()
    {
        for (int fps : { 75, 60 }) {
            QSettings().setValue("fractionalrefreshrate", true);
            QSettings().setValue("customrefreshrate", 75);
            QSettings().setValue("fps", fps);
            m_Prefs->reload();

            const QVariantList rates = m_Prefs->frameRateChoices({});
            QCOMPARE(labels(rates).last(), QString("Custom (75)"));
            QCOMPARE(m_Prefs->currentFrameRateChoice(rates), QString("custom"));
            QCOMPARE(m_Prefs->isFrameRateFractional(), false);
            QCOMPARE(m_Prefs->wholeFrameRate(), 75);
            QCOMPARE(m_Prefs->enableFractionalRefreshRate, true);
            QCOMPARE(m_Prefs->fps, fps);
        }
    }

    void frameRateOfTheCommandLine()
    {
        m_Prefs->setCustomFrameRate(59.94);
        m_Prefs->save();

        StreamCommandLineParser().parse({ "pheme", "stream", "Den", "Desktop" }, m_Prefs);
        QCOMPARE(m_Prefs->isFrameRateFractional(), true);

        StreamCommandLineParser().parse({ "pheme", "stream", "Den", "Desktop", "--fps", "120" }, m_Prefs);
        QCOMPARE(m_Prefs->isFrameRateFractional(), false);
        QCOMPARE(m_Prefs->wholeFrameRate(), 120);

        // Only for this start
        m_Prefs->reload();
        QCOMPARE(m_Prefs->isFrameRateFractional(), true);
        QCOMPARE(m_Prefs->fps, 60);
    }

    void bitrateFollows()
    {
        QSignalSpy mode(m_Prefs, &StreamingPreferences::displayModeChanged);
        QSignalSpy bitrate(m_Prefs, &StreamingPreferences::bitrateChanged);

        m_Prefs->setResolution(3840, 2160);
        QCOMPARE(m_Prefs->width, 3840);
        QCOMPARE(m_Prefs->height, 2160);
        QCOMPARE(m_Prefs->recommendedBitrate(), StreamingPreferences::getDefaultBitrate(3840, 2160, 60, false));
        QCOMPARE(m_Prefs->bitrateKbps, m_Prefs->recommendedBitrate());
        QCOMPARE(mode.count(), 1);
        QCOMPARE(bitrate.count(), 1);

        m_Prefs->setFrameRate(30);
        QCOMPARE(m_Prefs->bitrateKbps, StreamingPreferences::getDefaultBitrate(3840, 2160, 30, false));

        m_Prefs->setCustomFrameRate(120);
        QCOMPARE(m_Prefs->bitrateKbps, StreamingPreferences::getDefaultBitrate(3840, 2160, 120, false));

        QSignalSpy yuv(m_Prefs, &StreamingPreferences::enableYUV444Changed);
        m_Prefs->setFrameRate(30);
        m_Prefs->setYuv444(true);
        QCOMPARE(m_Prefs->enableYUV444, true);
        QCOMPARE(yuv.count(), 1);
        QCOMPARE(m_Prefs->bitrateKbps, StreamingPreferences::getDefaultBitrate(3840, 2160, 30, true));

        QSignalSpy automatic(m_Prefs, &StreamingPreferences::autoAdjustBitrateChanged);
        m_Prefs->setBitrateByHand(12500);
        QCOMPARE(m_Prefs->bitrateKbps, 12500);
        QCOMPARE(m_Prefs->autoAdjustBitrate, false);
        QCOMPARE(automatic.count(), 1);
        m_Prefs->setResolution(1920, 1080);
        m_Prefs->setFrameRate(60);
        m_Prefs->setCustomFrameRate(59.94);
        m_Prefs->setYuv444(false);
        QCOMPARE(m_Prefs->bitrateKbps, 12500);

        m_Prefs->useRecommendedBitrate();
        QCOMPARE(m_Prefs->autoAdjustBitrate, true);
        QCOMPARE(m_Prefs->bitrateKbps, StreamingPreferences::getDefaultBitrate(1920, 1080, 60, false));
        QCOMPARE(automatic.count(), 2);
    }

    void unchangedValueKeepsBitrate()
    {
        m_Prefs->bitrateKbps = 12500;    // as loaded, with automatic still on
        QSignalSpy mode(m_Prefs, &StreamingPreferences::displayModeChanged);
        QSignalSpy bitrate(m_Prefs, &StreamingPreferences::bitrateChanged);
        QSignalSpy yuv(m_Prefs, &StreamingPreferences::enableYUV444Changed);

        m_Prefs->setResolution(1280, 720);
        m_Prefs->setFrameRate(60);
        m_Prefs->setYuv444(false);
        QCOMPARE(m_Prefs->bitrateKbps, 12500);
        QCOMPARE(mode.count(), 0);
        QCOMPARE(bitrate.count(), 0);
        QCOMPARE(yuv.count(), 0);
    }

    void lockingLowersBitrate()
    {
        QSignalSpy unlock(m_Prefs, &StreamingPreferences::unlockBitrateChanged);
        QSignalSpy bitrate(m_Prefs, &StreamingPreferences::bitrateChanged);

        m_Prefs->setUnlockBitrate(true);
        m_Prefs->setBitrateByHand(300000);
        m_Prefs->setUnlockBitrate(false);
        QCOMPARE(m_Prefs->unlockBitrate, false);
        QCOMPARE(m_Prefs->bitrateKbps, 150000);
        QCOMPARE(unlock.count(), 2);
        QCOMPARE(bitrate.count(), 2);
    }

    void recommendedRespectsTheLock()
    {
        // 4K at 60 in 4:4:4 works out at 160 Mbps, above the locked limit
        m_Prefs->setYuv444(true);
        m_Prefs->setResolution(3840, 2160);
        QCOMPARE(m_Prefs->bitrateKbps, 150000);
        QCOMPARE(m_Prefs->recommendedBitrate(), 150000);

        m_Prefs->setUnlockBitrate(true);
        QCOMPARE(m_Prefs->recommendedBitrate(), 160000);
        QCOMPARE(m_Prefs->bitrateKbps, 160000);    // automatic follows the raised limit
    }

    void unlockingKeepsBitrateSetByHand()
    {
        m_Prefs->setBitrateByHand(12500);
        m_Prefs->setUnlockBitrate(true);
        QCOMPARE(m_Prefs->bitrateKbps, 12500);
    }

    void badInputChangesNothing()
    {
        m_Prefs->setCustomFrameRate(59.94);
        m_Prefs->bitrateKbps = 12500;    // as loaded, with automatic still on
        QSignalSpy mode(m_Prefs, &StreamingPreferences::displayModeChanged);
        QSignalSpy bitrate(m_Prefs, &StreamingPreferences::bitrateChanged);
        QSignalSpy automatic(m_Prefs, &StreamingPreferences::autoAdjustBitrateChanged);
        QSignalSpy fractional(m_Prefs, &StreamingPreferences::enableFractionalRefreshRateChanged);
        QSignalSpy rate(m_Prefs, &StreamingPreferences::customRefreshRateChanged);

        for (double hz : { qQNaN(), qInf(), -qInf(), 0.0, -60.0, 9.99, 500.01 }) {
            m_Prefs->setCustomFrameRate(hz);
        }
        for (const QSize& size : { QSize(255, 720), QSize(1280, 255), QSize(8193, 720),
                                   QSize(1280, 8193), QSize(0, 0), QSize(-1280, -720) }) {
            m_Prefs->setResolution(size.width(), size.height());
        }
        for (int value : { 0, -1 }) {
            m_Prefs->setFrameRate(value);
            m_Prefs->setBitrateByHand(value);
        }

        QCOMPARE(m_Prefs->width, 1280);
        QCOMPARE(m_Prefs->height, 720);
        QCOMPARE(m_Prefs->fps, 60);
        QCOMPARE(m_Prefs->bitrateKbps, 12500);
        QCOMPARE(m_Prefs->autoAdjustBitrate, true);
        QCOMPARE(m_Prefs->enableFractionalRefreshRate, true);
        QCOMPARE(m_Prefs->customRefreshRate, 59.94);
        QCOMPARE(mode.count() + bitrate.count() + automatic.count() + fractional.count() + rate.count(), 0);
    }

    void limitsAreAccepted()
    {
        m_Prefs->setResolution(256, 8192);
        QCOMPARE(m_Prefs->width, 256);
        QCOMPARE(m_Prefs->height, 8192);
        m_Prefs->setResolution(8192, 256);
        QCOMPARE(m_Prefs->width, 8192);
        m_Prefs->setCustomFrameRate(10);
        QCOMPARE(m_Prefs->fps, 10);
        m_Prefs->setCustomFrameRate(500);
        QCOMPARE(m_Prefs->fps, 500);
    }

    void bitrateByHandStaysWithinTheLimit()
    {
        m_Prefs->setBitrateByHand(200000);
        QCOMPARE(m_Prefs->bitrateKbps, 150000);
        m_Prefs->setUnlockBitrate(true);
        m_Prefs->setBitrateByHand(600000);
        QCOMPARE(m_Prefs->bitrateKbps, 500000);
    }

    void codecDefault()
    {
        QCOMPARE(StreamingPreferences::defaultCodec(true, true), StreamingPreferences::VCC_FORCE_H264);
        QCOMPARE(StreamingPreferences::defaultCodec(true, false), StreamingPreferences::VCC_AUTO);
        QCOMPARE(StreamingPreferences::defaultCodec(false, true), StreamingPreferences::VCC_AUTO);
        QCOMPARE(StreamingPreferences::defaultCodec(false, false), StreamingPreferences::VCC_AUTO);
    }

    void savedCodecStays()
    {
        QSettings().setValue("videocfg", static_cast<int>(StreamingPreferences::VCC_AUTO));
        m_Prefs->reload();
        QCOMPARE(m_Prefs->videoCodecConfig, StreamingPreferences::VCC_AUTO);

        QSettings().setValue("videocfg", static_cast<int>(StreamingPreferences::VCC_FORCE_HEVC));
        m_Prefs->reload();
        QCOMPARE(m_Prefs->videoCodecConfig, StreamingPreferences::VCC_FORCE_HEVC);
    }

    void firstStartCodec()
    {
        const QVariant h264(static_cast<int>(StreamingPreferences::VCC_FORCE_H264));
        QSettings settings;

        // An empty store on the legacy Mac build, and the value stays on the next start
        StreamingPreferences::chooseFirstStartCodec(settings, true);
        QCOMPARE(settings.allKeys(), QStringList("videocfg"));
        QCOMPARE(settings.value("videocfg").toInt(), h264.toInt());
        StreamingPreferences::chooseFirstStartCodec(settings, true);
        QCOMPARE(settings.value("videocfg").toInt(), h264.toInt());
        m_Prefs->reload();
        QCOMPARE(m_Prefs->videoCodecConfig, StreamingPreferences::VCC_FORCE_H264);

        // Anything already stored means an earlier run
        const QList<QPair<QString, QVariant>> earlier = {
            { "defaultver", 2 },
            { "videocfg", static_cast<int>(StreamingPreferences::VCC_AUTO) },
            { "hosts/1/hostname", "desk" },
        };
        for (const auto& entry : earlier) {
            settings.clear();
            settings.setValue(entry.first, entry.second);
            StreamingPreferences::chooseFirstStartCodec(settings, true);
            QCOMPARE(settings.allKeys(), QStringList(entry.first));
            QCOMPARE(settings.value(entry.first).toString(), entry.second.toString());
        }

        // Other builds write nothing
        settings.clear();
        StreamingPreferences::chooseFirstStartCodec(settings, false);
        QCOMPARE(settings.allKeys(), QStringList());
    }

    void firstStartIgnoresSharedKeys()
    {
        // On macOS the store also lists system-wide keys; the organization's
        // file is the equivalent that exists here
        QSettings shared(QSettings::defaultFormat(), QSettings::UserScope,
                         QCoreApplication::organizationName());
        shared.setValue("shared", 1);
        shared.sync();

        QSettings settings;
        StreamingPreferences::chooseFirstStartCodec(settings, true);
        const bool written = settings.contains("videocfg");

        shared.clear();
        shared.sync();
        QVERIFY(written);
    }

    void keysUnchanged()
    {
        // What save() writes on the publish branch, and the home screen's "lastpc"
        QStringList expected = {
            "width", "height", "fps", "bitrate", "unlockbitrate", "autoadjustbitrate", "vsync",
            "gameopts", "hostaudio", "multicontroller", "mdns", "quitAppAfter", "mouseacceleration",
            "abstouchmode", "framepacing", "connwarnings", "confwarnings", "richpresence",
            "gamepadmouse", "packetsize", "detectnetblocking", "showperfoverlay", "audiocfg", "hdr",
            "yuv444", "videocfg", "videodec", "windowmode", "uidisplaymode", "language",
            "rendererbackend", "defaultver", "swapmousebuttons", "muteonfocusloss",
            "backgroundgamepad", "reversescroll", "swapfacebuttons", "capturesyskeys", "keepawake",
            "virtualdisplay", "fractionalrefreshrate", "customrefreshrate", "resolutionscaling",
            "resolutionscalefactor", "enablemicrophone", "microphonedevice", "lastpc"
        };

        QCOMPARE(QSettings().allKeys(), QStringList());    // loading writes nothing
        m_Prefs->save();
        QStringList written = QSettings().allKeys();
        written.sort();
        expected.sort();
        QCOMPARE(written, expected);
    }

    void clipboardNoticeIsSaved()
    {
        const QString file =
            QStandardPaths::writableLocation(QStandardPaths::AppConfigLocation) + "/artemis-settings.ini";

        ClipboardManager first;
        QCOMPARE(first.showNotifications(), true);
        QCOMPARE(first.shouldShowToast(), true);
        first.setShowNotifications(false);
        QCOMPARE(QSettings(file, QSettings::IniFormat).value("ClipboardSync/showNotifications"), QVariant("false"));

        ArtemisSettings::instance()->load();    // as after a restart
        ClipboardManager second;
        QCOMPARE(second.showNotifications(), false);
        QCOMPARE(second.shouldShowToast(), false);

        // Nothing stored means on
        QSettings(file, QSettings::IniFormat).remove("ClipboardSync/showNotifications");
        ArtemisSettings::instance()->load();
        QCOMPARE(ClipboardManager().showNotifications(), true);
    }
};

int main(int argc, char* argv[])
{
    const IsolatedSettings isolated(argv[0], "tst_prefs");
    if (!isolated.isValid()) {
        return 1;
    }
    s_SettingsDir = isolated.path();

    // Before anything looks for microphones: without the dummy driver, no test may run
    qputenv("SDL_AUDIODRIVER", "dummy");
    SDL_SetMainReady();
    if (SDL_InitSubSystem(SDL_INIT_AUDIO) != 0 || qstrcmp(SDL_GetCurrentAudioDriver(), "dummy") != 0) {
        qCritical("SDL would open the real microphone");
        return 1;
    }
    SDL_QuitSubSystem(SDL_INIT_AUDIO);

    // No window and no access to the real clipboard
    qputenv("QT_QPA_PLATFORM", "offscreen");
    QGuiApplication app(argc, argv);
    // Keeps the debug lines of the code under test out of the results
    QLoggingCategory::setFilterRules("default.debug=false");

    TestPrefs test;
    return QTest::qExec(&test, argc, argv);
}

#include "tst_prefs.moc"
