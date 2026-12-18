#include "QFlutterApplication.h"

#include <QGuiApplication>
#include <QIcon>

#ifdef Q_OS_WIN
#  ifndef WIN32_LEAN_AND_MEAN
#    define WIN32_LEAN_AND_MEAN
#  endif
#  ifndef NOMINMAX
#    define NOMINMAX
#  endif
#  include <windows.h>
#  include <shobjidl.h>  // SetCurrentProcessExplicitAppUserModelID
#endif

namespace {

/// Application icon: several PNG sizes from resources/qflutter.qrc so title
/// bars, Alt-Tab and the taskbar stay crisp at every DPI.
QIcon buildAppIcon() {
    QIcon icon;
    icon.addFile(QStringLiteral(":/icons/app_32.png"));
    icon.addFile(QStringLiteral(":/icons/app_64.png"));
    icon.addFile(QStringLiteral(":/icons/app_256.png"));
    return icon;
}

}  // namespace

int main(int argc, char** argv) {
#ifdef Q_OS_WIN
    // Give the process its own AppUserModelID so the Windows taskbar groups all
    // QFlutter windows under one button and shows the exe's icon instead of a
    // generic one (works for secondary windows opened later as well).
    ::SetCurrentProcessExplicitAppUserModelID(L"QFlutter.QFlutter.Desktop");
#endif

    QGuiApplication app(argc, argv);
    QGuiApplication::setWindowIcon(buildAppIcon());

    QFlutterApplication qflutter(app);
    if (!qflutter.initialize()) return 2;
    return qflutter.exec();
}
