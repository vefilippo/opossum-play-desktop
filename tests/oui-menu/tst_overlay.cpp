// The texts drawn over the picture with SDL: whether their font has every letter, in English and in
// Italian, and whether they have the colours of the rest of the app.
#include <QtTest>

#include <QImage>
#include <QRegularExpression>
#include <QTranslator>

#include "streaming/video/overlaymanager.h"

class TestOverlay : public QObject
{
    Q_OBJECT

    QTranslator m_Italian;

    static QString source(const QString& path)
    {
        QFile file(QFINDTESTDATA("../../app/" + path));
        return file.open(QIODevice::ReadOnly) ? QString::fromUtf8(file.readAll()) : QString();
    }

    static QString accented() { return QString::fromUtf8("\u00e0\u00e8\u00e9\u00ec\u00f2\u00f9\u00c0\u00c8\u00c9\u00cc\u00d2\u00d9"); }

    static QStringList all(const QString& pattern, const QString& code)
    {
        QStringList found;
        QRegularExpressionMatchIterator matches = QRegularExpression(pattern).globalMatch(code);
        while (matches.hasNext()) {
            const QRegularExpressionMatch match = matches.next();
            found += match.captured(match.lastCapturedIndex());
        }
        return found;
    }

    // Those of the status, or the notices, in English and Italian
    QStringList translatedTexts(Overlay::OverlayType type) const
    {
        const QString session = source("streaming/session.cpp");
        // Everything that is given to these, and the text of the muted microphone
        const QStringList places = all("(?:showNotice|updateOverlayText)\\([^;]*;", session)
                + all("return Session::tr\\([^;]*;", session);
        QStringList texts;
        for (const QString& place : places) {
            if (place.contains("OverlayStatusUpdate") != (type == Overlay::OverlayStatusUpdate)) {
                continue;
            }
            const QStringList found = all("\\btr\\(\"([^\"]*)\"\\)", place);
            // No text that can't be translated
            if (all("\"[^\"]*\"", place).size() != found.size()) {
                QTest::qFail(qPrintable("Not translated: " + place), __FILE__, __LINE__);
            }
            texts += found;
        }
        texts.replaceInStrings("\\n", "\n");
        const QStringList english = texts;
        for (const QString& text : english) {
            texts += m_Italian.translate("Session", text.toUtf8());
        }
        return texts;
    }

    struct Renderer : Overlay::IOverlayRenderer
    {
        void notifyOverlayUpdated(Overlay::OverlayType) override {}
    };

    // A text as the renderers get it
    static QImage drawn(Overlay::OverlayManager& manager, Overlay::OverlayType type, const QString& text)
    {
        manager.updateOverlayText(type, text.toUtf8().constData());
        SDL_Surface* surface = manager.getUpdatedOverlaySurface(type);
        if (!surface) {
            return QImage();
        }
        const QImage image = QImage(static_cast<const uchar*>(surface->pixels), surface->w, surface->h, surface->pitch,
                                    QImage::Format_ARGB32).copy();
        SDL_FreeSurface(surface);
        return image;
    }

    static bool isEmpty(const QImage& image)
    {
        for (int y = 0; y < image.height(); y++) {
            for (int x = 0; x < image.width(); x++) {
                if (qAlpha(image.pixel(x, y)) != 0) {
                    return false;
                }
            }
        }
        return true;
    }

private slots:
    void initTestCase() { QVERIFY(m_Italian.load(":/languages/qml_it.qm")); }

    void overlayGlyphs_data()
    {
        QTest::addColumn<int>("overlay");
        QTest::addColumn<QString>("letters");

        // And every accented letter that Italian has
        QTest::newRow("status") << int(Overlay::OverlayStatusUpdate) << translatedTexts(Overlay::OverlayStatusUpdate).join("") + accented();
        QTest::newRow("notices") << int(Overlay::OverlayServerCommands) << translatedTexts(Overlay::OverlayServerCommands).join("") + accented();

        // The code of the statistics has no other texts in it. They stay English.
        const QString code = source("streaming/video/ffmpeg.cpp");
        const int start = code.indexOf("void FFmpegVideoDecoder::stringifyVideoStats(");
        QVERIFY(start > 0);
        const QString statistics = all("\"[^\"]*\"", code.mid(start, code.indexOf("\n}", start) - start)).join("");
        QVERIFY(statistics.contains("Incoming frame rate"));
        QTest::newRow("statistics") << int(Overlay::OverlayDebug) << statistics + "0123456789";
    }

    void overlayGlyphs()
    {
        QFETCH(int, overlay);
        QFETCH(QString, letters);
        const Overlay::OverlayType type = Overlay::OverlayType(overlay);
        Overlay::OverlayManager manager;
        Renderer renderer;
        manager.setOverlayRenderer(&renderer);
        manager.setOverlayState(type, true);

        // What is drawn for a letter that the font doesn't have
        const QImage missing = drawn(manager, type, QChar(0xE000));
        QVERIFY(!missing.isNull());
        QString wrong;
        for (const QChar letter : letters) {
            if (letter.isSpace() || wrong.contains(letter)) {
                continue;
            }
            const QImage picture = drawn(manager, type, letter);
            if (picture == missing || isEmpty(picture)) {
                wrong += letter;
            }
        }
        QVERIFY2(wrong.isEmpty(), ("Not in the font: " + wrong.toUtf8()).constData());
        // An accent is seen
        for (const QChar letter : accented()) {
            if (letters.contains(letter)) {
                QVERIFY(drawn(manager, type, letter) != drawn(manager, type, QString(letter.decomposition().at(0))));
            }
        }
    }

    // Between its own line breaks, no text is broken into more lines
    void linesFit()
    {
        for (const Overlay::OverlayType type : {Overlay::OverlayStatusUpdate, Overlay::OverlayServerCommands}) {
            const QStringList texts = translatedTexts(type);
            QVERIFY(!QTest::currentTestFailed());
            QVERIFY(texts.size() >= (type == Overlay::OverlayStatusUpdate ? 6 : 30));
            Overlay::OverlayManager manager;
            Renderer renderer;
            manager.setOverlayRenderer(&renderer);
            manager.setOverlayState(type, true);
            const int height = drawn(manager, type, "A").height();
            QVERIFY(height > 0);
            QVERIFY(drawn(manager, type, QString("word ").repeated(40)).height() > height);
            for (const QString& text : texts) {
                QVERIFY(!text.isEmpty());
                const QStringList lines = text.split('\n');
                for (const QString& line : lines) {
                    QVERIFY2(drawn(manager, type, line).height() == height, qPrintable(line));
                }
            }
        }
    }

    // One that is too long ends with a whole letter
    void longTextIsCut()
    {
        Overlay::OverlayManager manager;
        const int room = manager.getOverlayMaxTextLength() - 1;
        const auto kept = [&](const QByteArray& text) {
            manager.updateOverlayText(Overlay::OverlayServerCommands, text.constData());
            return QByteArray(manager.getOverlayText(Overlay::OverlayServerCommands));
        };
        QCOMPARE(kept("short"), QByteArray("short"));
        for (const char* letter : {"a", "\u00e8", "\u20ac", "\U0001F43E"}) {
            const int size = int(qstrlen(letter));
            for (int before = 0; before < size; before++) {
                const QByteArray start(before, 'x');
                const int whole = (room - before) / size;
                QCOMPARE(kept(start + QByteArray(letter).repeated(room)), start + QByteArray(letter).repeated(whole));
                // One that just fits is not cut
                const QByteArray fits = start + QByteArray(letter).repeated(whole);
                QCOMPARE(kept(fits), fits);
            }
        }
    }

    void positions()
    {
        const auto at = [](Overlay::OverlayType type, int width, int height) {
            const SDL_Point point = Overlay::OverlayManager::getOverlayPosition(type, width, height, 1280, 720);
            return QPoint(point.x, point.y);
        };
        QCOMPARE(at(Overlay::OverlayDebug, 400, 100), QPoint(0, 0));
        QCOMPARE(at(Overlay::OverlayStatusUpdate, 400, 100), QPoint(0, 620));
        QCOMPARE(at(Overlay::OverlayServerCommands, 400, 100), QPoint(440, 310));
        // Larger than the display: its start is seen
        QCOMPARE(at(Overlay::OverlayStatusUpdate, 1400, 800), QPoint(0, 0));
        QCOMPARE(at(Overlay::OverlayServerCommands, 1400, 800), QPoint(0, 0));
    }

    // A renderer that places the texts itself has a place for the notices too
    void everyRendererPlacesNotices()
    {
        const QDir renderers(QFINDTESTDATA("../../app/streaming/video/ffmpeg-renderers"));
        int found = 0;
        for (const QString& name : renderers.entryList({"*.cpp", "*.mm"})) {
            const QString code = source("streaming/video/ffmpeg-renderers/" + name);
            const bool shared = code.contains("getOverlayPosition(");
            const bool own = code.contains("Overlay::OverlayStatusUpdate");
            if (shared || own) {
                found++;
                QVERIFY2(shared || code.contains("Overlay::OverlayServerCommands"), qPrintable(name));
            }
        }
        QVERIFY2(found >= 9, qPrintable(QString::number(found)));
    }

    void coloursOfTheTheme_data()
    {
        QTest::addColumn<int>("overlay");
        QTest::addColumn<QString>("name");
        QTest::newRow("statistics") << int(Overlay::OverlayDebug) << "text";
        QTest::newRow("status") << int(Overlay::OverlayStatusUpdate) << "danger";
        QTest::newRow("notices") << int(Overlay::OverlayServerCommands) << "accent";
    }

    void coloursOfTheTheme()
    {
        QFETCH(int, overlay);
        QFETCH(QString, name);
        const QStringList colours = all("color " + name + ": \"(#[0-9A-F]{6})\"", source("gui/kit/Theme.qml"));
        QCOMPARE(colours.size(), 1);
        Overlay::OverlayManager manager;
        const SDL_Color colour = manager.getOverlayColor(Overlay::OverlayType(overlay));
        QCOMPARE(QColor(colour.r, colour.g, colour.b, colour.a).name().toUpper(), colours[0]);
    }
};

QTEST_GUILESS_MAIN(TestOverlay)
#include "tst_overlay.moc"
