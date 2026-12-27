#include "appfonts.h"

#include <QFontDatabase>
#include <QString>

bool loadAppFonts()
{
    bool all = true;
    for (const char* file : {"Figtree-Regular", "Figtree-Medium", "Figtree-Bold",
                             "BricolageGrotesque-SemiBold", "BricolageGrotesque-ExtraBold"}) {
        const QString path = QString(":/gui/kit/fonts/%1.ttf").arg(file);
        all &= QFontDatabase::addApplicationFont(path) != -1;
    }
    return all;
}
