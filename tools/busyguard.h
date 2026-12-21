// BusyGuard.h
#pragma once
#include "db/kirjanpito.h"

class BusyGuard {
public:
    explicit BusyGuard(bool enable=true) : on_(enable) {
        if (on_) kp()->odotusKursori(true);
    }
    ~BusyGuard() {
        if (on_) kp()->odotusKursori(false);
    }
    void disable() { on_ = false; }   // 若你想提前关闭，让析构器不再重复关
private:
    bool on_;
};
