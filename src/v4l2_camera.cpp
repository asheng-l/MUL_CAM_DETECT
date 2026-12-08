#include "v4l2_camera.h"

#include <QByteArray>
#include <QThread>
#include <cerrno>
#include <chrono>
#include <cstring>
#include <fcntl.h>
#include <linux/videodev2.h>
#include <poll.h>
#include <sys/ioctl.h>
#include <sys/mman.h>
#include <unistd.h>

namespace {
bool xioctl(int fd, unsigned long request, void *arg) {
    int result;
    do {
        result = ::ioctl(fd, request, arg);
    } while (result < 0 && errno == EINTR);
    return result == 0;
}

QString systemError(const char *operation) {
    return QString::fromLatin1(operation) + ": " +
           QString::fromLocal8Bit(std::strerror(errno));
}
}

V4l2Camera::V4l2Camera(const CameraConfig &config, QObject *parent)
    : QObject(parent), config_(config) {}

V4l2Camera::~V4l2Camera() {
    requestStop();
    closeDevice();
}

void V4l2Camera::requestStop() {
    stop_.store(true);
}

bool V4l2Camera::openDevice(QString *error) {
    // 1、以非阻塞方式打开对应设备，poll负责等待新帧。
    const QByteArray path = config_.device.toLocal8Bit();
    fd_ = ::open(path.constData(), O_RDWR | O_NONBLOCK | O_CLOEXEC);
    if (fd_ < 0) {
        *error = systemError("open camera");
        return false;
    }

    // 2、四路设备均要求支持V4L2多平面采集。
    v4l2_capability capability{};
    if (!xioctl(fd_, VIDIOC_QUERYCAP, &capability) ||
        !(capability.device_caps & V4L2_CAP_VIDEO_CAPTURE_MPLANE)) {
        *error = "camera does not support multiplanar capture";
        return false;
    }

    // 3、请求1920x1080 NV12，显示和RGA预处理都直接使用NV12。
    v4l2_format format{};
    format.type = V4L2_BUF_TYPE_VIDEO_CAPTURE_MPLANE;
    format.fmt.pix_mp.width = config_.width;
    format.fmt.pix_mp.height = config_.height;
    format.fmt.pix_mp.pixelformat = V4L2_PIX_FMT_NV12;
    format.fmt.pix_mp.field = V4L2_FIELD_NONE;
    if (!xioctl(fd_, VIDIOC_S_FMT, &format)) {
        *error = systemError("VIDIOC_S_FMT");
        return false;
    }
    if (static_cast<int>(format.fmt.pix_mp.width) != config_.width ||
        static_cast<int>(format.fmt.pix_mp.height) != config_.height ||
        format.fmt.pix_mp.pixelformat != V4L2_PIX_FMT_NV12) {
        *error = "driver rejected requested NV12 format";
        return false;
    }

    const int planeCount = format.fmt.pix_mp.num_planes;
    y_stride_ = format.fmt.pix_mp.plane_fmt[0].bytesperline;
    uv_stride_ = planeCount > 1
                     ? format.fmt.pix_mp.plane_fmt[1].bytesperline
                     : y_stride_;

    // 4、请求25 FPS，显示刷新率会在GUI中独立统计。
    v4l2_streamparm parameter{};
    parameter.type = V4L2_BUF_TYPE_VIDEO_CAPTURE_MPLANE;
    parameter.parm.capture.timeperframe.numerator = 1;
    parameter.parm.capture.timeperframe.denominator = config_.fps;
    xioctl(fd_, VIDIOC_S_PARM, &parameter);

    // 5、申请并映射驱动环形缓冲区。
    v4l2_requestbuffers request{};
    request.count = config_.buffers;
    request.type = V4L2_BUF_TYPE_VIDEO_CAPTURE_MPLANE;
    request.memory = V4L2_MEMORY_MMAP;
    if (!xioctl(fd_, VIDIOC_REQBUFS, &request) || request.count < 2) {
        *error = systemError("VIDIOC_REQBUFS");
        return false;
    }

    buffers_.resize(request.count);
    for (unsigned int i = 0; i < request.count; ++i) {
        v4l2_buffer buffer{};
        v4l2_plane planes[VIDEO_MAX_PLANES]{};
        buffer.type = request.type;
        buffer.memory = request.memory;
        buffer.index = i;
        buffer.length = VIDEO_MAX_PLANES;
        buffer.m.planes = planes;

        if (!xioctl(fd_, VIDIOC_QUERYBUF, &buffer)) {
            *error = systemError("VIDIOC_QUERYBUF");
            return false;
        }

        buffers_[i].planes.resize(buffer.length);
        for (unsigned int p = 0; p < buffer.length; ++p) {
            void *address = mmap(nullptr, planes[p].length,
                                 PROT_READ | PROT_WRITE, MAP_SHARED,
                                 fd_, planes[p].m.mem_offset);
            if (address == MAP_FAILED) {
                *error = systemError("mmap");
                return false;
            }
            buffers_[i].planes[p].addr = address;
            buffers_[i].planes[p].length = planes[p].length;
        }

        if (!xioctl(fd_, VIDIOC_QBUF, &buffer)) {
            *error = systemError("VIDIOC_QBUF");
            return false;
        }
    }

    v4l2_buf_type type = V4L2_BUF_TYPE_VIDEO_CAPTURE_MPLANE;
    if (!xioctl(fd_, VIDIOC_STREAMON, &type)) {
        *error = systemError("VIDIOC_STREAMON");
        return false;
    }
    streaming_ = true;
    return true;
}

bool V4l2Camera::copyFrame(const void *const *planes, int count,
                           VideoFrame *out) const {
    const int width = config_.width;
    const int height = config_.height;
    out->nv12.resize(static_cast<size_t>(width) * height * 3 / 2);

    uint8_t *dstY = out->nv12.data();
    uint8_t *dstUV = dstY + static_cast<size_t>(width) * height;
    const uint8_t *srcY = static_cast<const uint8_t *>(planes[0]);
    const uint8_t *srcUV =
        count > 1
            ? static_cast<const uint8_t *>(planes[1])
            : srcY + static_cast<size_t>(y_stride_) * height;

    // 逐行复制去掉驱动stride填充，使OpenGL和RGA收到连续NV12。
    for (int y = 0; y < height; ++y) {
        std::memcpy(dstY + static_cast<size_t>(y) * width,
                    srcY + static_cast<size_t>(y) * y_stride_, width);
    }
    for (int y = 0; y < height / 2; ++y) {
        std::memcpy(dstUV + static_cast<size_t>(y) * width,
                    srcUV + static_cast<size_t>(y) * uv_stride_, width);
    }
    return true;
}

bool V4l2Camera::waitForRetry(int milliseconds) {
    for (int elapsed = 0; elapsed < milliseconds && !stop_.load();
         elapsed += 50) {
        QThread::msleep(50);
    }
    return !stop_.load();
}

void V4l2Camera::captureLoop() {
    uint64_t sequence = 0;

    // 外层循环负责断线重连，失败后每秒重新打开对应设备。
    while (!stop_.load()) {
        QString error;
        emit signalStateChanged(config_.channel_id, false);
        if (!openDevice(&error)) {
            emit failed(config_.channel_id, error);
            closeDevice();
            if (!waitForRetry(1000)) break;
            continue;
        }

        emit signalStateChanged(config_.channel_id, true);
        bool reconnect = false;

        while (!stop_.load() && !reconnect) {
            pollfd descriptor{fd_, POLLIN, 0};
            const int pollResult = ::poll(&descriptor, 1, 500);
            if (pollResult < 0) {
                if (errno == EINTR) continue;
                emit failed(config_.channel_id, systemError("poll"));
                reconnect = true;
                continue;
            }
            if (pollResult == 0 ||
                (descriptor.revents & (POLLERR | POLLHUP | POLLNVAL))) {
                emit failed(config_.channel_id, "video signal timeout");
                reconnect = true;
                continue;
            }

            v4l2_buffer buffer{};
            v4l2_plane planes[VIDEO_MAX_PLANES]{};
            buffer.type = V4L2_BUF_TYPE_VIDEO_CAPTURE_MPLANE;
            buffer.memory = V4L2_MEMORY_MMAP;
            buffer.length = VIDEO_MAX_PLANES;
            buffer.m.planes = planes;
            if (!xioctl(fd_, VIDIOC_DQBUF, &buffer)) {
                if (errno == EAGAIN) continue;
                emit failed(config_.channel_id, systemError("VIDIOC_DQBUF"));
                reconnect = true;
                continue;
            }

            auto frame = std::make_shared<VideoFrame>();
            frame->channel_id = config_.channel_id;
            frame->width = config_.width;
            frame->height = config_.height;
            frame->sequence = ++sequence;
            frame->timestamp_ns =
                std::chrono::duration_cast<std::chrono::nanoseconds>(
                    std::chrono::steady_clock::now().time_since_epoch())
                    .count();

            const void *addresses[VIDEO_MAX_PLANES]{};
            for (unsigned int p = 0; p < buffer.length; ++p) {
                addresses[p] = buffers_[buffer.index].planes[p].addr;
            }
            copyFrame(addresses, buffer.length, frame.get());
            emit frameReady(frame);

            if (!xioctl(fd_, VIDIOC_QBUF, &buffer)) {
                emit failed(config_.channel_id, systemError("VIDIOC_QBUF"));
                reconnect = true;
            }
        }

        emit signalStateChanged(config_.channel_id, false);
        closeDevice();
        if (!stop_.load() && !waitForRetry(1000)) break;
    }

    emit signalStateChanged(config_.channel_id, false);
    closeDevice();
    emit stopped(config_.channel_id);
}

void V4l2Camera::closeDevice() {
    if (fd_ < 0) return;
    if (streaming_) {
        v4l2_buf_type type = V4L2_BUF_TYPE_VIDEO_CAPTURE_MPLANE;
        xioctl(fd_, VIDIOC_STREAMOFF, &type);
        streaming_ = false;
    }
    for (Buffer &buffer : buffers_) {
        for (Plane &plane : buffer.planes) {
            if (plane.addr && plane.addr != MAP_FAILED) {
                munmap(plane.addr, plane.length);
            }
        }
    }
    buffers_.clear();
    ::close(fd_);
    fd_ = -1;
}
