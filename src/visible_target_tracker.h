#pragma once

#include "types.h"
#include <vector>

/*
 * 每路各有一个跟踪器。
 * 目标按检测框底部位置由近到远编号，沿用单路工程规则。
 */
class VisibleTargetTracker {
public:
    std::vector<PersonDetection> update(
        const std::vector<PersonDetection> &detections);
    void reset();

private:
    static double iou(const QRectF &a, const QRectF &b);
    int next_id_ = 1;
    std::vector<PersonDetection> visible_;
};

