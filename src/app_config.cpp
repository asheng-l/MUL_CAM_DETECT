#include "app_config.h"
#include <QFileInfo>
#include <QSettings>

namespace {
CameraConfig loadCamera(QSettings &s, int index) {
    // camera1~camera4分别映射到/dev/video0~/dev/video3。
    const QString group = QString("camera%1").arg(index + 1);
    CameraConfig c;
    c.channel_id = index;
    c.device = s.value(group + "/device",
                       QString("/dev/video%1").arg(index)).toString();
    c.name = s.value(group + "/name",
                     QString("CAM%1").arg(index + 1)).toString();
    c.width = s.value(group + "/width", 1920).toInt();
    c.height = s.value(group + "/height", 1080).toInt();
    c.fps = s.value(group + "/fps", 25).toInt();
    c.buffers = s.value(group + "/buffers", 4).toInt();
    return c;
}
}

AppConfig AppConfig::load(const QString &path, QString *error) {
    // 1、配置文件不存在时返回默认对象，并通知main停止启动。
    AppConfig c;
    if (!QFileInfo::exists(path)) {
        if (error) *error = QString::fromUtf8("配置文件不存在: ") + path;
        return c;
    }

    QSettings s(path, QSettings::IniFormat);
    // Qt 5必须显式指定INI为UTF-8，保证中文配置稳定。
    s.setIniCodec("UTF-8");

    // 2、读取并验证四路摄像头参数。
    for (int i = 0; i < kCameraCount; ++i) {
        c.cameras[i] = loadCamera(s, i);
        if (c.cameras[i].width <= 0 || c.cameras[i].height <= 0 ||
            c.cameras[i].fps <= 0 || c.cameras[i].buffers < 2) {
            if (error) *error = QString::fromUtf8("摄像头配置无效");
        }
    }

    c.model_path = s.value("detector/model", c.model_path).toString();
    c.confidence = s.value("detector/confidence", c.confidence).toFloat();
    c.total_max_fps = s.value("detector/total_max_fps", c.total_max_fps).toInt();
    c.active_target_fps = s.value("detector/active_target_fps", c.active_target_fps).toInt();
    c.background_target_fps = s.value("detector/background_target_fps", c.background_target_fps).toInt();

    c.no_person_hold_ms = s.value("switch/no_person_hold_ms", c.no_person_hold_ms).toInt();
    c.minimum_switch_interval_ms = s.value("switch/minimum_switch_interval_ms", c.minimum_switch_interval_ms).toInt();
    c.candidate_confirmations = s.value("switch/candidate_confirmations", c.candidate_confirmations).toInt();
    c.result_freshness_ms = s.value("switch/result_freshness_ms", c.result_freshness_ms).toInt();

    c.fullscreen = s.value("display/fullscreen", c.fullscreen).toBool();
    c.hide_cursor = s.value("display/hide_cursor", c.hide_cursor).toBool();
    c.person_color = QColor(s.value("display/person_color", c.person_color.name()).toString());
    c.alarm_border_color = QColor(s.value("display/alarm_border_color", c.alarm_border_color.name()).toString());
    c.alarm_border_width = s.value("display/alarm_border_width", c.alarm_border_width).toInt();
    c.channel_color = QColor(s.value("display/channel_color", c.channel_color.name()).toString());
    c.fps_color = QColor(s.value("display/fps_color", c.fps_color.name()).toString());
    c.font_family = s.value("display/font_family", c.font_family).toString();
    c.channel_font_pixels = s.value("display/channel_font_pixels", c.channel_font_pixels).toInt();
    c.fps_font_pixels = s.value("display/fps_font_pixels", c.fps_font_pixels).toInt();
    c.person_font_pixels = s.value("display/person_font_pixels", c.person_font_pixels).toInt();
    c.no_signal_text = s.value("display/no_signal_text", c.no_signal_text).toString();

    if (c.total_max_fps <= 0 || c.active_target_fps <= 0 ||
        c.background_target_fps <= 0 || c.candidate_confirmations <= 0) {
        if (error) *error = QString::fromUtf8("检测或切换参数无效");
    }
    return c;
}

    // 3、读取模型、总吞吐和前后台通道目标检测帧率。
    // 4、读取人数仲裁的保持、确认、最短间隔和结果新鲜度。
    // 5、读取显示颜色、边框宽度和QLabel字体。
    // 6、调度与状态机参数必须为正数。
