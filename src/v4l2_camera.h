#pragma once

#include "types.h"
#include <QObject>
#include <atomic>
#include <vector>

/*
 * 一个V4l2Camera对象只操作一路设备。
 * 四个对象运行在四个独立QThread中，任意一路异常不会阻塞其他通道。
 */
class V4l2Camera : public QObject {
    Q_OBJECT

public:
    explicit V4l2Camera(const CameraConfig &config, QObject *parent = nullptr);
    ~V4l2Camera() override;
    void requestStop();

public slots:
    void captureLoop();

signals:
    void frameReady(VideoFramePtr frame);
    void signalStateChanged(int channelId, bool online);
    void failed(int channelId, QString message);
    void stopped(int channelId);

private:
    struct Plane {
        void *addr = nullptr;
        size_t length = 0;
    };
    struct Buffer {
        std::vector<Plane> planes;
    };

    bool openDevice(QString *error);
    void closeDevice();
    bool copyFrame(const void *const *planes, int count, VideoFrame *out) const;
    bool waitForRetry(int milliseconds);

    CameraConfig config_;
    std::atomic<bool> stop_{false};
    int fd_ = -1;
    bool streaming_ = false;
    int y_stride_ = 0;
    int uv_stride_ = 0;
    std::vector<Buffer> buffers_;
};

