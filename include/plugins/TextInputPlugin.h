#pragma once

#include "QtWindow.h"
#include "plugins/FlutterPlugin.h"

#include <QJsonObject>
#include <QJsonValue>
#include <QList>
#include <QMetaObject>
#include <QObject>
#include <QPointF>
#include <QPointer>
#include <QRectF>
#include <QSet>
#include <QSizeF>
#include <QString>

#include <array>
#include <cstddef>
#include <cstdint>

#include <embedder.h>

class FlutterEngineManager;
class FlutterViewManager;
class QtWindowManager;
class QInputMethodEvent;
class QKeyEvent;

/// Host side of Flutter's built-in "flutter/textinput" MethodChannel
/// (JSONMethodCodec), i.e. the keyboard / text input (IME) plugin.
///
///  * decodes TextInput.* calls (setClient / show / hide / setEditingState /
///    setCaretRect / ...) and maintains the editing state (text, selection,
///    composing range) of the active client;
///  * pushes TextInputClient.updateEditingState / performAction back to Dart;
///  * applies printable key presses and Qt IME preedit/commit events;
///  * forwards navigation and shortcut keys (arrows, backspace, tab, Ctrl+Z,
///    modifiers, ...) to the framework via FlutterEngineSendKeyEvent plus a
///    matching raw key message on flutter/keyevent, so the framework's
///    text-editing shortcuts run and reply with setEditingState;
///  * answers Qt's QInputMethodQueryEvent through QtWindow so the native IME
///    attaches to the focused window and places its candidate window at the
///    Flutter caret rect.
class TextInputPlugin final : public QObject, public FlutterPlugin {
public:
    explicit TextInputPlugin(QObject* parent = nullptr);
    ~TextInputPlugin() override;

    QString channel() const override;
    bool initialize(const PluginContext& context) override;
    QByteArray handleMessage(const uint8_t* data, size_t length) override;
    void shutdown() override;

private:
    struct EditingState {
        QString text;
        int selectionBase = 0;
        int selectionExtent = 0;
        int composingBase = -1;
        int composingExtent = -1;
    };

    // --- flutter/textinput (JSONMethodCodec) incoming calls ---------------
    QByteArray handleJsonCall(const QString& method, const QJsonValue& args);
    void handleSetClient(const QJsonValue& args);
    void handleUpdateConfig(const QJsonValue& args);
    void handleSetEditingState(const QJsonValue& args);
    void handleShow();
    void handleHide();
    void handleClearClient();
    void handleCaretRect(const QJsonValue& args, bool composing);
    void handleEditableSizeAndTransform(const QJsonValue& args);
    void applyConfig(const QJsonObject& config);

    // --- Qt input events ---------------------------------------------------
    void attachKeyWindow(QtWindow* window);
    void detachKeyWindow(QtWindow* window);
    void onKeyPressed(QtWindow* window, QKeyEvent* event);
    void onKeyReleased(QtWindow* window, QKeyEvent* event);
    void onImeEvent(QInputMethodEvent* event);
    bool handleShortcut(QKeyEvent* event);
    bool handleTextKey(QKeyEvent* event);
    void applyInputMethodEvent(const QInputMethodEvent& event);
    void forwardKeyEvent(QKeyEvent* event, bool press);

    // --- editing model -----------------------------------------------------
    void insertText(const QString& text);
    void removeSelection();
    void selectAll();
    void copySelection() const;
    void cutSelection();
    void pasteClipboard();
    void performAction(const QString& action);
    void resetEditing();
    void clampEditing();
    void sendEditingState();
    void sendToDart(const QString& method, const QJsonValue& args);

    // --- window / IME plumbing --------------------------------------------
    void bindWindow(QtWindow* window);
    void unbindWindow();
    void updateNativeInputState();
    QRectF cursorRectInWindow() const;
    bool hasSelection() const;
    bool hasComposing() const;
    int selStart() const;
    int selEnd() const;

    FlutterEngineManager* m_engine = nullptr;
    FlutterViewManager* m_views = nullptr;
    QtWindowManager* m_windows = nullptr;

    bool m_active = false;
    int m_clientId = -1;
    FlutterViewId m_viewId = 0;
    bool m_readOnly = false;
    bool m_obscureText = false;
    bool m_showRequested = false;
    QString m_inputAction;
    QString m_inputTypeName;
    EditingState m_editing;

    struct KeyWindowBinding {
        QPointer<QtWindow> window;
        quintptr key = 0;
        QList<QMetaObject::Connection> connections;
    };

    QPointer<QtWindow> m_window;
    QList<QMetaObject::Connection> m_windowConnections;
    QList<KeyWindowBinding> m_keyWindows;
    QMetaObject::Connection m_windowCreatedConnection;
    QSet<int> m_consumedKeys;

    // Caret/marked rect (logical pixels, local to the editable widget) and the
    // editable-to-window transform reported by Flutter for IME positioning.
    QPointF m_caretPos;
    QSizeF m_caretSize{1.0, 20.0};
    QPointF m_markedPos;
    QSizeF m_markedSize;
    bool m_hasMarkedRect = false;
    std::array<double, 16> m_transform{};
};
