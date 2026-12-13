// =============================================================================
// 第 9 章 编译、调试与工程实践 —— 配套示例合集 example.cpp
//
// 对应文档：编译链接过程/头文件与源文件；CMake、Makefile；静态库与动态库；
// 调试工具：gdb、lldb；内存检查：Valgrind、AddressSanitizer；单元测试：
// GoogleTest、Catch2；代码规范、版本控制 Git；性能分析；ABI 与链接错误排查。
// 说明：本章是工具主题，示例以「可演示的工程实践 + 构建/调试方法说明」为主，
//       外部工具（gdb/ASan/CMake 等）只作纯文本输出，不会被实际调用。
// 构建（MSVC）：cl /nologo /std:c++17 /EHsc /utf-8 example.cpp
// 构建（GCC） ：g++ -std=c++17 -Wall -Wextra -O2 example.cpp -o example
// 运行：example（全部）｜example --list（列表）｜example <名称>（单个）
// =============================================================================

#include <cassert>
#include <cstddef>
#include <exception>
#include <iostream>
#include <iterator>
#include <memory>
#include <string>
#include <string_view>
#include <type_traits>
#include <utility>
#include <vector>

// 演示用宏：故意不给参数加括号，用来展示「宏只是文本替换」。
#define KB_SQUARE_BAD(x) (x * x)
#define KB_SQUARE_GOOD(x) ((x) * (x))
// 调试日志宏：展开 __FILE__ / __LINE__ / __func__。
#define KB_LOG(msg)                                                           \
    do {                                                                      \
        std::cout << "[log] " << kb_detail::base_name(__FILE__) << ":"        \
                  << __LINE__ << " (" << __func__ << ") " << msg << "\n";     \
    } while (false)

namespace {
namespace kb_detail {
constexpr std::string_view base_name(std::string_view path) {
    const std::size_t pos = path.find_last_of("/\\");
    return pos == std::string_view::npos ? path : path.substr(pos + 1);
}
void section(const char* title) { std::cout << "\n==== " << title << " ====\n"; }
}  // namespace kb_detail

// ---------------------------------------------------------------------------
// 演示 1：预处理与宏 vs constexpr / inline 常量
//   对应「编译链接过程、头文件与源文件」：预处理只是纯文本替换，宏没有作用域、
//   没有类型检查、实参可能被重复求值；常量与工具函数优先用 constexpr 表达。
// ---------------------------------------------------------------------------
inline constexpr int kMaxItems = 64;        // C++17 inline 变量：可在头文件中定义
constexpr double kPi = 3.141592653589793;   // constexpr 变量：隐式内部链接

int demo_preprocess() {
    kb_detail::section("1. 预处理：宏是文本替换，constexpr 才是编译期常量");
    const int i = 3;
    std::cout << "  KB_SQUARE_BAD(i + 1) = " << KB_SQUARE_BAD(i + 1)
              << "（展开为 i + 1 * i + 1）\n";
    std::cout << "  KB_SQUARE_GOOD(i + 1) = " << KB_SQUARE_GOOD(i + 1) << "\n";
    int call_count = 0;
    const auto next_value = [&call_count]() { ++call_count; return 3; };
    const int macro_result = KB_SQUARE_GOOD(next_value());
    std::cout << "  宏内实参被求值 " << call_count << " 次，结果 " << macro_result
              << "（constexpr 函数只求值一次）\n";
    static_assert(kMaxItems == 64, "kMaxItems 必须是编译期常量");
    std::cout << "  constexpr：kMaxItems = " << kMaxItems << "，kPi = " << kPi
              << "，7 * 7 = " << (7 * 7) << "\n";
#if defined(_MSC_VER)
    std::cout << "  __cplusplus = " << __cplusplus << "（MSVC 默认 199711L）\n";
#else
    std::cout << "  __cplusplus = " << __cplusplus << "\n";
#endif
    return 0;
}

// ---------------------------------------------------------------------------
// 演示 2：ODR、inline 变量与内部/外部链接（对应「头文件与源文件」「链接排查」）
// ---------------------------------------------------------------------------
namespace header_sim {  // 模拟被多个翻译单元 include 的头文件
inline int kDefaultBase = 10;               // inline 变量：全程序唯一实例
inline int square(int x) { return x * x; }  // inline 函数：多 TU 各一份定义
constexpr double kEpsilon = 1e-9;           // constexpr：隐式内部链接
struct Config { static int s_instance_count; };
int Config::s_instance_count = 0;           // 唯一定义（真实工程写在 .cpp）
}  // namespace header_sim
int internal_counter = 0;                   // 匿名命名空间：内部链接

int demo_odr() {
    kb_detail::section("2. ODR：inline 变量、内部链接与唯一定义");
    ++header_sim::Config::s_instance_count;
    header_sim::kDefaultBase += 5;
    std::cout << "  kDefaultBase = " << header_sim::kDefaultBase
              << "，square(6) = " << header_sim::square(6)
              << "，s_instance_count = " << header_sim::Config::s_instance_count
              << "\n";
    internal_counter = 7;
    std::cout << "  匿名命名空间 internal_counter = " << internal_counter
              << "（内部链接），kEpsilon = " << header_sim::kEpsilon << "\n";
    std::cout << "  规则：普通函数/全局变量只能定义在一个 .cpp；inline 函数、inline\n"
              << "        变量、模板、类内成员函数允许多份等价定义；用 nm/dumpbin 看符号\n";
    return 0;
}

// ---------------------------------------------------------------------------
// 演示 3：编译期检查与日志宏（对应「代码规范」与定位手段）
// ---------------------------------------------------------------------------
static_assert(sizeof(int) >= 2, "本示例假设 int 至少 16 位");
template <class T>
constexpr const char* type_family() {
    if constexpr (std::is_integral_v<T>) return "整数（integral）";
    else if constexpr (std::is_floating_point_v<T>) return "浮点（floating point）";
    else return "其它（other）";
}
void log_demo_inner() { KB_LOG("编译期展开的文件名、行号与函数名"); }

int demo_compile_time() {
    kb_detail::section("3. 编译期检查：static_assert、if constexpr 与日志宏");
    std::cout << "  static_assert 通过：sizeof(int) = " << sizeof(int)
              << "，size_t = " << sizeof(std::size_t) << "\n";
    std::cout << "  if constexpr：int -> " << type_family<int>()
              << "，double -> " << type_family<double>() << "\n";
    log_demo_inner();
#if defined(_WIN32)
    std::cout << "  条件编译命中：_WIN32\n";
#else
    std::cout << "  条件编译命中：非 Windows 平台\n";
#endif
    return 0;
}

// ---------------------------------------------------------------------------
// 演示 4：调试友好——assert/NDEBUG 与 RAII 调用轨迹（对应「调试」「内存检查」）
// ---------------------------------------------------------------------------
#if defined(NDEBUG)
constexpr bool kAssertEnabled = false;
#else
constexpr bool kAssertEnabled = true;
#endif
bool soft_check(bool condition, const char* expression) {
    if (!condition) {
        std::cout << "    [CHECK 失败] " << expression << "  @ "
                  << kb_detail::base_name(__FILE__) << "\n";
    }
    return condition;
}
class TraceScope {
public:
    explicit TraceScope(const char* name) : name_(name) {
        std::cout << "    -> 进入 " << name_ << "\n";
    }
    ~TraceScope() { std::cout << "    <- 离开 " << name_ << "\n"; }
    TraceScope(const TraceScope&) = delete;
    TraceScope& operator=(const TraceScope&) = delete;
private:
    const char* name_;
};
int debug_divide(int a, int b) {
    TraceScope scope("debug_divide");
    assert(b != 0 && "除数不能为 0");   // 条件恒成立，避免示例真的 abort
    return a / b;
}
int demo_debugging() {
    kb_detail::section("4. 调试友好：assert/NDEBUG 与 RAII 调用轨迹");
    std::cout << "  assert 是否生效："
              << (kAssertEnabled ? "是（未定义 NDEBUG）" : "否（定义了 NDEBUG）")
              << "\n";
    std::cout << "  12 / 3 = " << debug_divide(12, 3) << "（->/<- 即调用栈轨迹）\n";
    const bool ok1 = soft_check(2 + 2 == 4, "2 + 2 == 4");
    const bool ok2 = soft_check(2 + 2 == 5, "2 + 2 == 5");
    std::cout << "  可恢复检查：" << (ok1 ? "通过" : "失败") << " / "
              << (ok2 ? "通过" : "失败") << "（失败只打印，不 abort）\n";
    return 0;
}
// ---------------------------------------------------------------------------
// 演示 5：Pimpl 惯用法与接口隔离（对应「头文件与源文件」「静态库与动态库」）
//   头文件只暴露接口与一个不透明指针；改 Impl 只重编 Widget.cpp。
// ---------------------------------------------------------------------------
class Widget {
public:
    explicit Widget(int id);
    ~Widget();                              // 必须在 Impl 完整之后定义
    Widget(Widget&&) noexcept;
    Widget& operator=(Widget&&) noexcept;
    Widget(const Widget&) = delete;
    int id() const;
    void add_layer(std::string_view name);
    void draw() const;
private:
    struct Impl;
    std::unique_ptr<Impl> impl_;
};
struct Widget::Impl {
    int id = 0;
    std::vector<std::string> layers;
};
Widget::Widget(int id) : impl_(std::make_unique<Impl>()) { impl_->id = id; }
Widget::~Widget() = default;
Widget::Widget(Widget&&) noexcept = default;
Widget& Widget::operator=(Widget&&) noexcept = default;
int Widget::id() const { return impl_->id; }
void Widget::add_layer(std::string_view name) {
    impl_->layers.emplace_back(std::string(name));
}
void Widget::draw() const {
    std::cout << "    Widget#" << impl_->id << " 图层：";
    for (const std::string& layer : impl_->layers) std::cout << layer << " ";
    std::cout << "\n";
}
int demo_pimpl() {
    kb_detail::section("5. Pimpl：接口隔离与编译依赖削减");
    static_assert(!std::is_copy_constructible_v<Widget>, "Widget 应为仅移动类型");
    std::cout << "  sizeof(Widget) = " << sizeof(Widget) << "，sizeof(void*) = "
              << sizeof(void*) << "（接口对象只持有一个不透明指针）\n";
    Widget widget(42);
    widget.add_layer("background");
    widget.add_layer("overlay");
    widget.draw();
    Widget moved = std::move(widget);
    std::cout << "  移动后仍可用，id = " << moved.id()
              << "；头文件不 include <vector>/<string>，改实现只重编 Widget.cpp\n";
    return 0;
}
// ---------------------------------------------------------------------------
// 演示 6：极简单元测试框架（测试注册表 + CHECK/EXPECT + 失败统计）
//   对应「单元测试：GoogleTest、Catch2」：断言、注册、汇总与退出码。
// ---------------------------------------------------------------------------
namespace mini_test {
int g_checks = 0;
int g_failures = 0;
using TestFn = void (*)();
struct TestCase { const char* name; TestFn fn; };
std::vector<TestCase>& registry() {
    static std::vector<TestCase> cases;
    return cases;
}
struct Registrar {
    Registrar(const char* name, TestFn fn) { registry().push_back(TestCase{name, fn}); }
};
}  // namespace mini_test
#define KB_EXPECT(cond)                                                       \
    do {                                                                      \
        ++mini_test::g_checks;                                                \
        if (!(cond)) {                                                        \
            ++mini_test::g_failures;                                          \
            std::cout << "    [FAIL] " #cond " ("                             \
                      << kb_detail::base_name(__FILE__) << ":" << __LINE__    \
                      << ")\n";                                               \
        }                                                                     \
    } while (false)
#define KB_TEST(name)                                                         \
    static void name();                                                       \
    static const mini_test::Registrar kb_test_reg_##name(#name, &name);       \
    static void name()
KB_TEST(test_vector_size) {
    std::vector<int> values{1, 2, 3};
    KB_EXPECT(values.size() == std::size_t{3});
    KB_EXPECT(values.front() == 1);
}
KB_TEST(test_string_view) {
    const std::string_view text = "kb";
    KB_EXPECT(text.size() == std::size_t{2});
    KB_EXPECT(text.substr(1) == "b");
}
// 这条测试故意失败：演示框架如何报告失败，演示结束会把失败计数清零。
KB_TEST(test_intentional_failure) { KB_EXPECT(1 + 1 == 3); }
int demo_unit_test() {
    kb_detail::section("6. 极简单元测试框架：注册、断言与失败统计");
    int failures = 0;
    std::size_t run = 0;
    for (const mini_test::TestCase& test : mini_test::registry()) {
        ++run;
        const int before = mini_test::g_failures;
        std::cout << "  [ RUN      ] " << test.name << "\n";
        try {
            test.fn();
        } catch (const std::exception& error) {
            ++mini_test::g_failures;
            std::cout << "    [异常] " << error.what() << "\n";
        }
        const bool ok = mini_test::g_failures == before;
        std::cout << (ok ? "  [       OK ] " : "  [  FAILED  ] ") << test.name << "\n";
        failures += ok ? 0 : 1;
    }
    std::cout << "  汇总：运行 " << run << " 个测试，断言 " << mini_test::g_checks
              << " 条，失败 " << failures << " 个\n";
    if (failures == 1 && mini_test::g_checks >= 5) {
        std::cout << "  预期内失败已被正确捕获（test_intentional_failure）\n";
        mini_test::g_failures = 0;
        return 0;
    }
    return failures == 0 ? 0 : 1;
}
// ---------------------------------------------------------------------------
// 演示 7：构建与调试工具说明（纯文本，不调用外部工具）
//   对应「CMake、Makefile」「内存检查」「性能分析」。
// ---------------------------------------------------------------------------
int demo_build_tools() {
    kb_detail::section("7. 构建与调试工具说明（只打印文本，不执行）");
#if defined(_MSC_VER)
    std::cout << "  当前编译器：MSVC，_MSC_VER = " << _MSC_VER << "，指针 "
              << sizeof(void*) * 8 << " 位\n";
#elif defined(__GNUC__)
    std::cout << "  当前编译器：GCC/Clang，__GNUC__ = " << __GNUC__ << "，指针 "
              << sizeof(void*) * 8 << " 位\n";
#else
    std::cout << "  当前编译器：未知，指针 " << sizeof(void*) * 8 << " 位\n";
#endif
#ifdef NDEBUG
    std::cout << "  构建类型：Release（NDEBUG 已定义）\n";
#else
    std::cout << "  构建类型：Debug 风格（NDEBUG 未定义，assert 生效）\n";
#endif
    std::cout << "  --- CMake（可执行文件 + 静态库 + 测试）---\n"
              << "    cmake_minimum_required(VERSION 3.16)\n"
              << "    project(kb_example CXX)\n"
              << "    add_library(kb_core STATIC src/core.cpp)\n"
              << "    add_executable(app src/main.cpp)\n"
              << "    target_link_libraries(app PRIVATE kb_core)\n"
              << "    enable_testing()\n"
              << "    add_test(NAME smoke COMMAND app --list)\n"
              << "  --- Makefile（头文件依赖自动生成）---\n"
              << "    CXXFLAGS := -std=c++17 -Wall -Wextra -O2 -MMD -MP\n"
              << "    app: main.o core.o\n"
              << "        $(CXX) $^ -o $@\n"
              << "    -include main.d core.d\n"
              << "  --- 调试 / 内存检查 / 剖析（纯文本命令，不执行）---\n"
              << "    gdb ./app  -> run / bt / frame 1 / info locals / break main.cpp:42\n"
              << "    lldb ./app -> run / bt / frame select 1 / frame variable\n"
              << "    g++ -g -fsanitize=address,undefined app.cpp -o app_asan\n"
              << "    cl /std:c++17 /EHsc /fsanitize=address app.cpp\n"
              << "    valgrind --leak-check=full --track-origins=yes ./app\n";
    std::cout << "  链接错误速查：未定义引用 = 只声明未定义 / 漏链库 / 名字修饰不一致\n";
    return 0;
}
// ===========================================================================
// 示例注册表与命令行入口
// ===========================================================================
struct Demo {
    const char* name;
    const char* title;
    int (*fn)();
};
const Demo kDemos[] = {
    {"preprocess", "预处理与宏 vs constexpr/inline 常量", &demo_preprocess},
    {"odr", "ODR 与 inline 变量、内部/外部链接", &demo_odr},
    {"compile_time", "编译期检查：static_assert 与日志宏", &demo_compile_time},
    {"debugging", "调试友好：assert/NDEBUG 与调用轨迹", &demo_debugging},
    {"pimpl", "Pimpl 惯用法与接口隔离", &demo_pimpl},
    {"unit_test", "极简单元测试框架与失败统计", &demo_unit_test},
    {"build_tools", "构建与调试工具说明（纯文本）", &demo_build_tools},
};
void print_usage() {
    std::cout << "用法：\n"
              << "  example           运行全部示例\n"
              << "  example --list    列出全部示例\n"
              << "  example <名称>    只运行指定示例\n";
}
void list_demos() {
    std::cout << "共 " << std::size(kDemos) << " 个示例：\n";
    for (const Demo& demo : kDemos) {
        std::cout << "  " << demo.name << "  -  " << demo.title << "\n";
    }
}
const Demo* find_demo(std::string_view name) {
    for (const Demo& demo : kDemos) if (name == demo.name) return &demo;
    return nullptr;
}
int run_demo(const Demo& demo) {
    std::cout << "\n### 运行示例：" << demo.name << " —— " << demo.title << " ###\n";
    try {
        return demo.fn();
    } catch (const std::exception& error) {
        std::cout << "  [异常] 示例抛出 std::exception：" << error.what() << "\n";
        return 1;
    } catch (...) {
        std::cout << "  [异常] 示例抛出未知异常\n";
        return 1;
    }
}
}  // namespace
int main(int argc, char** argv) {
    std::cout << "第 9 章 编译、调试与工程实践 —— 示例合集\n";
    std::cout << "（无参数运行全部；--list 查看列表；<名称> 只跑单个）\n";
    if (argc > 1) {
        const std::string_view arg = argv[1];
        if (arg == "--list" || arg == "-l") { list_demos(); return 0; }
        if (arg == "--help" || arg == "-h") { print_usage(); return 0; }
        const Demo* demo = find_demo(arg);
        if (demo == nullptr) {
            std::cout << "未知示例：" << arg << "\n";
            print_usage();
            return 2;
        }
        return run_demo(*demo);
    }
    int failed = 0;
    for (const Demo& demo : kDemos) if (run_demo(demo) != 0) ++failed;
    std::cout << "\n全部示例执行完毕：" << std::size(kDemos) << " 个中 " << failed
              << " 个失败\n";
    return failed == 0 ? 0 : 1;
}
