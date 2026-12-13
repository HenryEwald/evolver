#pragma once
#include "navigation.h"
#include <QTimer>
#include <QElapsedTimer>
#include <QPoint>
#include <functional>
class Viewport;
class QMouseEvent;
class QWheelEvent;
class QPainter;
class NavigationController {
public:
    explicit NavigationController(Viewport &);
    void press(QMouseEvent *); void move(QMouseEvent *); bool release(QMouseEvent *);
    void wheel(QWheelEvent *);
    void animateTo(const CameraParts &);
    void cancelAnimation();
    bool isDragging() const { return dragging; }
    Navigation::Gesture dragGesture() const { return dragging?gesture:Navigation::Gesture::None; }
    bool animating() const { return timer.isActive(); }
    void paint(QPainter &);
    std::function<void()> afterCommit;
private:
    Viewport &v;
    QTimer timer,wheelSettle;
    QElapsedTimer elapsed;
    CameraParts start,target;
    QPoint pressed,last,current;
    double pivot[3]={0,0,0};
    Navigation::Gesture gesture=Navigation::Gesture::None;
    bool dragging=false,changed=false,cubePress=false;
    int span=250;
    void preview(); void commit(); void flushWheel();
};
