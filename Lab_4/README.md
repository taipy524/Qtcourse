# 实验四：多线程程序设计 —— 多用户聊天室

基于 Qt 5（Qt Widgets + Qt Network + QThreadPool）的客户机/服务器聊天室。
实现必做要求、两项选做（私聊中转、线程池）以及心跳、自动重连、日志落盘等增强。

- 开发者：雷语（2024414300107）
- 工程结构：subdirs（`chatshared` / `chatserver` / `chatclient` / `tests`）

---

## 1. 目录结构

```
Lab_4/
├─ Lab_4.pro                 # subdirs 总工程
├─ lab_common.pri            # 编译选项（C++11、release、UTF-8）
├─ chatshared/               # 公共静态库
│   ├─ chatprotocol.h/.cpp   # JSON 协议、帧读取器、校验
│   ├─ appconfig.h           # 学号姓名、端口、各类限制
│   └─ outbox.h              # 跨线程发送队列（QMutex）
├─ chatserver/
│   ├─ main.cpp
│   ├─ serverwindow.h/.cpp   # 服务器界面
│   ├─ chatserver.h/.cpp     # QTcpServer + QThreadPool
│   ├─ chatroom.h/.cpp       # 用户表、广播、私聊、序号
│   ├─ sessionworker.h/.cpp  # 单连接工作对象（工作线程）
│   ├─ connectiontask.h/.cpp # QRunnable 任务
│   └─ sessionlog.h/.cpp     # 日志文件
├─ chatclient/
│   ├─ main.cpp
│   ├─ clientwindow.h/.cpp   # 登录页/聊天页切换、状态栏
│   ├─ loginpage.h/.cpp
│   ├─ chatpage.h/.cpp
│   └─ chatclient.h/.cpp     # 非阻塞连接、心跳、自动重连
└─ tests/
    ├─ protocol_tests/       # QtTest：协议与帧读取
    ├─ server_tests/         # QtTest：服务端并发/异常场景
    ├─ client_tests/         # QtTest：客户端收发与自动重连
    ├─ run_all.ps1           # 一键编译并运行全部测试
    └─ results/              # 测试输出（运行时生成）
```

---

## 2. 环境与编译

本机环境：

| 项 | 版本 |
|---|---|
| Qt | 5.15.2 MinGW 64-bit（`D:\Qt\5.15.2\mingw81_64`） |
| 编译器 | MinGW 8.1.0 64-bit（`D:\Qt\Tools\mingw810_64`） |
| 系统 | Windows 10/11 64 位 |

> 实验文档写的是 Qt 5.12.11；本工程只使用 Qt 5.12 已有的 API（并针对
> Qt 5.15 的 `errorOccurred` 做了条件编译），在 5.12 与 5.15 上均可编译。

### 命令行编译

```powershell
$env:Path = "D:\Qt\5.15.2\mingw81_64\bin;D:\Qt\Tools\mingw810_64\bin;" + $env:Path
mkdir "E:\yuwans QT\Lab_4\build"
cd "E:\yuwans QT\Lab_4\build"
qmake ..\Lab_4.pro -spec win32-g++ "CONFIG+=release"
mingw32-make -j4
```

生成文件：

| 程序 | 路径 |
|---|---|
| 服务器 | `build\chatserver\chatserver.exe` |
| 客户端 | `build\chatclient\chatclient.exe` |
| 协议单测 | `build\tests\protocol_tests\protocol_tests.exe` |
| 服务端测试 | `build\tests\server_tests\server_tests.exe` |
| 客户端测试 | `build\tests\client_tests\client_tests.exe` |

### Qt Creator

打开 `Lab_4/Lab_4.pro`，选择 `Desktop Qt 5.15.2 MinGW 64-bit` 套件，
先构建 `chatserver` / `chatclient` 即可（测试子项目也会一起构建）。

---

## 3. 运行方式

1. 启动 `chatserver.exe`，程序会自动监听固定端口 `8888`，线程池默认 `16`；
   状态灯为绿色“运行中”，右侧显示在线用户；可点击“停止服务器”停止监听。
2. 启动多个 `chatclient.exe`，填写服务器 IP（本机 `127.0.0.1`）和昵称
   （1–16 位中英文/数字/下划线/短横线），端口固定为 `8888`，点击“登录聊天室”。
3. 输入框 Enter 发送、Shift+Enter 换行；点击“发送”按钮同样可发送。
4. 双击右侧某个在线用户进入私聊模式，消息只发送给该用户；点击“取消私聊”恢复群聊。
5. 点击“退出”主动离开；直接关闭客户端窗口或结束进程则模拟异常断开。

服务端界面提供：

- 自动监听固定端口 8888，启动/停止（停止时向所有客户端发送 shutdown 通知）
- 线程池上限（重启后生效）
- 断开全部客户端（保持监听，便于演示自动重连）
- 在线用户、会话数、消息条数、活跃线程数实时统计
- 日志面板与日志文件

日志文件位置：**可执行文件同目录** `logs\server_yyyyMMdd.log`，界面“打开日志目录”可直接定位。

---

## 4. 线程模型（对象归属与跨线程通信）

| 对象 | 所属线程 | 说明 |
|---|---|---|
| `ServerWindow`、`ChatServer`、`ChatRoom`、日志缓冲 | 主线程 | accept、用户表、消息路由、界面刷新 |
| `ConnectionTask`（QRunnable） | 由 QThreadPool 调用 `run()` | 仅负责在工作线程创建并运行 `SessionWorker` |
| `SessionWorker`、`QTcpSocket`、`QTimer` | 线程池工作线程 | 读数据、解析 JSON、写 socket；内部运行 `QEventLoop` |
| `Outbox`（`QMutex` + `QSemaphore` + `QByteArray`） | 主线程与工作线程共享 | 主线程投递待发字节，工作线程定时取出写 socket；信号量限制积压条数 |
| `ChatClient`、所有窗口 | 客户端主线程 | 非阻塞 socket，UI 不被网络 I/O 阻塞 |

关键设计：

1. **重写 `QTcpServer::incomingConnection(qintptr)`**，不创建临时 `QTcpSocket`，
   直接把描述符交给线程池，避免描述符被临时对象析构关闭、避免对象跨线程。
2. 每个连接一个 `SessionWorker`，在自己的线程里 `setSocketDescriptor` 并运行
   `QEventLoop`；socket 的读写始终发生在创建它的线程内。
3. 工作线程 → 主线程：`frameReceived` / `peerIdentified` / `sessionClosed`
   使用队列连接（`Qt::QueuedConnection`），携带 `QJsonObject`（已注册元类型）。
4. 主线程 → 工作线程：不跨线程调用对象，只把 `QByteArray` 放进 `Outbox`；
   工作线程每 15 ms 取出并写入 socket。关闭时先发完队列再退出。
   `Outbox` 用 `QMutex` 保护缓冲区，用 `QSemaphore` 统计空闲槽位：
   每个连接最多排队 512 条报文，客户端长期不读导致积压时服务器主动断开它，
   避免主线程被慢客户端拖住（背压）。
5. `ChatRoom` 的所有状态只在主线程访问，因此 `QHash`、序号、用户索引无需加锁。
6. 线程池满（`tryStart` 失败）时立即向新连接回 `busy` 错误并断开，避免无限排队。
7. 客户端使用非阻塞 `QTcpSocket`，GUI 线程只处理信号，不会因收发卡死。

---

## 5. JSON 协议

一行一帧，UTF-8，单帧上限 64 KB。服务器为每条广播/私聊分配全局递增 `seq`，
客户端据此判断重复或遗漏。

客户端 → 服务器：

```json
{"type":"login","name":"wliu","version":1}
{"type":"message","text":"你好"}
{"type":"private","target":"wliu1","text":"悄悄话"}
{"type":"ping","t":1690000000000}
{"type":"leave"}
```

服务器 → 客户端：

```json
{"type":"login_ok","name":"wliu","users":["wliu","wliu1"],"serverTime":"12:00:00"}
{"type":"userlist","users":["wliu","wliu1"]}
{"type":"system","text":"wliu 加入聊天室","time":"12:00:00","seq":1}
{"type":"message","sender":"wliu","text":"你好","time":"12:00:01","seq":2}
{"type":"private","sender":"wliu","target":"wliu1","text":"悄悄话","time":"12:00:02","seq":3}
{"type":"error","code":"name_taken","text":"昵称已被占用"}
{"type":"pong","t":1690000000000}
{"type":"shutdown","text":"服务器正在停止，连接即将断开"}
```

校验与限制：

- 昵称：1–16 位中英文、数字、`_`、`-`，不区分大小写判重
- 消息：1–500 字，过滤控制字符
- 非法 JSON / 缺 `type` / 超长帧：返回 `error`；连续 3 次非法报文断开
- 60 秒无数据（无心跳、无消息）服务端主动断开
- 私聊目标离线、给自己发私聊均有明确错误码

---

## 6. 功能清单

必做：

- [x] 客户机/服务器模型，多客户端同时在线
- [x] 广播消息到所有成员（服务器回显，客户端不重复显示）
- [x] 加入、主动退出、异常断开后用户列表实时一致
- [x] 服务器启动/停止状态明确，端口占用与启动失败有提示
- [x] 连接失败、服务器停止、登录被拒均有明确提示
- [x] 单客户端崩溃不影响服务器与其他客户端
- [x] 网络 I/O 在工作线程/非阻塞 socket，界面不卡死

选做：

- [x] 私聊：服务器中转，仅发送者与目标收到；离线目标提示
- [x] 线程池：`QThreadPool` + `QRunnable`，线程数可配，满载保护
- [x] 额外增强：心跳保活、空闲超时、自动重连、`shutdown` 通知、
      日志文件、消息/昵称/帧长度限制、`QSettings` 记住参数

---

## 7. 测试

### 一键运行

```powershell
cd "E:\yuwans QT\Lab_4"
powershell -ExecutionPolicy Bypass -File .\tests\run_all.ps1
```

脚本会编译工程、依次运行三个测试程序，输出写入 `tests/results/`，
任一测试失败时返回非 0。

### 测试覆盖

| 测试程序 | 场景 |
|---|---|
| `protocol_tests` | JSON 编解码、非法报文、粘包/半包、超长帧、昵称/消息校验、控制字符过滤 |
| `server_tests` | 4 客户端登录与用户列表一致；5 条广播顺序与去重；私聊只到目标；离线私聊拒绝；异常断开更新列表；3 客户端各 50 条并发快发（150 条无丢失/重复）；非法报文与重名；线程池满拒绝；ping/pong；服务器停止通知 |
| `client_tests` | 登录、广播、私聊、用户列表；重名被拒；非法昵称被拒；服务器主动断开后自动重连并重新登录；服务器停止后进入重连状态 |

本机实测结果（Qt 5.15.2 MinGW 64-bit，release）：

```
protocol_tests : 11 passed, 0 failed
server_tests   : 12 passed, 0 failed
client_tests   :  7 passed, 0 failed
```

详细输出见 `tests/results/*.txt`。

### 手工验收建议

1. 启动服务器 + 3 个客户端，分别登录 `alice` / `bob` / `carol`；
   观察三端用户列表均为 3 人，服务端日志出现 3 条登录记录。
2. alice 发送广播，三端各出现一次；服务端统计消息数 +1。
3. alice 双击 carol 进入私聊发送消息，只有 alice 与 carol 可见，bob 不可见。
4. 直接结束 bob 进程（任务管理器），alice/carol 用户列表在 1 秒内变为 2 人。
5. 在服务器点击“停止服务器”，客户端提示服务器停止并开始重连；
   重启服务器后客户端自动重新登录。
6. 使用“断开全部客户端”按钮，客户端会自动重连成功（监听未停止）。

---

## 8. 已知边界与设计取舍

- 每个长连接占用一个线程池线程，这是本实验“线程池处理客户端连接”的直接做法；
  默认上限 16，满载时拒绝新连接并提示，而不是排队导致所有客户端一起卡住。
- 服务端停止/断开全部时会等待工作线程退出（最多 3 秒），此期间界面短暂阻塞；
  正常情况下几十毫秒内完成。
- 自动重连为固定间隔（3 秒）无限重试，直到用户主动退出或登录被拒。
- 每个连接的发送队列上限为 512 条，超过后服务器主动断开该慢客户端（背压），
  正常聊天和压力测试（150 条并发）不会触发。
- 广播/私聊日志会记录原始 JSON（便于实验报告分析并发与异常），
  长时间运行时日志文件会持续增长。
- 本仓库当前只包含代码与测试，实验报告和演示视频另行完成。
