// =============================================================================
// 第 7 章 异常处理与错误管理 —— 配套示例合集（单文件、仅标准库、C++17）
// 对应文档：try、catch、throw / 异常安全 / noexcept / 错误码、optional、expected / 断言与日志
// 构建（MSVC）：cl /nologo /std:c++17 /EHsc /utf-8 example.cpp
// 构建（GCC）  ：g++ -std=c++17 -Wall -Wextra -O2 example.cpp -o example.exe
// 运行：example（全部）｜ example --list（列出）｜ example <名称>（只跑一个）；不会 terminate/崩溃
// =============================================================================
#include <cassert>
#include <charconv>
#include <cstddef>
#include <exception>
#include <iostream>
#include <optional>
#include <stdexcept>
#include <string>
#include <system_error>
#include <type_traits>
#include <utility>
#include <vector>
#include <version>

#if __cplusplus >= 202002L && defined(__cpp_lib_expected)
#  include <expected>
#  define KB_HAS_EXPECTED 1
#else
#  define KB_HAS_EXPECTED 0
#endif

namespace {

void section(const char* title) { std::cout << "\n  --- " << title << " ---\n"; }

// =============================================================================
// 演示 1：throw / try / catch 与异常传播（对应主题「try、catch、throw」）
// =============================================================================
struct AppError : std::runtime_error { using std::runtime_error::runtime_error; };
struct TimeoutError : AppError { using AppError::AppError; };

int load_port(const std::string& text) {
    int value = 0;
    const char* begin = text.data();
    const char* end = begin + text.size();
    const std::from_chars_result parsed = std::from_chars(begin, end, value);
    if (parsed.ec != std::errc() || parsed.ptr != end)
        throw std::invalid_argument("端口格式非法: " + text);
    return value;
}

void connect_to(const std::string& host, int port) {
    if (host.empty()) throw AppError("主机名为空");      // 本层不处理，交给上层
    if (port == 0) throw TimeoutError("连接超时: " + host);
}

int demo_try_catch() {
    int caught = 0;
    section("1.1 throw 与按类型捕获");
    try {
        load_port("80a");
    } catch (const std::invalid_argument& e) {
        std::cout << "  捕获 invalid_argument: " << e.what() << '\n'; ++caught;
    }
    section("1.2 派生类 catch 必须写在基类之前");
    try {
        connect_to("db.local", 0);                       // 抛 TimeoutError
    } catch (const TimeoutError& e) {
        std::cout << "  捕获 TimeoutError（最具体）: " << e.what() << '\n'; ++caught;
    } catch (const std::exception& e) {
        std::cout << "  捕获 std::exception: " << e.what() << '\n';
    }
    section("1.3 跨层传播与 rethrow（throw; 保留同一异常对象）");
    try {
        try {
            connect_to("", 80);                          // 抛 AppError
        } catch (const AppError& e) {
            std::cout << "  内层记录日志: " << e.what() << '\n';
            throw;                                       // 重新抛出，动态类型不变
        }
    } catch (const std::runtime_error& e) {              // 外层按更基类捕获同一对象
        std::cout << "  外层捕获同一异常: " << e.what() << '\n'; ++caught;
    }
    std::cout << "  按预期捕获 " << caught << " 次（期望 3）；按值捕获会发生切片。\n";
    return caught == 3 ? 0 : 1;
}

// =============================================================================
// 演示 2：栈展开与 RAII 清理顺序（对应主题「try、catch、throw」「异常安全」）
// =============================================================================
class ScopeGuard {
public:
    explicit ScopeGuard(const char* tag) : tag_(tag) { std::cout << "    构造 " << tag_ << '\n'; }
    ~ScopeGuard() {
        std::cout << "    析构 " << tag_
                  << (std::uncaught_exceptions() > 0 ? "（正在栈展开）" : "（正常退出）") << '\n';
    }
    ScopeGuard(const ScopeGuard&) = delete;
    ScopeGuard& operator=(const ScopeGuard&) = delete;
private:
    const char* tag_;
};
static_assert(std::is_nothrow_destructible<ScopeGuard>::value, "析构默认 noexcept：展开途中再抛会 terminate");

void unwinding_worker(bool fail) {
    ScopeGuard guard1("g1");
    ScopeGuard guard2("g2");
    ScopeGuard guard3("g3");
    if (fail) throw std::runtime_error("unwinding_worker 失败");
    std::cout << "    正常返回\n";
}

int demo_unwinding() {
    section("2.1 正常返回：局部对象按构造逆序析构");
    unwinding_worker(false);
    section("2.2 抛出异常：栈展开阶段逆序析构，然后才进入 catch");
    try {
        ScopeGuard outer("outer");
        unwinding_worker(true);
    } catch (const std::exception& e) {
        std::cout << "  catch 中看到: " << e.what() << "（此时栈已展开完毕）\n";
    }
    std::cout << "  析构默认 noexcept；析构中抛异常会直接触发 std::terminate，故只打印不抛。\n";
    return 0;
}

// =============================================================================
// 演示 3：异常安全三级保证（对应主题「异常安全」）
// 用带计数的 Tracked 资源观察失败路径上临时对象是否全部释放。
// =============================================================================
struct Tracked {
    static long alive;                    // 当前存活的 Tracked 对象数（计数器型资源）
    int value = 0;
    explicit Tracked(int v) : value(v) { ++alive; }
    Tracked(const Tracked& other) : value(other.value) { ++alive; }
    Tracked(Tracked&& other) noexcept : value(other.value) { ++alive; }
    ~Tracked() { --alive; }
};
long Tracked::alive = 0;
static_assert(std::is_nothrow_move_constructible<Tracked>::value, "移动构造 noexcept，容器才敢搬移");

void maybe_throw(bool do_throw) {
    if (do_throw) throw std::runtime_error("模拟中途失败");
}
// 基本保证：失败后对象仍合法，但内容可能已被部分修改
void append_basic(std::vector<Tracked>& values, int n) {
    values.push_back(Tracked(n));         // 已生效
    maybe_throw(true);                    // 失败
}
// 强保证：先改副本，再 noexcept 提交；失败时原对象完全不变
void append_strong(std::vector<Tracked>& values, int n) {
    std::vector<Tracked> next = values;   // 拷贝可能失败，values 不受影响
    next.push_back(Tracked(n));
    maybe_throw(true);                    // 提交前失败，临时对象自动释放
    values.swap(next);                    // noexcept 提交
}
// 不抛保证：提交只做交换，绝不失败
void nothrow_commit(std::vector<Tracked>& target, std::vector<Tracked>& source) noexcept {
    target.swap(source);
}
static_assert(noexcept(nothrow_commit(std::declval<std::vector<Tracked>&>(),
                                      std::declval<std::vector<Tracked>&>())),
              "提交操作必须提供不抛保证（nothrow guarantee）");

int demo_exception_safety() {
    section("3.1 基本保证（basic）：失败后对象仍合法，内容可能已变");
    std::vector<Tracked> basic{Tracked(1), Tracked(2)};
    const std::size_t basic_before = basic.size();
    try { append_basic(basic, 3); }
    catch (const std::exception& e) { std::cout << "  捕获: " << e.what() << '\n'; }
    std::cout << "  失败前 size=" << basic_before << "，失败后 size=" << basic.size() << "（仍合法）\n";

    section("3.2 强保证（strong）：失败后完全不变");
    std::vector<Tracked> strong{Tracked(1), Tracked(2)};
    const std::size_t strong_size = strong.size();
    const int strong_front = strong.front().value;
    const long alive_before = Tracked::alive;
    try { append_strong(strong, 3); }
    catch (const std::exception& e) { std::cout << "  捕获: " << e.what() << '\n'; }
    std::cout << "  size=" << strong.size() << "（期望 " << strong_size << "），front="
              << strong.front().value << "（期望 " << strong_front << "），存活=" << Tracked::alive << '\n';
    const bool strong_ok = strong.size() == strong_size && strong.front().value == strong_front &&
                           Tracked::alive == alive_before;

    section("3.3 不抛保证（nothrow）：只做 noexcept 的 swap 提交");
    std::vector<Tracked> committed;
    nothrow_commit(committed, strong);
    std::cout << "  committed.size=" << committed.size() << "，strong.size=" << strong.size() << "（交换后源为空）\n";
    committed.clear(); strong.clear(); basic.clear();
    std::cout << "  清理后存活 Tracked 对象=" << Tracked::alive << "（期望 0：异常路径无泄漏）\n";
    return (strong_ok && committed.empty() && Tracked::alive == 0) ? 0 : 1;
}

// =============================================================================
// 演示 4：noexcept 与移动 / 容器行为（对应主题「noexcept」）
// =============================================================================
template <bool Nothrow>
struct MoveProbe {
    static int copies;
    static int moves;
    MoveProbe() = default;
    MoveProbe(const MoveProbe&) { ++copies; }
    MoveProbe(MoveProbe&&) noexcept(Nothrow) { ++moves; }
    MoveProbe& operator=(const MoveProbe&) = default;
    MoveProbe& operator=(MoveProbe&&) = default;
};
template <bool Nothrow> int MoveProbe<Nothrow>::copies = 0;
template <bool Nothrow> int MoveProbe<Nothrow>::moves = 0;
using ThrowingMove = MoveProbe<false>;   // 移动可能抛
using NothrowMove = MoveProbe<true>;     // 移动承诺不抛

int safe_divide(int numerator, int denominator) noexcept {
    return denominator == 0 ? 0 : numerator / denominator;
}
static_assert(noexcept(safe_divide(1, 2)), "safe_divide 声明了 noexcept");

int demo_noexcept() {
    section("4.1 移动构造是否 noexcept，决定 vector 扩容用移动还是拷贝");
    ThrowingMove::copies = ThrowingMove::moves = 0;
    {
        std::vector<ThrowingMove> values;
        values.reserve(4);
        for (int i = 0; i < 4; ++i) values.emplace_back();
        values.reserve(8);                                // 触发一次扩容
        std::cout << "  ThrowingMove: copies=" << ThrowingMove::copies << " moves="
                  << ThrowingMove::moves << "（退化为拷贝以维持强异常保证）\n";
    }
    NothrowMove::copies = NothrowMove::moves = 0;
    {
        std::vector<NothrowMove> values;
        values.reserve(4);
        for (int i = 0; i < 4; ++i) values.emplace_back();
        values.reserve(8);
        std::cout << "  NothrowMove : copies=" << NothrowMove::copies << " moves="
                  << NothrowMove::moves << "（扩容放心使用移动）\n";
    }
    section("4.2 std::move_if_noexcept 与诚实的 noexcept 接口");
    ThrowingMove throwing;
    auto&& from_throwing = std::move_if_noexcept(throwing);
    static_assert(std::is_lvalue_reference<decltype(from_throwing)>::value, "可能抛移动返回 const&");
    NothrowMove nothrow;
    auto&& from_nothrow = std::move_if_noexcept(nothrow);
    static_assert(std::is_rvalue_reference<decltype(from_nothrow)>::value, "不抛移动返回右值引用");
    (void)from_throwing; (void)from_nothrow;
    std::cout << "  move_if_noexcept(可能抛)->const&，(不抛)->&&；safe_divide(10,0)="
              << safe_divide(10, 0) << "（noexcept 函数内部自行兜底）\n";
    return (ThrowingMove::copies == 4 && ThrowingMove::moves == 0 &&
            NothrowMove::copies == 0 && NothrowMove::moves == 4) ? 0 : 1;
}

// =============================================================================
// 演示 5：错误处理方式对比（对应主题「错误码、optional、expected 等」）
// =============================================================================
std::optional<int> parse_port_optional(const std::string& text) {
    if (text.empty()) return std::nullopt;
    int value = 0;
    for (char ch : text) {
        if (ch < '0' || ch > '9') return std::nullopt;
        value = value * 10 + (ch - '0');
        if (value > 65535) return std::nullopt;
    }
    return value;
}

std::error_code open_config(const std::string& path, std::string& content) {
    content.clear();
    if (path.empty()) return std::make_error_code(std::errc::invalid_argument);
    if (path == "missing.ini") return std::make_error_code(std::errc::no_such_file_or_directory);
    content = "theme=dark";
    return {};
}

int demo_error_modes() {
    section("5.1 std::error_code：可预期失败 + 不抛接口");
    std::string content;
    std::error_code code = open_config("missing.ini", content);
    if (code == std::errc::no_such_file_or_directory)
        std::cout << "  失败: " << code.message() << "（可与 errc 精确比较，value=" << code.value() << "）\n";
    code = open_config("app.ini", content);
    std::cout << "  成功: content=" << content << "，ec=" << code.value() << '\n';

    section("5.2 std::optional：只表示「可能没有」，不表示「为什么没有」");
    for (const std::string& text : {"8080", "abc", ""}) {
        std::optional<int> port = parse_port_optional(text);
        std::cout << "  parse_port_optional(\"" << text << "\") = "
                  << (port ? std::to_string(*port) : std::string("nullopt")) << '\n';
    }

    section("5.3 std::expected（C++23，用标准版本守卫）");
#if KB_HAS_EXPECTED
    auto parse_expected = [](const std::string& text) -> std::expected<int, std::string> {
        std::optional<int> port = parse_port_optional(text);
        if (!port) return std::unexpected("端口格式非法: " + text);
        return *port;
    };
    const auto good = parse_expected("8080");
    const auto bad = parse_expected("abc");
    std::cout << "  成功分支: " << (good ? std::to_string(*good) : "无")
              << "；失败分支: " << (bad ? "无" : bad.error()) << '\n';
#else
    std::cout << "  当前按 C++17 编译（__cplusplus=" << __cplusplus
              << "），std::expected 不可用；代码已有版本守卫，C++23 下自动启用。\n";
#endif

    std::cout << "  选型：异常=可恢复跨层；error_code=不抛系统边界；optional=只需有无；expected=值或错误\n";
    return 0;
}

// =============================================================================
// 演示 6：断言与日志（对应主题「断言与日志」）
// =============================================================================
enum class LogLevel { Debug = 0, Info = 1, Warning = 2, Error = 3 };

struct Logger {
    LogLevel threshold = LogLevel::Info;
    int emitted = 0;
    int suppressed = 0;
    void log(LogLevel level, const char* module, const std::string& message) {
        if (static_cast<int>(level) < static_cast<int>(threshold)) { ++suppressed; return; }
        static const char* names[] = {"DEBUG", "INFO", "WARN", "ERROR"};
        std::cout << "  [" << names[static_cast<int>(level)] << "] " << module << ": " << message << '\n';
        ++emitted;
    }
};

template <class T>
T clamp_value(T value, T low, T high) {
    static_assert(std::is_arithmetic<T>::value, "clamp_value 只接受算术类型");
    if (value < low) return low;
    if (value > high) return high;
    return value;
}

int demo_assert_log() {
    section("6.1 static_assert：编译期校验契约");
    static_assert(std::is_nothrow_destructible<std::string>::value, "标准库对象析构不应抛");
    std::cout << "  clamp_value(300, 0, 255)=" << clamp_value(300, 0, 255)
              << "（模板参数不满足算术类型时编译期报错）\n";
    section("6.2 assert：管内部 bug，Release（NDEBUG）下被编译掉");
#ifdef NDEBUG
    std::cout << "  当前构建定义了 NDEBUG：assert 不产生运行时代码\n";
#else
    std::cout << "  当前构建未定义 NDEBUG：assert 生效\n";
#endif
    int denominator = 2;
    assert(denominator != 0 && "除数为 0 属于内部 bug");
    std::cout << "  assert 通过：10 / " << denominator << " = " << 10 / denominator << '\n';
    section("6.3 分级日志：可观测信息不应靠 assert");
    Logger logger;
    logger.log(LogLevel::Debug, "parser", "这条被阈值过滤");
    logger.log(LogLevel::Info, "parser", "解析完成，共 3 条记录");
    logger.log(LogLevel::Warning, "config", "未找到可选字段，使用默认值");
    logger.log(LogLevel::Error, "network", "重试 2 次后仍失败");
    std::cout << "  输出 " << logger.emitted << " 条，过滤 " << logger.suppressed << " 条（期望 3 / 1）\n";
    return (logger.emitted == 3 && logger.suppressed == 1) ? 0 : 1;
}

}  // namespace

// =============================================================================
// 示例注册表与 main
// =============================================================================
struct Demo {
    const char* name;
    const char* title;
    int (*fn)();
};

int main(int argc, char** argv) {
    const Demo demos[] = {
        {"try-catch", "throw / try / catch 与异常传播", demo_try_catch},
        {"unwinding", "栈展开与 RAII 清理顺序", demo_unwinding},
        {"safety", "异常安全三级保证（基本 / 强 / 不抛）", demo_exception_safety},
        {"noexcept", "noexcept 与移动、容器行为", demo_noexcept},
        {"error-modes", "错误处理方式对比（error_code / optional / expected）", demo_error_modes},
        {"assert-log", "assert / static_assert 与简易分级日志", demo_assert_log},
    };
    const std::size_t count = sizeof(demos) / sizeof(demos[0]);
    if (argc == 2 && std::string(argv[1]) == "--list") {
        std::cout << "可用示例（共 " << count << " 个）：\n";
        for (std::size_t i = 0; i < count; ++i)
            std::cout << "  " << demos[i].name << "\t" << demos[i].title << '\n';
        return 0;
    }
    auto run_one = [](const Demo& demo) -> int {
        std::cout << "\n===== [" << demo.name << "] " << demo.title << " =====\n";
        try {
            const int rc = demo.fn();
            if (rc != 0) std::cout << "  [失败] 返回码 " << rc << '\n';
            return rc;
        } catch (const std::exception& e) {
            std::cout << "  [异常] " << e.what() << '\n';
        } catch (...) {
            std::cout << "  [异常] 未知类型\n";
        }
        return 1;
    };
    int failures = 0;
    if (argc == 2) {
        const std::string wanted = argv[1];
        bool found = false;
        for (std::size_t i = 0; i < count; ++i)
            if (wanted == demos[i].name) { found = true; failures += run_one(demos[i]); }
        if (!found) {
            std::cout << "未找到示例: " << wanted << "（用 --list 查看名称）\n";
            return 2;
        }
    } else {
        for (std::size_t i = 0; i < count; ++i) failures += run_one(demos[i]);
    }
    std::cout << "\n共 " << count << " 个示例，失败 " << failures << " 个。\n";
    return failures == 0 ? 0 : 1;
}
