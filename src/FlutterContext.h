#pragma once

#include <QObject>
#include <QString>
#include <memory>

class QtWindow;

class FlutterContext final : public QObject {
    Q_OBJECT
public:
    explicit FlutterContext(QtWindow* window, QObject* parent = nullptr);
    ~FlutterContext() override;

    bool start(const QString& assetsDirectory, const QString& icuDataPath);
    void stop();
    bool isRunning() const;

private:
    class Impl;
    std::unique_ptr<Impl> d;
};
