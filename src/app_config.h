#pragma once

#include "types.h"
#include <QColor>
#include <QString>
#include <array>

struct AppConfig {
    // 1、四路摄像头，数组下标0~3对应CAM1~CAM4。
    std::array<CameraConfig, kCameraCount> cameras;

    // 2、RKNN模型和动态推理调度参数。
    QString model_path = "./model/yolov5n.rknn";
    float confidence = 0.40f;
    int total_max_fps = 25;
    int active_target_fps = 10;
    int background_target_fps = 5;

    // 3、告警通道切换状态机参数。
    int no_person_hold_ms = 3000;
    int minimum_switch_interval_ms = 2000;
    int candidate_confirmations = 2;
    int result_freshness_ms = 1200;

    // 4、全屏显示、红色告警和QLabel字体参数。
    bool fullscreen = true;
    bool hide_cursor = true;
    QColor person_color = QColor("#ff3030");
    QColor alarm_border_color = QColor("#ff0000");
    int alarm_border_width = 8;
    QColor channel_color = QColor("#00d26a");
    QColor fps_color = QColor("#ffffff");
    QString font_family = "WenQuanYi Zen Hei";
    int channel_font_pixels = 30;
    int fps_font_pixels = 22;
    int person_font_pixels = 19;
    QString no_signal_text = "no signal";

    // 从UTF-8 INI文件加载全部参数，并检查基本有效性。
    static AppConfig load(const QString &path, QString *error);
};

