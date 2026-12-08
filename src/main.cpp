#include "app_config.h"
#include "main_window.h"
#include "types.h"

#include <QApplication>
#include <QCoreApplication>
#include <QDir>
#include <QSurfaceFormat>
#include <QTextCodec>
#include <QDebug>

int main(int argc, char **argv) {
    // 1、RK3588使用OpenGL ES 2.0，必须在QApplication之前设置。
    QSurfaceFormat format;
    format.setRenderableType(QSurfaceFormat::OpenGLES);
    format.setVersion(2, 0);
    QSurfaceFormat::setDefaultFormat(format);

    // 2、创建Qt GUI应用并统一UTF-8本地编码。
    QApplication application(argc, argv);
    QTextCodec::setCodecForLocale(QTextCodec::codecForName("UTF-8"));
    application.setApplicationName(
        QString::fromUtf8("四路人物告警检测"));

    // 3、注册跨线程队列信号携带的自定义类型。
    qRegisterMetaType<VideoFramePtr>("VideoFramePtr");
    qRegisterMetaType<ChannelDetectionFrame>("ChannelDetectionFrame");

    // 4、默认读取可执行程序目录下的config/app.ini。
    const QString configPath =
        argc > 1
            ? QString::fromLocal8Bit(argv[1])
            : QDir(QCoreApplication::applicationDirPath())
                  .filePath("config/app.ini");

    QString error;
    AppConfig config = AppConfig::load(configPath, &error);
    if (!error.isEmpty()) {
        qCritical().noquote() << error;
        return 2;
    }

    // 5、模型相对路径以可执行程序目录为基准。
    if (QDir::isRelativePath(config.model_path)) {
        config.model_path =
            QDir(QCoreApplication::applicationDirPath())
                .absoluteFilePath(config.model_path);
    }
    if (config.hide_cursor) {
        QApplication::setOverrideCursor(Qt::BlankCursor);
    }

    // 6、默认全屏启动并进入Qt事件循环。
    MainWindow window(config);
    config.fullscreen ? window.showFullScreen() : window.show();
    window.start();
    return application.exec();
}

