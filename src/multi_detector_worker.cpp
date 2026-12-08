#include "multi_detector_worker.h"

#include "image_utils.h"
#include <QFileInfo>
#include <QMutexLocker>
#include <algorithm>
#include <chrono>
#include <limits>
#include <utility>

MultiDetectorWorker::MultiDetectorWorker(const AppConfig &config,
                                         QObject *parent)
    : QObject(parent), config_(config) {
    for (int i = 0; i < kCameraCount; ++i) {
        results_[i].channel_id = i;
    }
}

MultiDetectorWorker::~MultiDetectorWorker() {
    stop();
}

int64_t MultiDetectorWorker::monotonicNowNs() {
    return std::chrono::duration_cast<std::chrono::nanoseconds>(
               std::chrono::steady_clock::now().time_since_epoch())
        .count();
}

void MultiDetectorWorker::submitFrame(VideoFramePtr frame) {
    if (!frame || frame->channel_id < 0 ||
        frame->channel_id >= kCameraCount) return;

    // C++11不保证赋值两侧顺序，因此移动shared_ptr前先保存通道号。
    const int channel = frame->channel_id;
    QMutexLocker lock(&mutex_);
    latest_[channel] = std::move(frame);
}

void MultiDetectorWorker::start() {
    if (!QFileInfo::exists(config_.model_path)) {
        emit failed(QString::fromUtf8("RKNN模型不存在: ") +
                    config_.model_path);
        return;
    }

    const QByteArray modelPath =
        QFileInfo(config_.model_path).absoluteFilePath().toLocal8Bit();
    if (init_yolov5_model(modelPath.constData(), &context_) != 0) {
        emit failed("init_yolov5_model failed");
        return;
    }
    initialized_ = true;
    last_switch_ns_ = monotonicNowNs();
    emit selectedChannelChanged(0);

    /*
     * 定时器只限制“最多何时尝试一次推理”。
     * 具体选哪一路由selectDueChannel根据10/5 FPS目标决定。
     */
    const int intervalMs =
        std::max(1, 1000 / std::max(1, config_.total_max_fps));
    timer_ = new QTimer(this);
    timer_->setTimerType(Qt::PreciseTimer);
    timer_->setInterval(intervalMs);
    connect(timer_, &QTimer::timeout,
            this, &MultiDetectorWorker::processScheduledFrame);
    timer_->start();
}

void MultiDetectorWorker::stop() {
    if (timer_) {
        timer_->stop();
        timer_->deleteLater();
        timer_ = nullptr;
    }
    if (initialized_) {
        release_yolov5_model(&context_);
        initialized_ = false;
    }
}

void MultiDetectorWorker::onChannelStateChanged(int channelId, bool online) {
    if (channelId < 0 || channelId >= kCameraCount) return;

    QMutexLocker lock(&mutex_);
    online_[channelId] = online;
    if (!online) {
        latest_[channelId].reset();
        processed_sequence_[channelId] = 0;
        trackers_[channelId].reset();
        results_[channelId].persons.clear();
        results_[channelId].completed_ns = 0;
        last_inference_ns_[channelId] = 0;
        last_person_ns_[channelId] = 0;

        // 当前告警通道掉线时立即回到固定默认通道CAM1。
        if (selected_channel_ == channelId && channelId != 0) {
            switchTo(0, monotonicNowNs());
        }
    }
}

int MultiDetectorWorker::selectDueChannel(int64_t nowNs) {
    QMutexLocker lock(&mutex_);

    int bestChannel = -1;
    double bestUrgency = -1.0;

    for (int channel = 0; channel < kCameraCount; ++channel) {
        const VideoFramePtr &frame = latest_[channel];
        if (!online_[channel] || !frame ||
            frame->sequence == processed_sequence_[channel]) {
            continue;
        }

        const int targetFps =
            channel == selected_channel_
                ? config_.active_target_fps
                : config_.background_target_fps;
        const int64_t desiredPeriodNs =
            1000000000LL / std::max(1, targetFps);
        const int64_t elapsedNs =
            last_inference_ns_[channel] == 0
                ? std::numeric_limits<int64_t>::max() / 4
                : nowNs - last_inference_ns_[channel];

        /*
         * urgency=已经等待时间/目标周期。
         * 数值越大说明该通道越“欠推理”，可自然实现10/5/5/5的比例。
         */
        const double urgency =
            double(elapsedNs) / double(desiredPeriodNs);
        if (urgency > bestUrgency) {
            bestUrgency = urgency;
            bestChannel = channel;
        }
    }

    // 尚未达到目标周期时本次定时器不推理，避免超过总目标帧率。
    if (bestChannel >= 0 && bestUrgency < 0.90) return -1;
    return bestChannel;
}

void MultiDetectorWorker::processScheduledFrame() {
    if (!initialized_) return;

    const int64_t nowNs = monotonicNowNs();
    const int channel = selectDueChannel(nowNs);
    if (channel < 0) return;

    VideoFramePtr frame;
    {
        QMutexLocker lock(&mutex_);
        frame = latest_[channel];
        if (!frame || frame->sequence == processed_sequence_[channel]) return;
        processed_sequence_[channel] = frame->sequence;
        last_inference_ns_[channel] = nowNs;
    }

    ChannelDetectionFrame result = inferFrame(frame);
    {
        QMutexLocker lock(&mutex_);
        results_[channel] = result;
        if (!result.persons.empty()) {
            last_person_ns_[channel] = result.completed_ns;
        }
    }

    emit detectionsReady(result);
    evaluateChannelSwitch(channel, result.completed_ns);
}

ChannelDetectionFrame MultiDetectorWorker::inferFrame(
    const VideoFramePtr &frame) {
    ChannelDetectionFrame result;
    result.channel_id = frame->channel_id;
    result.source_sequence = frame->sequence;
    result.completed_ns = monotonicNowNs();

    image_buffer_t image{};
    image.width = frame->width;
    image.height = frame->height;
    image.width_stride = frame->width;
    image.height_stride = frame->height;
    image.format = IMAGE_FORMAT_YUV420SP_NV12;
    image.virt_addr = const_cast<uint8_t *>(frame->nv12.data());
    image.size = frame->nv12.size();
    image.fd = -1;

    object_detect_result_list raw{};
    if (inference_yolov5_model(&context_, &image, &raw) != 0) {
        emit failed(QString("CAM%1 inference failed")
                        .arg(frame->channel_id + 1));
        return result;
    }

    std::vector<PersonDetection> persons;
    for (int i = 0; i < raw.count; ++i) {
        const auto &source = raw.results[i];
        if (source.cls_id != 0 || source.prop < config_.confidence) {
            continue; // 只保留COCO person类别。
        }

        PersonDetection person;
        person.confidence = source.prop;
        person.box = QRectF(
            source.box.left, source.box.top,
            source.box.right - source.box.left,
            source.box.bottom - source.box.top);
        persons.push_back(person);
    }

    result.persons =
        trackers_[frame->channel_id].update(persons);
    result.completed_ns = monotonicNowNs();
    return result;
}

int MultiDetectorWorker::effectivePersonCount(
    int channelId, int64_t nowNs) const {
    if (channelId < 0 || channelId >= kCameraCount ||
        !online_[channelId]) return 0;

    const ChannelDetectionFrame &result = results_[channelId];
    const int64_t freshnessNs =
        int64_t(config_.result_freshness_ms) * 1000000LL;
    if (result.completed_ns == 0 ||
        nowNs - result.completed_ns > freshnessNs) {
        return 0; // 过期结果不能继续参与人数仲裁。
    }
    return static_cast<int>(result.persons.size());
}

void MultiDetectorWorker::evaluateChannelSwitch(
    int updatedChannel, int64_t nowNs) {
    QMutexLocker lock(&mutex_);

    std::array<int, kCameraCount> counts{{0, 0, 0, 0}};
    for (int i = 0; i < kCameraCount; ++i) {
        counts[i] = effectivePersonCount(i, nowNs);
    }

    const int currentCount = counts[selected_channel_];
    int bestChannel = selected_channel_;
    int bestCount = currentCount;
    for (int i = 0; i < kCameraCount; ++i) {
        if (counts[i] > bestCount) {
            bestCount = counts[i];
            bestChannel = i;
        }
    }

    /*
     * 人数相同保持当前通道。只有严格更多的人数才成为切换候选，
     * 从根本上避免两个通道人数相同时反复跳屏。
     */
    if (bestCount <= currentCount || bestChannel == selected_channel_) {
        candidate_channel_ = -1;
        candidate_confirmations_ = 0;

        // 当前无人超过3秒且所有通道都无人，回到固定默认CAM1。
        const int64_t holdNs =
            int64_t(config_.no_person_hold_ms) * 1000000LL;
        const bool holdExpired =
            last_person_ns_[selected_channel_] == 0 ||
            nowNs - last_person_ns_[selected_channel_] >= holdNs;
        if (currentCount == 0 && bestCount == 0 &&
            holdExpired && selected_channel_ != 0) {
            switchTo(0, nowNs);
        }
        return;
    }

    /*
     * 当前通道刚失去人物时先保持3秒。
     * 当前仍有人但其他通道人更多，则无需等待3秒，只受2秒最短切换间隔约束。
     */
    if (currentCount == 0) {
        const int64_t holdNs =
            int64_t(config_.no_person_hold_ms) * 1000000LL;
        if (last_person_ns_[selected_channel_] != 0 &&
            nowNs - last_person_ns_[selected_channel_] < holdNs) {
            return;
        }
    }

    // 只有候选通道产生新的检测结果时才增加确认次数。
    if (bestChannel != updatedChannel) return;
    if (candidate_channel_ != bestChannel ||
        candidate_result_ns_ == results_[bestChannel].completed_ns) {
        if (candidate_channel_ != bestChannel) {
            candidate_channel_ = bestChannel;
            candidate_confirmations_ = 0;
        }
    }
    if (candidate_result_ns_ != results_[bestChannel].completed_ns) {
        candidate_result_ns_ = results_[bestChannel].completed_ns;
        ++candidate_confirmations_;
    }

    const int64_t minimumNs =
        int64_t(config_.minimum_switch_interval_ms) * 1000000LL;
    if (candidate_confirmations_ >= config_.candidate_confirmations &&
        nowNs - last_switch_ns_ >= minimumNs) {
        switchTo(bestChannel, nowNs);
    }
}

void MultiDetectorWorker::switchTo(int channelId, int64_t nowNs) {
    if (channelId < 0 || channelId >= kCameraCount ||
        channelId == selected_channel_) return;

    selected_channel_ = channelId;
    last_switch_ns_ = nowNs;
    candidate_channel_ = -1;
    candidate_confirmations_ = 0;
    candidate_result_ns_ = 0;
    emit selectedChannelChanged(channelId);
}
