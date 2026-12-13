// ==========================================================================
// 第 5 章 模板与泛型编程 —— 配套示例合集 example.cpp
// 对应文档：本章各主题目录下的 README.md（函数模板、类模板 / 模板参数推导、
//           特化、偏特化 / 可变参数模板 / SFINAE、类型萃取 / concepts 与约束 /
//           模板元编程基础 / CRTP、策略模式等泛型技巧）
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
// 说明：concepts 演示用 __cplusplus 守卫，C++17 下编译时自动跳过。
// ==========================================================================

#include <cstddef>
#include <exception>
#include <iomanip>
#include <iostream>
#include <memory>
#include <string>
#include <string_view>
#include <type_traits>
#include <utility>
#include <vector>

#if __cplusplus >= 202002L
#include <concepts>
#endif

namespace {

// 1. 函数模板与类模板：一份代码适配多种类型
//    对应《函数模板、类模板》
template <typename T>
T add(const T& a, const T& b) {
    return a + b;
}

// 类模板 + 非类型模板参数：N 是编译期常量，不占运行期存储
template <typename T, std::size_t N>
struct FixedArray {
    T data[N]{};
    constexpr std::size_t size() const { return N; }
    T& operator[](std::size_t i) { return data[i]; }
    const T& operator[](std::size_t i) const { return data[i]; }
};

int demo_function_class_template() {
    std::cout << "  主题：函数模板与类模板\n";
    // 显式指定模板实参
    std::cout << "  add<int>(2, 3)=" << add<int>(2, 3) << '\n';
    // 实参推导：1.5 / 2.5 推出 T=double
    std::cout << "  add(1.5, 2.5)=" << add(1.5, 2.5) << "（推导 T=double）\n";
    // 同一模板可实例化为不同类型的多个版本
    std::cout << "  add<std::string>(\"C++\", \"17\")=" << add<std::string>("C++", "17") << '\n';
    FixedArray<int, 3> arr;
    arr[0] = 7;
    arr[1] = 8;
    arr[2] = 9;
    std::cout << "  FixedArray<int, 3>: size=" << arr.size() << " 内容=" << arr[0] << ','
              << arr[1] << ',' << arr[2] << '\n';
    // 模板定义通常必须放头文件：编译器需要看到完整定义才能实例化
    return 0;
}

// 2. 模板参数推导、全特化、偏特化与 C++17 CTAD
//    对应《模板参数推导、特化、偏特化》
template <typename T>
struct Kind {
    static const char* name() { return "通用模板"; }
};
template <>
struct Kind<int> {
    static const char* name() { return "全特化 int"; }
};
template <typename T>
struct Kind<T*> {
    static const char* name() { return "偏特化 T*"; }
};

int demo_deduction_specialization() {
    std::cout << "  主题：模板参数推导、全特化与偏特化\n";
    // auto 推导按值丢弃 const；decltype 保留表达式的精确类型
    const int x = 42;
    auto y = x;
    std::cout << "  auto 推导 y=" << y << "，is_const_v<decltype(y)>="
              << std::is_const_v<decltype(y)> << '\n';
    std::cout << "  decltype(x) 保留 const: is_const_v<decltype(x)>="
              << std::is_const_v<decltype(x)> << '\n';
    // 全特化 / 偏特化：编译器优先选择更特化的版本
    std::cout << "  Kind<double>::name()=" << Kind<double>::name() << '\n';
    std::cout << "  Kind<int>::name()=" << Kind<int>::name() << '\n';
    std::cout << "  Kind<double*>::name()=" << Kind<double*>::name() << '\n';
    // C++17 CTAD：从构造函数 / 推导指引自动推导类模板实参
    const std::pair p{1, std::string("two")};  // pair<int, std::string>
    const std::vector v{1, 2, 3};              // vector<int>
    std::cout << "  CTAD: pair.first=" << p.first << " pair.second=" << p.second
              << " vector.size=" << v.size() << '\n';
    return 0;
}

// 3. 可变参数模板与折叠表达式
//    对应《可变参数模板》
template <typename... Ts>
auto sumFold(const Ts&... ts) {
    return (ts + ... + 0);  // 二元左折叠：带初值 0，空包安全
}

template <typename... Ts>
void printAll(const Ts&... ts) {
    ((std::cout << ts << ' '), ...);  // 逗号折叠：从左到右依次求值
    std::cout << '\n';
}

template <typename... Ts>
constexpr std::size_t countArgs() {
    return sizeof...(Ts);  // 编译期得到参数包大小
}

// 完美转发：参数包逐个保持值类别传给目标构造函数
template <typename T, typename... Args>
std::unique_ptr<T> makeObject(Args&&... args) {
    return std::make_unique<T>(std::forward<Args>(args)...);
}

int demo_variadic() {
    std::cout << "  主题：可变参数模板与折叠表达式\n";
    static_assert(countArgs<int, double, char>() == 3);
    std::cout << "  sizeof...(args)=" << countArgs<int, double, char>() << '\n';
    std::cout << "  sumFold(1, 2, 3, 4)=" << sumFold(1, 2, 3, 4) << '\n';
    std::cout << "  sumFold(1.5, 2.5)=" << sumFold(1.5, 2.5) << "（返回 double）\n";
    std::cout << "  逗号折叠: ";
    printAll(1, 2.5, std::string("three"), 'x');
    const auto text = makeObject<std::string>(3, 'x');
    std::cout << "  makeObject<std::string>(3, 'x')=" << *text << "（unique_ptr 管理）\n";
    return 0;
}

// 4. SFINAE、enable_if 与类型萃取
//    对应《SFINAE、类型萃取》
// void_t 探测「是否存在 size() 成员」：有则 true，无则 false
template <typename T, typename = void>
struct has_size : std::false_type {};
template <typename T>
struct has_size<T, std::void_t<decltype(std::declval<const T&>().size())>> : std::true_type {};

// enable_if：条件不满足时该重载从候选集移除，而不是编译报错
template <typename T, std::enable_if_t<std::is_integral_v<T>, int> = 0>
const char* classify(T) {
    return "整型";
}
template <typename T, std::enable_if_t<std::is_floating_point_v<T>, int> = 0>
const char* classify(T) {
    return "浮点";
}

int demo_sfinae_traits() {
    std::cout << "  主题：SFINAE、enable_if 与类型萃取\n";
    // void_t 探测成员：vector 有 size()，int 没有
    std::cout << "  has_size<std::vector<int>>=" << has_size<std::vector<int>>::value << '\n';
    std::cout << "  has_size<int>=" << has_size<int>::value << '\n';
    std::cout << "  classify(1)=" << classify(1) << "，classify(1.5)=" << classify(1.5) << '\n';
    // type_traits 常用工具：编译期类型判断与选择
    std::cout << "  is_same_v<int, int>=" << std::is_same_v<int, int>
              << "，conditional_t<true, int, double> 大小="
              << sizeof(std::conditional_t<true, int, double>) << '\n';
    std::cout << "  decay_t<const int&>="
              << (std::is_same_v<std::decay_t<const int&>, int> ? "int" : "其他")
              << "，is_arithmetic_v<double>=" << std::is_arithmetic_v<double> << '\n';
    return 0;
}

// 5. concepts 与 requires 表达式（C++20）；C++17 编译时走跳过分支
//    对应《concepts 与约束（C++20）》
#if __cplusplus >= 202002L
template <typename T>
concept Numeric = std::integral<T> || std::floating_point<T>;

template <Numeric T>
T sum3(T a, T b, T c) {
    return a + b + c;
}

// requires 表达式：只接受同时有 size() 与 empty() 的类型
template <typename T>
    requires requires(const T& c) {
        c.size();
        c.empty();
    }
void describe(const T& c) {
    std::cout << "  describe: size=" << c.size() << " empty=" << c.empty() << '\n';
}

int demo_concepts() {
    std::cout << "  主题：concepts 与 requires 表达式（C++20）\n";
    static_assert(Numeric<int>);
    static_assert(!Numeric<std::string>);
    std::cout << "  Numeric<int>=" << Numeric<int> << "，Numeric<std::string>="
              << Numeric<std::string> << '\n';
    std::cout << "  sum3(1, 2, 3)=" << sum3(1, 2, 3)
              << "，sum3(1.5, 2.5, 0.5)=" << sum3(1.5, 2.5, 0.5) << '\n';
    describe(std::vector<int>{1, 2, 3});
    // 简写模板参数（abbreviated template）：Numeric auto
    const auto twice = [](Numeric auto v) { return v + v; };
    std::cout << "  Numeric auto lambda: twice(21)=" << twice(21) << '\n';
    return 0;
}
#else
int demo_concepts() {
    std::cout << "  主题：concepts 与 requires（C++20）—— 当前标准早于 C++20，已跳过\n";
    std::cout << "  提示：用 cl /std:c++20 或 g++ -std=c++20 可运行此示例\n";
    return 0;
}
#endif

// 6. 模板元编程：编译期阶乘、type_list、if constexpr
//    对应《模板元编程基础》
constexpr std::size_t factorial(std::size_t n) {
    return n <= 1 ? 1 : n * factorial(n - 1);
}

template <typename... Ts>
struct TypeList {
    static constexpr std::size_t size = sizeof...(Ts);
};

template <typename T, typename List>
struct Contains;
template <typename T, typename... Ts>
struct Contains<T, TypeList<Ts...>> : std::bool_constant<(std::is_same_v<T, Ts> || ...)> {};

template <typename T>
std::string toText(const T& value) {
    if constexpr (std::is_same_v<T, std::string>) {
        return "字符串: " + value;  // 未选中分支不会实例化
    } else if constexpr (std::is_arithmetic_v<T>) {
        return "数值: " + std::to_string(value);
    } else {
        return "其他类型";
    }
}

int demo_metaprogramming() {
    std::cout << "  主题：模板元编程（编译期阶乘 / type_list / if constexpr）\n";
    static_assert(factorial(6) == 720);  // 编译期校验，不产生运行期开销
    std::cout << "  factorial(6)=" << factorial(6) << "（static_assert 已校验）\n";
    using List = TypeList<int, double, std::string>;
    std::cout << "  TypeList.size=" << List::size
              << "，Contains<double>=" << Contains<double, List>::value
              << "，Contains<char>=" << Contains<char, List>::value << '\n';
    std::cout << "  toText(42)=" << toText(42) << '\n';
    std::cout << "  toText(\"cpp\")=" << toText(std::string("cpp")) << '\n';
    return 0;
}

// 7. CRTP 静态多态与策略模式
//    对应《CRTP、策略模式等泛型技巧》
template <typename Derived>
struct ShapeBase {
    std::string describe() const {
        const auto& self = static_cast<const Derived&>(*this);  // CRTP：静态向下转换
        return std::string(self.name()) + " 面积=" + std::to_string(self.area());
    }
};

struct Circle : ShapeBase<Circle> {
    explicit Circle(double r) : radius(r) {}
    const char* name() const { return "Circle"; }
    double area() const { return 3.14159 * radius * radius; }
    double radius;
};

struct Square : ShapeBase<Square> {
    explicit Square(double s) : side(s) {}
    const char* name() const { return "Square"; }
    double area() const { return side * side; }
    double side;
};

// 策略模式：策略类型作为模板参数在编译期注入，运行期没有虚函数调用
struct FastPolicy {
    static const char* name() { return "Fast"; }
};
struct SafePolicy {
    static const char* name() { return "Safe"; }
};

template <typename Policy>
struct Engine {
    static std::string run() { return std::string("引擎策略=") + Policy::name(); }
};

int demo_crtp_policy() {
    std::cout << "  主题：CRTP 静态多态与策略模式\n";
    // CRTP：派生类把自己作为模板实参传给基类，基类静态转换回派生类
    const Circle circle{2.0};
    const Square square{3.0};
    std::cout << "  " << circle.describe() << '\n';
    std::cout << "  " << square.describe() << '\n';
    std::cout << "  （对比：虚函数是运行期多态，有虚表开销；CRTP 在编译期绑定）\n";
    std::cout << "  Engine<FastPolicy>::run()=" << Engine<FastPolicy>::run() << '\n';
    std::cout << "  Engine<SafePolicy>::run()=" << Engine<SafePolicy>::run() << '\n';
    // 取舍：CRTP 无法通过同一个基类指针存放不同派生类；需要运行期多态时用虚函数
    return 0;
}

// 示例注册表：统一入口，支持 --list / 无参全跑 / 指定名称跑单个
struct Demo {
    const char* name;
    const char* title;
    int (*fn)();
};

const Demo kDemos[] = {
    {"templates", "函数模板与类模板", &demo_function_class_template},
    {"deduction", "推导、全特化与偏特化", &demo_deduction_specialization},
    {"variadic", "可变参数模板与折叠表达式", &demo_variadic},
    {"sfinae", "SFINAE 与类型萃取", &demo_sfinae_traits},
    {"concepts", "concepts 与 requires（C++20）", &demo_concepts},
    {"metaprogramming", "模板元编程", &demo_metaprogramming},
    {"crtp", "CRTP 与策略模式", &demo_crtp_policy},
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
            std::cout << "第 5 章示例列表（共 " << kDemoCount << " 个）:\n";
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
    std::cout << "第 5 章 模板与泛型编程 —— 配套示例（共 " << kDemoCount << " 个）\n";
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
