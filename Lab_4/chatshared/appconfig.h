#ifndef APPCONFIG_H
#define APPCONFIG_H

#include <QString>
#include <QtGlobal>

// ---------------------------------------------------------------------------
// 开发者信息：实验要求“在界面的某个位置添加开发者的学号和姓名”
// 只改这两个常量即可，客户端标题栏与状态栏会自动同步。
// ---------------------------------------------------------------------------
namespace AppInfo {
static const QString kStudentId   = QStringLiteral("2024414300107");
static const QString kStudentName = QStringLiteral("雷语");
static const QString kAppTitle    = QStringLiteral("多线程聊天室");
static const QString kServerTitle = QStringLiteral("多线程聊天室 - 服务器");
static const QString kClientTitle = QStringLiteral("多线程聊天室 - 客户端");
}

// 聊天室默认参数与各类限制（服务器和客户端共用，避免两端不一致）
namespace ChatDefaults {
static const quint16 kPort = 8888;

static const int kMaxFrameBytes       = 64 * 1024;  // 单帧上限
static const int kMaxNameLength       = 16;         // 昵称长度上限
static const int kMaxTextLength       = 500;        // 单条消息长度上限
static const int kMaxProtocolViolation = 3;         // 连续非法报文上限

static const int kHeartbeatIntervalMs = 20000;      // 客户端发送 ping 的间隔
static const int kIdleTimeoutMs       = 60000;      // 服务端判定掉线的空闲时间
static const int kReconnectIntervalMs = 3000;       // 客户端自动重连间隔
static const int kConnectTimeoutMs    = 5000;       // 连接超时

static const int kDefaultPoolSize = 16;             // 线程池默认大小
static const int kMinPoolSize     = 4;
static const int kMaxPoolSize     = 64;
}

#endif // APPCONFIG_H
