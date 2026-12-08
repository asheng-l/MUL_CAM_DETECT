#pragma once

#include "app_config.h"
#include "types.h"
#include "visible_target_tracker.h"
#include "yolov5.h"

#include <QMutex>
#include <QObject>
#include <QTimer>
#include <array>

/*
 * MultiDetectorWorker持有唯一的RKNN上下文，并在四路最新帧之间动态调度。
 *
 * 调度目标：
 *   当前全屏通道约10次/秒；
 *   其他三个后台通道各约5次/秒；
 *   合计不超过25次/秒。
 *
 * 每路拥有独立Tracker和人数结果，共用NPU不等于混用检测结果。
 */
class MultiDetectorWorker : public QObject {
    Q_OBJECT

public:
    explicit MultiDetectorWorker(const AppConfig &config,
                                 QObject *parent = nullptr);
    ~MultiDetectorWorker() override;
    void submitFrame(VideoFramePtr frame);

public slots:
    void start();
    void stop();
    void onChannelStateChanged(int channelId, bool online);

signals:
    void detectionsReady(ChannelDetectionFrame result);
    void selectedChannelChanged(int channelId);
    void failed(QString message);

private slots:
    void processScheduledFrame();

private:
    static int64_t monotonicNowNs();
    int selectDueChannel(int64_t nowNs);
    ChannelDetectionFrame inferFrame(const VideoFramePtr &frame);
    int effectivePersonCount(int channelId, int64_t nowNs) const;
    void evaluateChannelSwitch(int updatedChannel, int64_t nowNs);
    void switchTo(int channelId, int64_t nowNs);

    AppConfig config_;
    QMutex mutex_;
    std::array<VideoFramePtr, kCameraCount> latest_;
    std::array<uint64_t, kCameraCount> processed_sequence_{{0, 0, 0, 0}};
    std::array<bool, kCameraCount> online_{{false, false, false, false}};

    std::array<VisibleTargetTracker, kCameraCount> trackers_;
    std::array<ChannelDetectionFrame, kCameraCount> results_;
    std::array<int64_t, kCameraCount> last_inference_ns_{{0, 0, 0, 0}};
    std::array<int64_t, kCameraCount> last_person_ns_{{0, 0, 0, 0}};

    int selected_channel_ = 0;
    int candidate_channel_ = -1;
    int candidate_confirmations_ = 0;
    int64_t candidate_result_ns_ = 0;
    int64_t last_switch_ns_ = 0;

    QTimer *timer_ = nullptr;
    bool initialized_ = false;
    rknn_app_context_t context_{};
};

