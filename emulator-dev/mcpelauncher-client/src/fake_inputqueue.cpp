#include "fake_inputqueue.h"
#include "guest_abi.h"

#include <stdexcept>
#include "armhfrewrite.h"

static float MCPE_CLIENT_GUEST_ABI _AMotionEvent_getX(const AInputEvent *event, size_t pointerIndex) {
    return ((const FakeMotionEvent *)(const void *)event)->x;
}

static float MCPE_CLIENT_GUEST_ABI _AMotionEvent_getY(const AInputEvent *event, size_t pointerIndex) {
    return ((const FakeMotionEvent *)(const void *)event)->y;
}

static float MCPE_CLIENT_GUEST_ABI _AMotionEvent_getAxisValue(const AInputEvent *event, int32_t axis, size_t pointerIndex) {
    auto axisFunction = ((const FakeMotionEvent *)(const void *)event)->axisFunction;
    if(axisFunction) {
        return axisFunction(axis);
    }
    int32_t dy = ((const FakeMotionEvent *)(const void *)event)->dy;
    if(dy)
        return dy;
    return 0;
}


void FakeInputQueue::initHybrisHooks(std::unordered_map<std::string, void *> &syms) {
    syms["AInputQueue_getEvent"] = (void *)+[](AInputQueue *queue, AInputEvent **outEvent) MCPE_CLIENT_GUEST_ABI {
        return ((FakeInputQueue *)(void *)queue)->getEvent((FakeInputEvent **)(void **)outEvent);
    };
    syms["AInputQueue_finishEvent"] = (void *)+[](AInputQueue *queue, AInputEvent *event, int handled) MCPE_CLIENT_GUEST_ABI {
        ((FakeInputQueue *)(void *)queue)->finishEvent((FakeInputEvent *)(void *)event);
    };
    syms["AInputQueue_preDispatchEvent"] = (void *)+[]() MCPE_CLIENT_GUEST_ABI {
        return 0;
    };
    syms["AInputEvent_getSource"] = (void *)+[](const AInputEvent *event) MCPE_CLIENT_GUEST_ABI {
        return ((const FakeInputEvent *)(const void *)event)->source;
    };
    syms["AInputEvent_getType"] = (void *)+[](const AInputEvent *event) MCPE_CLIENT_GUEST_ABI {
        return ((const FakeInputEvent *)(const void *)event)->type;
    };
    syms["AInputEvent_getDeviceId"] = (void *)+[](const AInputEvent *event) MCPE_CLIENT_GUEST_ABI {
        return ((const FakeInputEvent *)(const void *)event)->deviceId;
    };
    syms["AKeyEvent_getAction"] = (void *)+[](const AInputEvent *event) MCPE_CLIENT_GUEST_ABI {
        return ((const FakeKeyEvent *)(const void *)event)->action;
    };
    syms["AKeyEvent_getKeyCode"] = (void *)+[](const AInputEvent *event) MCPE_CLIENT_GUEST_ABI {
        return ((const FakeKeyEvent *)(const void *)event)->keyCode;
    };
    syms["AKeyEvent_getRepeatCount"] = (void *)+[](const AInputEvent *event) MCPE_CLIENT_GUEST_ABI {
        return (int32_t)0;
    };
    syms["AKeyEvent_getMetaState"] = (void *)+[](const AInputEvent *event) MCPE_CLIENT_GUEST_ABI {
        return ((const FakeKeyEvent *)(const void *)event)->metaState;
    };
    syms["AMotionEvent_getAction"] = (void *)+[](const AInputEvent *event) MCPE_CLIENT_GUEST_ABI {
        return ((const FakeMotionEvent *)(const void *)event)->action;
    };
    syms["AMotionEvent_getPointerCount"] = (void *)+[](const AInputEvent *event) MCPE_CLIENT_GUEST_ABI {
        return 1;
    };
    syms["AMotionEvent_getButtonState"] = (void *)+[](const AInputEvent *event) MCPE_CLIENT_GUEST_ABI {
        if(((const FakeMotionEvent *)(const void *)event)->btn)
            return ((const FakeMotionEvent *)(const void *)event)->btn;
        return 0;
    };
    syms["AMotionEvent_getPointerId"] = (void *)+[](const AInputEvent *event) MCPE_CLIENT_GUEST_ABI {
        return ((const FakeMotionEvent *)(const void *)event)->pointerId;
    };

    syms["AMotionEvent_getHistorySize"] = (void *)+[](const AInputEvent *event) MCPE_CLIENT_GUEST_ABI {
        return 0;
    };

    syms["AMotionEvent_getX"] = reinterpret_cast<void *>(ARMHFREWRITE(_AMotionEvent_getX));
    syms["AMotionEvent_getY"] = reinterpret_cast<void *>(ARMHFREWRITE(_AMotionEvent_getY));
    syms["AMotionEvent_getRawX"] = reinterpret_cast<void *>(ARMHFREWRITE(_AMotionEvent_getX));
    syms["AMotionEvent_getRawY"] = reinterpret_cast<void *>(ARMHFREWRITE(_AMotionEvent_getY));
    syms["AMotionEvent_getAxisValue"] = reinterpret_cast<void *>(ARMHFREWRITE(_AMotionEvent_getAxisValue));
}

int FakeInputQueue::getEvent(FakeInputEvent **event) {
    if(!keyEvents.empty()) {
        *event = &keyEvents.front();
        return 0;
    }
    if(!motionEvents.empty()) {
        *event = &motionEvents.front();
        return 0;
    }
    return -1;
}

void FakeInputQueue::finishEvent(FakeInputEvent *event) {
    if(!keyEvents.empty() && &keyEvents.front() == event) {
        keyEvents.pop_front();
        return;
    }
    if(!motionEvents.empty() && &motionEvents.front() == event) {
        motionEvents.pop_front();
        return;
    }
    throw std::runtime_error("finishEvent: the event is not the event on the front of queue");
}

void FakeInputQueue::addEvent(FakeKeyEvent event) {
    keyEvents.push_back(event);
}

void FakeInputQueue::addEvent(FakeMotionEvent event) {
    motionEvents.push_back(std::move(event));
}
