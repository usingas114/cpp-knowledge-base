// ==========================================================================
// 第 6 章 现代 C++ 特性 —— 配套示例合集 example.cpp
// 对应文档：本章各主题目录下的 README.md（auto、范围 for、nullptr /
//           constexpr、consteval、constinit / 结构化绑定 / 统一初始化 /
//           右值引用与移动语义 / 智能指针 / lambda 与闭包 /
//           模块（C++20）/ 协程（C++20）/ 概念与 ranges（C++20））
//
// 构建（MSVC，C++17）：cl /nologo /std:c++17 /EHsc /utf-8 /W4 example.cpp
// 可选 C++20 验证    ：cl /nologo /std:c++20 /Zc:__cplusplus /EHsc /utf-8 /W4 example.cpp
//                     （MSVC 默认 __cplusplus 为 199711L，/Zc:__cplusplus 才会启用下方守卫代码）
// 构建（GCC，C++17） ：g++ -std=c++17 -Wall -Wextra -O2 example.cpp -o example
// 可选 C++20         ：g++ -std=c++20 -Wall -Wextra -O2 example.cpp -o example
//
// 运行：example.exe            运行全部安全示例
//       example.exe --list     列出全部示例
//       example.exe <名称>     只运行指定示例（名称见 --list）
// 退出码：0 表示全部成功，非 0 表示失败示例数。
// 说明：consteval / constinit / concepts / ranges 用 __cplusplus 守卫，
//       C++17 编译时自动跳过；模块与协程无法单文件编译，用 #if 0 注释说明。
// ==========================================================================

#include <algorithm>
#include <cstddef>
#include <exception>
#include <functional>
#include <iomanip>
#include <iostream>
#include <map>
#include <memory>
#include <string>
#include <string_view>
#include <tuple>
#include <type_traits>
#include <utility>
#include <vector>

#if __cplusplus >= 202002L
#include <concepts>
#include <ranges>
#endif

namespace {

// 1. auto / 范围 for / nullptr
//    对应《auto、范围 for、nullptr》
const char* overloadPick(int*) {
    return "指针重载";
}
const char* overloadPick(int) {
    return "整数重载";
}

int demo_auto_range_nullptr() {
    std::cout << "  主题：auto、范围 for、nullptr\n";
    // auto 按值推导会丢弃顶层 const；decltype / decltype(auto) 保留精确类型
    const int number = 7;
    auto copied = number;
    decltype(auto) alias = (number);  // 带括号的表达式 -> const int&
    std::cout << "  auto copied=" << copied
              << "，is_const_v<decltype(copied)>=" << std::is_const_v<decltype(copied)> << '\n';
    std::cout << "  decltype(auto) alias=" << alias
              << "，其底层类型 const=" << std::is_const_v<std::remove_reference_t<decltype(alias)>>
              << '\n';
    // 范围 for：用引用遍历可修改元素，用 const 引用遍历只读
    std::vector<int> values{1, 2, 3, 4};
    for (auto& v : values) v *= 2;
    std::cout << "  范围 for 修改后:";
    for (const auto& v : values) std::cout << ' ' << v;
    std::cout << '\n';
    // nullptr 类型安全：不会与整数 0 混淆，重载解析选指针版本
    std::cout << "  overloadPick(nullptr)=" << overloadPick(nullptr)
              << "，overloadPick(0)=" << overloadPick(0) << '\n';
    return 0;
}

// 2. constexpr / consteval / constinit
//    对应《constexpr、consteval、constinit》
constexpr int square(int x) {
    return x * x;
}
constexpr int factorial(int n) {
    return n <= 1 ? 1 : n * factorial(n - 1);
}

#if __cplusplus >= 202002L
consteval int squareEval(int x) {  // consteval：只能在编译期求值
    return x * x;
}
constinit int g_counter = 100;  // constinit：静态初始化，运行期可以修改
#endif

int demo_constexpr() {
    std::cout << "  主题：constexpr / consteval / constinit\n";
    constexpr int compileTime = square(5);  // 编译期求值
    static_assert(compileTime == 25);
    std::cout << "  constexpr square(5)=" << compileTime << "（static_assert 已校验）\n";
    std::cout << "  运行期调用 square(6)=" << square(6) << "（constexpr 函数也可运行期执行）\n";
    static_assert(factorial(5) == 120);
    std::cout << "  constexpr factorial(5)=" << factorial(5) << '\n';
#if __cplusplus >= 202002L
    std::cout << "  consteval squareEval(7)=" << squareEval(7) << "（只能编译期调用）\n";
    g_counter += 1;
    std::cout << "  constinit g_counter=" << g_counter << "（静态初始化，运行期可修改）\n";
#else
    std::cout << "  consteval / constinit 需要 C++20，当前标准已跳过\n";
#endif
    return 0;
}

// 3. 结构化绑定
//    对应《结构化绑定》
struct Student {
    std::string name;
    int score;
};

std::tuple<std::string, int> splitScore(int total) {
    return {total >= 60 ? "pass" : "fail", total};
}

int demo_structured_binding() {
    std::cout << "  主题：结构化绑定\n";
    // 结构体解包
    const Student student{"Ann", 92};
    const auto& [name, score] = student;
    std::cout << "  结构体: name=" << name << " score=" << score << '\n';
    // tuple 解包：函数返回多个值
    const auto [result, total] = splitScore(85);
    std::cout << "  tuple: result=" << result << " total=" << total << '\n';
    // map 遍历：同时拿到 key 与 value
    const std::map<std::string, int> scores{{"Ann", 92}, {"Bob", 78}};
    for (const auto& [key, value] : scores) {
        std::cout << "  map: " << key << '=' << value << '\n';
    }
    // 用 auto& 绑定可写引用
    std::pair<int, int> point{1, 2};
    auto& [px, py] = point;
    px = 10;
    std::cout << "  修改绑定后 point=(" << point.first << ',' << point.second << ")，py=" << py
              << '\n';
    return 0;
}

// 4. 统一初始化与 initializer_list 陷阱
//    对应《统一初始化》
struct Config {
    int width = 0;
    int height = 0;
};

int demo_uniform_init() {
    std::cout << "  主题：统一初始化与 initializer_list 陷阱\n";
    // {} 与 () 的关键区别：存在 initializer_list 构造函数时，{} 优先选它
    const std::vector<int> listInit{3, 5};  // 两个元素：3 和 5
    const std::vector<int> fillInit(3, 5);  // 3 个元素，每个都是 5
    std::cout << "  vector{3,5}.size=" << listInit.size() << "，vector(3,5).size=" << fillInit.size()
              << '\n';
    std::cout << "  vector(3,5) 内容:";
    for (int x : fillInit) std::cout << ' ' << x;
    std::cout << '\n';
    // 聚合初始化 + 默认成员初始化
    const Config config{1920, 1080};
    std::cout << "  聚合初始化 Config{" << config.width << ", " << config.height << "}\n";
    // 列表初始化禁止窄化转换：int{3.14} 无法编译，这里用合法示例
    int value{42};
    std::cout << "  int value{42}=" << value << "（{} 禁止窄化，int{3.14} 编译失败）\n";
    // 陷阱：vector<int>{10} 是一个元素 10，而不是 10 个 0
    const std::vector<int> tricky{10};
    std::cout << "  vector<int>{10}.size=" << tricky.size() << "（不是 10 个元素）\n";
    return 0;
}

// 5. 移动语义与智能指针
//    对应《右值引用与移动语义》《智能指针》
struct Tracker {
    static int copies;
    static int moves;
    std::string payload;
    Tracker() = default;
    explicit Tracker(std::string text) : payload(std::move(text)) {}
    Tracker(const Tracker& other) : payload(other.payload) { ++copies; }
    Tracker(Tracker&& other) noexcept : payload(std::move(other.payload)) { ++moves; }
};
int Tracker::copies = 0;
int Tracker::moves = 0;

int demo_move_smart_ptr() {
    std::cout << "  主题：移动语义与智能指针\n";
    Tracker::copies = 0;
    Tracker::moves = 0;
    Tracker first("data");
    Tracker second = first;             // 拷贝构造
    Tracker third = std::move(first);   // 移动构造：窃取资源，不拷贝
    std::cout << "  拷贝次数=" << Tracker::copies << "，移动次数=" << Tracker::moves << '\n';
    std::cout << "  second.payload=" << second.payload << "，third.payload=" << third.payload << '\n';
    // unique_ptr：独占所有权，只能移动不能拷贝
    auto owner = std::make_unique<Tracker>("unique");
    auto movedOwner = std::move(owner);  // 所有权转移
    std::cout << "  unique_ptr 转移后 owner 为空=" << (owner == nullptr)
              << "，movedOwner->payload=" << movedOwner->payload << '\n';
    // shared_ptr 引用计数；weak_ptr 只观察、不延长生命周期
    auto shared = std::make_shared<Tracker>("shared");
    const std::weak_ptr<Tracker> observer = shared;
    std::cout << "  shared_ptr use_count=" << shared.use_count()
              << "，weak 过期=" << observer.expired() << '\n';
    shared.reset();
    std::cout << "  reset 后 use_count=" << shared.use_count()
              << "，weak 过期=" << observer.expired() << '\n';
    return 0;
}

// 6. lambda 与闭包
//    对应《lambda 与闭包》
int demo_lambda() {
    std::cout << "  主题：lambda 与闭包\n";
    // 引用捕获 / 值捕获：值捕获在创建时拷贝当时的值
    int counter = 0;
    const auto snapshot = [counter]() { return counter; };  // 先捕获 0
    const auto addTo = [&counter](int n) { counter += n; };
    addTo(5);
    addTo(3);
    std::cout << "  引用捕获 counter=" << counter << "，值捕获快照=" << snapshot() << '\n';
    // 泛型 lambda（C++14）：参数与返回类型自动推导
    const auto twice = [](const auto& x) { return x + x; };
    std::cout << "  泛型 lambda: 21 -> " << twice(21) << "，\"ab\" -> " << twice(std::string("ab"))
              << '\n';
    // std::function 类型擦除：统一存放 lambda / 函数对象
    const std::function<int(int)> op = [](int x) { return x * 3; };
    std::cout << "  std::function op(4)=" << op(4) << '\n';
    // 闭包作为算法谓词，捕获外部阈值
    std::vector<int> values{4, 1, 3, 2};
    const int threshold = 2;
    values.erase(std::remove_if(values.begin(), values.end(),
                                [threshold](int v) { return v < threshold; }),
                 values.end());
    std::cout << "  lambda 谓词过滤后:";
    for (int v : values) std::cout << ' ' << v;
    std::cout << '\n';
    // mutable：允许修改值捕获的副本，不影响外部变量
    auto counter2 = [n = 0]() mutable { return ++n; };
    counter2();
    counter2();
    std::cout << "  mutable 闭包内部计数=" << counter2() << '\n';
    return 0;
}

// 7. C++20：concepts / ranges；模块与协程用 #if 0 注释说明
//    对应《概念与 ranges（C++20）》《模块（C++20）》《协程（C++20）》
// 模块需要独立的模块接口单元（.ixx / .cppm）与 import，无法放进单文件编译：
#if 0
export module math;                       // 模块接口单元 math.ixx
export int add(int a, int b) { return a + b; }
// 使用方：import math;  std::cout << add(1, 2);
#endif
// 协程需要 co_await / co_yield / co_return 与自定义 promise_type 框架：
#if 0
#include <coroutine>
struct Task { /* promise_type / operator co_await 等由库或自定义实现 */ };
Task example() { co_return 42; }
#endif

#if __cplusplus >= 202002L
template <std::integral T>
T triple(T value) {
    return value * 3;
}

int demo_cpp20() {
    std::cout << "  主题：concepts、ranges、协程与模块（C++20）\n";
    // concepts：用标准概念约束模板参数，错误信息更清晰
    std::cout << "  concepts triple(14)=" << triple(14) << '\n';
    // ranges / views：直接传容器，filter + transform 惰性组合
    const std::vector<int> nums{1, 2, 3, 4, 5, 6};
    std::cout << "  ranges 过滤偶数并平方:";
    for (int v : nums | std::views::filter([](int x) { return x % 2 == 0; }) |
                      std::views::transform([](int x) { return x * x; })) {
        std::cout << ' ' << v;
    }
    std::cout << '\n';
    std::cout << "  协程/模块：单文件无法编译，见 #if 0 注释（不参与编译）\n";
    return 0;
}
#else
int demo_cpp20() {
    std::cout << "  主题：C++20 concepts / ranges / 协程 / 模块 —— 当前标准早于 C++20，已跳过\n";
    std::cout << "  提示：用 cl /std:c++20 或 g++ -std=c++20 可运行 concepts 与 ranges 示例\n";
    std::cout << "  说明：模块需独立模块接口单元，协程需库支持，单文件示例只做注释说明\n";
    return 0;
}
#endif

// 示例注册表：统一入口，支持 --list / 无参全跑 / 指定名称跑单个
struct Demo {
    const char* name;
    const char* title;
    int (*fn)();
};

const Demo kDemos[] = {
    {"auto_basics", "auto、范围 for、nullptr", &demo_auto_range_nullptr},
    {"constexpr", "constexpr / consteval / constinit", &demo_constexpr},
    {"structured_binding", "结构化绑定", &demo_structured_binding},
    {"uniform_init", "统一初始化", &demo_uniform_init},
    {"move_smart_ptr", "移动语义与智能指针", &demo_move_smart_ptr},
    {"lambda", "lambda 与闭包", &demo_lambda},
    {"cpp20", "C++20 concepts / ranges / 协程 / 模块", &demo_cpp20},
};

constexpr std::size_t kDemoCount = sizeof(kDemos) / sizeof(kDemos[0]);

void printUsage(const char* exe) {
    std::cout << "用法:\n"
              << "  " << exe << "            运行全部安全示例\n"
              << "  " << exe << " --list     列出全部示例\n"
              << "  " << exe << " <名称>     只运行指定示例\n";
}

}  // namespace

int main(int argc, char* argv[]) {
    std::ios::sync_with_stdio(false);
    if (argc > 2) {
        std::cerr << "参数过多：一次只能指定一个示例名。\n";
        printUsage(argv[0]);
        return 2;
    }
    if (argc == 2) {
        const std::string_view arg = argv[1];
        if (arg == "--list") {
            std::cout << "第 6 章示例列表（共 " << kDemoCount << " 个）:\n";
            for (const auto& demo : kDemos)
                std::cout << "  " << std::left << std::setw(20) << demo.name << demo.title << '\n';
            return 0;
        }
        for (const auto& demo : kDemos) {
            if (arg != demo.name) continue;
            try {
                return demo.fn();
            } catch (const std::exception& e) {
                std::cerr << "示例 " << demo.name << " 抛出异常: " << e.what() << '\n';
                return 1;
            }
        }
        std::cerr << "未知示例: " << arg << '\n';
        printUsage(argv[0]);
        return 2;
    }
    int failed = 0;
    std::cout << "第 6 章 现代 C++ 特性 —— 配套示例（共 " << kDemoCount << " 个）\n";
    for (const auto& demo : kDemos) {
        std::cout << "\n=== " << demo.name << " · " << demo.title << " ===\n";
        try {
            if (demo.fn() != 0) ++failed;
        } catch (const std::exception& e) {
            ++failed;
            std::cout << "  [异常] " << demo.name << ": " << e.what() << '\n';
        }
    }
    std::cout << "\n完成: 共 " << kDemoCount << " 个示例，失败 " << failed << " 个\n";
    return failed;  // 失败计数作为退出码，0 表示全部成功
}
