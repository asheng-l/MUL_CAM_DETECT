#pragma once

#include "app_config.h"
#include "types.h"

#include <QElapsedTimer>
#include <QOpenGLFunctions>
#include <QOpenGLShaderProgram>
#include <QOpenGLWidget>
#include <QTimer>
#include <array>
#include <vector>

class QLabel;
class QPainter;
class QResizeEvent;

/*
 * AlarmVideoWidget只显示selected_channel_对应的一路全屏画面。
 *
 * 视频和红框在paintGL中绘制；CAM、FPS、人物编号和no signal全部使用
 * 独立QLabel子控件，避免Qt 5.12 + EGLFS + Mali下文字纹理镜像。
 */
class AlarmVideoWidget : public QOpenGLWidget,
                         protected QOpenGLFunctions {
    Q_OBJECT

public:
    explicit AlarmVideoWidget(const AppConfig &config,
                              QWidget *parent = nullptr);

public slots:
    void setFrame(VideoFramePtr frame);
    void setDetections(const ChannelDetectionFrame &result);
    void setChannelOnline(int channelId, bool online);
    void setSelectedChannel(int channelId);

protected:
    void initializeGL() override;
    void paintGL() override;
    void resizeEvent(QResizeEvent *event) override;

private:
    QRectF videoRect() const;
    bool selectedFrameUsable() const;
    void drawNv12Frame(const QRectF &target);
    void drawAlarmBoxes(QPainter &painter, const QRectF &target);
    void updateFixedLabels();
    void updatePersonLabels();
    QLabel *obtainPersonLabel(int index);

    AppConfig config_;
    int selected_channel_ = 0;
    std::array<VideoFramePtr, kCameraCount> frames_;
    std::array<ChannelDetectionFrame, kCameraCount> detections_;
    std::array<bool, kCameraCount> online_{{false, false, false, false}};
    std::array<QElapsedTimer, kCameraCount> frame_age_;

    QOpenGLShaderProgram program_;
    GLuint textures_[2]{0, 0};

    QLabel *channel_label_ = nullptr;
    QLabel *fps_label_ = nullptr;
    QLabel *no_signal_label_ = nullptr;
    std::vector<QLabel *> person_labels_;

    QElapsedTimer display_fps_timer_;
    int display_frames_ = 0;
    int display_fps_ = 0;
};

