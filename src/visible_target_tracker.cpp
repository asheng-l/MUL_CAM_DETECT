#include "visible_target_tracker.h"
#include <algorithm>

double VisibleTargetTracker::iou(const QRectF &a, const QRectF &b) {
    // 交并比越大，两个框越可能是相邻检测帧中的同一个人物。
    const QRectF intersection = a.intersected(b);
    const double inter = std::max(0.0, intersection.width()) *
                         std::max(0.0, intersection.height());
    const double uni = a.width() * a.height() + b.width() * b.height() - inter;
    return uni > 0.0 ? inter / uni : 0.0;
}

std::vector<PersonDetection> VisibleTargetTracker::update(
    const std::vector<PersonDetection> &input) {
    // 1、复制本次检测结果，在副本中写入ID、平滑框和显示编号。
    std::vector<PersonDetection> output = input;
    std::vector<bool> used(visible_.size(), false);

    for (PersonDetection &current : output) {
        // 2、为当前人物寻找上一检测帧中IoU最大的未使用框。
        int best = -1;
        double bestIou = 0.30;
        for (size_t i = 0; i < visible_.size(); ++i) {
            if (used[i]) continue;
            const double score = iou(visible_[i].box, current.box);
            if (score > bestIou) {
                bestIou = score;
                best = static_cast<int>(i);
            }
        }

        if (best >= 0) {
            // 匹配成功：沿用ID，并用75%新位置+25%旧位置减小抖动。
            used[best] = true;
            current.track_id = visible_[best].track_id;
            const QRectF &old = visible_[best].box;
            current.box = QRectF(
                old.x() * 0.25 + current.box.x() * 0.75,
                old.y() * 0.25 + current.box.y() * 0.75,
                old.width() * 0.25 + current.box.width() * 0.75,
                old.height() * 0.25 + current.box.height() * 0.75);
        } else {
            // 匹配失败：把它当成新出现的人物。
            current.track_id = next_id_++;
        }
    }

    // 3、沿用单路规则：框底越靠下越近，从近到远编号人物#1、#2……
    std::sort(output.begin(), output.end(),
              [](const PersonDetection &a, const PersonDetection &b) {
                  return a.box.bottom() > b.box.bottom();
              });
    for (size_t i = 0; i < output.size(); ++i) {
        output[i].distance_rank = static_cast<int>(i) + 1;
    }

    // 4、未出现在本帧的目标不保存，因此遮挡后不保留原编号。
    visible_ = output;
    return output;
}

void VisibleTargetTracker::reset() {
    visible_.clear();
    next_id_ = 1;
}
