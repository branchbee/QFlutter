#include "log/log.h"

#include <QString>

namespace {

QDebug makeLogStream(QtMsgType type, const char* scope) {
    QDebug stream(type);
    stream.noquote() << QStringLiteral("[QFlutter][%1]")
                            .arg(QLatin1String(scope ? scope : ""));
    return stream;
}

}  // namespace

QDebug logD(const char* scope) { return makeLogStream(QtDebugMsg, scope); }
QDebug logI(const char* scope) { return makeLogStream(QtInfoMsg, scope); }
QDebug logW(const char* scope) { return makeLogStream(QtWarningMsg, scope); }
QDebug logE(const char* scope) { return makeLogStream(QtCriticalMsg, scope); }
