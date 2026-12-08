QT += core gui
CONFIG += console c++11
CONFIG -= app_bundle
TEMPLATE = app
TARGET = tracker_tests
INCLUDEPATH += ../src
SOURCES += tracker_tests.cpp ../src/visible_target_tracker.cpp
HEADERS += ../src/types.h ../src/visible_target_tracker.h
