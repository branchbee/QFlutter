#pragma once

#include <QList>
#include <QString>

#include <embedder.h>

class QtWindow;

/// Creates the native Qt windows that host Flutter views and centralises
/// window operations (show, activate, close, geometry).
class QtWindowManager final {
public:
    QtWindowManager() = default;
    ~QtWindowManager();

    QtWindowManager(const QtWindowManager&) = delete;
    QtWindowManager& operator=(const QtWindowManager&) = delete;

    /// Creates (but does not show) a window bound to |viewId|.
    QtWindow* createWindow(FlutterViewId viewId, const QString& title,
                           int width, int height);
    void showWindow(QtWindow* window);
    /// Hides the window and schedules its deletion.
    void destroyWindow(QtWindow* window);
    /// Raises and focuses the window.
    void activateWindow(QtWindow* window);

    // Geometry helpers used by the window platform channel.
    bool resizeWindow(QtWindow* window, int width, int height);
    void setMinimumSize(QtWindow* window, int width, int height);
    bool centerWindow(QtWindow* window);

private:
    QList<QtWindow*> m_windows;
};
