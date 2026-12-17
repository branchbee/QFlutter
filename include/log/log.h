#pragma once

#include <QDebug>

// QFlutter logging module.
//
// Thin function wrappers around Qt's logging streams that add a consistent
// "[QFlutter][scope] " prefix so host logs are easy to spot and filter:
//
//   logD(kRender) << "created backing store" << fbo;
//   logI(kEngine) << "engine started";
//   logW(kView)   << "FlutterEngineAddView failed for view" << viewId;
//   logE(kEngine) << "FlutterEngineInitialize failed:" << static_cast<int>(result);
//
// Severity mapping:
//   logD -> qDebug()    detailed tracing / frequent paths
//   logI -> qInfo()     key state transitions (engine / view / window)
//   logW -> qWarning()  recoverable failures
//   logE -> qCritical() unrecoverable failures

namespace QFlutterLog {

// Log scopes used across the host.
inline constexpr char kApp[] = "app";            // process / main window
inline constexpr char kEngine[] = "engine";      // Flutter engine lifecycle
inline constexpr char kView[] = "view";          // Flutter views & Qt window views
inline constexpr char kWindow[] = "window";      // native QtWindow events
inline constexpr char kRender[] = "render";      // OpenGL context & compositor
inline constexpr char kPlatform[] = "platform";  // MethodChannel / platform messages
inline constexpr char kInput[] = "input";        // keyboard / text input (IME) plugin

}  // namespace QFlutterLog

// Log entry points. Each returns a QDebug stream that has already been
// initialised with the "[QFlutter][scope]" prefix; stream the payload with <<.
QDebug logD(const char* scope);
QDebug logI(const char* scope);
QDebug logW(const char* scope);
QDebug logE(const char* scope);
