// ============================================================================
// 第 1 章 基础语法与程序设计 —— 配套示例合集（example.cpp）
// 对应文档：本章 README.md 与 7 个主题子目录的 README：
//   变量/常量/作用域/生命周期、运算符与类型转换、流程控制、函数、
//   数组/字符串/结构体/枚举/联合体、命名空间/预处理/头文件、输入输出。
// 构建（MSVC）: cl /nologo /std:c++17 /EHsc /utf-8 example.cpp
// 构建（GCC）:  g++ -std=c++17 -Wall -Wextra example.cpp -o example
// 运行方式：无参数运行全部安全示例；--list 列出全部示例；<名称> 只运行指定示例。
// 仅使用 C++17 标准库；输出确定、总运行时间远小于 3 秒；UB 写法只用注释说明。
// ============================================================================

#include <array>
#include <cstddef>
#include <cstdint>
#include <iomanip>
#include <iostream>
#include <limits>
#include <sstream>
#include <string>
#include <string_view>
#include <utility>
#include <variant>

namespace {

// 统一的小节标题输出，保证每个演示边界清晰。
void print_header(const char* title)
{
    std::cout << "\n== " << title << " ==\n";
}

// 演示 1：变量、常量、作用域、生命周期（主题 1）
int demo_variables()
{
    print_header("演示 1：变量、常量、作用域、生命周期");
    // sizeof 返回 std::size_t；类型大小由实现定义，不能假设 int 一定是 4 字节。
    std::cout << "  sizeof: char=" << sizeof(char) << " int=" << sizeof(int)
              << " double=" << sizeof(double) << " 字节\n";
    static_assert(sizeof(char) == 1, "char 的大小按定义恒为 1 字节");
    // 初始化：优先列表初始化 {}，它禁止窄化转换（narrowing）。
    int copied = 42, direct(7), listed{2024}, zeroed{};  // int x{3.14}; 会因窄化编译失败
    std::cout << "  初始化: " << copied << ' ' << direct << ' ' << listed << ' '
              << zeroed << '\n';
    // const 只保证运行期只读；constexpr 是编译期常量，可作数组长度。
    constexpr int kMaxScore = 100;
    const int runtimeReadOnly = kMaxScore;
    int scores[kMaxScore]{90, 85};  // 其余元素值初始化为 0
    std::cout << "  constexpr=" << kMaxScore << " 运行期只读=" << runtimeReadOnly
              << " scores[2]=" << scores[2] << '\n';
    // 引用是别名（必须初始化、不可改绑）；指针保存地址（可为空）。
    int value = 10, &alias = value, *pointer = &value;
    alias += 5;
    *pointer += 5;
    std::cout << "  引用与指针同时修改，value=" << value << '\n';
    // 块作用域对象离开 {} 即析构；static 局部变量只初始化一次、活到程序结束。
    struct Tag {
        Tag() { std::cout << "  [block-local] 构造：进入块作用域\n"; }
        ~Tag() { std::cout << "  [block-local] 析构：生命周期结束\n"; }
    };
    { Tag tag; }
    static int call_count = 0;  // 只初始化一次，活到程序结束
    const int id1 = ++call_count, id2 = ++call_count;
    std::cout << "  static 局部计数器: " << id1 << ", " << id2 << '\n';
    // 作用域遮蔽（shadowing）需用 :: 或重命名访问外层；此处用嵌套块演示名字可见范围。
    int outer = 1;
    { int inner = outer + 1; std::cout << "  嵌套块: outer=" << outer
                                       << " inner=" << inner << '\n'; }
    return 0;
}

// 演示 2：运算符、表达式、类型转换（主题 2）
int demo_operators()
{
    print_header("演示 2：运算符、表达式、隐式类型转换");
    // 优先级与结合性：乘除先于加减，括号显式改变求值顺序。
    std::cout << "  2+3*4=" << 2 + 3 * 4 << ", (2+3)*4=" << (2 + 3) * 4 << '\n';
    // 整数除法向零截断，取模符号随被除数（C++11 起有定义）。
    std::cout << "  7/2=" << 7 / 2 << " 7%2=" << 7 % 2 << " -7/2=" << -7 / 2
              << " -7%2=" << -7 % 2 << '\n';
    // 隐式转换：int 提升为 double；显式截断避免 C4244 告警。
    const double total = 19.9 * 3;
    std::cout << "  隐式提升 total=" << total
              << " 显式截断=" << static_cast<int>(total) << '\n';
    // 无符号回绕（wrap-around）有定义；有符号溢出是 UB（禁止实际执行）：
    //   int x = std::numeric_limits<int>::max(); x += 1;  // UB
    std::uint8_t byte = 255;
    std::cout << "  uint8_t 255+1 回绕=" << static_cast<int>(++byte)
              << " 加宽后 INT_MAX+1="
              << static_cast<long long>(std::numeric_limits<int>::max()) + 1 << '\n';
    // 有符号/无符号混合运算：-1 参与无符号运算会变成最大值，比较结果反直觉。
    const int negative = -1;
    std::cout << "  unsigned(-1)=" << static_cast<unsigned int>(negative)
              << " 其 < 1u = " << (static_cast<unsigned int>(negative) < 1u) << '\n';
    // 位运算：掩码 / 置位 / 异或，建议使用无符号类型。
    const unsigned int flags = 0xA5u, mask = 0x0Fu;
    std::cout << std::hex << std::showbase << "  位运算: &=" << (flags & mask)
              << " |=" << (flags | mask) << " ^=" << (flags ^ mask)
              << std::dec << std::noshowbase << '\n';
    // 三目运算符与短路求值：&& 左侧为 false 时右侧不求值。
    bool called = false;
    auto touch = [&called]() { called = true; return true; };
    const bool result = false && touch();
    std::cout << "  max=" << (5 > 9 ? 5 : 9) << " 短路后 called=" << std::boolalpha
              << called << std::noboolalpha << " 表达式=" << result << '\n';
    return 0;
}

// 演示 3：流程控制（主题 3）
int demo_control_flow()
{
    print_header("演示 3：流程控制（条件、循环、跳转）");
    // if / else if / else：按区间分类。
    auto grade = [](int score) -> char {
        if (score >= 90) return 'A';
        if (score >= 75) return 'B';
        return score >= 60 ? 'C' : 'D';
    };
    std::cout << "  等级: " << grade(95) << grade(80) << grade(60) << grade(42)
              << '\n';
    // switch + [[fallthrough]]：显式声明「故意贯穿」到下一个 case。
    int light = 1; std::string signal;
    switch (light) {
    case 1: signal += "红"; [[fallthrough]];
    case 2: signal += "黄"; [[fallthrough]];
    case 3: signal += "绿"; break;
    default: signal += "无效";
    }
    std::cout << "  switch: " << signal << '\n';
    // for / range-for / while / do-while。
    int sum = 0;
    for (int i = 1; i <= 10; ++i) sum += i;
    int range_sum = 0;
    for (int v : std::array{3, 1, 4, 1, 5}) range_sum += v;
    int n = 27, steps = 0;
    while (n != 1) {  // Collatz 序列步数，输出确定
        n = (n % 2 == 0) ? n / 2 : 3 * n + 1;
        ++steps;
    }
    int attempts = 0;
    do { ++attempts; } while (attempts < 3);  // 循环体至少执行一次
    std::cout << "  for 求和=" << sum << " range-for=" << range_sum
              << " Collatz(27) 步数=" << steps << " do-while=" << attempts << '\n';
    // break / continue：跳过非 7 的倍数，找到第一个就提前结束。
    int first = -1;
    for (int i = 1; i <= 100; ++i) {
        if (i % 7 != 0) continue;
        first = i;
        break;
    }
    std::cout << "  第一个 7 的倍数=" << first << '\n';
    // 嵌套循环：乘法表片段。
    std::cout << "  乘法表片段:\n";
    for (int i = 1; i <= 3; ++i)
        for (int j = 1; j <= i; ++j)
            std::cout << "   " << i << 'x' << j << '=' << i * j << (j == i ? "\n" : " ");
    // 跳转语句还有 goto；它会破坏作用域，现代 C++ 用 RAII + 提前 return 替代。
    return 0;
}

// 演示 4：函数（主题 4）——辅助函数放在匿名命名空间，避免链接冲突
std::string greet(const std::string& name, const std::string& prefix = "你好") { return prefix + "，" + name + "！"; }
// 函数重载（overload）：编译器按实参类型选择最佳匹配。
std::string describe(int value) { return "int(" + std::to_string(value) + ")"; }
std::string describe(double value) { return "double(" + std::to_string(value) + ")"; }
std::string describe(const std::string& value) { return "string(" + value + ")"; }
void add_to(int& target, int delta) { target += delta; }  // 引用传参：可修改实参
int read_only(const int& value) { return value * 2; }     // const 引用：只读且免拷贝
int factorial(int n) { return n <= 1 ? 1 : n * factorial(n - 1); }
// 函数指针：把「行为」作为参数传入，是 std::function / lambda 的前身。
int apply(int (*op)(int, int), int a, int b) { return op(a, b); }
int add(int a, int b) { return a + b; }
int multiply(int a, int b) { return a * b; }

int demo_functions()
{
    print_header("演示 4：函数（默认参数、重载、引用传参、返回）");
    // 默认参数：只能从右向左省略，通常在声明处给出。
    std::cout << "  默认参数: " << greet("C++") << " | "
              << greet("C++", "Hello") << '\n';
    // 重载解析：精确匹配优先，其次整型提升、标准转换、用户定义转换。
    std::cout << "  重载选择: " << describe(42) << ", " << describe(3.5) << ", "
              << describe(std::string("text")) << '\n';
    // 值传递拷贝实参；引用传递修改实参；const 引用只读且避免拷贝。
    int acc = 10; add_to(acc, 5);
    std::cout << "  引用传参后 acc=" << acc
              << " const 引用只读结果=" << read_only(acc) << '\n';
    std::cout << "  递归 factorial(5)=" << factorial(5) << '\n';
    // 函数指针：apply 接受不同函数，实现「参数化行为」。
    std::cout << "  函数指针: add=" << apply(add, 3, 4)
              << " multiply=" << apply(multiply, 3, 4) << '\n';
    // 声明与定义分离：声明可重复，定义全程序只能一份（ODR），多文件工程靠头文件共享。
    return 0;
}

// 演示 5：数组、字符串、结构体、枚举、联合体（主题 5）
struct Point { int x; int y; };
enum class Color : std::uint8_t { Red = 1, Green = 2, Blue = 3 };
// 联合体（union）：成员共享同一块存储，同一时刻只有一个成员是「活动的」。
struct TaggedValue {
    enum class Kind { Integer, Real } kind;
    union Value { int i; double d; } value;
};

int demo_aggregates()
{
    print_header("演示 5：数组、字符串、结构体、枚举、联合体");
    // 裸数组 vs std::array：后者知道长度、可拷贝、可配合 STL。
    const int raw[5] = {5, 4, 3, 2, 1};
    std::array<int, 5> arr{5, 4, 3, 2, 1};
    std::cout << "  裸数组个数=" << sizeof(raw) / sizeof(raw[0])
              << " std::array size()=" << arr.size() << '\n';
    // C 字符串 vs std::string vs std::string_view（C++17 只读视图，不拥有数据）。
    const char* cstr = "hello";
    const std::string text = "hello, 世界";
    const std::string_view view(text);
    std::cout << "  C 字符串=" << cstr << " string=" << text.size() << " view="
              << view.size() << " substr=" << text.substr(0, 5) << " find="
              << text.find("世界") << '\n';
    // 结构体：聚合初始化；sizeof 可能含填充，offsetof 得到成员偏移。
    const Point p{3, 4};
    auto [x, y] = p;  // C++17 结构化绑定（structured binding）
    std::cout << "  Point sizeof=" << sizeof(Point) << " offsetof(x)="
              << offsetof(Point, x) << " offsetof(y)=" << offsetof(Point, y)
              << " 解构 x=" << x << " y=" << y << '\n';
    // 枚举类：必须显式转换才能得到底层值，避免与整数混用。
    const Color color = Color::Green;
    std::cout << "  enum class Green 底层值=" << static_cast<int>(color)
              << " sizeof(Color)=" << sizeof(Color) << '\n';
    // 联合体：只读「最后写入的成员」合法；读非活动成员是 UB（不实际执行）。
    TaggedValue tv{};
    tv.kind = TaggedValue::Kind::Integer;
    tv.value.i = 42;
    std::cout << "  union 活动成员 i=" << tv.value.i << '\n';
    // 现代安全替代：std::variant 记录当前活动类型并检查访问。
    std::variant<int, double> safe = 42;
    std::cout << "  std::variant index=" << safe.index() << " value="
              << std::get<int>(safe) << '\n';
    return 0;
}

// 演示 6：命名空间、预处理指令、头文件（主题 6）
namespace physics {
inline constexpr double kGravity = 9.8;  // C++17 inline 变量：头文件定义也只保留一份
namespace detail {
constexpr double square(double x) { return x * x; }
}  // namespace detail
inline namespace v1 {  // 内联命名空间：名字可直接用外层命名空间访问
constexpr int kVersion = 1;
}  // namespace v1
}  // namespace physics
namespace app { namespace math = physics; }  // 命名空间别名，减少长名字

int demo_namespace_preprocessor()
{
    print_header("演示 6：命名空间、预处理指令、头文件");
    std::cout << "  physics::kGravity=" << physics::kGravity << '\n';
    std::cout << "  physics::detail::square(3)=" << physics::detail::square(3)
              << '\n';
    std::cout << "  physics::v1::kVersion=" << physics::v1::kVersion
              << " 或 physics::kVersion=" << physics::kVersion << '\n';
    std::cout << "  app::math::kGravity=" << app::math::kGravity << '\n';
    using physics::detail::square;  // using 声明：只引入一个名字
    std::cout << "  using 声明后 square(4)=" << square(4) << '\n';
    // 预处理指令：宏在预处理阶段做纯文本替换，不参与类型检查，参数需加括号。
#define KB_SQUARE(x) ((x) * (x))
    std::cout << "  宏 KB_SQUARE(5 + 1)=" << KB_SQUARE(5 + 1)
              << "（括号保证优先级正确）\n";
#undef KB_SQUARE
    // 条件编译：MSVC 默认的 __cplusplus 不准，应配合 _MSVC_LANG 或 /Zc:__cplusplus。
#if defined(_MSVC_LANG)
    constexpr long kStdLanguage = _MSVC_LANG;
    std::cout << "  条件编译: _MSVC_LANG=" << kStdLanguage;
#else
    constexpr long kStdLanguage = __cplusplus;
    std::cout << "  条件编译: __cplusplus=" << kStdLanguage;
#endif
    std::cout << "（C++17 应为 201703L）\n";
    // 头文件组织：include guard / #pragma once + 只放声明；定义放 .cpp，
    // inline 函数与 inline / constexpr 变量可放头文件（ODR 允许）。
#if defined(_WIN32)
    std::cout << "  平台宏 _WIN32 已定义，可用于条件编译\n";
#else
    std::cout << "  平台宏 _WIN32 未定义，可用于条件编译\n";
#endif
    return 0;
}

// 演示 7：输入输出与字符串流（主题 7）
int demo_io_format()
{
    print_header("演示 7：iostream 格式化输出与字符串流");
    // 流格式控制：宽度、填充、对齐；操纵符只影响后续输出，注意恢复状态。
    std::cout << "  对齐填充: [" << std::setw(8) << std::left << std::setfill('.')
              << "abc" << "]\n"
              << std::right << std::setfill(' ');
    std::cout << "  进制: " << std::hex << std::showbase << 255 << std::dec
              << std::noshowbase << " 浮点: " << std::fixed << std::setprecision(2)
              << 3.14159 << std::defaultfloat << " bool: " << std::boolalpha
              << true << std::noboolalpha << '\n';
    // ostringstream：把格式化结果写进内存字符串。
    std::ostringstream table;
    table << std::setw(6) << "id" << std::setw(10) << "score" << '\n';
    const std::pair<const char*, int> rows[] = {
        {"A01", 90}, {"B02", 85}, {"C03", 100}};
    for (const auto& row : rows)
        table << std::setw(6) << row.first << std::setw(10) << row.second << '\n';
    std::cout << "  ostringstream 表格:\n" << table.str();
    // istringstream：>> 跳过前导空白，getline 不跳过；二者混用需 std::ws / ignore。
    std::istringstream input("42 hello world");
    int number = 0;
    std::string rest;
    input >> number;
    std::getline(input, rest);  // 紧跟在 >> 后会读到空串（停在空格处）
    std::cout << "  >> 后 getline: number=" << number << " rest=\"" << rest
              << "\"\n";
    std::istringstream input2("42 hello world");
    input2 >> number;
    std::getline(input2 >> std::ws, rest);  // std::ws 跳过前导空白
    std::cout << "  配合 std::ws: rest=\"" << rest << "\"\n";
    // 按分隔符切分（CSV 片段）——解析任务的常见形态。
    std::istringstream csv("apple,10;banana,20;cherry,30");
    std::string item;
    while (std::getline(csv, item, ';')) {
        const auto comma = item.find(',');
        std::cout << "  解析: name=" << item.substr(0, comma)
                  << " qty=" << item.substr(comma + 1) << '\n';
    }
    return 0;
}

// 演示注册表：main 通过这张表实现 --list / 全部运行 / 单个运行
struct Demo { const char* name; const char* title; int (*fn)(); };

const Demo kDemos[] = {
    {"variables", "变量、常量、作用域、生命周期", demo_variables},
    {"operators", "运算符、表达式、隐式类型转换", demo_operators},
    {"control_flow", "流程控制（条件、循环、跳转）", demo_control_flow},
    {"functions", "函数（默认参数、重载、引用传参）", demo_functions},
    {"aggregates", "数组、字符串、结构体、枚举、联合体", demo_aggregates},
    {"namespace_preprocessor", "命名空间、预处理指令、头文件", demo_namespace_preprocessor},
    {"io_format", "iostream 格式化与字符串流", demo_io_format},
};

constexpr std::size_t kDemoCount = sizeof(kDemos) / sizeof(kDemos[0]);

void list_demos()
{
    std::cout << "第 1 章配套示例（共 " << kDemoCount << " 个）：\n";
    for (const Demo& demo : kDemos)
        std::cout << "  " << std::left << std::setw(24) << demo.name << demo.title << '\n';
}

const Demo* find_demo(std::string_view name)
{
    for (const Demo& demo : kDemos) {
        if (name == demo.name) return &demo;
    }
    return nullptr;
}

int run_demo(const Demo& demo)
{
    try {
        return demo.fn() == 0 ? 0 : 1;
    } catch (const std::exception& e) {
        std::cerr << "示例 \"" << demo.name << "\" 抛出异常: " << e.what() << '\n';
        return 1;
    }
}

}  // namespace

int main(int argc, char* argv[])
{
    if (argc > 2) {
        std::cerr << "用法: " << argv[0] << " [--list | 示例名称]\n";
        return 2;
    }
    if (argc == 2) {
        const std::string_view arg{argv[1]};
        if (arg == "--list") { list_demos(); return 0; }
        const Demo* demo = find_demo(arg);
        if (demo == nullptr) {
            std::cerr << "未找到示例或选项: " << arg << '\n';
            list_demos();
            return 2;
        }
        return run_demo(*demo);
    }
    std::cout << "第 1 章 基础语法与程序设计 —— 配套示例合集\n";
    int failures = 0;
    for (const Demo& demo : kDemos) failures += run_demo(demo);
    std::cout << "\n== 运行结束：共 " << kDemoCount << " 个示例，失败 " << failures
              << " 个 ==\n";
    return failures == 0 ? 0 : 1;
}
