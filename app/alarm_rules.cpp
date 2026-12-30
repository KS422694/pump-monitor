#include "alarm_rules.h"

QStringList AlarmRules::update(const PumpSample& sample)
{
    QStringList events;
    const bool hot = sample.temperatureC > 70.0;
    if (hot != hot_) {
        hot_ = hot;
        events << (hot ? QStringLiteral("高温告警触发") : QStringLiteral("高温告警恢复"));
    }
    if (sample.fault != fault_) {
        fault_ = sample.fault;
        events << (fault_ ? QStringLiteral("设备故障触发") : QStringLiteral("设备故障恢复"));
    }
    return events;
}
