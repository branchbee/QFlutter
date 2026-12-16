#pragma once

#include <QSize>
#include <QWindow>
#include <QExposeEvent>
#include <QResizeEvent>
#include <QMouseEvent>
#include <QWheelEvent>
#include <QKeyEvent>
#include <QEnterEvent>

class QtWindow final : public QWindow {
    Q_OBJECT
public:
    explicit QtWindow(QWindow* parent = nullptr);

    /// Flutter view id this native window is bound to (-1 until attached).
    qint64 viewId() const { return m_viewId; }
    void setViewId(qint64 viewId) { m_viewId = viewId; }

    /// Client area size in physical pixels (matches the OpenGL framebuffer).
    QSize physicalPixelSize() const;

signals:
    void metricsChanged();
    void windowClosing();

    // phase uses FlutterPointerPhase values: kUp=1, kDown=2, kMove=3,
    // kAdd=4, kRemove=5, kHover=6. buttons uses the mouse button bitmask.
    void pointerEvent(double x, double y, int phase, int buttons,
                      double scrollX, double scrollY);

    void keyInput(int type, unsigned int key, unsigned long long timestamp);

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
    QPointF m_lastMousePosition;
    qint64 m_viewId = -1;
};
