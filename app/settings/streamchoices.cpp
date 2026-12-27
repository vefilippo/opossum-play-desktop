#include "streamchoices.h"

#include <QLocale>
#include <QMap>
#include <QVariantMap>

#include <algorithm>

namespace {

struct Resolution
{
    QSize size;
    QString label;
};

int pixels(const QSize& size)
{
    return size.width() * size.height();
}

int indexOf(const QList<Resolution>& list, const QSize& size)
{
    for (int i = 0; i < list.size(); i++) {
        if (list[i].size == size) {
            return i;
        }
    }
    return -1;
}

// Keeps the list ordered by pixel count
void insertBySize(QList<Resolution>& list, const QSize& size, const QString& label)
{
    auto after = std::find_if(list.begin(), list.end(), [&](const Resolution& entry) {
        return pixels(entry.size) > pixels(size);
    });
    list.insert(after, { size, label });
}

QVariantMap resolutionEntry(const QString& label, const QString& value, const QSize& size)
{
    return { { "label", label }, { "value", value }, { "width", size.width() }, { "height", size.height() } };
}

QVariantMap frameRateEntry(const QString& label, const QString& value, int fps)
{
    return { { "label", label }, { "value", value }, { "fps", fps } };
}

}

QVariantList StreamChoices::resolutions(const QList<Screen>& screens, QSize decoderMax, QSize saved)
{
    const QList<Resolution> presets = {
        { QSize(1280, 720), tr("720p") },
        { QSize(1920, 1080), tr("1080p") },
        { QSize(2560, 1440), tr("1440p") },
        { QSize(3840, 2160), tr("4K") },
    };
    QList<Resolution> list = presets;

    // Native sizes first, so that a size which is one screen's native resolution
    // and another's safe area is named as native
    for (const Screen& screen : screens) {
        if (screen.native.isEmpty()) {
            continue;
        }

        int preset = indexOf(presets, screen.native);
        if (preset >= 0) {
            list[indexOf(list, screen.native)].label = tr("%1 (native)").arg(presets[preset].label);
        }
        else if (indexOf(list, screen.native) < 0) {
            insertBySize(list, screen.native,
                         tr("Native (%1x%2)").arg(screen.native.width()).arg(screen.native.height()));
        }
    }
    for (const Screen& screen : screens) {
        if (!screen.safeArea.isEmpty() && screen.safeArea != screen.native && indexOf(list, screen.safeArea) < 0) {
            insertBySize(list, screen.safeArea,
                         tr("Below the notch (%1x%2)").arg(screen.safeArea.width()).arg(screen.safeArea.height()));
        }
    }

    QVariantList result;
    bool savedListed = false;
    for (const Resolution& entry : list) {
        if (!decoderMax.isEmpty() && pixels(entry.size) > pixels(decoderMax)) {
            continue;
        }

        savedListed = savedListed || entry.size == saved;
        result.append(resolutionEntry(entry.label,
                                      QString("%1x%2").arg(entry.size.width()).arg(entry.size.height()),
                                      entry.size));
    }

    if (savedListed) {
        result.append(resolutionEntry(tr("Custom", "resolution"), "custom", QSize(0, 0)));
    }
    else {
        result.append(resolutionEntry(tr("Custom (%1x%2)").arg(saved.width()).arg(saved.height()),
                                      "custom", saved));
    }
    return result;
}

QVariantList StreamChoices::frameRates(const QList<Screen>& screens, int savedFps, bool fractional, double customHz)
{
    // Ordered by rate
    QMap<int, QString> rates = { { 30, "30" }, { 60, "60" } };
    for (const Screen& screen : screens) {
        if (screen.refreshRate > 0 && !rates.contains(screen.refreshRate)) {
            rates.insert(screen.refreshRate, tr("Screen's (%1)").arg(screen.refreshRate));
        }
    }

    QVariantList result;
    for (auto rate = rates.constBegin(); rate != rates.constEnd(); ++rate) {
        result.append(frameRateEntry(rate.value(), QString::number(rate.key()), rate.key()));
    }

    if (!fractional && rates.contains(savedFps)) {
        result.append(frameRateEntry(tr("Custom", "frames per second"), "custom", 0));
    }
    else {
        // 59,94 where the language writes it so
        const QString saved = fractional ? QString::number(customHz).replace('.', QLocale().decimalPoint())
                                         : QString::number(savedFps);
        result.append(frameRateEntry(tr("Custom (%1)").arg(saved), "custom", savedFps));
    }
    return result;
}
