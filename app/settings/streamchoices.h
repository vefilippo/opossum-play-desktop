#pragma once

#include <QCoreApplication>
#include <QList>
#include <QSize>
#include <QVariantList>

// The entries of the resolution and frame rate choices in Settings
struct StreamChoices
{
    struct Screen
    {
        QSize native;
        QSize safeArea;    // differs from native when part of the screen is unusable (a notch)
        int refreshRate;
    };

    // Each entry: {"label": QString, "value": QString, "width": int, "height": int};
    // value is "WxH" or "custom". The custom entry holds the saved size when no other
    // entry has it, and 0x0 otherwise. An empty decoderMax means no limit.
    static QVariantList resolutions(const QList<Screen>& screens, QSize decoderMax, QSize saved);

    // Each entry: {"label": QString, "value": QString, "fps": int}; value is the number
    // or "custom". The custom entry holds the saved rate when no other entry has it
    // or it is fractional, and 0 otherwise.
    static QVariantList frameRates(const QList<Screen>& screens, int savedFps, bool fractional, double customHz);

    // Gives the labels their translation context. Keep it last: it ends in a private section.
    Q_DECLARE_TR_FUNCTIONS(StreamChoices)
};
