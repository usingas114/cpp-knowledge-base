> 所属章节：[5. 模板与泛型编程](../README.md)｜[返回知识库总目录](../../README.md)

# 模板元编程基础

## 一、定位与解决的问题

模板元编程（Template Metaprogramming，TMP）是「**把计算从运行期搬到编译期**」的技术：用模板递归、偏特化与 `constexpr` 在编译期算出数值、构造类型、生成查找表、选择实现分支。它的价值不只是「炫技」——编译期算出的常量可以直接成为数组大小、模板实参、`static_assert` 断言，从而消除运行期开销；类型层面的计算（如 `std::is_pointer`、`std::decay`）则是泛型库表达「类型之间的关系」的唯一手段。

现代 C++ 大幅降低了 TMP 的门槛：**`constexpr` 函数**（C++11 起，C++14 放宽函数体）让数值计算可以直接写普通代码，**`if constexpr`**（C++17）让编译期分支不再需要偏特化 + 标签分发，**consteval**（C++20）保证函数只能在编译期求值。因此今天的实践原则是：**数值计算优先用 `constexpr` 函数，类型计算用模板 / type traits，分支用 `if constexpr`**；模板递归只在必要时（如变参类型处理、编译期类型列表）使用。

代价必须认识清楚：编译期计算会消耗**编译时间与内存**，过度实例化会造成**代码膨胀**（每个实参组合一份机器码）。TMP 是「把成本从运行期挪到编译期」，当编译期成本超过收益时，就该退回运行期实现。

## 二、核心概念

| 概念 | 说明 | 关键要点 |
| --- | --- | --- |
| 模板元编程 | 用模板机制在编译期完成计算 | 计算对象是**类型**与**常量**，不是运行期值 |
| 模板递归 | 用 `N` 依赖 `N-1` 的实例化实现循环 | 必须有特化作为递归终点，否则无限实例化 |
| `constexpr` 变量 | 编译期常量 | 可用于数组大小、模板实参、`static_assert` |
| `constexpr` 函数 | 既可在编译期也可在运行期求值 | C++14 起允许局部变量、循环、`if` |
| `consteval`（C++20） | 只能在编译期求值的函数（immediate function） | 实参必须是常量表达式，保证零运行期成本 |
| `std::integral_constant` | 把「值」编码为「类型」 | `true_type` / `false_type` 是它的特例 |
| type list | 用变参模板表示类型序列 | `type_list<Ts...>`，操作靠偏特化递归实现 |
| `if constexpr`（C++17） | 编译期分支，丢弃的分支不实例化 | 丢弃分支仍需语法正确（非依赖部分） |
| 编译期选择 | 根据类型性质选不同实现 | `if constexpr` 优于标签分发，优于偏特化 |
| 编译期容器 | `constexpr std::array`、C++20 `constexpr std::vector` | 可在编译期生成查找表，运行期零初始化成本 |
| 编译期分支 vs 运行期分支 | 前者零开销、后者可预测性更好 | 类型相关分支用编译期；数据相关分支用运行期 |
| 代码膨胀 | 每个实例组合生成独立代码 | 公共逻辑下沉到非模板函数，或改用类型擦除 |
| 编译时间 | 实例化、递归深度与模板复杂度非线性增长 | 用 `constexpr` 循环、折叠表达式替代深递归 |

## 三、语法速查

```cpp
#include <array>
#include <type_traits>

// 1. 模板递归：阶乘
template <int N>
struct Fact { static constexpr int value = N * Fact<N - 1>::value; };
template <>
struct Fact<0> { static constexpr int value = 1; };

// 2. constexpr 函数：同样的计算，代码短得多
constexpr int fact(int n) { return n <= 1 ? 1 : n * fact(n - 1); }

// 3. consteval（C++20）：只能编译期求值
consteval int square(int n) { return n * n; }

// 4. integral_constant：值 → 类型
using Five = std::integral_constant<int, 5>;
static_assert(Five::value == 5);
static_assert(std::is_same_v<std::true_type, std::integral_constant<bool, true>>);

// 5. type list：类型序列
template <typename... Ts> struct type_list { static constexpr std::size_t size = sizeof...(Ts); };

// 6. if constexpr：编译期分支
template <typename T>
auto toNumber(T v) {
    if constexpr (std::is_integral_v<T>) return static_cast<long long>(v);
    else return static_cast<long long>(v * 100);   // 丢弃分支不实例化依赖部分
}

// 7. 编译期查找表（C++20 constexpr 容器）
constexpr std::array<int, 4> squares{0, 1, 4, 9};
static_assert(squares[3] == 9);

// 8. static_assert 做编译期契约
static_assert(fact(5) == 120, "factorial mismatch");
```

## 四、代码示例

### 示例 1：编译期阶乘的三种写法

```cpp
#include <iostream>
// 写法一：C++11 模板递归 + 全特化终止
template <int N>
struct Fact {
    static constexpr int value = N * Fact<N - 1>::value;
};
template <>
struct Fact<0> {
    static constexpr int value = 1;
};
// 写法二：C++11 constexpr 函数（C++14 放宽了函数体限制）
constexpr int fact(int n) {
    return n <= 1 ? 1 : n * fact(n - 1);
}
// 写法三：C++20 consteval，禁止运行期调用，保证编译期完成
consteval int factCe(int n) {
    return n <= 1 ? 1 : n * factCe(n - 1);
}
int main() {
    static_assert(Fact<5>::value == 120);
    static_assert(fact(5) == 120);
    static_assert(factCe(5) == 120);
    constexpr int n = 5;
    std::cout << fact(n) << ' ' << factCe(n) << '\n';  // 120 120
    // int m = 5;
    // factCe(m);   // 错误：consteval 的实参必须是常量表达式
}
```

**要点**：三种写法中，`constexpr` 函数最易读、编译错误最友好，应作为首选；模板递归适合「计算结果是类型」或需要偏特化分派的场景；`consteval` 用于「必须编译期完成、绝不允许运行期求值」的场合（如生成固定大小缓冲区、编译期校验）。注意 `constexpr` 函数**不保证**编译期求值，只有用在常量表达式语境（`static_assert`、模板实参、`constexpr` 变量）时才强制编译期。

### 示例 2：`integral_constant` 与 type list 的类型级计算

```cpp
#include <iostream>
#include <string>
#include <type_traits>
// integral_constant：值编码为类型，可参与类型分派
using Five = std::integral_constant<int, 5>;
// type_list：编译期类型序列
template <typename... Ts>
struct type_list {
    static constexpr std::size_t size = sizeof...(Ts);
};
// 头部插入类型（偏特化“解包”）
template <typename T, typename List>
struct push_front;
template <typename T, typename... Ts>
struct push_front<T, type_list<Ts...>> {
    using type = type_list<T, Ts...>;
};
// 判断类型是否在列表中：递归 + 条件选择，避免偏特化歧义
template <typename T, typename List>
struct contains;   // 主模板只声明
template <typename T>
struct contains<T, type_list<>> : std::false_type {};
template <typename T, typename First, typename... Rest>
struct contains<T, type_list<First, Rest...>>
    : std::conditional_t<std::is_same_v<T, First>,
                         std::true_type,
                         contains<T, type_list<Rest...>>> {};
int main() {
    static_assert(Five::value == 5);
    using L = type_list<int, double>;
    using L2 = push_front<char, L>::type;
    static_assert(L2::size == 3);
    static_assert(contains<double, L2>::value);
    static_assert(!contains<std::string, L2>::value);
    std::cout << "type-level checks passed\n";
}
```

**要点**：类型级计算与数值级计算同构：`type_list` 相当于编译期链表，`push_front` 是「构造新节点」，`contains` 是递归查找，`std::false_type` 是递归终点。`contains` 的两个偏特化中，`type_list<T, Rest...>` 比 `type_list<First, Rest...>` 更特化，编译器会优先匹配「命中」的那一个。这正是 `<type_traits>` 中 `std::is_same`、`std::is_convertible` 等实现的套路。

### 示例 3：`if constexpr` 取代编译期标签分发

```cpp
#include <iostream>
#include <string>
#include <type_traits>
// 根据类型性质选择实现：丢弃的分支不会实例化依赖 T 的代码
template <typename T>
std::string stringify(const T& value) {
    if constexpr (std::is_same_v<T, std::string>) {
        return value;                        // 仅当 T 是 std::string 时编译
    } else if constexpr (std::is_arithmetic_v<T>) {
        return std::to_string(value);        // 仅当 T 是算术类型时编译
    } else {
        return "unknown";
    }
}
struct Point { int x, y; };
int main() {
    std::cout << stringify(std::string("hello")) << '\n';  // hello
    std::cout << stringify(42) << '\n';                    // 42
    std::cout << stringify(Point{1, 2}) << '\n';           // unknown
    // 对比：普通 if 会对 Point 也编译 std::to_string(Point)，直接报错
    // 对比：C++11 需要重载 + enable_if 或标签分发，代码量数倍
}
```

**要点**：`if constexpr` 的条件必须是编译期常量；条件为假的分支**不会被实例化**，因此可以在分支里写只对特定 `T` 合法的代码。注意丢弃分支仍要**语法正确**，且若分支内有不依赖 `T` 的错误，编译器照样报错——这是它与「预处理器 `#if`」的本质区别。

### 示例 4：编译期查找表与成本权衡

```cpp
#include <array>
#include <cstddef>
#include <iostream>
// C++20：constexpr 函数中可以创建并修改 std::array，用于生成查找表
consteval std::array<int, 10> makeSquares() {
    std::array<int, 10> a{};
    for (std::size_t i = 0; i < a.size(); ++i) {
        a[i] = static_cast<int>(i * i);
    }
    return a;
}
constexpr auto kSquares = makeSquares();   // 编译期生成，运行期只读
static_assert(kSquares[3] == 9);
int main() {
    std::cout << kSquares[7] << '\n';      // 49，运行期无计算
}
```

**要点**：编译期生成查找表是 TMP 最实用的场景之一：把运行期的循环计算变成只读数据，既不增加运行期开销，也让数据可被 `static_assert` 校验。但要注意：表越大、实例化越多，**编译时间与目标文件体积**增长越明显；C++20 的 `constexpr std::vector` 可在编译期动态分配，但生成的对象仍需静态存储，过大时不如运行期初始化。

## 五、常见陷阱与最佳实践

| 陷阱 | 原因 | 正确做法 |
| --- | --- | --- |
| 模板递归缺少终止特化 | 实例化无限展开，触发递归深度上限 | 提供 `Fact<0>` 这类终止特化；优先用 `constexpr` 循环 |
| 以为 `constexpr` 函数一定编译期求值 | 只在常量表达式语境才强制编译期 | 需要保证时用 `consteval`（C++20）或 `static_assert` 验证 |
| 用 `if constexpr` 写运行期分支 | 条件是编译期常量，无法依赖运行期数据 | 数据相关分支用普通 `if`；类型相关才用 `if constexpr` |
| 丢弃分支里写不依赖 `T` 的错误代码 | 非依赖部分仍会被检查 | 把依赖 `T` 的代码放进分支，或抽成模板函数 |
| 编译期计算过度导致编译变慢 | 每个实例都消耗编译器资源 | 控制实例数量，用 `constexpr` 循环 / 折叠替代深递归 |
| 模板实例化造成代码膨胀 | 每个类型组合生成一份机器码 | 公共逻辑下沉到非模板函数，或用类型擦除 |
| 头文件中定义非 `inline` 的 `constexpr` 变量（C++17 前） | 每个 TU 一份定义，ODR 冲突 | C++17 起 `constexpr` 静态数据成员隐含 `inline`；否则用 `inline constexpr` |
| 依赖 `std::vector` 做编译期容器 | C++20 前 `std::vector` 不是 `constexpr` 容器 | 用 `std::array`；需要动态大小再考虑 C++20 `constexpr std::vector` |
| 用 TMP 替代所有运行期逻辑 | 编译期计算不总是更快，且显著增加维护成本 | 只把「必须编译期」的部分搬到编译期 |

## 六、与其他主题的关系

- **前置**：[函数模板、类模板](../函数模板、类模板/README.md)——模板递归、显式特化与实例化是 TMP 的语法基础。
- **前置**：[模板参数推导、特化、偏特化](../模板参数推导、特化、偏特化/README.md)——偏特化是 type-level 计算的核心手段（如 `contains` 的递归）。
- **前置**：[SFINAE、类型萃取](../SFINAE、类型萃取/README.md)——`integral_constant`、`conditional`、`void_t` 是编译期计算的积木。
- **延伸**：[concepts 与约束（C++20）](../concepts%20与约束（C++20）/README.md)——concept 与 `if constexpr` 结合，可在编译期做类型分派与静态校验。
- **延伸**：[CRTP、策略模式等泛型技巧](../CRTP、策略模式等泛型技巧/README.md)——编译期多态与策略组合是 TMP 的工程化应用。
- **延伸**：[第 6 章 现代 C++ 特性](../../6.%20现代%20C++%20特性/README.md)——`constexpr` / `consteval` / `if constexpr` 的演进是现代 C++ 的主线之一。
- **延伸**：[第 9 章 编译、调试与工程实践](../../9.%20编译、调试与工程实践/README.md)——模板实例化对编译时间、内存占用与二进制体积的影响。

## 七、自测与面试追问

1. 模板元编程的计算对象是什么？它和「运行期计算」的本质区别在哪里？
2. 分别用模板递归、`constexpr` 函数、`consteval` 写一个编译期阶乘，三者各适合什么场景？
3. `constexpr` 函数一定能编译期求值吗？怎么保证编译器真的在编译期完成计算？
4. `std::integral_constant` 解决了什么问题？`true_type` / `false_type` 与它是什么关系？
5. 如何用 type list 实现「判断类型是否在列表中」？请描述偏特化与递归终止条件。
6. `if constexpr` 与普通 `if`、与 `#if`、与标签分发分别有什么区别？
7. 编译期计算过多会带来哪些代价？什么情况下应该放弃编译期优化、改回运行期实现？
8. 为什么说「优先用 `constexpr` 函数而不是模板递归」？请从可读性、编译时间、错误信息三方面比较。

> 下一篇：[CRTP、策略模式等泛型技巧](../CRTP、策略模式等泛型技巧/README.md)
