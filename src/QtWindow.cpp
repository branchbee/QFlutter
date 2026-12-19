#include "QtWindow.h"
#include "FlutterVsyncScheduler.h"
#include "log/log.h"
#include <QSurfaceFormat>
#include <QScreen>
#include <QCursor>
#include <QEvent>
#include <QInputMethodEvent>
#include <QtMath>
#ifdef Q_OS_WIN
#include <qt_windows.h>
#endif

using namespace QFlutterLog;

namespace {

// Mirrors FlutterPointerPhase in embedder.h.
constexpr int kPointerUp = 1;
constexpr int kPointerDown = 2;
constexpr int kPointerMove = 3;
constexpr int kPointerAdd = 4;
constexpr int kPointerRemove = 5;
constexpr int kPointerHover = 6;

// Flutter's desktop scroll convention: one wheel notch scrolls ~53 logical pixels.
constexpr double kScrollPixelsPerNotch = 53.0;

#ifdef Q_OS_WIN
// Win32 timer that pumps pending vsync ticks on the GUI thread while Windows
// runs its modal move/size loop. WM_TIMER is dispatched by that native loop
// directly, whereas Qt's queued events and timers do not run until it exits.
constexpr UINT_PTR kSizeMovePumpTimerId = 0x5146;
constexpr UINT kSizeMovePumpIntervalMs = 8;
#endif

}  // namespace

QtWindow::QtWindow(QWindow* parent) : QWindow(parent) {
    setSurfaceType(QSurface::OpenGLSurface);
    QSurfaceFormat fmt;
    fmt.setRenderableType(QSurfaceFormat::OpenGL);
    fmt.setVersion(3, 2);
    fmt.setProfile(QSurfaceFormat::CoreProfile);
    fmt.setDepthBufferSize(0);
    fmt.setStencilBufferSize(8);
    fmt.setSamples(0);
    setFormat(fmt);
    setTitle(QStringLiteral("QFlutter 0.1"));
    resize(1100, 720);
    setFlags(Qt::Window);

    connect(this, &QWindow::screenChanged, this, [this](QScreen* screen) {
        if (screen) {
            connect(screen, &QScreen::logicalDotsPerInchChanged, this,
                    &QtWindow::metricsChanged, Qt::UniqueConnection);
            connect(screen, &QScreen::geometryChanged, this,
                    &QtWindow::metricsChanged, Qt::UniqueConnection);
        }
        emit metricsChanged();
    });
    logD(kWindow) << "created native window (OpenGL 3.2 core)" << title();
}

QSize QtWindow::physicalPixelSize() const {
#ifdef Q_OS_WIN
    if (HWND hwnd = reinterpret_cast<HWND>(winId())) {
        RECT rc{};
        if (::GetClientRect(hwnd, &rc)) {
            const int w = rc.right - rc.left;
            const int h = rc.bottom - rc.top;
            if (w > 0 && h > 0) return QSize(w, h);
        }
    }
#endif
    const qreal dpr = devicePixelRatio();
    return QSize(qRound(width() * dpr), qRound(height() * dpr));
}

bool QtWindow::nativeEvent(const QByteArray& eventType, void* message, qintptr* result) {
#ifdef Q_OS_WIN
    if (eventType == "windows_generic_MSG" || eventType == "windows_dispatcher_MSG") {
        auto* msg = static_cast<MSG*>(message);
        if (msg) {
            switch (msg->message) {
            case WM_CLOSE:
                // Shut the engine down while the native window still exists.
                logD(kWindow) << "WM_CLOSE received for window" << title();
                if (m_inSizeMove) {
                    m_inSizeMove = false;
                    if (msg->hwnd) ::KillTimer(msg->hwnd, kSizeMovePumpTimerId);
                    emit nativeInteractiveResize(false);
                }
                emit windowClosing();
                break;
            case kFlutterVsyncWakeMessage:
                // Posted by the vsync scheduler: deliver due ticks now on the
                // GUI thread (works inside the native modal resize loop).
                emit vsyncPumpRequested();
                if (result) *result = 0;
                return true;
            case WM_ENTERSIZEMOVE:
                m_inSizeMove = true;
                emit nativeInteractiveResize(true);
                if (msg->hwnd) {
                    ::SetTimer(msg->hwnd, kSizeMovePumpTimerId,
                               kSizeMovePumpIntervalMs, nullptr);
                }
                emit vsyncPumpRequested();
                break;
            case WM_EXITSIZEMOVE:
                if (m_inSizeMove) {
                    m_inSizeMove = false;
                    if (msg->hwnd) ::KillTimer(msg->hwnd, kSizeMovePumpTimerId);
                    emit nativeInteractiveResize(false);
                    // Flush whatever became ready for the final size.
                    emit vsyncPumpRequested();
                }
                // The native modal move/size loop consumes the mouse-up, and a
                // focus change (window sent to the background mid-drag) or
                // WM_CANCELMODE can end it without Qt ever seeing a release.
                // Hand Flutter the pointer-up it is waiting for; without it a
                // drag gesture stays stuck and the title bar stops responding.
                flushPointerRelease("move/size loop ended");
                break;
            case WM_CANCELMODE:
                flushPointerRelease("cancel mode");
                break;
            case WM_CAPTURECHANGED:
                // A click on the title bar / resize border starts an OS move or
                // size loop. When the user clicks without dragging, Windows
                // consumes the mouse-up and ends the loop without ever sending
                // WM_EXITSIZEMOVE or a Qt mouse release. Capture is released
                // as the loop ends and the button is already up by then, so
                // this is the reliable place to hand Flutter its pointer-up.
                if (m_pointerDown &&
                    (::GetAsyncKeyState(VK_LBUTTON) & 0x8000) == 0) {
                    flushPointerRelease("capture lost");
                }
                break;
            case WM_ACTIVATE:
                if (LOWORD(msg->wParam) == WA_INACTIVE) {
                    flushPointerRelease("deactivated");
                }
                break;
            case WM_TIMER:
                if (m_inSizeMove && msg->wParam == kSizeMovePumpTimerId) {
                    emit vsyncPumpRequested();
                    if (result) *result = 0;
                    return true;
                }
                break;
            case WM_SIZE:
            case WM_MOUSEMOVE:
                if (m_inSizeMove) emit vsyncPumpRequested();
                break;
            default:
                break;
            }
        }
    }
#endif
    return QWindow::nativeEvent(eventType, message, result);
}

void QtWindow::exposeEvent(QExposeEvent* e) {
    QWindow::exposeEvent(e);
    emit metricsChanged();
}

void QtWindow::resizeEvent(QResizeEvent* e) {
    QWindow::resizeEvent(e);
    emit metricsChanged();
}

void QtWindow::setInputMethodState(bool enabled, const QRectF& cursorRect,
                                   const QString& surroundingText, int cursorPosition,
                                   int anchorPosition, Qt::InputMethodHints hints) {
    m_imeEnabled = enabled;
    m_imeCursorRect = cursorRect;
    m_imeSurroundingText = surroundingText;
    m_imeCursorPosition = cursorPosition;
    m_imeAnchorPosition = anchorPosition;
    m_imeHints = hints;
}

bool QtWindow::event(QEvent* e) {
    if (e->type() == QEvent::InputMethod) {
        // QWindow has no virtual inputMethodEvent(); QInputMethodEvent is
        // delivered through event() (as QQuickWindow does).
        auto* ime = static_cast<QInputMethodEvent*>(e);
        emit imeEvent(ime);
        e->accept();
        return true;
    }
    if (e->type() == QEvent::InputMethodQuery) {
        // Qt's platform input context (QWindowsInputContext) queries the focus
        // object for Qt::ImEnabled / caret rect / surrounding text.
        auto* query = static_cast<QInputMethodQueryEvent*>(e);
        const Qt::InputMethodQueries queries = query->queries();
        if (queries & Qt::ImEnabled) {
            query->setValue(Qt::ImEnabled, m_imeEnabled);
        }
        if (queries & Qt::ImCursorRectangle) {
            query->setValue(Qt::ImCursorRectangle, m_imeCursorRect);
        }
        if (queries & Qt::ImSurroundingText) {
            query->setValue(Qt::ImSurroundingText, m_imeSurroundingText);
        }
        if (queries & Qt::ImCursorPosition) {
            query->setValue(Qt::ImCursorPosition, m_imeCursorPosition);
        }
        if (queries & Qt::ImAnchorPosition) {
            query->setValue(Qt::ImAnchorPosition, m_imeAnchorPosition);
        }
        if (queries & Qt::ImHints) {
            query->setValue(Qt::ImHints, static_cast<int>(m_imeHints));
        }
        if (queries & Qt::ImTextBeforeCursor) {
            const int cursor = qBound(0, m_imeCursorPosition, m_imeSurroundingText.size());
            query->setValue(Qt::ImTextBeforeCursor, m_imeSurroundingText.left(cursor));
        }
        if (queries & Qt::ImTextAfterCursor) {
            const int cursor = qBound(0, m_imeCursorPosition, m_imeSurroundingText.size());
            query->setValue(Qt::ImTextAfterCursor, m_imeSurroundingText.mid(cursor));
        }
        e->accept();
        return true;
    }
    if (e->type() == QEvent::Close) {
        // Let the host shut the engine down while the window surface is still
        // valid and exposed, so the renderer can release its GL resources.
        logD(kWindow) << "close event for window" << title();
        emit windowClosing();
    } else if (e->type() == QEvent::Enter) {
        m_lastMousePosition = mapFromGlobal(QCursor::pos());
        emit pointerEvent(m_lastMousePosition.x(), m_lastMousePosition.y(),
                          kPointerAdd, 0, 0.0, 0.0);
    } else if (e->type() == QEvent::Leave) {
        emit pointerEvent(m_lastMousePosition.x(), m_lastMousePosition.y(),
                          kPointerRemove, 0, 0.0, 0.0);
    } else if (e->type() == QEvent::Show || e->type() == QEvent::WinIdChange ||
               e->type() == QEvent::WindowStateChange) {
        // Surface size or exposure may have changed; keep Flutter's view in sync
        // so its frame always covers the whole window.
        if (e->type() == QEvent::Show || e->type() == QEvent::WinIdChange) {
            emit nativeHandleChanged(static_cast<quintptr>(winId()));
        }
        emit metricsChanged();
#if QT_VERSION >= QT_VERSION_CHECK(6, 6, 0)
    } else if (e->type() == QEvent::DevicePixelRatioChange) {
        emit metricsChanged();
#endif
    }
    return QWindow::event(e);
}

void QtWindow::mouseMoveEvent(QMouseEvent* e) {
    m_lastMousePosition = e->position();
    const int buttons = static_cast<int>(e->buttons());
    emit pointerEvent(m_lastMousePosition.x(), m_lastMousePosition.y(),
                      buttons ? kPointerMove : kPointerHover, buttons, 0.0, 0.0);
}

void QtWindow::mousePressEvent(QMouseEvent* e) {
    m_lastMousePosition = e->position();
    const int buttons = static_cast<int>(e->buttons());
    const int otherButtons = buttons & ~static_cast<int>(e->button());
    m_pointerDown = true;
    // Per the embedder contract, pressing another button while one is already
    // held is reported as a move, not as a new down event.
    emit pointerEvent(m_lastMousePosition.x(), m_lastMousePosition.y(),
                      otherButtons ? kPointerMove : kPointerDown, buttons, 0.0, 0.0);
}

void QtWindow::mouseReleaseEvent(QMouseEvent* e) {
    m_lastMousePosition = e->position();
    const int buttons = static_cast<int>(e->buttons());
    const bool hadPress = m_pointerDown;
    m_pointerDown = buttons != 0;
    if (!hadPress) {
        // A synthetic release was already delivered (native move/size loop,
        // deactivation or cancel mode); drop the duplicate so Flutter sees
        // exactly one pointer-up per press.
        return;
    }
    emit pointerEvent(m_lastMousePosition.x(), m_lastMousePosition.y(),
                      buttons ? kPointerMove : kPointerUp, buttons, 0.0, 0.0);
}

void QtWindow::flushPointerRelease(const char* reason) {
    if (!m_pointerDown) return;
    m_pointerDown = false;
    logD(kWindow) << "synthesizing pointer release (" << reason << ") for"
                  << title();
    emit pointerEvent(m_lastMousePosition.x(), m_lastMousePosition.y(), kPointerUp, 0,
                      0.0, 0.0);
}

void QtWindow::wheelEvent(QWheelEvent* e) {
    const QPointF pos = e->position();
    m_lastMousePosition = pos;
    const int buttons = static_cast<int>(e->buttons());
    const double scrollX = -static_cast<double>(e->angleDelta().x()) / 120.0 * kScrollPixelsPerNotch;
    const double scrollY = -static_cast<double>(e->angleDelta().y()) / 120.0 * kScrollPixelsPerNotch;
    emit pointerEvent(pos.x(), pos.y(), kPointerMove, buttons, scrollX, scrollY);
}

void QtWindow::keyPressEvent(QKeyEvent* e) {
    emit keyPressed(e);
    QWindow::keyPressEvent(e);
}

void QtWindow::keyReleaseEvent(QKeyEvent* e) {
    emit keyReleased(e);
    QWindow::keyReleaseEvent(e);
}
