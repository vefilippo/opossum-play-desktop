#include "trialfonts.h"

#include <QDebug>
#include <QFontDatabase>
#include <QFontInfo>

bool loadTrialFonts()
{
    static const bool loaded = [] {
        bool all = true;
        for (const char* file : {"Figtree-Regular", "Figtree-Medium", "Figtree-Bold",
                                 "BricolageGrotesque-SemiBold", "BricolageGrotesque-ExtraBold"}) {
            const QString path = QString(":/trial/fonts/%1.ttf").arg(file);
            all &= QFontDatabase::addApplicationFont(path) != -1;
        }

        // What Qt really draws with, which need not be what the menu asks for
        const struct {
            const char* family;
            int cssWeight;
            QFont::Weight weight;
        } asked[] = {{"Figtree", 400, QFont::Normal}, {"Figtree", 500, QFont::Medium}, {"Figtree", 700, QFont::Bold},
                     {"Bricolage Grotesque", 600, QFont::DemiBold}, {"Bricolage Grotesque", 800, QFont::ExtraBold}};
        for (const auto& wanted : asked) {
            QFont font(wanted.family);
            font.setWeight(wanted.weight);
            const QFontInfo info(font);
            qInfo("OP-TRIAL font %s %d -> %s weight %d", wanted.family, wanted.cssWeight,
                  qPrintable(info.family()), int(info.weight()));
        }
        return all;
    }();
    return loaded;
}
