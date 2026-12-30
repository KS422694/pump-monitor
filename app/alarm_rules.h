#pragma once

#include <QStringList>
#include "pump_sample.h"

// 每个手动会话持有一份告警状态。断线期间没有样本，不能推断故障已恢复。
class AlarmRules {
public:
    QStringList update(const PumpSample& sample);
    bool hot() const { return hot_; }
    bool fault() const { return fault_; }

private:
    bool hot_ = false;
    bool fault_ = false;
};
