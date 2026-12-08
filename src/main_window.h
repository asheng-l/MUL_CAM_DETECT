#pragma once

#include "alarm_video_widget.h"
#include "app_config.h"
#include "multi_detector_worker.h"
#include "v4l2_camera.h"

#include <QMainWindow>
#include <QThread>

/*
 * MainWindow负责装配六条执行路径：
 *   GUI主线程；
 *   四个独立摄像头线程；
 *   一个RGA/NPU检测线程。
 */
class MainWindow : public QMainWindow {
    Q_OBJECT

public:
    explicit MainWindow(const AppConfig &config,
                        QWidget *parent = nullptr);
    ~MainWindow() override;
    void start();

private slots:
    void onFrame(VideoFramePtr frame);
    void onCameraFailure(int channelId, const QString &message);
    void onDetectorFailure(const QString &message);

private:
    AppConfig config_;
    AlarmVideoWidget *video_ = nullptr;
    QThread camera_threads_[kCameraCount];
    V4l2Camera *cameras_[kCameraCount]{nullptr, nullptr, nullptr, nullptr};
    QThread detector_thread_;
    MultiDetectorWorker *detector_ = nullptr;
};

