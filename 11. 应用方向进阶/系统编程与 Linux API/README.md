> 所属章节：[11. 应用方向进阶](../README.md)｜[返回知识库总目录](../../README.md)

# 系统编程与 Linux API

## 一、定位与解决的问题

系统编程（system programming）指直接与内核打交道、管理文件、进程、内存、信号与 IPC 的编程层次。在 Linux 上，这一层的入口是**系统调用**（system call）：进程通过 `syscall` 指令从用户态陷入内核态，请求内核完成「打开文件」「创建进程」等特权操作。C 库把系统调用包装成 `open`、`read`、`fork` 这类函数，C++ 程序绝大多数时候用的就是这些 C 接口，因此「C++ 系统编程」实际是「C++ 语法 + POSIX/Linux C API」。

C++ 在这个方向的角色是**零成本封装者**：内核只认裸 fd、裸指针和 `errno`，C++ 用 RAII 把 fd 包装成对象、用 `std::expected` 或异常把错误码转成类型安全的返回值、用 `std::filesystem` 提供可移植的路径抽象。语言特性要为「正确释放内核资源」服务，而不是炫技；前置知识包括内存布局与指针（第 3 章）、RAII、并发基础与 C ABI，它们决定了你能否正确理解 `mmap` 返回的地址、`fork` 复制出的地址空间，以及信号处理函数为何不能做复杂操作。

## 二、核心概念

| 概念 | 说明 | 关键要点 |
| --- | --- | --- |
| 系统调用 | 用户态请求内核服务的唯一入口 | `strace` 可观察每一次调用及其返回值 |
| libc 包装 | glibc 对系统调用的薄封装 | 返回 `-1` 并设置 `errno`，不抛异常 |
| 文件描述符 fd | 进程内打开文件表的下标，非负整数 | 0/1/2 是标准流；用完必须 `close` |
| VFS 与 inode | 内核统一抽象所有文件系统 | 目录也是文件；`stat` 读的是 inode 元数据 |
| 阻塞与非阻塞 | 慢速调用是否让线程睡眠 | 非阻塞必须配合 I/O 多路复用才高效 |
| `fork` / `clone` | 复制进程（写时复制），`clone` 可共享地址空间 | 子进程返回 0、父进程返回子 pid；线程底层即 `clone` |
| `exec` 家族 | 用新程序替换当前进程映像 | 成功不返回；失败才继续执行后续代码 |
| `wait/waitpid` | 回收子进程并取退出状态 | 不回收会产生僵尸进程（zombie） |
| 信号 signal | 内核投递的异步通知 | 处理函数只能调用 async-signal-safe 函数 |
| 管道与 IPC | 进程间传递数据的机制 | `pipe` 单向；Socket、共享内存各有适用场景 |
| `/proc` 与 `/sys` | 内核暴露的伪文件系统 | 进程状态、内存映射、设备与调参入口 |
| 权限、用户与 umask | uid/gid、rwx 位与默认掩码 | 新建权限 = 请求权限 & `~umask`；setuid 程序须及时降权 |
| systemd | init 与服务中心 | 用 unit 描述服务、依赖与重启策略 |
| POSIX | 跨类 Unix 的 API 标准 | Windows 无原生 POSIX，需 Win32 或兼容层 |

## 三、语法速查

```cpp
// 1. 打开与关闭（O_CLOEXEC 防止 fd 泄漏给 exec 后的子进程）
#include <fcntl.h>
int fd = ::open("/tmp/a.txt", O_RDONLY | O_CLOEXEC);
if (fd < 0) { /* errno: ENOENT/EACCES/EMFILE/... */ }

// 2. 读写：返回值可能小于请求长度，也可能被信号打断
ssize_t n = ::read(fd, buf, sizeof buf);   // n < 0 且 errno == EINTR → 重试
ssize_t m = ::write(fd, p, left);          // 返回 0 或 < left 时须循环写完

// 3. 元数据
#include <sys/stat.h>
struct stat st{};
::fstat(fd, &st);                          // st_size / st_mode / st_mtim

// 4. 内存映射
#include <sys/mman.h>
void* p = ::mmap(nullptr, len, PROT_READ, MAP_PRIVATE, fd, 0);
::munmap(p, len);                          // MAP_SHARED 的修改才回写文件

// 5. 进程：fork → exec → wait
#include <unistd.h>
#include <sys/wait.h>
pid_t pid = ::fork();                      // 0=子进程；>0=子 pid；-1=失败
if (pid == 0) { ::execvp("ls", argv); ::_exit(127); }
int status = 0;
::waitpid(pid, &status, 0);                // WIFEXITED / WEXITSTATUS / WIFSIGNALED

// 6. 信号：优先 sigaction，不用 signal
#include <csignal>
struct sigaction sa{};
sa.sa_handler = on_sig;                    // 处理函数内只能调 async-signal-safe 函数
sigemptyset(&sa.sa_mask);
sa.sa_flags = SA_RESTART;                  // 自动重启被中断的慢速系统调用
::sigaction(SIGTERM, &sa, nullptr);

// 7. 管道与重定向
int fds[2];
::pipe(fds);                               // fds[0] 读端、fds[1] 写端
::dup2(fds[1], STDOUT_FILENO);             // 让标准输出指向管道写端
```

```bash
strace -f -e trace=openat,read,write ./app   # 跟踪系统调用（-f 跟子进程）
man 2 open && man 2 fork                     # 系统调用在 2 区，库函数在 3 区
ls -l /proc/self/fd                          # 当前进程打开的 fd
cat /proc/self/maps                          # 进程虚拟地址空间布局
ulimit -n                                    # 单进程 fd 上限
```

## 四、代码示例

### 示例 1：RAII 封装 fd 与全量写

```cpp
#include <fcntl.h>
#include <unistd.h>
#include <cerrno>
#include <cstring>
#include <iostream>
#include <string>

class Fd {
public:
    explicit Fd(int fd = -1) noexcept : fd_(fd) {}
    ~Fd() { reset(); }
    Fd(const Fd&) = delete;
    Fd& operator=(const Fd&) = delete;
    Fd(Fd&& o) noexcept : fd_(o.fd_) { o.fd_ = -1; }
    Fd& operator=(Fd&& o) noexcept {
        if (this != &o) { reset(); fd_ = o.fd_; o.fd_ = -1; }
        return *this;
    }
    int get() const noexcept { return fd_; }
    void reset() noexcept { if (fd_ >= 0) { ::close(fd_); fd_ = -1; } }
private:
    int fd_;
};

bool writeAll(int fd, const char* data, std::size_t len) {
    while (len > 0) {
        ssize_t n = ::write(fd, data, len);
        if (n < 0) {
            if (errno == EINTR) continue;   // 被信号打断，重试
            return false;
        }
        data += n;                          // 可能只写出一部分
        len -= static_cast<std::size_t>(n);
    }
    return true;
}

int main() {
    Fd fd(::open("out.txt", O_WRONLY | O_CREAT | O_TRUNC | O_CLOEXEC, 0644));
    if (fd.get() < 0) {
        std::cerr << "open 失败: " << std::strerror(errno) << '\n';
        return 1;
    }
    const std::string s = "hello, linux\n";
    if (!writeAll(fd.get(), s.data(), s.size())) {
        std::cerr << "write 失败: " << std::strerror(errno) << '\n';
        return 1;
    }
}
```

**要点**：`write` 返回的是实际写入字节数，磁盘满、管道对端关闭、信号打断都会让它小于请求长度；`EINTR` 必须重试，`EPIPE` 要按业务处理。RAII 包装保证任何提前 `return` 或异常都不会泄漏 fd。

### 示例 2：fork + exec + waitpid

```cpp
#include <sys/wait.h>
#include <unistd.h>
#include <cstdio>
#include <iostream>

int main() {
    pid_t pid = ::fork();
    if (pid < 0) { std::perror("fork"); return 1; }
    if (pid == 0) {                                  // 子进程分支
        char* argv[] = {const_cast<char*>("echo"),
                        const_cast<char*>("hello from child"), nullptr};
        ::execvp(argv[0], argv);                     // 成功则不再返回
        ::_exit(127);                                // 失败：用 _exit 而非 exit
    }
    int status = 0;
    if (::waitpid(pid, &status, 0) < 0) { std::perror("waitpid"); return 1; }
    if (WIFEXITED(status))
        std::cout << "正常退出 code=" << WEXITSTATUS(status) << '\n';
    else if (WIFSIGNALED(status))
        std::cout << "被信号杀死 signal=" << WTERMSIG(status) << '\n';
}
```

**要点**：`fork` 后子进程复制地址空间（写时复制），但**不复制**其他线程；因此多线程程序 `fork` 出的子进程只能调用 async-signal-safe 函数。`exec` 失败后用 `_exit`，避免把父进程遗留的缓冲区与 `atexit` 逻辑在子进程再跑一遍。

### 示例 3：用 sigaction 优雅退出

```cpp
#include <csignal>
#include <cstdio>
#include <unistd.h>

static volatile sig_atomic_t g_stop = 0;
extern "C" void onTerm(int) { g_stop = 1; }   // 只做最简单的赋值

int main() {
    struct sigaction sa{};
    sa.sa_handler = onTerm;
    sigemptyset(&sa.sa_mask);
    sa.sa_flags = SA_RESTART;
    ::sigaction(SIGTERM, &sa, nullptr);
    ::sigaction(SIGINT, &sa, nullptr);
    while (!g_stop) {
        ::pause();                            // 被信号打断时返回 -1/EINTR
    }
    std::puts("收到终止信号，开始释放资源");
    // 清理：关闭 fd、刷盘、通知对端断开……
}
```

**要点**：信号处理函数可能打断任意一条指令，包括 `malloc` 内部，因此只能写 `volatile sig_atomic_t`、调用 `write` 等 async-signal-safe 函数，绝不能用 `printf`、`malloc`、`std::cout`。`pause()` 被信号打断后返回，循环重新检查标志即可。

## 五、常见陷阱与最佳实践

| 陷阱 | 原因 | 正确做法 |
| --- | --- | --- |
| 假设 `read`/`write` 一次完成 | 慢速设备、管道、信号导致部分读写 | 循环到长度满足，正确处理 `EINTR` |
| 不处理 `EINTR` | 信号打断慢速调用，返回 `-1` | 重试，或设置 `SA_RESTART`（并非覆盖全部调用） |
| fd 泄漏 | 忘记 `close`，或异常路径提前返回 | RAII 包装；非阻塞、`O_CLOEXEC` 全用上 |
| `fork` 后调用非异步信号安全函数 | 子进程只继承一个线程，锁状态可能不一致 | 子进程只调 `exec`/`_exit`；或改用 `posix_spawn` |
| 僵尸进程堆积 | 只 `fork` 不 `wait` | `waitpid`，或忽略 `SIGCHLD` 并处理 `ECHILD` |
| 信号处理函数里 `printf`/`malloc` | 可能重入死锁，行为未定义 | 只置标志或写管道，主循环里做真正处理 |
| 忽略 `SIGPIPE` | 写已关闭管道/Socket 默认杀进程 | `signal(SIGPIPE, SIG_IGN)`，改判 `EPIPE` |
| `mmap` 后文件被截断 | 访问不存在的页触发 `SIGBUS` | 约定文件生命周期，或退回 `read` 拷贝 |
| `open` 权限写死 0777 | 受 `umask` 影响且过宽有安全风险 | 最小权限（0644/0600），敏感文件 0600 |

## 六、与其他主题的关系

- **前置**：[内存管理与资源管理](../../3.%20内存管理与资源管理/README.md)——RAII 是 fd、`mmap`、锁等内核资源的统一释放手段。
- **前置**：[并发与多线程](../../8.%20并发与多线程/README.md)——`fork` 与线程、信号与阻塞调用的交互是难点。
- **同章**：[网络编程：Socket、TCP、UDP、epoll](../网络编程：Socket、TCP、UDP、epoll/README.md)——Socket 本身就是 fd，是系统调用的直接延伸。
- **同章**：[分布式与后端服务](../分布式与后端服务/README.md)——守护进程、systemd unit、容器部署都在这一层之上。
- **延伸**：[编译、调试与工程实践](../../9.%20编译、调试与工程实践/README.md)——`strace`、`gdb`、`valgrind` 是系统层排错主力。
- **延伸**：[性能优化与底层知识](../../10.%20性能优化与底层知识/README.md)——页缓存、缺页与 I/O 路径是性能分析基础。

## 七、自测与面试追问

1. 系统调用和 libc 函数是什么关系？哪些 libc 函数不产生系统调用？
2. 文件描述符的本质是什么？`open` 失败有哪些典型 `errno`？
3. `fork` 后父子进程共享哪些资源、各自独立哪些资源？为什么 `exec` 前用 `_exit`？
4. 为什么 `write` 可能只写一部分？如何实现「全量写」并正确处理错误？
5. `EINTR` 从哪里来？`SA_RESTART` 能解决什么、不能解决什么？
6. 什么是 async-signal-safe 函数？为什么信号处理函数里不能调用 `printf`？
7. `/proc` 与 `/sys` 分别暴露什么？如何用 `/proc/self/maps` 排查内存问题？

## 八、入门路线与练手项目

### 学习路径

1. **读手册**：用 `man 2 open/read/write/fork/execve/waitpid/sigaction` 逐个过，重点看返回值与 `errno`。
2. **写文件工具**：实现 `cat`、`cp` 迷你版，刻意处理部分读写、`EINTR`、权限错误。
3. **造 shell**：用 `fork`/`exec`/`pipe`/`dup2` 实现支持管道与重定向的 mini shell。
4. **读 `/proc`**：解析 `/proc/<pid>/stat`、`/proc/self/maps`，写一个进程观察工具。
5. **跨平台对照**：把同一功能用 Win32 API 写一遍，理解 POSIX 与 Windows 的抽象差异。

### 必读 / 必会

- man-pages（`man 2`、`man 3`、`man 7 signal-safety`）——最权威、最不会过时。
- 《UNIX 环境高级编程》（APUE）——POSIX 系统编程的标准教材。
- Linux 内核文档中 `/proc`、`/sys` 的说明——排查问题的第一手资料。
- RAII 与错误处理规范：自定义删除器、`std::error_code`、`std::expected`（C++23）。
- `strace`、`lsof`、`ss`、`gdb` 的基本用法——定位问题的效率工具。

### 练手项目

1. **健壮的文件拷贝工具（易）**：验收标准：处理 `EINTR` 与部分写；权限/磁盘满时给出可读错误并以非 0 退出；`valgrind --leak-check=full` 无泄漏；输出与 `cp` 逐字节一致。
2. **mini shell（中）**：支持 `|`、`>`、`<`、`&`、`cd`、`exit`。验收标准：`ls | grep cpp > out.txt` 行为与 bash 一致；管道两端正确关闭、无 fd 泄漏；`Ctrl-C` 只杀前台作业；`waitpid` 回收全部子进程、无僵尸。
3. **进程监控小工具（难）**：读 `/proc` 输出类似 `top` 的进程 CPU/内存排行。验收标准：按 CPU 使用率排序并定时刷新；采样间隔可配置；自身内存稳定；能正确显示 CPU 打满的进程；以 systemd user unit 托管并支持 `SIGTERM` 优雅退出。
