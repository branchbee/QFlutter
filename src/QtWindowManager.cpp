#include "QtWindowManager.h"
#include "QtWindow.h"
#include "log/log.h"

#include <QGuiApplication>
#include <QScreen>

using namespace QFlutterLog;

QtWindowManager::QtWindowManager(QObject* parent) : QObject(parent) {}

QtWindowManager::~QtWindowManager() {
    const QList<QtWindow*> windows = m_windows;
    m_windows.clear();
    for (QtWindow* window : windows) {
        delete window;
    }
}

QtWindow* QtWindowManager::createWindow(FlutterViewId viewId, const QString& title,
                                        int width, int height, bool frameless) {
    auto* window = new QtWindow();
    window->setViewId(viewId);
    if (!title.isEmpty()) window->setTitle(title);
    if (width > 0 && height > 0) window->resize(width, height);
    if (frameless) window->setFlags(Qt::Window | Qt::FramelessWindowHint);

    m_windows.append(window);
    QObject::connect(window, &QObject::destroyed, [this, window] {
        m_windows.removeAll(window);
    });
    emit windowCreated(window);
    return window;
}

void QtWindowManager::showWindow(QtWindow* window) {
    if (!window) return;
    window->show();
}

void QtWindowManager::destroyWindow(QtWindow* window) {
    if (!window) return;
    m_windows.removeAll(window);
    window->hide();
    window->deleteLater();
}

void QtWindowManager::activateWindow(QtWindow* window) {
    if (!window) return;
    window->raise();
    window->requestActivate();
}

bool QtWindowManager::resizeWindow(QtWindow* window, int width, int height) {
    if (!window) return false;
    window->resize(width, height);
    return true;
}

void QtWindowManager::setMinimumSize(QtWindow* window, int width, int height) {
    if (!window) return;
    window->setMinimumSize(QSize(width, height));
}

void QtWindowManager::setMaximumSize(QtWindow* window, int width, int height) {
    if (!window) return;
    // A non-positive dimension means "no upper bound".
    window->setMaximumSize(QSize(width > 0 ? width : kNoMaximumSize,
                                 height > 0 ? height : kNoMaximumSize));
}

bool QtWindowManager::centerWindow(QtWindow* window) {
    if (!window) return false;
    QScreen* screen = window->screen();
    if (!screen) screen = QGuiApplication::primaryScreen();
    if (!screen) return false;
    const QRect area = screen->availableGeometry();
    const QPoint topLeft(area.center().x() - window->width() / 2,
                         area.center().y() - window->height() / 2);
    window->setPosition(topLeft);
    return true;
}
