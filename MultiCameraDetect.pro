QT += core gui widgets opengl
CONFIG += c++11 release
CONFIG -= app_bundle
TEMPLATE = app
TARGET = multi_camera_detect

MODEL_ZOO_ROOT = $$(RKNN_MODEL_ZOO)
isEmpty(MODEL_ZOO_ROOT): MODEL_ZOO_ROOT = /home/lps/rknn-deploy/src/rknn_model_zoo-1.6.0

Y5_ROOT = $$MODEL_ZOO_ROOT/examples/yolov5
RKNPU_ROOT = $$MODEL_ZOO_ROOT/3rdparty/rknpu2
RGA_ROOT = $$MODEL_ZOO_ROOT/3rdparty/librga
JPEG_ROOT = $$MODEL_ZOO_ROOT/3rdparty/jpeg_turbo

INCLUDEPATH += \
    $$PWD/src \
    $$Y5_ROOT/cpp \
    $$Y5_ROOT/cpp/rknpu2 \
    $$MODEL_ZOO_ROOT/utils \
    $$RKNPU_ROOT/include \
    $$RGA_ROOT/include \
    $$JPEG_ROOT/include \
    $$MODEL_ZOO_ROOT/3rdparty/stb_image

SOURCES += \
    src/main.cpp \
    src/app_config.cpp \
    src/v4l2_camera.cpp \
    src/visible_target_tracker.cpp \
    src/multi_detector_worker.cpp \
    src/alarm_video_widget.cpp \
    src/main_window.cpp \
    $$Y5_ROOT/cpp/rknpu2/yolov5.cc \
    $$Y5_ROOT/cpp/postprocess.cc \
    $$MODEL_ZOO_ROOT/utils/file_utils.c \
    $$MODEL_ZOO_ROOT/utils/image_utils.c

HEADERS += \
    src/types.h \
    src/app_config.h \
    src/v4l2_camera.h \
    src/visible_target_tracker.h \
    src/multi_detector_worker.h \
    src/alarm_video_widget.h \
    src/main_window.h

LIBS += \
    -L$$RKNPU_ROOT/Linux/aarch64 -lrknnrt \
    -L$$RGA_ROOT/Linux/aarch64 -lrga \
    -L$$JPEG_ROOT/Linux/aarch64 -lturbojpeg \
    -lpthread -ldl

QMAKE_CXXFLAGS += -O3 -pthread -finput-charset=UTF-8 -fexec-charset=UTF-8
QMAKE_CFLAGS += -O3 -finput-charset=UTF-8 -fexec-charset=UTF-8
QMAKE_LFLAGS += -Wl,-rpath,'\$$ORIGIN/lib'

