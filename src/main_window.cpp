#include "main_window.h"
#include <QDebug>
#include <QMetaObject>
#include <utility>

MainWindow::MainWindow(const AppConfig &config, QWidget *parent)
    : QMainWindow(parent), config_(config) {
    // 1、创建唯一的全屏OpenGL显示控件。
    video_ = new AlarmVideoWidget(config_, this);
    setCentralWidget(video_);

    // 2、创建唯一的NPU调度器并移动到检测线程。
    detector_ = new MultiDetectorWorker(config_);
    detector_->moveToThread(&detector_thread_);
    connect(&detector_thread_, &QThread::started,
            detector_, &MultiDetectorWorker::start);
    connect(detector_, &MultiDetectorWorker::detectionsReady,
            video_, &AlarmVideoWidget::setDetections,
            Qt::QueuedConnection);
    connect(detector_, &MultiDetectorWorker::selectedChannelChanged,
            video_, &AlarmVideoWidget::setSelectedChannel,
            Qt::QueuedConnection);
    connect(detector_, &MultiDetectorWorker::failed,
            this, &MainWindow::onDetectorFailure,
            Qt::QueuedConnection);

    // 3、每路设备创建独立对象和线程。
    for (int channel = 0; channel < kCameraCount; ++channel) {
        cameras_[channel] = new V4l2Camera(config_.cameras[channel]);
        cameras_[channel]->moveToThread(&camera_threads_[channel]);

        connect(&camera_threads_[channel], &QThread::started,
                cameras_[channel], &V4l2Camera::captureLoop);
        connect(cameras_[channel], &V4l2Camera::frameReady,
                this, &MainWindow::onFrame,
                Qt::QueuedConnection);
        connect(cameras_[channel], &V4l2Camera::signalStateChanged,
                video_, &AlarmVideoWidget::setChannelOnline,
                Qt::QueuedConnection);
        connect(cameras_[channel], &V4l2Camera::signalStateChanged,
                detector_, &MultiDetectorWorker::onChannelStateChanged,
                Qt::QueuedConnection);
        connect(cameras_[channel], &V4l2Camera::failed,
                this, &MainWindow::onCameraFailure,
                Qt::QueuedConnection);
    }
}

MainWindow::~MainWindow() {
    // 1、先通知四路采集循环退出。
    for (V4l2Camera *camera : cameras_) {
        if (camera) camera->requestStop();
    }
    for (QThread &thread : camera_threads_) {
        thread.quit();
        thread.wait(2500);
    }

    // 2、在检测线程中同步释放QTimer和RKNN上下文。
    if (detector_thread_.isRunning()) {
        QMetaObject::invokeMethod(detector_, "stop",
                                  Qt::BlockingQueuedConnection);
        detector_thread_.quit();
        detector_thread_.wait(2500);
    }

    // 3、对象移回GUI线程后销毁，避免Qt跨线程析构警告。
    for (V4l2Camera *&camera : cameras_) {
        if (!camera) continue;
        camera->moveToThread(QThread::currentThread());
        delete camera;
        camera = nullptr;
    }
    detector_->moveToThread(QThread::currentThread());
    delete detector_;
    detector_ = nullptr;
}

void MainWindow::start() {
    // 先加载模型，再开始四路持续采集。
    detector_thread_.start();
    for (QThread &thread : camera_threads_) thread.start();
}

void MainWindow::onFrame(VideoFramePtr frame) {
    // 显示模块保存四路最新帧；NPU调度器也只保存每路最新帧。
    video_->setFrame(frame);
    detector_->submitFrame(std::move(frame));
}

void MainWindow::onCameraFailure(int channelId,
                                 const QString &message) {
    qWarning().noquote()
        << QString("CAM%1: %2").arg(channelId + 1).arg(message);
}

void MainWindow::onDetectorFailure(const QString &message) {
    qCritical().noquote() << message;
}

