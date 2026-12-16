#include "QFlutterApplication.h"

#include <QGuiApplication>

int main(int argc, char** argv) {
    QGuiApplication app(argc, argv);
    QFlutterApplication qflutter(app);
    if (!qflutter.initialize()) return 2;
    return qflutter.exec();
}
