#pragma once

#include <QDir>
#include <QQmlComponent>
#include <QQmlContext>
#include <QQmlEngine>
#include <QQuickItem>
#include <QQuickView>
#include <QtTest>

#include <functional>

#include "nothingcut.h"
#include "quietwindow.h"
#include "streaming/menu/streammenustate.h"

// A window with the stream menu in it, at the bottom centre as over a stream, 24 px from each edge.
// "menuState" is a real StreamMenuState, filled as below before the menu is made.
class MenuStage
{
public:
    explicit MenuStage(QSize size = {1280, 720})
        : m_Component(&m_Engine)
    {
        state.setNames("Star Courier", "Living-room PC");
        state.setTiles(StreamMenuState::MicOn, false, true, false);
        state.setClipboard(StreamMenuState::ClipAllowed, StreamMenuState::ClipAllowed);
        state.setCommands({"Restart the PC", "Night mode"});
        m_Engine.rootContext()->setContextProperty("menuState", &state);
        // A game behind it, for the pictures
        const QByteArray qml = "import QtQuick 2.15\n"
                               "import \"qrc:/gui/streammenu\"\n"
                               "Rectangle {\n"
                               "    color: \"#15302B\"\n"
                               "    width: " + QByteArray::number(size.width()) + "; height: " + QByteArray::number(size.height()) + "\n"
                               "    Rectangle { x: parent.width / 5; y: parent.height / 8; width: 90; height: 90; radius: 45; color: \"#E9C46A\" }\n"
                               "    StreamMenu {\n"
                               "        objectName: \"menu\"\n"
                               "        availableWidth: parent.width - 48\n"
                               "        availableHeight: parent.height - 48\n"
                               "        anchors.horizontalCenter: parent.horizontalCenter\n"
                               "        anchors.bottom: parent.bottom\n"
                               "        anchors.bottomMargin: 24\n"
                               "    }\n"
                               "}\n";
        m_Component.setData(qml, QUrl("qrc:/stage.qml"));
        QObject* root = m_Component.isReady() ? m_Component.create() : nullptr;
        if (!root) {
            return;
        }
        QQuickView* view = new QQuickView(&m_Engine, nullptr);
        view->setContent(m_Component.url(), &m_Component, root);
        window = view;
        menu = root->findChild<QQuickItem*>("menu");
        if (menu && showQuietly(window)) {
            menu->forceActiveFocus();
            settle();
        }
    }

    ~MenuStage() { delete window; }

    bool ready() const { return menu && menu->hasActiveFocus(); }
    QString error() const { return m_Component.errorString(); }

    QImage settle()
    {
        QImage picture;
        for (int i = 0; i < 3; i++) {
            QCoreApplication::processEvents();
            picture = window->grabWindow();
        }
        return picture;
    }

    QQuickItem* find(const std::function<bool(QQuickItem*)>& matches, QQuickItem* root = nullptr) const
    {
        root = root ? root : window->contentItem();
        if (matches(root)) {
            return root;
        }
        const QList<QQuickItem*> children = root->childItems();
        for (QQuickItem* child : children) {
            if (QQuickItem* found = find(matches, child)) {
                return found;
            }
        }
        return nullptr;
    }

    QQuickItem* item(const QString& name) const
    {
        return find([&](QQuickItem* item) { return item->objectName() == name; });
    }

    // Seen: it and everything around it is visible
    bool shows(const QString& name) const
    {
        QQuickItem* found = item(name);
        return found && found->isVisible();
    }

    // A visible text with these words
    QQuickItem* text(const QString& words) const
    {
        return find([&](QQuickItem* item) {
            return item->isVisible() && item->inherits("QQuickText") && item->property("text").toString() == words;
        });
    }

    QString current() const { return menu->property("current").toString(); }
    void setCurrent(const QString& name) { menu->setProperty("current", name); }
    bool expanded() const { return menu->property("expanded").toBool(); }

    void press(Qt::Key key) { QTest::keyPress(window, key); }
    void release(Qt::Key key) { QTest::keyRelease(window, key); }
    void key(Qt::Key key) { QTest::keyClick(window, key); }

    // Moves there and chooses it with Return
    void choose(const QString& name)
    {
        setCurrent(name);
        key(Qt::Key_Return);
        settle();
    }

    void expand()
    {
        if (!expanded()) {
            choose("tile-more");
        }
    }

    void click(QQuickItem* item)
    {
        QTest::mouseClick(window, Qt::LeftButton, Qt::NoModifier, rect(item).center().toPoint());
    }

    void setActive(bool active)
    {
        QFocusEvent event(active ? QEvent::FocusIn : QEvent::FocusOut, Qt::ActiveWindowFocusReason);
        QCoreApplication::sendEvent(window, &event);
        settle();
    }

    bool hasRing(const QString& name) const
    {
        QQuickItem* control = item(name);
        QQuickItem* ring = control ? find([](QQuickItem* item) { return item->objectName() == "focusRing"; }, control) : nullptr;
        return ring && ring->isVisible();
    }

    static QRectF rect(const QQuickItem* item)
    {
        return item->mapRectToScene(QRectF(0, 0, item->width(), item->height()));
    }

    // Beside the builds, named after the run
    void savePicture(const QString& name)
    {
        const QString run = QString("qt%1-%2").arg(QT_VERSION_MAJOR)
                                .arg(qgetenv("QT_QUICK_BACKEND") == "software" ? "software" : "gpu");
        QDir folder(QCoreApplication::applicationDirPath() + "/../../pictures");
        QVERIFY(folder.mkpath("."));
        QVERIFY(settle().save(folder.filePath(QString("%1-%2.png").arg(run, name))));
    }

    StreamMenuState state;
    QQuickWindow* window = nullptr;
    QQuickItem* menu = nullptr;

private:
    QQmlEngine m_Engine;
    QQmlComponent m_Component;
};
