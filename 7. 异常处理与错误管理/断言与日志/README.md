> 所属章节：[7. 异常处理与错误管理](../README.md)｜[返回知识库总目录](../../README.md)

# 断言与日志

## 一、定位与解决的问题

程序里有两类「异常情况」需要区分：**程序自身的 bug**（内部不变式被破坏、不可能到达的分支被走到）和**运行时可观测的事实**（请求失败、连接超时、重试次数、耗时）。前者对应的正确反应是**立即失败**，把现场留在崩溃点，而不是带病运行；后者需要被**记录、分级、检索**，供事后分析。断言（assert）负责前者，日志（logging）负责后者。

`assert` 在调试构建中生效，条件为假时打印表达式、文件、行号并 `abort`；Release 构建通常定义 `NDEBUG`，断言被编译成空操作。`static_assert` 是编译期断言，用来在模板实例化时检查类型契约，失败直接编译报错。断言的核心原则是：**只检查程序内部的不变式，不用它校验用户输入**——用户输入非法是预期内的事，应该用异常、错误码或 `std::expected` 处理和上报；而断言一旦失效（Release 下被移除），这类检查就彻底消失。日志则要解决「线上发生了什么」：分级、结构化字段、调试/发布构建的开关差异、崩溃现场（core dump / backtrace）以及日志自身的开销。

## 二、核心概念

| 概念 | 说明 | 关键要点 |
| --- | --- | --- |
| `assert` | 运行期断言宏，条件为假时输出表达式/文件/行并 `abort` | 受 `NDEBUG` 控制；不要放副作用 |
| `static_assert` | 编译期断言，条件必须是常量表达式 | C++17 起可省略消息；模板契约常用 |
| `NDEBUG` | 定义后 `assert` 变为空操作 | Release 构建常见 `-DNDEBUG`，断言消失 |
| 内部不变式（invariant） | 代码逻辑保证为真的条件，如「已初始化」「下标在范围内」 | 违反就是 bug，应尽早暴露 |
| 用户输入校验 | 外部数据可能不合法，属于正常分支 | 用异常/错误码/`expected`，不用 `assert` |
| 快速失败（fail fast） | 出错立即终止，避免破坏更多状态 | 断言 + core dump 是最直接的现场保留方式 |
| 日志级别 | TRACE/DEBUG/INFO/WARN/ERROR/FATAL | 级别语义要统一；ERROR 应当「可行动」 |
| 结构化日志 | 以 key=value 或 JSON 输出字段 | 便于检索、聚合、告警；避免拼自然语言 |
| 调试构建 | `-O0 -g`，断言开启，日志全开 | 复现问题、看完整栈与变量 |
| 发布构建 | `-O2 -DNDEBUG`，断言关闭，日志过滤/采样 | 性能与体积优先，保留关键 ERROR/FATAL |
| core dump | 崩溃瞬间的进程内存快照（`ulimit -c`、Windows MiniDump） | 事后用 gdb 看栈与变量；需保留符号 |
| backtrace | 运行时或调试器中的调用栈回溯 | `-g`、`-rdynamic` 才能符号化；信号处理器中要谨慎 |

## 三、语法速查

```cpp
#include <cassert>
#include <cstddef>
#include <cstdlib>
// 1. 运行期断言：只用于内部不变式
assert(ptr != nullptr);
assert(index < size());
// 2. 断言中不要放副作用：NDEBUG 下整条表达式消失
// assert(init() == 0);           // Release 下 init() 根本不会被调用
const int rc = init();
assert(rc == 0);
// 3. 编译期断言
static_assert(sizeof(void*) >= 4, "需要 32/64 位平台");
static_assert(sizeof(int) == 4);                 // C++17 起可省略消息
// 4. 构建配置（命令行约定）：调试 -O0 -g；发布 -O2 -DNDEBUG
// 5. 自定义断言宏：保留表达式、文件、行号，并记录上下文
#define CHECK(cond)                                                     \
    do {                                                                \
        if (!(cond)) { report(#cond, __FILE__, __LINE__); std::abort(); } \
    } while (0)
// 6. 日志宏（示意）：级别过低时连参数求值都跳过
#define LOG(level, ...) do { if (isEnabled(level)) logImpl(level, __VA_ARGS__); } while (0)
// 7. 结构化日志：一行一个 JSON 对象，字段可查询
LOG(LogLevel::Error, R"({"event":"request","request_id":42,"status":500})");
```

## 四、代码示例

### 示例 1：`NDEBUG` 如何改变 `assert` 的行为

```cpp
#include <cassert>
#include <iostream>
int nextId() {
    static int id = 0;
    return ++id;
}
int main() {
#ifdef NDEBUG
    std::cout << "NDEBUG：assert 被替换为空操作\n";
#endif
    // 错误用法：Release 下 nextId() 不会执行，副作用消失
    // assert(nextId() == 1);
    const int id = nextId();   // 正确：先求值，再断言
    assert(id == 1);
    int* p = nullptr;
    (void)p;
    // assert(p != nullptr);   // 取消注释，调试构建会打印信息并终止
    std::cout << "id = " << id << '\n';
}
```

编译方式不同，行为就不同：`g++ main.cpp -DNDEBUG -O2` 时断言全部消失，`g++ main.cpp -O0 -g` 时断言生效。由此得到两条铁律：**断言里不要写副作用**（否则 Release 下逻辑悄悄改变）；**不要把必须执行的检查放在断言里**（Release 下它不存在）。

### 示例 2：`static_assert` 在模板实例化时检查契约

```cpp
#include <cassert>
#include <cstddef>
#include <type_traits>
template <class T, std::size_t N>
class FixedBuffer {
    static_assert(N > 0, "N 必须大于 0");
    static_assert(std::is_trivially_copyable_v<T>, "T 必须可平凡复制");
public:
    T& at(std::size_t i) {
        assert(i < N);           // 运行期不变式：调用方保证下标合法
        return data_[i];
    }
private:
    T data_[N]{};
};
// FixedBuffer<std::string, 8> bad;   // 编译期报错：string 不可平凡复制
// FixedBuffer<int, 0> empty;         // 编译期报错：N 必须大于 0
int main() {
    FixedBuffer<int, 4> buffer;
    buffer.at(0) = 42;
    (void)buffer;
}
```

`static_assert` 的报错发生在编译期，信息里带有你写的说明，比「模板实例化三层后某处报错」好读得多。它适合检查模板参数是否满足算法前提：类型是否可平凡复制、是否可比较、尺寸是否满足 ABI 要求等。

### 示例 3：断言管内部 bug，异常管外部输入

```cpp
#include <cassert>
#include <stdexcept>
#include <string>
class Connection {
public:
    void open(const std::string& host) {
        if (host.empty())                       // 外部输入：可恢复，抛异常
            throw std::invalid_argument("host 不能为空");
        assert(!open_ && "重复 open 是调用方逻辑错误");   // 内部不变式
        open_ = true;
    }
    void send(const std::string& payload) const {
        assert(open_ && "send 前必须先 open");           // 生命周期契约
        if (payload.empty())                    // 空消息是合法输入
            return;
    }
private:
    bool open_ = false;
};
int main() {
    Connection c;
    try {
        c.open("");              // 抛异常，由调用方决定如何提示用户
    } catch (const std::invalid_argument&) {
        // 记录/提示，不终止进程
    }
    c.open("example.com");
    c.send("ping");
}
```

判断标准是「谁来负责」：用户输入、配置文件、网络报文、磁盘内容都可能不合法，这是**正常分支**，必须用异常/错误码处理并可恢复；而「`send` 之前一定 `open` 过」是**程序自己保证**的前提，破坏它说明有 bug，快速失败反而能保护数据。把外部输入交给 `assert` 是最常见的严重错误：Release 下断言消失，非法输入被直接放行，可能变成安全漏洞。

### 示例 4：分级日志与结构化日志

```cpp
#include <iostream>
#include <ostream>
#include <string_view>
enum class LogLevel { Trace = 0, Debug, Info, Warn, Error, Fatal };
const char* levelName(LogLevel level) {
    static const char* names[] = {"TRACE", "DEBUG", "INFO", "WARN", "ERROR", "FATAL"};
    return names[static_cast<int>(level)];
}
class Logger {
public:
    explicit Logger(std::ostream& out = std::clog, LogLevel min = LogLevel::Info)
        : out_(out), min_(min) {}
    void log(LogLevel level, std::string_view msg) {
        if (static_cast<int>(level) < static_cast<int>(min_))
            return;                        // 级别过滤：调试构建可下调到 Trace
        out_ << '[' << levelName(level) << "] " << msg << '\n';
    }
private:
    std::ostream& out_;
    LogLevel min_;
};
int main() {
    Logger logger;
    logger.log(LogLevel::Debug, "这条会被默认级别过滤");
    logger.log(LogLevel::Info, R"({"event":"startup","port":8080})");
    logger.log(LogLevel::Error, R"({"event":"request","request_id":42,"status":500})");
}
```

结构化日志把「事件」写成字段：`event`、`request_id`、`status`，日志系统可以按字段检索、聚合与告警；自然语言日志只能靠正则猜。生产环境通常还会带时间戳、线程 ID、服务名、trace ID。级别语义要统一：`WARN` 表示「需要关注但可自愈」，`ERROR` 表示「本次请求失败/需要人介入」，`FATAL` 表示「进程无法继续」。

### 示例 5：崩溃现场——core dump 与 backtrace（简述）

```cpp
#include <csignal>
#include <cstdio>
#include <cstdlib>
#if defined(__linux__)
#include <execinfo.h>
#endif
void dumpBacktrace() {
#if defined(__linux__)
    void* frames[64];
    const int n = ::backtrace(frames, 64);
    char** symbols = ::backtrace_symbols(frames, n);
    for (int i = 0; i < n; ++i)
        std::fprintf(stderr, "  #%d %s\n", i, symbols[i]);
    std::free(symbols);    // 生产环境应改用更安全的崩溃上报库
#else
    std::fprintf(stderr, "Windows：用 MiniDumpWriteDump 生成 dump，配合 PDB 分析\n");
#endif
}
void onFatal(int sig) {
    std::fprintf(stderr, "收到信号 %d\n", sig);
    dumpBacktrace();
    std::abort();
}
int main() {
    std::signal(SIGSEGV, onFatal);   // 仅示意；处理器中不宜调用非 async-signal-safe 函数
    volatile int* p = nullptr;
    *p = 1;                          // 故意触发段错误，仅供阅读
}
```

现场信息有两条路：**core dump**（`ulimit -c unlimited` 后崩溃留下 core 文件，用 `gdb ./app core` 执行 `bt` 看完整栈）和**运行时 backtrace**（`backtrace()`/`CaptureStackBackTrace`，需 `-g` 编译、`-rdynamic` 链接才能把地址解析成函数名）。Windows 上对应 MiniDump + PDB。工程上更推荐接入成熟的崩溃上报组件，由它在信号处理器里只做最小、异步安全的操作，把 dump 交给独立进程处理。

## 五、常见陷阱与最佳实践

| 陷阱 | 原因 | 正确做法 |
| --- | --- | --- |
| 用 `assert` 校验用户输入 | Release 下断言消失，非法数据被放行 | 外部输入用异常/错误码/`expected` |
| `assert` 中带副作用 | `NDEBUG` 下表达式不执行，逻辑被悄悄改变 | 先求值存入变量，再断言变量 |
| 把必须执行的检查放进 `assert` | 发布构建中检查不存在 | 关键前置条件用异常或显式错误处理 |
| 依赖 Release 中的断言拦截越界/空指针 | 断言被优化掉，问题变成未定义行为 | 边界检查用真实分支 + 异常/错误码 |
| 日志在热点路径拼接字符串 | 格式化、分配、IO 阻塞业务线程 | 级别判断前置、惰性求值、异步日志、采样 |
| 日志无上下文（只有一句「失败」） | 无法定位请求、线程、输入 | 结构化字段：request_id、thread_id、耗时、状态码 |
| 日志级别滥用（全 INFO/全 ERROR） | 噪声淹没信号，告警失效 | 明确级别语义；ERROR 必须可行动 |
| 崩溃转储未开启 / 无符号 | 线上崩溃无现场，无法定位 | 发布包保留符号、开启 core dump 或接入崩溃上报 |

## 六、与其他主题的关系

- **前置**：[try/catch/throw](../try、catch、throw/README.md)——不可恢复的程序错误用断言，可恢复的用异常，二者要划清边界。
- **同章**：[错误码、optional、expected 等错误处理方式](../错误码、optional、expected%20等错误处理方式/README.md)——用户输入与运行时失败用返回式机制表达并记录。
- **同章**：[noexcept](../noexcept/README.md)——日志/清理路径中的失败不能破坏 `noexcept` 契约。
- **延伸**：[第 9 章 编译、调试与工程实践](../../9.%20编译、调试与工程实践/README.md)——gdb/lldb、ASan、GoogleTest/Catch2 与断言的关系。
- **延伸**：[第 10 章 性能优化与底层知识](../../10.%20性能优化与底层知识/README.md)——日志与断言的开销、profiling 与观测。
- **延伸**：[第 11 章 应用方向进阶](../../11.%20应用方向进阶/README.md)——服务端可观测性（日志、指标、链路追踪）与线上排障。

## 七、自测与面试追问

1. `assert` 在 Release 构建中会发生什么？为什么断言中不能有副作用？
2. 举三个「应该用断言」和三个「应该用异常/错误码」的场景，并说明判断依据。
3. `static_assert` 与 `assert` 的执行时机、检查内容、失败后果分别是什么？
4. 结构化日志相比自然语言日志有什么优势？一条好的请求日志应该包含哪些字段？
5. 调试构建与发布构建在断言、优化、符号、日志上有哪些差异？分别带来什么风险？
6. core dump 和 backtrace 各自如何获取？为什么需要 `-g`、符号表或 MiniDump？
7. 热点路径上打日志怎样避免拖慢程序？异步日志有什么代价？
