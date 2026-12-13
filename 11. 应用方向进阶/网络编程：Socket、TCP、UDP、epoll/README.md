> 所属章节：[11. 应用方向进阶](../README.md)｜[返回知识库总目录](../../README.md)

# 网络编程：Socket、TCP、UDP、epoll

## 一、定位与解决的问题

网络编程解决的是「两个进程如何通过网卡和协议栈交换数据」。C++ 程序员通常不直接碰协议栈，而是使用 **Socket API**：它把 TCP/UDP 连接抽象成文件描述符，于是「读写网络」与「读写文件」共用同一套 `read`/`write` 语义。理解 socket 的关键是分清三层——**应用层协议**（消息格式）、**传输层语义**（TCP 可靠字节流 vs UDP 不可靠数据报）、**I/O 模型**（阻塞、非阻塞、多路复用）。

C++ 在网络层的角色是「高性能服务端的主力语言」：没有 GC、内存布局可控、能直接操作缓冲区与 fd，因此 Nginx、muduo、Envoy 这类基础设施多选 C++。代价是这些能力不会自动带来正确性——粘包、半包、超时、连接生命周期、信号安全全部要自己处理。前置知识：系统调用与 fd（见「系统编程与 Linux API」）、线程与锁、字节序，以及一点状态机思维：一条连接不是一次函数调用，而是有生命周期的对象。

## 二、核心概念

| 概念 | 说明 | 关键要点 |
| --- | --- | --- |
| socket | 通信端点，表现为 fd | `SOCK_STREAM`（TCP 字节流）/ `SOCK_DGRAM`（UDP 数据报，保留边界但可能丢包） |
| `bind` / `listen` | 绑定地址端口、进入监听 | 服务端先 `bind` 再 `listen`；`SO_REUSEADDR` 复用端口 |
| `accept` | 从已完成连接队列取连接 | 返回**新的** fd，监听 fd 继续使用 |
| `connect` | 客户端发起连接 | 阻塞版等握手完成；非阻塞版返回 `EINPROGRESS` |
| 三次握手 | SYN → SYN+ACK → ACK | 完成前在「半连接队列」，`accept` 看不到 |
| 四次挥手 | FIN → ACK → FIN → ACK | 主动关闭方进入 `TIME_WAIT`，持续 2MSL |
| 粘包 / 半包 | TCP 是字节流，无消息边界 | 应用层自己定界：长度前缀或分隔符 |
| 字节序 | 网络序为大端 | 多字节字段必须 `htonl`/`ntohl` |
| 阻塞与非阻塞 | 慢速调用是否让线程睡眠 | 非阻塞必须配合多路复用，否则空转烧 CPU |
| `select` / `poll` | 就绪事件轮询 | `select` 受 `FD_SETSIZE`（通常 1024）限制 |
| `epoll` | Linux 事件通知机制 | `epoll_ctl` 注册、`epoll_wait` 取就绪 |
| 水平触发 / 边缘触发 | LT 反复通知 vs ET 只通知一次 | ET 必须循环读到 `EAGAIN`，否则丢事件 |
| Reactor 与网络库 | 事件循环 + 回调；Boost.Asio、libevent、muduo | Asio 提供异步/协程接口；muduo 是 Linux 多线程 Reactor 典型实现 |
| 心跳与超时 | 检测对端假死 | 应用层 ping/pong，配合空闲淘汰 |

## 三、语法速查

```cpp
// 1. 服务端基本流程：socket → bind → listen → accept
int lfd = ::socket(AF_INET, SOCK_STREAM | SOCK_CLOEXEC, 0);
int one = 1;
::setsockopt(lfd, SOL_SOCKET, SO_REUSEADDR, &one, sizeof one);
sockaddr_in addr{};
addr.sin_family = AF_INET;
addr.sin_addr.s_addr = htonl(INADDR_ANY);   // 监听所有网卡
addr.sin_port = htons(9000);                // 端口必须转网络序
::bind(lfd, reinterpret_cast<sockaddr*>(&addr), sizeof addr);
::listen(lfd, SOMAXCONN);
int cfd = ::accept4(lfd, nullptr, nullptr, SOCK_CLOEXEC);   // 新连接 fd

// 2. 设为非阻塞（或创建时加 SOCK_NONBLOCK）
int flags = ::fcntl(fd, F_GETFL, 0);
::fcntl(fd, F_SETFL, flags | O_NONBLOCK);

// 3. epoll：注册 → 等待 → 处理
int epfd = ::epoll_create1(EPOLL_CLOEXEC);
epoll_event ev{};
ev.events = EPOLLIN | EPOLLET;              // 边缘触发
ev.data.fd = cfd;
::epoll_ctl(epfd, EPOLL_CTL_ADD, cfd, &ev);
epoll_event out[64];
int n = ::epoll_wait(epfd, out, 64, 1000);  // 1000ms 超时，-1 永久阻塞

// 4. 收发选项：避免 SIGPIPE、关闭 Nagle、设置超时
::send(fd, data, len, MSG_NOSIGNAL);
::setsockopt(fd, IPPROTO_TCP, TCP_NODELAY, &one, sizeof one);
timeval tv{1, 0};
::setsockopt(fd, SOL_SOCKET, SO_RCVTIMEO, &tv, sizeof tv);

// 5. UDP 收发的数据报语义
::sendto(fd, buf, n, 0, reinterpret_cast<sockaddr*>(&dst), sizeof dst);
::recvfrom(fd, buf, sizeof buf, 0, nullptr, nullptr);   // 一次一个报文
```

```bash
ss -tlnp                       # 查看监听端口与所属进程
ss -tan state time-wait        # 查看 TIME_WAIT 数量
tcpdump -i any -nn port 9000   # 抓包定位握手/重传问题
nc -vz 127.0.0.1 9000          # 探测端口连通性
```

## 四、代码示例

### 示例 1：阻塞式 TCP echo 服务器

```cpp
#include <arpa/inet.h>
#include <netinet/in.h>
#include <sys/socket.h>
#include <unistd.h>
#include <cerrno>
#include <cstdio>

int main() {
    int lfd = ::socket(AF_INET, SOCK_STREAM | SOCK_CLOEXEC, 0);
    int one = 1;
    ::setsockopt(lfd, SOL_SOCKET, SO_REUSEADDR, &one, sizeof one);
    sockaddr_in a{};
    a.sin_family = AF_INET;
    a.sin_addr.s_addr = htonl(INADDR_ANY);
    a.sin_port = htons(9000);
    if (::bind(lfd, reinterpret_cast<sockaddr*>(&a), sizeof a) < 0) {
        std::perror("bind"); return 1;
    }
    if (::listen(lfd, SOMAXCONN) < 0) { std::perror("listen"); return 1; }

    for (;;) {
        int cfd = ::accept(lfd, nullptr, nullptr);
        if (cfd < 0) { if (errno == EINTR) continue; break; }
        char buf[4096];
        for (;;) {
            ssize_t n = ::read(cfd, buf, sizeof buf);
            if (n == 0) break;                       // 对端关闭
            if (n < 0) { if (errno == EINTR) continue; break; }
            for (ssize_t off = 0; off < n;) {        // 回显必须写全
                ssize_t w = ::write(cfd, buf + off, n - off);
                if (w < 0) { if (errno == EINTR) continue; break; }
                off += w;
            }
        }
        ::close(cfd);
    }
}
```

**要点**：一次只能服务一个连接，第二个客户端必须等第一个断开——这是阻塞模型的天然缺陷。代码演示了正确读写循环：`read` 返回 0 表示对端有序关闭，`write` 可能短写，`EINTR` 要重试；生产代码还需处理 `EAGAIN`、`SIGPIPE` 与连接超时。

### 示例 2：epoll 边缘触发服务器骨架（示意，非完整可编译）

```cpp
// 省略连接表管理、协议解析、错误处理与优雅退出
int epfd = ::epoll_create1(EPOLL_CLOEXEC);
epoll_event ev{};
ev.events = EPOLLIN | EPOLLET;
ev.data.fd = lfd;
::epoll_ctl(epfd, EPOLL_CTL_ADD, lfd, &ev);

epoll_event events[64];
for (;;) {
    int n = ::epoll_wait(epfd, events, 64, -1);
    if (n < 0) { if (errno == EINTR) continue; break; }
    for (int i = 0; i < n; ++i) {
        int fd = events[i].data.fd;
        if (fd == lfd) {
            for (;;) {                       // ET：accept 到 EAGAIN 才停
                int c = ::accept4(lfd, nullptr, nullptr,
                                  SOCK_NONBLOCK | SOCK_CLOEXEC);
                if (c < 0) { if (errno == EAGAIN) break; if (errno == EINTR) continue; break; }
                epoll_event cev{};
                cev.events = EPOLLIN | EPOLLET | EPOLLRDHUP;
                cev.data.fd = c;
                ::epoll_ctl(epfd, EPOLL_CTL_ADD, c, &cev);
            }
        } else {
            char buf[8192];
            for (;;) {                       // ET：一次把内核缓冲区读空
                ssize_t r = ::read(fd, buf, sizeof buf);
                if (r > 0) { /* 交给协议解析器，必要时回写 */ continue; }
                if (r == 0) { /* 对端关闭：注销并 close */ break; }
                if (errno == EAGAIN || errno == EWOULDBLOCK) break;
                if (errno == EINTR) continue;
                break;                       // 真正的错误
            }
        }
    }
}
```

**要点**：`EPOLLET` 只在该 fd 状态**变化**时通知一次，一次没读干净可能永远等不到下次通知，因此必须「循环读到 `EAGAIN`」。读完后还要按需关注 `EPOLLOUT`（写就绪）。LT 模式则只要缓冲区有数据就会反复返回，写法简单但可能重复唤醒。

### 示例 3：长度前缀协议编解码

```cpp
#include <arpa/inet.h>
#include <cstdint>
#include <cstring>
#include <stdexcept>
#include <vector>

// 发送端：先写 htonl(len) 的 4 字节头部，再紧跟负载；接收端按长度拼帧
class FrameDecoder {
public:
    void feed(const std::uint8_t* p, std::size_t n) {
        buf_.insert(buf_.end(), p, p + n);
        for (;;) {
            if (buf_.size() < 4) return;
            std::uint32_t net_len = 0;
            std::memcpy(&net_len, buf_.data(), 4);
            std::size_t len = ntohl(net_len);
            if (len > kMaxFrame) throw std::runtime_error("帧过大");
            if (buf_.size() < 4 + len) return;
            onFrame(buf_.data() + 4, len);            // 交付一帧
            buf_.erase(buf_.begin(), buf_.begin() + 4 + len);
        }
    }
private:
    static constexpr std::size_t kMaxFrame = 1u << 20;  // 1MB 上限
    std::vector<std::uint8_t> buf_;
    void onFrame(const std::uint8_t*, std::size_t) { /* 交给业务 */ }
};
```

**要点**：长度前缀是二进制协议最常见的定界方式：无须转义、解析 O(1)。必须同时做三件事——限制最大长度（防内存耗尽攻击）、处理半包（凑不齐就缓存）、处理粘包（一次 `read` 可能含多帧，循环解析）。文本协议可用 `\r\n` 分隔，但转义规则更复杂；UDP 保留报文边界，没有粘包但有丢包与乱序。

## 五、常见陷阱与最佳实践

| 陷阱 | 原因 | 正确做法 |
| --- | --- | --- |
| 假设一次 `read` 就是一条消息 | TCP 是字节流，无消息边界 | 长度前缀或分隔符 + 状态机解析 |
| 忽略短写 | `send` 返回小于请求长度 | 循环发送，配合 `EPOLLOUT` 或写缓冲 |
| 忘记 `SIGPIPE` | 写已关闭连接导致进程被杀 | `MSG_NOSIGNAL` 或忽略 `SIGPIPE` |
| 阻塞调用无超时 | 客户端半开导致线程永久卡住 | 非阻塞 + 多路复用，或 `SO_RCVTIMEO` |
| 把 `EAGAIN` 当错误关闭连接 | 非阻塞下无数据是正常状态 | 区分 `EAGAIN`、`EINTR` 与真实错误 |
| ET 模式只读一次 | 未读到 `EAGAIN` 会丢事件 | 循环读空，区别「读到 0」与「读到 `EAGAIN`」 |
| 协议不转字节序 | 小端机器直接发多字节字段 | 协议字段统一 `htonl`/`ntohl` |

## 六、与其他主题的关系

- **前置**：[系统编程与 Linux API](../系统编程与%20Linux%20API/README.md)——fd、`fcntl`、`EINTR`、信号是 socket 编程的地基。
- **前置**：[并发与多线程](../../8.%20并发与多线程/README.md)——多线程 Reactor、线程池与连接生命周期管理。
- **同章**：[分布式与后端服务](../分布式与后端服务/README.md)——RPC 与网关建立在 TCP/HTTP 之上，超时与重试一脉相承。
- **同章**：[音视频、图像处理](../音视频、图像处理/README.md)——实时流媒体对 UDP、抖动缓冲与带宽估计要求更高。
- **延伸**：[性能优化与底层知识](../../10.%20性能优化与底层知识/README.md)——零拷贝、`sendfile` 与内存拷贝次数决定吞吐上限。

## 七、自测与面试追问

1. `socket`、`bind`、`listen`、`accept` 各自做了什么？`accept` 返回的 fd 与监听 fd 是什么关系？
2. 三次握手为什么不能是两次？四次挥手后主动关闭方为什么必须等 `TIME_WAIT`？
3. 什么是粘包和半包？为什么 UDP 没有粘包问题？
4. 阻塞、非阻塞、I/O 多路复用、异步 I/O 的区别？各自适合什么场景？
5. `epoll` 的 LT 与 ET 有什么区别？ET 模式下为什么必须循环读到 `EAGAIN`？
6. 一个连接上 `read` 返回 0 意味着什么？与返回 `-1/EAGAIN` 有何不同？
7. 如何设计应用层协议？长度前缀方案要防哪些攻击？

## 八、入门路线与练手项目

### 学习路径

1. **打通最小闭环**：用阻塞 socket 写 echo server + client，用 `nc` 手工验证。
2. **理解字节流**：让客户端一次发 1KB、服务端每次读 100B，观察粘包与半包，再实现长度前缀解析。
3. **换成事件驱动**：把阻塞服务器改写成 `epoll` LT 版本，再改 ET 版本，对比 CPU 占用。
4. **补齐工程能力**：加连接超时、心跳、优雅关闭、日志与统计，用 `ss`/`tcpdump` 验证状态。
5. **对照成熟库**：读 muduo 或 Boost.Asio 的 echo 示例，理解它们如何封装上述细节。

### 必读 / 必会

- 《UNIX 网络编程》（UNP）第 1、5、6 章——socket API 与 I/O 模型权威解释。
- 《TCP/IP 详解 卷 1》——握手、挥手、流量控制与拥塞控制。
- `man 7 tcp`、`man 7 epoll`、`man 7 socket`——内核行为第一手说明。
- muduo 源码或 Boost.Asio 文档——工业级 Reactor 与异步模型参考。

### 练手项目

1. **阻塞式 echo 服务器与客户端（易）**：验收标准：`nc` 与自动化脚本均通过；正确处理 `EINTR`、短写、对端关闭；`Ctrl-C` 优雅退出；`strace` 能看到完整 `accept/read/write` 序列。
2. **epoll 高并发服务器（中）**：支持 1 万空闲连接 + 并发回显。验收标准：ET 模式无丢事件；空闲连接不占 CPU；用压测工具给出吞吐数据；连接关闭后 fd 数量回到基线。
3. **带协议的文件传输 / 聊天室（难）**：长度前缀帧 + 心跳 + 断线重连。验收标准：大文件传输 MD5 一致；人为断网后自动重连；超大帧/截断帧返回明确错误而不崩溃；`tcpdump` 抓包证明帧边界正确。
