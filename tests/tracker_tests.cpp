#include "../src/visible_target_tracker.h"
#include <QCoreApplication>
#include <cassert>
#include <iostream>

PersonDetection person(double y, double height) {
    PersonDetection p;
    p.box = QRectF(10, y, 100, height);
    p.confidence = 0.9f;
    return p;
}

int main(int argc, char **argv) {
    QCoreApplication app(argc, argv);
    VisibleTargetTracker tracker;
    auto result = tracker.update({person(100, 100), person(400, 200)});
    assert(result.size() == 2);
    assert(result[0].distance_rank == 1);
    assert(result[0].box.bottom() > result[1].box.bottom());
    tracker.update({});
    std::cout << "tracker tests passed\n";
    return 0;
}

