#include "domain.h"

namespace smartpet {

bool isGpsTrackerRole(const QString &role)
{
    return role == QStringLiteral("gps_tracker");
}

bool isEnvironmentRole(const QString &role)
{
    return role == QStringLiteral("environment_hub") || role == QStringLiteral("all_in_one");
}

QString sourceDisplayName(const QString &source)
{
    if (source == QStringLiteral("simulation"))
        return QStringLiteral("模拟(simulation)");
    if (source == QStringLiteral("hardware"))
        return QStringLiteral("硬件(hardware)");
    return source.isEmpty() ? QStringLiteral("-") : source;
}

QString deviceRoleDisplayName(const QString &role)
{
    if (role == QStringLiteral("all_in_one"))
        return QStringLiteral("环境 + 模拟投喂一体设备");
    if (role == QStringLiteral("environment_hub"))
        return QStringLiteral("环境控制设备");
    if (role == QStringLiteral("feeder"))
        return QStringLiteral("模拟投喂器");
    if (role == QStringLiteral("gps_tracker"))
        return QStringLiteral("GPS 定位设备");
    return role;
}

QString gpsStatusDisplayName(const QString &status)
{
    if (status == QStringLiteral("fixed")) return QStringLiteral("已定位");
    if (status == QStringLiteral("searching")) return QStringLiteral("搜索卫星");
    if (status == QStringLiteral("no_fix")) return QStringLiteral("暂无有效定位");
    if (status == QStringLiteral("unavailable")) return QStringLiteral("定位不可用");
    return status.isEmpty() ? QStringLiteral("未知") : status;
}

QString commandDisplayName(const QString &command)
{
    if (command == QStringLiteral("set_mode")) return QStringLiteral("切换模式");
    if (command == QStringLiteral("set_light")) return QStringLiteral("控制补光灯");
    if (command == QStringLiteral("set_motor")) return QStringLiteral("控制电机");
    if (command == QStringLiteral("set_thresholds")) return QStringLiteral("下发阈值");
    if (command == QStringLiteral("feed")) return QStringLiteral("模拟投喂");
    if (command == QStringLiteral("refill")) return QStringLiteral("补充储粮");
    if (command == QStringLiteral("auto_adjust")) return QStringLiteral("自动调节");
    if (command == QStringLiteral("local_change")) return QStringLiteral("设备本地操作");
    return command;
}

QString triggerDisplayName(const QString &trigger)
{
    if (trigger == QStringLiteral("qt_manual")) return QStringLiteral("Qt 手动");
    if (trigger == QStringLiteral("schedule")) return QStringLiteral("定时计划");
    if (trigger == QStringLiteral("auto")) return QStringLiteral("自动规则");
    if (trigger == QStringLiteral("local")) return QStringLiteral("设备本地");
    return trigger;
}

QString commandStatusDisplayName(const QString &status)
{
    if (status == QStringLiteral("pending")) return QStringLiteral("待发送");
    if (status == QStringLiteral("executing")) return QStringLiteral("等待设备应答");
    if (status == QStringLiteral("completed")) return QStringLiteral("已完成");
    if (status == QStringLiteral("failed")) return QStringLiteral("失败");
    if (status == QStringLiteral("timeout")) return QStringLiteral("应答超时");
    if (status == QStringLiteral("rejected")) return QStringLiteral("已拒绝");
    return status;
}

QString feedingStatusDisplayName(const QString &status)
{
    if (status == QStringLiteral("pending")) return QStringLiteral("待执行");
    if (status == QStringLiteral("executing")) return QStringLiteral("执行中");
    if (status == QStringLiteral("completed")) return QStringLiteral("完成");
    if (status == QStringLiteral("failed")) return QStringLiteral("失败");
    if (status == QStringLiteral("timeout")) return QStringLiteral("超时");
    return status;
}

QString alarmTypeDisplayName(const QString &type)
{
    if (type == QStringLiteral("temp_high")) return QStringLiteral("温度过高");
    if (type == QStringLiteral("temp_low")) return QStringLiteral("温度过低");
    if (type == QStringLiteral("humidity_high")) return QStringLiteral("湿度过高");
    if (type == QStringLiteral("humidity_low")) return QStringLiteral("湿度过低");
    if (type == QStringLiteral("light_low")) return QStringLiteral("光照偏低");
    if (type == QStringLiteral("low_stock")) return QStringLiteral("储粮不足");
    if (type == QStringLiteral("feed_failed")) return QStringLiteral("喂食失败");
    if (type == QStringLiteral("refill_failed")) return QStringLiteral("补充储粮失败");
    if (type == QStringLiteral("device_offline")) return QStringLiteral("设备离线");
    if (type == QStringLiteral("sensor_anomaly")) return QStringLiteral("传感器/数据异常");
    if (type == QStringLiteral("control_failed")) return QStringLiteral("命令执行失败");
    if (type == QStringLiteral("command_timeout")) return QStringLiteral("命令应答超时");
    return type;
}

QString processStatusDisplayName(const QString &status)
{
    if (status == QStringLiteral("unhandled")) return QStringLiteral("未处理");
    if (status == QStringLiteral("acknowledged")) return QStringLiteral("已确认");
    if (status == QStringLiteral("processed")) return QStringLiteral("已处理");
    return status;
}

QString directionDisplayName(const QString &direction)
{
    if (direction == QStringLiteral("rx")) return QStringLiteral("接收");
    if (direction == QStringLiteral("tx")) return QStringLiteral("发送");
    if (direction == QStringLiteral("system")) return QStringLiteral("系统");
    return direction;
}

QString logCategoryDisplayName(const QString &category)
{
    if (category == QStringLiteral("connection")) return QStringLiteral("连接");
    if (category == QStringLiteral("heartbeat")) return QStringLiteral("心跳");
    if (category == QStringLiteral("telemetry")) return QStringLiteral("遥测");
    if (category == QStringLiteral("command")) return QStringLiteral("命令");
    if (category == QStringLiteral("ack")) return QStringLiteral("应答");
    if (category == QStringLiteral("status")) return QStringLiteral("状态");
    if (category == QStringLiteral("event")) return QStringLiteral("事件");
    if (category == QStringLiteral("hello")) return QStringLiteral("握手");
    if (category == QStringLiteral("gps")) return QStringLiteral("定位");
    if (category == QStringLiteral("protocol")) return QStringLiteral("协议");
    if (category == QStringLiteral("system")) return QStringLiteral("系统");
    return category;
}

QString actuatorReasonDisplayName(const QString &reason)
{
    if (reason == QStringLiteral("AUTO_LIGHT_ON_LOW_LUX")) return QStringLiteral("光照低于开灯阈值，自动开灯");
    if (reason == QStringLiteral("AUTO_LIGHT_OFF_RECOVERED")) return QStringLiteral("光照达到关灯阈值，自动关灯");
    if (reason == QStringLiteral("AUTO_MOTOR_ON_ENV_HIGH")) return QStringLiteral("温度或湿度超过上限，自动开启电机");
    if (reason == QStringLiteral("AUTO_MOTOR_OFF_RECOVERED")) return QStringLiteral("温湿度均恢复到回差范围内，自动关闭电机");
    if (reason == QStringLiteral("LOCAL_STATE_RESET")) return QStringLiteral("模拟设备本地恢复默认状态");
    return reason;
}

} // namespace smartpet
