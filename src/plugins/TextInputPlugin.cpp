#include "plugins/TextInputPlugin.h"

#include "FlutterEngineManager.h"
#include "FlutterViewManager.h"
#include "QtWindowManager.h"
#include "log/log.h"
#include "plugins/FlutterMethodCodec.h"

#include <QClipboard>
#include <QGuiApplication>
#include <QInputMethod>
#include <QInputMethodEvent>
#include <QJsonArray>
#include <QJsonDocument>
#include <QJsonParseError>
#include <QKeyEvent>

#ifdef Q_OS_WIN
#ifndef NOMINMAX
#define NOMINMAX
#endif
#ifndef WIN32_LEAN_AND_MEAN
#define WIN32_LEAN_AND_MEAN
#endif
#include <windows.h>
#endif

#include <cmath>

using namespace QFlutterLog;

namespace {

constexpr const char* kTextInputChannel = "flutter/textinput";

int intValue(const QJsonValue& value, int fallback) {
    if (!value.isDouble()) return fallback;
    const double number = value.toDouble();
    if (!std::isfinite(number)) return fallback;
    return static_cast<int>(std::llround(number));
}

QByteArray jsonEnvelope(const QJsonValue& result) {
    QJsonArray envelope;
    envelope.append(result);
    return QJsonDocument(envelope).toJson(QJsonDocument::Compact);
}

QByteArray jsonErrorEnvelope(const QString& code, const QString& message) {
    QJsonArray envelope;
    envelope.append(code);
    envelope.append(message);
    envelope.append(QJsonValue());
    return QJsonDocument(envelope).toJson(QJsonDocument::Compact);
}

bool isPrintableText(const QString& text) {
    if (text.isEmpty()) return false;
    for (const QChar ch : text) {
        switch (ch.category()) {
        case QChar::Other_Control:
        case QChar::Other_Format:
        case QChar::Other_NotAssigned:
            return false;
        default:
            break;
        }
        if (ch == QLatin1Char('\r') || ch == QLatin1Char('\n') ||
            ch == QLatin1Char('\t') || ch == QLatin1Char('\b')) {
            return false;
        }
    }
    return true;
}

struct KeyIds {
    uint64_t physical = 0;
    uint64_t logical = 0;
};

// Maps a Qt key to Flutter's PhysicalKeyboardKey (USB HID usage) and
// LogicalKeyboardKey ids (see flutter/services/keyboard_key.g.dart).
KeyIds mapKey(int qtKey) {
    if (qtKey >= Qt::Key_A && qtKey <= Qt::Key_Z) {
        const int idx = qtKey - Qt::Key_A;
        return {0x00070004ull + static_cast<uint64_t>(idx),
                static_cast<uint64_t>('a' + idx)};
    }
    if (qtKey >= Qt::Key_0 && qtKey <= Qt::Key_9) {
        const int digit = qtKey - Qt::Key_0;
        const uint64_t usage = digit == 0 ? 0x27ull : static_cast<uint64_t>(0x1e + (digit - 1));
        return {0x00070000ull | usage, static_cast<uint64_t>('0' + digit)};
    }
    if (qtKey >= Qt::Key_F1 && qtKey <= Qt::Key_F12) {
        const int idx = qtKey - Qt::Key_F1;
        return {0x0007003aull + static_cast<uint64_t>(idx),
                0x00100000801ull + static_cast<uint64_t>(idx)};
    }
    switch (qtKey) {
    case Qt::Key_Space:
        return {0x0007002c, 0x20};
    case Qt::Key_Return:
    case Qt::Key_Enter:
        return {0x00070028, 0x0010000000d};
    case Qt::Key_Escape:
        return {0x00070029, 0x0010000001b};
    case Qt::Key_Backspace:
        return {0x0007002a, 0x00100000008};
    case Qt::Key_Tab:
    case Qt::Key_Backtab:
        return {0x0007002b, 0x00100000009};
    case Qt::Key_Minus:
        return {0x0007002d, '-'};
    case Qt::Key_Equal:
        return {0x0007002e, '='};
    case Qt::Key_BracketLeft:
        return {0x0007002f, '['};
    case Qt::Key_BracketRight:
        return {0x00070030, ']'};
    case Qt::Key_Backslash:
        return {0x00070031, '\\'};
    case Qt::Key_Semicolon:
        return {0x00070033, ';'};
    case Qt::Key_Apostrophe:
        return {0x00070034, '\''};
    case Qt::Key_QuoteLeft:
        return {0x00070035, '`'};
    case Qt::Key_Comma:
        return {0x00070036, ','};
    case Qt::Key_Period:
        return {0x00070037, '.'};
    case Qt::Key_Slash:
        return {0x00070038, '/'};
    case Qt::Key_CapsLock:
        return {0x00070039, 0x00100000104};
    case Qt::Key_Insert:
        return {0x00070049, 0x00100000407};
    case Qt::Key_Home:
        return {0x0007004a, 0x00100000306};
    case Qt::Key_PageUp:
        return {0x0007004b, 0x00100000308};
    case Qt::Key_Delete:
        return {0x0007004c, 0x0010000007f};
    case Qt::Key_End:
        return {0x0007004d, 0x00100000305};
    case Qt::Key_PageDown:
        return {0x0007004e, 0x00100000307};
    case Qt::Key_Right:
        return {0x0007004f, 0x00100000303};
    case Qt::Key_Left:
        return {0x00070050, 0x00100000302};
    case Qt::Key_Down:
        return {0x00070051, 0x00100000301};
    case Qt::Key_Up:
        return {0x00070052, 0x00100000304};
    case Qt::Key_Shift:
        return {0x000700e1, 0x00200000102};
    case Qt::Key_Control:
        return {0x000700e0, 0x00200000100};
    case Qt::Key_Alt:
        return {0x000700e2, 0x00200000104};
    case Qt::Key_Meta:
    case Qt::Key_Super_L:
        return {0x000700e3, 0x00200000106};
    default:
        return {};
    }
}

// Modifier bits expected by RawKeyEventDataWindows (see Flutter's
// raw_keyboard_windows.dart). Use the Win32 key state so that left/right
// variants are reported as well.
uint32_t rawModifierMask(Qt::KeyboardModifiers mods, int releasedQtKey) {
    uint32_t mask = 0;
    bool shiftLeft = false, shiftRight = false;
    bool ctrlLeft = false, ctrlRight = false;
    bool altLeft = false, altRight = false;
    bool metaLeft = false, metaRight = false;
#ifdef Q_OS_WIN
    const auto down = [](int vk) { return (GetKeyState(vk) & 0x8000) != 0; };
    shiftLeft = down(VK_LSHIFT);
    shiftRight = down(VK_RSHIFT);
    ctrlLeft = down(VK_LCONTROL);
    ctrlRight = down(VK_RCONTROL);
    altLeft = down(VK_LMENU);
    altRight = down(VK_RMENU);
    metaLeft = down(VK_LWIN);
    metaRight = down(VK_RWIN);
    if (GetKeyState(VK_CAPITAL) & 0x0001) mask |= 1u << 11;
    if (GetKeyState(VK_NUMLOCK) & 0x0001) mask |= 1u << 12;
    if (GetKeyState(VK_SCROLL) & 0x0001) mask |= 1u << 13;
#endif
    const bool shift = mods.testFlag(Qt::ShiftModifier);
    const bool ctrl = mods.testFlag(Qt::ControlModifier);
    const bool alt = mods.testFlag(Qt::AltModifier);
    const bool meta = mods.testFlag(Qt::MetaModifier);
    if (shift || shiftLeft || shiftRight) {
        mask |= 1u << 0;
        if (shiftLeft || (!shiftRight && shift)) mask |= 1u << 1;
        if (shiftRight) mask |= 1u << 2;
    }
    if (ctrl || ctrlLeft || ctrlRight) {
        mask |= 1u << 3;
        if (ctrlLeft || (!ctrlRight && ctrl)) mask |= 1u << 4;
        if (ctrlRight) mask |= 1u << 5;
    }
    if (alt || altLeft || altRight) {
        mask |= 1u << 6;
        if (altLeft || (!altRight && alt)) mask |= 1u << 7;
        if (altRight) mask |= 1u << 8;
    }
    if (metaLeft || meta) mask |= 1u << 9;
    if (metaRight) mask |= 1u << 10;

    // The raw event for the release of a modifier key still sees the key as
    // down in Qt's modifier snapshot; report it as released.
    switch (releasedQtKey) {
    case Qt::Key_Shift:
        mask &= ~((1u << 0) | (1u << 1) | (1u << 2));
        break;
    case Qt::Key_Control:
        mask &= ~((1u << 3) | (1u << 4) | (1u << 5));
        break;
    case Qt::Key_Alt:
        mask &= ~((1u << 6) | (1u << 7) | (1u << 8));
        break;
    case Qt::Key_Meta:
    case Qt::Key_Super_L:
        mask &= ~((1u << 9) | (1u << 10));
        break;
    default:
        break;
    }
    return mask;
}

// Windows scan code in the form Flutter's kWindowsToPhysicalKey expects:
// plain set-1 scan codes, and 0xE000 | code for extended keys.
uint32_t rawScanCode(const QKeyEvent* event) {
#ifdef Q_OS_WIN
    const UINT vk = static_cast<UINT>(event->nativeVirtualKey());
    if (vk != 0) {
        const UINT ext = MapVirtualKeyW(vk, MAPVK_VK_TO_VSC_EX);
        if (ext != 0) {
            const uint32_t low = ext & 0xffu;
            if ((ext & 0xff00u) == 0xe000u || (ext & 0xff00u) == 0xe100u) {
                return 0xe000u | low;
            }
            return low;
        }
    }
#endif
    const uint32_t native = static_cast<uint32_t>(event->nativeScanCode());
    if ((native & 0xff00u) == 0xe000u) return native;
    const uint32_t low = native & 0xffu;
    if ((native & 0x100u) != 0) return 0xe000u | low;
    return low;
}

}  // namespace

TextInputPlugin::TextInputPlugin(QObject* parent) : QObject(parent) {
    m_transform.fill(0.0);
    m_transform[0] = 1.0;
    m_transform[5] = 1.0;
    m_transform[10] = 1.0;
    m_transform[15] = 1.0;
}

TextInputPlugin::~TextInputPlugin() {
    shutdown();
}

QString TextInputPlugin::channel() const {
    return QString::fromLatin1(kTextInputChannel);
}

bool TextInputPlugin::initialize(const PluginContext& context) {
    if (!context.engine || !context.views) {
        logE(kInput) << "text input plugin requires engine and view manager";
        return false;
    }
    m_engine = context.engine;
    m_views = context.views;
    m_windows = context.windows;
    // Forward keyboard events for every host window, not only the one with an
    // active text input client: games, shortcuts and focus traversal need
    // keyboard input on plain widgets too.
    if (m_windows) {
        m_windowCreatedConnection = QObject::connect(
            m_windows, &QtWindowManager::windowCreated, this,
            [this](QtWindow* window) { attachKeyWindow(window); });
        for (QtWindow* window : m_windows->windows()) attachKeyWindow(window);
    }
    return true;
}

void TextInputPlugin::shutdown() {
    if (m_active) {
        m_active = false;
        if (QInputMethod* im = QGuiApplication::inputMethod()) {
            im->setVisible(false);
            im->reset();
        }
    }
    unbindWindow();
    QObject::disconnect(m_windowCreatedConnection);
    m_windowCreatedConnection = QMetaObject::Connection();
    for (const KeyWindowBinding& binding : m_keyWindows) {
        for (const QMetaObject::Connection& connection : binding.connections) {
            QObject::disconnect(connection);
        }
    }
    m_keyWindows.clear();
    m_engine = nullptr;
    m_views = nullptr;
    m_windows = nullptr;
    m_clientId = -1;
    m_showRequested = false;
    m_editing = EditingState{};
    m_consumedKeys.clear();
}

// --- flutter/textinput channel (JSONMethodCodec) ---------------------------

QByteArray TextInputPlugin::handleMessage(const uint8_t* data, size_t length) {
    if (!data || length == 0) {
        return jsonErrorEnvelope(QStringLiteral("BAD_ARGS"),
                                 QStringLiteral("Empty method call."));
    }
    QJsonParseError error{};
    const QJsonDocument doc = QJsonDocument::fromJson(
        QByteArray(reinterpret_cast<const char*>(data), static_cast<int>(length)), &error);
    if (error.error != QJsonParseError::NoError || !doc.isObject()) {
        logW(kInput) << "malformed JSON method call on" << channel() << error.errorString();
        return jsonErrorEnvelope(QStringLiteral("BAD_ARGS"),
                                 QStringLiteral("Malformed JSON method call."));
    }
    const QJsonObject call = doc.object();
    const QString method = call.value(QStringLiteral("method")).toString();
    if (method.isEmpty()) {
        return jsonErrorEnvelope(QStringLiteral("BAD_ARGS"),
                                 QStringLiteral("Missing method name."));
    }
    return handleJsonCall(method, call.value(QStringLiteral("args")));
}

QByteArray TextInputPlugin::handleJsonCall(const QString& method, const QJsonValue& args) {
    if (method == QLatin1String("TextInput.setClient")) {
        handleSetClient(args);
    } else if (method == QLatin1String("TextInput.clearClient")) {
        handleClearClient();
    } else if (method == QLatin1String("TextInput.show")) {
        handleShow();
    } else if (method == QLatin1String("TextInput.hide")) {
        handleHide();
    } else if (method == QLatin1String("TextInput.setEditingState")) {
        handleSetEditingState(args);
    } else if (method == QLatin1String("TextInput.updateConfig")) {
        handleUpdateConfig(args);
    } else if (method == QLatin1String("TextInput.setCaretRect")) {
        handleCaretRect(args, /*composing=*/false);
    } else if (method == QLatin1String("TextInput.setMarkedTextRect")) {
        handleCaretRect(args, /*composing=*/true);
    } else if (method == QLatin1String("TextInput.setEditableSizeAndTransform")) {
        handleEditableSizeAndTransform(args);
    } else if (method == QLatin1String("TextInput.setStyle") ||
               method == QLatin1String("TextInput.setSelectionRects") ||
               method == QLatin1String("TextInput.requestAutofill") ||
               method == QLatin1String("TextInput.finishAutofillContext") ||
               method == QLatin1String("TextInput.setComposingRect")) {
        // Accepted for compatibility; not needed for desktop keyboard/IME input.
    } else {
        logD(kInput) << "unhandled text input method" << method;
    }
    return jsonEnvelope(QJsonValue());
}

void TextInputPlugin::applyConfig(const QJsonObject& config) {
    const int viewId = intValue(config.value(QStringLiteral("viewId")),
                                static_cast<int>(m_viewId));
    if (viewId >= 0) m_viewId = static_cast<FlutterViewId>(viewId);
    m_readOnly = config.value(QStringLiteral("readOnly")).toBool(false);
    m_obscureText = config.value(QStringLiteral("obscureText")).toBool(false);
    const QJsonObject inputType = config.value(QStringLiteral("inputType")).toObject();
    m_inputTypeName =
        inputType.value(QStringLiteral("name")).toString(QStringLiteral("TextInputType.text"));
    m_inputAction = config.value(QStringLiteral("inputAction"))
                        .toString(QStringLiteral("TextInputAction.done"));
}

void TextInputPlugin::handleSetClient(const QJsonValue& args) {
    const QJsonArray array = args.toArray();
    if (array.size() < 2) {
        logW(kInput) << "setClient: missing arguments";
        return;
    }
    unbindWindow();
    m_active = true;
    m_clientId = intValue(array.at(0), -1);
    m_showRequested = false;
    applyConfig(array.at(1).toObject());
    resetEditing();

    if (m_views) {
        FlutterViewId targetView = m_viewId;
        QtWindow* window = m_views->windowForView(targetView);
        if (!window) {
            targetView = kImplicitViewId;
            window = m_views->windowForView(targetView);
        }
        m_viewId = targetView;
        bindWindow(window);
    }
    logI(kInput) << "client attached" << m_clientId << "view" << m_viewId
                 << "type" << m_inputTypeName << "action" << m_inputAction
                 << "readOnly" << m_readOnly << "obscure" << m_obscureText;
    updateNativeInputState();
}

void TextInputPlugin::handleUpdateConfig(const QJsonValue& args) {
    const FlutterViewId previousView = m_viewId;
    applyConfig(args.toObject());
    if (m_active && m_viewId != previousView && m_views) {
        bindWindow(m_views->windowForView(m_viewId));
    }
    logD(kInput) << "config updated: type" << m_inputTypeName << "action" << m_inputAction
                 << "readOnly" << m_readOnly << "obscure" << m_obscureText;
    updateNativeInputState();
}

void TextInputPlugin::handleSetEditingState(const QJsonValue& args) {
    const QJsonObject state = args.toObject();
    m_editing.text = state.value(QStringLiteral("text")).toString();
    m_editing.selectionBase =
        intValue(state.value(QStringLiteral("selectionBase")), m_editing.selectionBase);
    m_editing.selectionExtent =
        intValue(state.value(QStringLiteral("selectionExtent")), m_editing.selectionExtent);
    m_editing.composingBase = intValue(state.value(QStringLiteral("composingBase")), -1);
    m_editing.composingExtent = intValue(state.value(QStringLiteral("composingExtent")), -1);
    clampEditing();
    logD(kInput) << "setEditingState text:" << m_editing.text
                 << "sel:" << m_editing.selectionBase << m_editing.selectionExtent
                 << "composing:" << m_editing.composingBase << m_editing.composingExtent;
    updateNativeInputState();
}

void TextInputPlugin::handleShow() {
    if (!m_active) return;
    m_showRequested = true;
    logI(kInput) << "show client" << m_clientId << "view" << m_viewId;
    updateNativeInputState();
    if (QInputMethod* im = QGuiApplication::inputMethod()) {
        im->setVisible(true);
        im->update(Qt::ImQueryAll);
    }
}

void TextInputPlugin::handleHide() {
    m_showRequested = false;
    logI(kInput) << "hide client" << m_clientId;
    if (QInputMethod* im = QGuiApplication::inputMethod()) {
        im->setVisible(false);
    }
    updateNativeInputState();
}

void TextInputPlugin::handleClearClient() {
    if (!m_active) return;
    logI(kInput) << "client detached" << m_clientId;
    m_active = false;
    m_showRequested = false;
    // Clear m_active first so a reset() commit event is ignored.
    if (QInputMethod* im = QGuiApplication::inputMethod()) {
        im->setVisible(false);
        im->reset();
    }
    unbindWindow();
    m_clientId = -1;
    m_editing = EditingState{};
    m_consumedKeys.clear();
}

void TextInputPlugin::handleCaretRect(const QJsonValue& args, bool composing) {
    const QJsonObject rect = args.toObject();
    const double x = rect.value(QStringLiteral("x")).toDouble();
    const double y = rect.value(QStringLiteral("y")).toDouble();
    const double w = rect.value(QStringLiteral("width")).toDouble();
    const double h = rect.value(QStringLiteral("height")).toDouble();
    if (composing) {
        const QPointF pos(x, y);
        const QSizeF size(w, h);
        if (m_hasMarkedRect && pos == m_markedPos && size == m_markedSize) return;
        m_markedPos = pos;
        m_markedSize = size;
        m_hasMarkedRect = true;
    } else {
        const QPointF pos(x, y);
        const QSizeF size(w, h);
        if (pos == m_caretPos && size == m_caretSize) return;
        m_caretPos = pos;
        m_caretSize = size;
    }
    if (m_window) updateNativeInputState();
}

void TextInputPlugin::handleEditableSizeAndTransform(const QJsonValue& args) {
    const QJsonObject info = args.toObject();
    const QJsonArray transform = info.value(QStringLiteral("transform")).toArray();
    if (transform.size() != 16) return;
    std::array<double, 16> next{};
    for (int i = 0; i < 16; ++i) next[static_cast<size_t>(i)] = transform.at(i).toDouble();
    bool changed = false;
    for (int i = 0; i < 16; ++i) {
        if (std::abs(next[static_cast<size_t>(i)] - m_transform[static_cast<size_t>(i)]) >
            1e-6) {
            changed = true;
            break;
        }
    }
    if (!changed) return;
    m_transform = next;
    if (m_window) updateNativeInputState();
}

// --- Qt input events --------------------------------------------------------

void TextInputPlugin::attachKeyWindow(QtWindow* window) {
    if (!window) return;
    const quintptr key = reinterpret_cast<quintptr>(window);
    for (const KeyWindowBinding& binding : m_keyWindows) {
        if (!binding.window.isNull() && binding.key == key) return;
    }
    KeyWindowBinding binding;
    binding.window = window;
    binding.key = key;
    binding.connections
        << QObject::connect(window, &QtWindow::keyPressed, this,
                            [this, window](QKeyEvent* event) {
                                onKeyPressed(window, event);
                            })
        << QObject::connect(window, &QtWindow::keyReleased, this,
                            [this, window](QKeyEvent* event) {
                                onKeyReleased(window, event);
                            });
    m_keyWindows.append(binding);
}

void TextInputPlugin::detachKeyWindow(QtWindow* window) {
    const quintptr key = reinterpret_cast<quintptr>(window);
    for (int i = m_keyWindows.size() - 1; i >= 0; --i) {
        const KeyWindowBinding& binding = m_keyWindows.at(i);
        if (binding.window.isNull() || binding.key == key) {
            for (const QMetaObject::Connection& connection : binding.connections) {
                QObject::disconnect(connection);
            }
            m_keyWindows.removeAt(i);
        }
    }
}

void TextInputPlugin::bindWindow(QtWindow* window) {
    unbindWindow();
    if (!window) return;
    m_window = window;
    // Key events are already routed by attachKeyWindow() for every window;
    // only the IME events are tied to the window that owns the active client.
    m_windowConnections << QObject::connect(window, &QtWindow::imeEvent, this,
                                            [this](QInputMethodEvent* event) { onImeEvent(event); });
    logD(kInput) << "bound to window for view" << m_viewId;
}

void TextInputPlugin::unbindWindow() {
    for (const QMetaObject::Connection& connection : m_windowConnections) {
        QObject::disconnect(connection);
    }
    m_windowConnections.clear();
    if (m_window) {
        m_window->setInputMethodState(false, QRectF(), QString(), 0, 0, Qt::ImhNone);
        m_window.clear();
    }
}

void TextInputPlugin::onKeyPressed(QtWindow* window, QKeyEvent* event) {
    if (!event || !m_engine) return;
    if (m_active && window && window == m_window) {
        if (handleShortcut(event)) return;
        if (handleTextKey(event)) return;
    }
    forwardKeyEvent(event, /*press=*/true);
}

void TextInputPlugin::onKeyReleased(QtWindow* window, QKeyEvent* event) {
    if (!event || !m_engine) return;
    if (m_active && window && window == m_window && m_consumedKeys.remove(event->key())) {
        return;
    }
    forwardKeyEvent(event, /*press=*/false);
}

bool TextInputPlugin::handleShortcut(QKeyEvent* event) {
    const Qt::KeyboardModifiers mods = event->modifiers();
    const bool command = mods.testFlag(Qt::ControlModifier) || mods.testFlag(Qt::MetaModifier);
    if (!command || mods.testFlag(Qt::AltModifier) || mods.testFlag(Qt::ShiftModifier) ||
        event->isAutoRepeat()) {
        return false;
    }
    switch (event->key()) {
    case Qt::Key_A:
        m_consumedKeys.insert(event->key());
        selectAll();
        return true;
    case Qt::Key_C:
        m_consumedKeys.insert(event->key());
        copySelection();
        return true;
    case Qt::Key_X:
        m_consumedKeys.insert(event->key());
        cutSelection();
        return true;
    case Qt::Key_V:
        m_consumedKeys.insert(event->key());
        pasteClipboard();
        return true;
    default:
        return false;
    }
}

bool TextInputPlugin::handleTextKey(QKeyEvent* event) {
    const int key = event->key();
    const Qt::KeyboardModifiers mods = event->modifiers();
    const bool ctrlLike = mods.testFlag(Qt::ControlModifier) ||
                          mods.testFlag(Qt::MetaModifier);

    if (key == Qt::Key_Return || key == Qt::Key_Enter) {
        m_consumedKeys.insert(key);
        if (event->isAutoRepeat() || m_readOnly) return true;
        if (m_inputAction == QLatin1String("TextInputAction.newline")) {
            insertText(QStringLiteral("\n"));
        } else {
            const QString action = m_inputAction.isEmpty()
                                       ? QStringLiteral("TextInputAction.done")
                                       : m_inputAction;
            performAction(action);
        }
        return true;
    }

    const QString text = event->text();
    if (text.isEmpty() || !isPrintableText(text)) return false;
    // Ctrl+<key> combinations are shortcuts (Ctrl+Z is forwarded to Flutter).
    if (ctrlLike && !mods.testFlag(Qt::AltModifier)) return false;
    if (mods.testFlag(Qt::AltModifier) && !mods.testFlag(Qt::ControlModifier)) return false;

    m_consumedKeys.insert(key);
    if (!m_readOnly) insertText(text);
    return true;
}

void TextInputPlugin::onImeEvent(QInputMethodEvent* event) {
    if (!event) return;
    applyInputMethodEvent(*event);
}

void TextInputPlugin::applyInputMethodEvent(const QInputMethodEvent& event) {
    if (!m_active || m_readOnly) return;

    const QString commit = event.commitString();
    const QString preedit = event.preeditString();
    if (commit.isEmpty() && preedit.isEmpty() && !hasComposing() &&
        event.replacementLength() == 0) {
        return;
    }

    int start = 0;
    int end = 0;
    if (hasComposing()) {
        start = m_editing.composingBase;
        end = m_editing.composingExtent;
    } else if (hasSelection()) {
        start = selStart();
        end = selEnd();
    } else {
        start = end = qBound(0, m_editing.selectionExtent, m_editing.text.size());
    }

    if (event.replacementLength() > 0) {
        // replacementStart is relative to the start of the preedit string (or
        // to the caret when there is no preedit yet).
        const int base = hasComposing() ? m_editing.composingBase : start;
        const int from = qBound(0, base + event.replacementStart(), m_editing.text.size());
        start = from;
        end = qBound(from, from + event.replacementLength(), m_editing.text.size());
    } else if (!hasComposing() && event.replacementStart() != 0) {
        const int from =
            qBound(0, start + event.replacementStart(), m_editing.text.size());
        start = end = from;
    }

    start = qBound(0, start, m_editing.text.size());
    end = qBound(start, end, m_editing.text.size());

    const QString inserted = commit + preedit;
    m_editing.text.replace(start, end - start, inserted);

    int caret = start + inserted.length();
    if (!preedit.isEmpty()) {
        m_editing.composingBase = start + commit.length();
        m_editing.composingExtent = m_editing.composingBase + preedit.length();
        int preeditCursor = preedit.length();
        const QList<QInputMethodEvent::Attribute>& attributes = event.attributes();
        for (const QInputMethodEvent::Attribute& attribute : attributes) {
            if (attribute.type == QInputMethodEvent::Cursor) {
                preeditCursor = qBound(0, attribute.start, static_cast<int>(preedit.length()));
                break;
            }
        }
        caret = m_editing.composingBase + preeditCursor;
    } else {
        m_editing.composingBase = -1;
        m_editing.composingExtent = -1;
    }

    m_editing.selectionBase = m_editing.selectionExtent =
        qBound(0, caret, m_editing.text.size());
    sendEditingState();
    updateNativeInputState();
}

void TextInputPlugin::forwardKeyEvent(QKeyEvent* event, bool press) {
    if (!m_engine || !event) return;
    const KeyIds ids = mapKey(event->key());
    if (ids.physical == 0 && ids.logical == 0) return;
    QString text = event->text();
    if (!press) text.clear();
    const bool printable = isPrintableText(text);
    QByteArray character;
    if (printable) character = text.toUtf8();

    FlutterKeyEvent keyEvent{};
    keyEvent.struct_size = sizeof(keyEvent);
    keyEvent.timestamp = static_cast<double>(FlutterEngineGetCurrentTime());
    keyEvent.type = press ? (event->isAutoRepeat() ? kFlutterKeyEventTypeRepeat
                                                   : kFlutterKeyEventTypeDown)
                          : kFlutterKeyEventTypeUp;
    keyEvent.physical = ids.physical;
    keyEvent.logical = ids.logical;
    keyEvent.character = character.isEmpty() ? nullptr : character.constData();
    keyEvent.synthesized = false;
    keyEvent.device_type = kFlutterKeyEventDeviceTypeKeyboard;
    m_engine->sendKeyEvent(keyEvent);

    // FlutterEngineSendKeyEvent only produces a key data event on
    // flutter/keydata. The framework's KeyEventManager buffers key data events
    // until the matching legacy raw key event arrives on flutter/keyevent, so
    // send one raw key event per key data event to make the framework (and its
    // text editing shortcuts) actually dispatch them.
    QJsonObject raw;
    raw.insert(QStringLiteral("type"), press ? QStringLiteral("keydown")
                                             : QStringLiteral("keyup"));
    raw.insert(QStringLiteral("keymap"), QStringLiteral("windows"));
    raw.insert(QStringLiteral("keyCode"), static_cast<int>(event->nativeVirtualKey()));
    raw.insert(QStringLiteral("scanCode"),
               static_cast<int>(rawScanCode(event)));
    int codePoint = 0;
    if (printable) {
        const QList<uint> ucs4 = text.toUcs4();
        if (!ucs4.isEmpty()) codePoint = static_cast<int>(ucs4.first());
    }
    raw.insert(QStringLiteral("characterCodePoint"), codePoint);
    raw.insert(QStringLiteral("modifiers"),
               static_cast<int>(rawModifierMask(event->modifiers(),
                                                press ? 0 : event->key())));
    const QByteArray payload = QJsonDocument(raw).toJson(QJsonDocument::Compact);
    m_engine->sendPlatformMessage("flutter/keyevent", payload);
}

// --- editing model ----------------------------------------------------------

bool TextInputPlugin::hasSelection() const {
    return m_editing.selectionBase != m_editing.selectionExtent;
}

bool TextInputPlugin::hasComposing() const {
    return m_editing.composingBase >= 0 &&
           m_editing.composingExtent >= m_editing.composingBase;
}

int TextInputPlugin::selStart() const {
    return qBound(0, qMin(m_editing.selectionBase, m_editing.selectionExtent),
                  m_editing.text.size());
}

int TextInputPlugin::selEnd() const {
    return qBound(0, qMax(m_editing.selectionBase, m_editing.selectionExtent),
                  m_editing.text.size());
}

void TextInputPlugin::clampEditing() {
    const int length = m_editing.text.size();
    m_editing.selectionBase = qBound(0, m_editing.selectionBase, length);
    m_editing.selectionExtent = qBound(0, m_editing.selectionExtent, length);
    if (m_editing.composingBase < 0 || m_editing.composingExtent < m_editing.composingBase ||
        m_editing.composingExtent > length) {
        m_editing.composingBase = -1;
        m_editing.composingExtent = -1;
    }
}

void TextInputPlugin::resetEditing() {
    m_editing = EditingState{};
    m_caretPos = QPointF();
    m_caretSize = QSizeF(1.0, 20.0);
    m_markedPos = QPointF();
    m_markedSize = QSizeF();
    m_hasMarkedRect = false;
    m_consumedKeys.clear();
}

void TextInputPlugin::sendEditingState() {
    if (!m_active || m_clientId < 0 || !m_engine) return;
    clampEditing();

    QJsonObject state;
    state.insert(QStringLiteral("text"), m_editing.text);
    state.insert(QStringLiteral("selectionBase"), m_editing.selectionBase);
    state.insert(QStringLiteral("selectionExtent"), m_editing.selectionExtent);
    state.insert(QStringLiteral("selectionAffinity"), QStringLiteral("TextAffinity.downstream"));
    state.insert(QStringLiteral("selectionIsDirectional"), false);
    state.insert(QStringLiteral("composingBase"), m_editing.composingBase);
    state.insert(QStringLiteral("composingExtent"), m_editing.composingExtent);

    logD(kInput) << "updateEditingState client" << m_clientId << "text:" << m_editing.text
                 << "sel:" << m_editing.selectionBase << m_editing.selectionExtent
                 << "composing:" << m_editing.composingBase << m_editing.composingExtent;

    QJsonArray args;
    args.append(m_clientId);
    args.append(state);
    sendToDart(QStringLiteral("TextInputClient.updateEditingState"), args);
}

void TextInputPlugin::sendToDart(const QString& method, const QJsonValue& args) {
    if (!m_engine) return;
    QJsonObject call;
    call.insert(QStringLiteral("method"), method);
    call.insert(QStringLiteral("args"), args);
    const QByteArray payload = QJsonDocument(call).toJson(QJsonDocument::Compact);
    if (!m_engine->sendPlatformMessage(kTextInputChannel, payload)) {
        logW(kInput) << "failed to send" << method << "to Dart";
    }
}

void TextInputPlugin::insertText(const QString& text) {
    if (!m_active || m_readOnly || text.isEmpty()) return;
    int start;
    int end;
    if (hasSelection()) {
        start = selStart();
        end = selEnd();
    } else {
        start = end = qBound(0, m_editing.selectionExtent, m_editing.text.size());
    }
    if (hasComposing()) {
        // Typing while a preedit is active replaces the preedit region.
        start = qMin(start, m_editing.composingBase);
        end = qMax(end, m_editing.composingExtent);
    }
    start = qBound(0, start, m_editing.text.size());
    end = qBound(start, end, m_editing.text.size());

    m_editing.text.replace(start, end - start, text);
    m_editing.selectionBase = m_editing.selectionExtent = start + text.length();
    m_editing.composingBase = -1;
    m_editing.composingExtent = -1;
    sendEditingState();
    updateNativeInputState();
}

void TextInputPlugin::removeSelection() {
    if (!m_active || m_readOnly || !hasSelection()) return;
    const int start = selStart();
    const int end = selEnd();
    m_editing.text.remove(start, end - start);
    m_editing.selectionBase = m_editing.selectionExtent = start;
    m_editing.composingBase = -1;
    m_editing.composingExtent = -1;
    sendEditingState();
    updateNativeInputState();
}

void TextInputPlugin::selectAll() {
    if (!m_active) return;
    m_editing.selectionBase = 0;
    m_editing.selectionExtent = m_editing.text.size();
    m_editing.composingBase = -1;
    m_editing.composingExtent = -1;
    sendEditingState();
    updateNativeInputState();
}

void TextInputPlugin::copySelection() const {
    if (!hasSelection()) return;
    if (QClipboard* clipboard = QGuiApplication::clipboard()) {
        clipboard->setText(m_editing.text.mid(selStart(), selEnd() - selStart()));
    }
}

void TextInputPlugin::cutSelection() {
    if (!m_active || m_readOnly || !hasSelection()) return;
    copySelection();
    removeSelection();
}

void TextInputPlugin::pasteClipboard() {
    if (!m_active || m_readOnly) return;
    const QClipboard* clipboard = QGuiApplication::clipboard();
    if (!clipboard) return;
    const QString text = clipboard->text();
    if (text.isEmpty()) return;
    insertText(text);
}

void TextInputPlugin::performAction(const QString& action) {
    if (!m_active || m_clientId < 0) return;
    logI(kInput) << "performAction" << action << "client" << m_clientId;
    QJsonArray args;
    args.append(m_clientId);
    args.append(action);
    sendToDart(QStringLiteral("TextInputClient.performAction"), args);
}

// --- native input method state ----------------------------------------------

QRectF TextInputPlugin::cursorRectInWindow() const {
    QPointF pos = m_caretPos;
    QSizeF size = m_caretSize;
    if (hasComposing() && m_hasMarkedRect) {
        pos = m_markedPos;
        size = m_markedSize;
    }
    // Flutter reports the editable widget transform to the view root in
    // logical pixels (Matrix4 storage, column-major).
    const double x = pos.x();
    const double y = pos.y();
    const double mappedX = m_transform[0] * x + m_transform[4] * y + m_transform[12];
    const double mappedY = m_transform[1] * x + m_transform[5] * y + m_transform[13];
    if (size.width() < 1.0) size.setWidth(1.0);
    if (size.height() < 1.0) size.setHeight(20.0);
    return QRectF(mappedX, mappedY, size.width(), size.height());
}

void TextInputPlugin::updateNativeInputState() {
    if (m_window) {
        const QString& text = m_editing.text;
        const int cursor = qBound(0, m_editing.selectionExtent, text.size());
        const int anchor = qBound(0, m_editing.selectionBase, text.size());
        Qt::InputMethodHints hints = Qt::ImhNone;
        if (m_obscureText) {
            hints |= Qt::ImhHiddenText | Qt::ImhNoPredictiveText | Qt::ImhNoAutoUppercase |
                     Qt::ImhSensitiveData;
        }
        if (m_readOnly) hints |= Qt::ImhNoPredictiveText;
        const bool enabled = m_active && m_showRequested && !m_readOnly;
        m_window->setInputMethodState(enabled, cursorRectInWindow(), text, cursor, anchor,
                                      hints);
    }
    if (QInputMethod* inputMethod = QGuiApplication::inputMethod()) {
        inputMethod->update(Qt::ImQueryAll);
    }
}
