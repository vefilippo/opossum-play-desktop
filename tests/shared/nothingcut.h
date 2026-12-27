#pragma once

#include <QQuickItem>
#include <QtTest>

// Every text gets the room it needs: no line is left out, shortened or wider than its place, and
// neither texts nor controls reach out of what clips them, except where that scrolls
inline void verifyNothingCut(QQuickItem* root)
{
    if ((root->inherits("QQuickText") || root->inherits("QQuickTextEdit")) && root->isVisible()) {
        const QByteArray text = root->property("text").toString().toUtf8();
        QVERIFY2(!root->property("truncated").toBool(), text);
        QVERIFY2(root->property("contentWidth").toReal() <= root->width() + 1, text);
        QVERIFY2(root->property("contentHeight").toReal() <= root->height() + 1, text);
    }
    if (root->isVisible() && (root->inherits("QQuickText") || root->activeFocusOnTab())) {
        for (QQuickItem* frame = root->parentItem(); frame; frame = frame->parentItem()) {
            if (!frame->clip()) {
                continue;
            }
            QQuickItem* content = frame->property("contentItem").value<QQuickItem*>();
            QRectF room(0, 0, frame->width(), frame->height());
            if (content) {
                room.moveTop(frame->property("originY").toReal());
                room.setHeight(qMax(frame->height(), frame->property("contentHeight").toReal()));
            }
            const QRectF place = root->mapRectToItem(content ? content : frame, QRectF(0, 0, root->width(), root->height()));
            QVERIFY2(room.adjusted(-1, -1, 1, 1).contains(place), qPrintable(root->property("text").toString()
                     + " " + root->metaObject()->className()));
        }
    }
    const QList<QQuickItem*> children = root->childItems();
    for (QQuickItem* child : children) {
        verifyNothingCut(child);
        if (QTest::currentTestFailed()) {
            return;
        }
    }
}

struct SeenItem { QQuickItem* item; QRectF place; };

// The texts and controls below this item, as far as they can be seen
inline void collectSeen(QList<SeenItem>& seen, QQuickItem* root, QRectF room)
{
    if (!root->isVisible()) {
        return;
    }
    const QRectF whole = root->mapRectToScene(QRectF(0, 0, root->width(), root->height()));
    if (root->clip()) {
        room &= whole;
    }
    if (root->activeFocusOnTab() || (root->inherits("QQuickText") && !root->property("text").toString().isEmpty())) {
        // Less than a pixel is rounding
        const QRectF place = (whole & room).adjusted(0.5, 0.5, -0.5, -0.5);
        if (place.isValid()) {
            seen += {root, place};
        }
    }
    const QList<QQuickItem*> children = root->childItems();
    for (QQuickItem* child : children) {
        collectSeen(seen, child, room);
    }
}

// No text or control of a page or dialog lies over another one, unless it is inside that one. "under":
// the names of controls that others may lie on. "fewest": so many must be there to be compared.
inline void verifyApart(QQuickItem* root, int fewest, const QStringList& under = {})
{
    QList<SeenItem> seen;
    collectSeen(seen, root, root->mapRectToScene(QRectF(0, 0, root->width(), root->height())));
    QVERIFY2(seen.size() >= fewest, QByteArray::number(int(seen.size())));
    const auto name = [](QQuickItem* item) { return item->objectName() + " \"" + item->property("text").toString() + "\""; };
    const auto mayLieUnder = [&](QQuickItem* item) { return under.contains(item->objectName()); };
    for (int i = 0; i < seen.size(); i++) {
        for (int j = i + 1; j < seen.size(); j++) {
            if (!seen[i].item->isAncestorOf(seen[j].item) && !mayLieUnder(seen[i].item) && !mayLieUnder(seen[j].item)) {
                QVERIFY2(!seen[i].place.intersects(seen[j].place),
                         qPrintable(name(seen[i].item) + " and " + name(seen[j].item)));
            }
        }
    }
}
