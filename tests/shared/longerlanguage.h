#pragma once

#include <QTranslator>
#include <QtMath>

// A language whose texts are 30 % longer than the English ones
class Longer : public QTranslator
{
public:
    bool isEmpty() const override { return false; }
    QString translate(const char*, const char* text, const char*, int) const override
    {
        const QString english = QString::fromUtf8(text);
        return english + QString("entia multiplicanda sunt praeter necessitatem ").repeated(3).left(qCeil(0.3 * english.size())).trimmed();
    }
};
