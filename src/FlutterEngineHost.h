#pragma once

#include <QObject>
#include <QString>
#include <memory>

class QtWindow;

class FlutterEngineHost final : public QObject {
    Q_OBJECT
public:
    explicit FlutterEngineHost(QtWindow* window, QObject* parent = nullptr);
    ~FlutterEngineHost() override;

    bool start(const QString& assetsDirectory, const QString& icuDataPath);
    void stop();
    bool isRunning() const;

private:
    class Impl;
    std::unique_ptr<Impl> d;
};
