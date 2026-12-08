#include "alarm_video_widget.h"

#include <QFont>
#include <QFontMetrics>
#include <QLabel>
#include <QPainter>
#include <QPalette>
#include <QResizeEvent>
#include <QtGlobal>
#include <algorithm>

namespace {
void configureOverlayLabel(QLabel *label, const QFont &font,
                           const QColor &color) {
    label->setFont(font);
    label->setTextFormat(Qt::PlainText);
    label->setAlignment(Qt::AlignCenter);
    label->setAttribute(Qt::WA_TransparentForMouseEvents);
    label->setAttribute(Qt::WA_TranslucentBackground);
    label->setAutoFillBackground(false);
    QPalette palette = label->palette();
    palette.setColor(QPalette::WindowText, color);
    label->setPalette(palette);
    label->raise();
}
}

AlarmVideoWidget::AlarmVideoWidget(const AppConfig &config, QWidget *parent)
    : QOpenGLWidget(parent), config_(config) {
    setAutoFillBackground(false);
    display_fps_timer_.start();
    for (int i = 0; i < kCameraCount; ++i) {
        detections_[i].channel_id = i;
    }

    // 左上角CAM名称。
    QFont channelFont(config_.font_family);
    channelFont.setPixelSize(config_.channel_font_pixels);
    channelFont.setBold(true);
    channel_label_ = new QLabel(this);
    configureOverlayLabel(channel_label_, channelFont,
                          config_.channel_color);
    channel_label_->setAlignment(Qt::AlignLeft | Qt::AlignVCenter);

    // 右上角实际显示刷新率。
    QFont fpsFont(config_.font_family);
    fpsFont.setPixelSize(config_.fps_font_pixels);
    fpsFont.setBold(true);
    fps_label_ = new QLabel(this);
    configureOverlayLabel(fps_label_, fpsFont, config_.fps_color);
    fps_label_->setAlignment(Qt::AlignRight | Qt::AlignVCenter);

    // 当前通道没有可用帧时的提示。
    QFont noSignalFont(config_.font_family);
    noSignalFont.setPixelSize(36);
    noSignalFont.setBold(true);
    no_signal_label_ = new QLabel(config_.no_signal_text, this);
    configureOverlayLabel(no_signal_label_, noSignalFont, Qt::white);

    updateFixedLabels();

    // 显示目标25 FPS，与NPU推理频率解耦。
    QTimer *refreshTimer = new QTimer(this);
    refreshTimer->setTimerType(Qt::PreciseTimer);
    refreshTimer->setInterval(1000 / 25);
    connect(refreshTimer, &QTimer::timeout,
            this, QOverload<>::of(&AlarmVideoWidget::update));
    refreshTimer->start();
}

void AlarmVideoWidget::setFrame(VideoFramePtr frame) {
    if (!frame || frame->channel_id < 0 ||
        frame->channel_id >= kCameraCount) return;
    const int channel = frame->channel_id;
    frames_[channel] = std::move(frame);
    frame_age_[channel].restart();
    if (channel == selected_channel_) updatePersonLabels();
}

void AlarmVideoWidget::setDetections(
    const ChannelDetectionFrame &result) {
    if (result.channel_id < 0 ||
        result.channel_id >= kCameraCount) return;
    detections_[result.channel_id] = result;
    if (result.channel_id == selected_channel_) {
        updatePersonLabels();
    }
}

void AlarmVideoWidget::setChannelOnline(int channelId, bool online) {
    if (channelId < 0 || channelId >= kCameraCount) return;
    online_[channelId] = online;
    if (!online) {
        frames_[channelId].reset();
        detections_[channelId].persons.clear();
    }
    if (channelId == selected_channel_) {
        updatePersonLabels();
        updateFixedLabels();
    }
}

void AlarmVideoWidget::setSelectedChannel(int channelId) {
    if (channelId < 0 || channelId >= kCameraCount ||
        channelId == selected_channel_) return;
    selected_channel_ = channelId;
    updateFixedLabels();
    updatePersonLabels();
    update();
}

void AlarmVideoWidget::resizeEvent(QResizeEvent *event) {
    QOpenGLWidget::resizeEvent(event);
    updateFixedLabels();
    updatePersonLabels();
}

void AlarmVideoWidget::initializeGL() {
    initializeOpenGLFunctions();
    glGenTextures(2, textures_);
    glPixelStorei(GL_UNPACK_ALIGNMENT, 1);

    const char *vertexShader =
        "attribute vec2 pos;"
        "attribute vec2 tex;"
        "varying vec2 uv;"
        "void main(){gl_Position=vec4(pos,0,1);uv=tex;}";
    const char *fragmentShader =
        "precision mediump float;"
        "varying vec2 uv;"
        "uniform sampler2D ytex;"
        "uniform sampler2D uvtex;"
        "void main(){"
        " float y=texture2D(ytex,uv).r;"
        " vec2 c=texture2D(uvtex,uv).ra-vec2(.5,.5);"
        " gl_FragColor=vec4(y+1.402*c.y,"
        " y-.344136*c.x-.714136*c.y,"
        " y+1.772*c.x,1);"
        "}";

    program_.addShaderFromSourceCode(QOpenGLShader::Vertex, vertexShader);
    program_.addShaderFromSourceCode(QOpenGLShader::Fragment, fragmentShader);
    program_.link();

    for (int i = 0; i < 2; ++i) {
        glBindTexture(GL_TEXTURE_2D, textures_[i]);
        glTexParameteri(GL_TEXTURE_2D, GL_TEXTURE_MIN_FILTER, GL_LINEAR);
        glTexParameteri(GL_TEXTURE_2D, GL_TEXTURE_MAG_FILTER, GL_LINEAR);
        glTexParameteri(GL_TEXTURE_2D, GL_TEXTURE_WRAP_S, GL_CLAMP_TO_EDGE);
        glTexParameteri(GL_TEXTURE_2D, GL_TEXTURE_WRAP_T, GL_CLAMP_TO_EDGE);
    }
}

QRectF AlarmVideoWidget::videoRect() const {
    const VideoFramePtr &frame = frames_[selected_channel_];
    if (!frame || frame->width <= 0 || frame->height <= 0) {
        // 未收到帧时按当前固定1920x1080能力计算16:9区域。
        const double scale = std::min(width() / 1920.0,
                                      height() / 1080.0);
        const QSizeF size(1920.0 * scale, 1080.0 * scale);
        return QRectF((width() - size.width()) / 2.0,
                      (height() - size.height()) / 2.0,
                      size.width(), size.height());
    }

    // 单路方案：1024x600中显示约1024x576，上下各约12像素黑边。
    const double scale =
        std::min(width() / double(frame->width),
                 height() / double(frame->height));
    const QSizeF size(frame->width * scale, frame->height * scale);
    return QRectF((width() - size.width()) / 2.0,
                  (height() - size.height()) / 2.0,
                  size.width(), size.height());
}

bool AlarmVideoWidget::selectedFrameUsable() const {
    return online_[selected_channel_] &&
           frames_[selected_channel_] &&
           frame_age_[selected_channel_].isValid() &&
           frame_age_[selected_channel_].elapsed() < 1500;
}

void AlarmVideoWidget::drawNv12Frame(const QRectF &target) {
    const VideoFramePtr &frame = frames_[selected_channel_];
    if (!frame || frame->nv12.empty()) return;

    const float left = float(target.left() / width() * 2.0 - 1.0);
    const float right = float(target.right() / width() * 2.0 - 1.0);
    const float top = float(1.0 - target.top() / height() * 2.0);
    const float bottom = float(1.0 - target.bottom() / height() * 2.0);
    const GLfloat vertices[] = {
        left, bottom, 0, 1, right, bottom, 1, 1,
        left, top, 0, 0, right, top, 1, 0
    };

    program_.bind();
    glActiveTexture(GL_TEXTURE0);
    glBindTexture(GL_TEXTURE_2D, textures_[0]);
    glTexImage2D(GL_TEXTURE_2D, 0, GL_LUMINANCE,
                 frame->width, frame->height, 0,
                 GL_LUMINANCE, GL_UNSIGNED_BYTE,
                 frame->nv12.data());

    glActiveTexture(GL_TEXTURE1);
    glBindTexture(GL_TEXTURE_2D, textures_[1]);
    glTexImage2D(
        GL_TEXTURE_2D, 0, GL_LUMINANCE_ALPHA,
        frame->width / 2, frame->height / 2, 0,
        GL_LUMINANCE_ALPHA, GL_UNSIGNED_BYTE,
        frame->nv12.data() +
            static_cast<size_t>(frame->width) * frame->height);

    program_.setUniformValue("ytex", 0);
    program_.setUniformValue("uvtex", 1);
    const int pos = program_.attributeLocation("pos");
    const int tex = program_.attributeLocation("tex");
    program_.enableAttributeArray(pos);
    program_.enableAttributeArray(tex);
    program_.setAttributeArray(pos, GL_FLOAT,
                               vertices, 2, 4 * sizeof(GLfloat));
    program_.setAttributeArray(tex, GL_FLOAT,
                               vertices + 2, 2, 4 * sizeof(GLfloat));
    glDrawArrays(GL_TRIANGLE_STRIP, 0, 4);
    program_.disableAttributeArray(pos);
    program_.disableAttributeArray(tex);
    program_.release();
}

void AlarmVideoWidget::drawAlarmBoxes(QPainter &painter,
                                      const QRectF &target) {
    const VideoFramePtr &frame = frames_[selected_channel_];
    if (!frame) return;

    const double scaleX = target.width() / frame->width;
    const double scaleY = target.height() / frame->height;
    const auto &persons = detections_[selected_channel_].persons;

    painter.save();
    painter.setClipRect(target);
    painter.setPen(QPen(config_.person_color, 3));
    for (const PersonDetection &person : persons) {
        painter.drawRect(QRectF(
            target.left() + person.box.x() * scaleX,
            target.top() + person.box.y() * scaleY,
            person.box.width() * scaleX,
            person.box.height() * scaleY));
    }
    painter.restore();

    // 当前全屏通道有人时，在整个屏幕边缘画醒目的红色警示框。
    if (!persons.empty()) {
        const qreal half = config_.alarm_border_width / 2.0;
        painter.setPen(QPen(config_.alarm_border_color,
                            config_.alarm_border_width));
        painter.drawRect(QRectF(half, half,
                                width() - config_.alarm_border_width,
                                height() - config_.alarm_border_width));
    }
}

QLabel *AlarmVideoWidget::obtainPersonLabel(int index) {
    while (static_cast<int>(person_labels_.size()) <= index) {
        QLabel *label = new QLabel(this);
        QFont font(config_.font_family);
        font.setPixelSize(config_.person_font_pixels);
        font.setBold(true);
        configureOverlayLabel(label, font, config_.person_color);
        label->setStyleSheet(
            "QLabel { background-color: rgba(0, 0, 0, 175);"
            " padding: 2px 5px; }");
        person_labels_.push_back(label);
    }
    return person_labels_[index];
}

void AlarmVideoWidget::updateFixedLabels() {
    if (!channel_label_ || !fps_label_ || !no_signal_label_) return;
    channel_label_->setText(config_.cameras[selected_channel_].name);
    channel_label_->setGeometry(12, 8,
                                std::max(0, width() / 2 - 20), 48);
    fps_label_->setGeometry(width() / 2, 8,
                            std::max(0, width() / 2 - 12), 42);
    no_signal_label_->setGeometry(rect());
    no_signal_label_->setVisible(!selectedFrameUsable());
    channel_label_->raise();
    fps_label_->raise();
    no_signal_label_->raise();
}

void AlarmVideoWidget::updatePersonLabels() {
    for (QLabel *label : person_labels_) label->hide();
    if (!selectedFrameUsable()) return;

    const VideoFramePtr &frame = frames_[selected_channel_];
    const QRectF target = videoRect();
    const double scaleX = target.width() / frame->width;
    const double scaleY = target.height() / frame->height;
    const auto &persons = detections_[selected_channel_].persons;

    for (size_t i = 0; i < persons.size(); ++i) {
        QLabel *label = obtainPersonLabel(static_cast<int>(i));
        label->setText(QString::fromUtf8("人物 #%1")
                           .arg(persons[i].distance_rank));
        label->adjustSize();

        const QRectF box(
            target.left() + persons[i].box.x() * scaleX,
            target.top() + persons[i].box.y() * scaleY,
            persons[i].box.width() * scaleX,
            persons[i].box.height() * scaleY);

        int x = qRound(box.left());
        int y = qRound(box.top()) - label->height();
        if (y < qRound(target.top())) y = qRound(box.top());
        x = std::max(qRound(target.left()),
                     std::min(x, qRound(target.right()) - label->width()));
        label->move(x, y);
        label->show();
        label->raise();
    }
}

void AlarmVideoWidget::paintGL() {
    QPainter painter(this);
    painter.beginNativePainting();

    glClearColor(0, 0, 0, 1);
    glClear(GL_COLOR_BUFFER_BIT);
    const QRectF target = videoRect();
    const bool usable = selectedFrameUsable();
    if (usable) drawNv12Frame(target);

    painter.endNativePainting();
    painter.setRenderHint(QPainter::Antialiasing);

    if (!usable) {
        // 罕见情况下CAM1也无帧，使用蓝色故障底色。
        painter.fillRect(rect(), QColor(0, 70, 190));
    } else {
        drawAlarmBoxes(painter, target);
    }

    // 统计当前全屏画面的实际Qt/OpenGL刷新率。
    ++display_frames_;
    if (display_fps_timer_.elapsed() >= 1000) {
        display_fps_ = qRound(
            display_frames_ * 1000.0 /
            display_fps_timer_.elapsed());
        display_frames_ = 0;
        display_fps_timer_.restart();
        fps_label_->setText(QString("FPS: %1").arg(display_fps_));
        fps_label_->raise();
    }

    updateFixedLabels();
    updatePersonLabels();
}
