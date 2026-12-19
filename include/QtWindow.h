#pragma once

#include <QSize>
#include <QSizeF>
#include <QRectF>
#include <QString>
#include <QWindow>
#include <QExposeEvent>
#include <QResizeEvent>
#include <QMouseEvent>
#include <QWheelEvent>
#include <QKeyEvent>
#include <QEnterEvent>

class QInputMethodEvent;

class QtWindow final : public QWindow {
    Q_OBJECT
public:
    explicit QtWindow(QWindow* parent = nullptr);

    /// Flutter view id this native window is bound to (-1 until attached).
    qint64 viewId() const { return m_viewId; }
    void setViewId(qint64 viewId) { m_viewId = viewId; }

    /// Client area size in physical pixels (matches the OpenGL framebuffer).
    QSize physicalPixelSize() const;

    /// Input-method state answered to Qt's QInputMethodQueryEvent, so the
    /// platform IME (e.g. Chinese/Japanese/Korean input) can attach, show the
    /// candidate window near the caret and read the surrounding text.
    void setInputMethodState(bool enabled, const QRectF& cursorRect,
                             const QString& surroundingText, int cursorPosition,
                             int anchorPosition, Qt::InputMethodHints hints);

signals:
    void metricsChanged();
    void windowClosing();
    /// Emitted on the GUI thread when the platform should hand due vsync
    /// ticks to the engine right away. While Windows runs its modal move/size
    /// loop, Qt's queued events and timers are stalled, so the native window
    /// proc pumps this itself (WM_TIMER / mouse messages) to keep Flutter
    /// rendering live during an interactive resize.
    void vsyncPumpRequested();

    /// Emitted with the current winId when the native window is shown or
    /// recreated (0 when it is being destroyed), so the scheduler can post
    /// wakeup messages to it.
    void nativeHandleChanged(quintptr handle);
    /// Emitted when Windows enters/exits its modal size/move loop.
    void nativeInteractiveResize(bool active);

    // phase uses FlutterPointerPhase values: kUp=1, kDown=2, kMove=3,
    // kAdd=4, kRemove=5, kHover=6. buttons uses the mouse button bitmask.
    void pointerEvent(double x, double y, int phase, int buttons,
                      double scrollX, double scrollY);

    // Raw keyboard / input-method events forwarded to the input plugin.
    void keyPressed(QKeyEvent* event);
    void keyReleased(QKeyEvent* event);
    void imeEvent(QInputMethodEvent* event);

protected:
    bool event(QEvent* event) override;
    bool nativeEvent(const QByteArray& eventType, void* message, qintptr* result) override;
    void exposeEvent(QExposeEvent* event) override;
    void resizeEvent(QResizeEvent* event) override;
    void mouseMoveEvent(QMouseEvent* event) override;
    void mousePressEvent(QMouseEvent* event) override;
    void mouseReleaseEvent(QMouseEvent* event) override;
    void wheelEvent(QWheelEvent* event) override;
    void keyPressEvent(QKeyEvent* event) override;
    void keyReleaseEvent(QKeyEvent* event) override;

private:
    /// Emits a synthetic pointer-up if Flutter still believes a mouse button
    /// is held (used when the OS takes over or drops the real release).
    void flushPointerRelease(const char* reason);

    QPointF m_lastMousePosition;
    /// True between a press forwarded to Flutter and its matching release.
    bool m_pointerDown = false;
    qint64 m_viewId = -1;
#ifdef Q_OS_WIN
    bool m_inSizeMove = false;
#endif

    // State for QInputMethodQueryEvent (Qt::Im* queries).
    bool m_imeEnabled = false;
    QRectF m_imeCursorRect;
    QString m_imeSurroundingText;
    int m_imeCursorPosition = 0;
    int m_imeAnchorPosition = 0;
    Qt::InputMethodHints m_imeHints = Qt::ImhNone;
};
