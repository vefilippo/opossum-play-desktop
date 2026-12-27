#include "trialfonts.h"

#include <QFontDatabase>

bool loadTrialFonts()
{
    static const bool loaded = [] {
        bool all = true;
        for (const char* file : {"Figtree-Regular", "Figtree-Medium", "Figtree-Bold",
                                 "BricolageGrotesque-SemiBold", "BricolageGrotesque-ExtraBold"}) {
            const QString path = QString(":/trial/fonts/%1.ttf").arg(file);
            all &= QFontDatabase::addApplicationFont(path) != -1;
        }
        return all;
    }();
    return loaded;
}
