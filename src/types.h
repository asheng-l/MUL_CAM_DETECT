#pragma once

#include <QMetaType>
#include <QRectF>
#include <QString>
#include <cstdint>
#include <memory>
#include <vector>

constexpr int kCameraCount = 4;

// 一路固定摄像头的启动参数。
struct CameraConfig {
    int channel_id = 0;
    QString device;
    QString name;
    int width = 1920;
    int height = 1080;
    int fps = 25;
    int buffers = 4;
};

/*
 * 一帧连续NV12图像。
 * channel_id说明帧来自哪一路；sequence在每路内部独立递增。
 */
struct VideoFrame {
    int channel_id = 0;
    int width = 0;
    int height = 0;
    uint64_t sequence = 0;
    int64_t timestamp_ns = 0;
    std::vector<uint8_t> nv12;
};
using VideoFramePtr = std::shared_ptr<const VideoFrame>;

// 四路版本只检测人物，不再处理车辆类别。
struct PersonDetection {
    QRectF box;             // 原始1920x1080图像坐标。
    float confidence = 0.0f;
    int track_id = 0;       // 连续可见期间的内部编号。
    int distance_rank = 0;  // 当前画面按近到远显示的“人物 #N”。
};

// 某一路一次推理完成后的全部人物结果。
struct ChannelDetectionFrame {
    int channel_id = 0;
    uint64_t source_sequence = 0;
    int64_t completed_ns = 0;
    std::vector<PersonDetection> persons;
};

Q_DECLARE_METATYPE(VideoFramePtr)
Q_DECLARE_METATYPE(ChannelDetectionFrame)

