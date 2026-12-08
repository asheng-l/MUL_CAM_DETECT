# MUL_CAM_DETECT

RK3588四路人物检测与自动告警切换工程。

## 功能

- 固定映射：CAM1=`/dev/video0`、CAM2=`/dev/video1`、
  CAM3=`/dev/video2`、CAM4=`/dev/video3`。
- 四路均以1920×1080 NV12、25 FPS采集。
- 默认全屏显示CAM1，画面按单路方案保持16:9比例。
- 只检测人物，不检测车辆。
- 自动选择人数最多的通道全屏显示。
- 人数相同时保持当前通道。
- 候选通道连续确认2次，且切换间隔至少2秒。
- 当前通道人物消失后保持3秒；全部无人则回到CAM1。
- 当前全屏通道约10 FPS检测，其他通道各约5 FPS检测。
- 人物使用红色框，界面边缘显示8像素红色告警框。
- 左上角显示CAM1~CAM4，右上角显示当前画面实际FPS。
- 每个人使用独立QLabel显示“人物 #N”，编号规则沿用单路工程。

## 编译

复制到Ubuntu虚拟机后：

```bash
cd ~/MUL_CAM_DETECT
chmod +x scripts/*.sh
bash scripts/build-rk3588.sh
bash scripts/package-rk3588.sh
```

生成：

```text
package/multi-camera-detect-rk3588.tar.gz
```

## 阅读顺序

1. `src/main.cpp`
2. `src/main_window.*`
3. `src/v4l2_camera.*`
4. `src/multi_detector_worker.*`
5. `src/visible_target_tracker.*`
6. `src/alarm_video_widget.*`
7. `docs/工程流程.md`

