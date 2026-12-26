#pragma once

#include <QList>
#include <QObject>
#include <QString>

#include <embedder.h>

class QtWindow;

/// Creates the native Qt windows that host Flutter views and centralises
/// window operations (show, activate, close, geometry).
class QtWindowManager final : public QObject {
    Q_OBJECT
public:
    explicit QtWindowManager(QObject* parent = nullptr);
    ~QtWindowManager() override;

    QtWindowManager(const QtWindowManager&) = delete;
    QtWindowManager& operator=(const QtWindowManager&) = delete;

    /// Creates (but does not show) a window bound to |viewId|. When |frameless|
    /// is true the native title bar/border is removed (for custom title bars);
    /// the flag is applied before the window is shown so no recreation occurs.
    QtWindow* createWindow(FlutterViewId viewId, const QString& title,
                           int width, int height, bool frameless = false);
    void showWindow(QtWindow* window);
    /// Hides the window and schedules its deletion.
    void destroyWindow(QtWindow* window);
    /// Raises and focuses the window.
    void activateWindow(QtWindow* window);

    /// Native windows currently managed (in creation order).
    const QList<QtWindow*>& windows() const { return m_windows; }

    // Geometry helpers used by the window platform channel.
    bool resizeWindow(QtWindow* window, int width, int height);
    void setMinimumSize(QtWindow* window, int width, int height);
    /// Sets the maximum size; a non-positive dimension clears that bound using
    /// [kNoMaximumSize].
    void setMaximumSize(QtWindow* window, int width, int height);
    bool centerWindow(QtWindow* window);

    /// "No upper bound" sentinel for a window's maximum size, equal to Qt's
    /// QWIDGETSIZE_MAX. Inlined here because this host links QtGui only.
    static constexpr int kNoMaximumSize = 16777215;

signals:
    /// Emitted after |window| is created and registered with the manager.
    void windowCreated(QtWindow* window);

private:
    QList<QtWindow*> m_windows;
};
