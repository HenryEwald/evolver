// gui/tests/test_routeengine.cpp
// Architecture B2 step 2: a delayed verification route resolves the engine the
// window holds when its timer fires. Covers replacement before the callback,
// a destroyed engine whose successor reuses the address, and no engine.
#include "unit.h"
#include "verificationroutes.h"
#include <QObject>
#include <new>

UNIT_SUITE(routeEngine)
{
    QObject first;
    QPointer<QObject> scheduled(&first);
    u.check(resolveRouteEngine<QObject>(&first,scheduled)==RouteEngine::Scheduled,
            "unchanged engine is the scheduled one");

    QObject second;
    u.check(resolveRouteEngine<QObject>(&second,scheduled)==RouteEngine::Replaced,
            "engine replaced before the callback resolves to the live engine");
    u.check(resolveRouteEngine<QObject>(nullptr,scheduled)==RouteEngine::Missing,
            "window without an engine is reported missing");

    // Destroy the scheduled engine and build a successor in the same storage:
    // a raw pointer comparison would call it unchanged, the guard does not.
    alignas(QObject) unsigned char storage[sizeof(QObject)];
    auto *dead=new(storage) QObject;
    QPointer<QObject> guard(dead);
    dead->~QObject();
    u.check(guard.isNull(),"guard clears when the scheduled engine is destroyed");
    auto *successor=new(storage) QObject;
    u.check(static_cast<void *>(successor)==static_cast<void *>(dead) &&
            resolveRouteEngine<QObject>(successor,guard)==RouteEngine::Replaced,
            "successor at the same address counts as replaced");
    successor->~QObject();
    u.check(resolveRouteEngine<QObject>(nullptr,QPointer<QObject>())==RouteEngine::Missing,
            "no engine and no scheduled engine is missing");
}
