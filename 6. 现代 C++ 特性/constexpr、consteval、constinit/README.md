> 所属章节：[6. 现代 C++ 特性](../README.md)｜[返回知识库总目录](../../README.md)

# constexpr、consteval、constinit

## 一、定位与解决的问题

编译期计算是现代 C++ 最重要的性能与安全手段之一：能在编译期确定的值，就不该留到运行期算。数组长度、模板参数、`static_assert` 断言、查表数据、配置合法性检查，都可以提前到编译期完成，运行时只留下一次内存读取，甚至整段代码被优化掉。C++11 之前这些只能靠宏和模板元编程实现，代码晦涩、报错难读；`constexpr` 家族把「常量表达式」变成了语言的一等概念。

这套机制经历了清晰的演进：C++11 引入 `constexpr` 变量与函数，但函数体限制极严（基本只有一条 `return`，靠递归表达循环）；C++14 放宽为可声明局部变量、写循环与多语句；C++17 加入 `constexpr` lambda、`if constexpr` 与 `inline` 变量，让编译期分支和头文件常量真正可用；C++20 再引入 `consteval`（立即函数）与 `constinit`（常量初始化），并允许常量求值中动态分配内存；C++23 用 `if consteval` 统一编译期/运行期双路径的写法。

三个关键字的分工容易混淆，记住一句话即可：**`constexpr` 是「可以」在编译期求值，`consteval` 是「必须」在编译期求值，`constinit` 只保证「初始化」发生在编译期**（变量本身仍可修改）。把 `constexpr` 当成「一定编译期执行」是新手最常见的误解，而把需要常量初始化的全局对象交给动态初始化，则会踩中静态初始化顺序问题（SIOF）。

## 二、核心概念

| 概念 | 说明 | 关键要点 |
| --- | --- | --- |
| `constexpr` 变量 | 隐含 `const`，必须初始化，可用于常量表达式 | 初始化器本身必须是常量表达式，否则编译报错 |
| `constexpr` 函数 | 对某些实参可在编译期求值，也可在运行期调用 | 隐含 `inline`；C++11 限制多，C++14 起放宽 |
| 常量表达式 | 编译器能求出值、且不触发未定义行为的表达式 | 字面量、`constexpr` 变量、`constexpr` 函数调用的组合 |
| `if constexpr` | 编译期条件分支，C++17 引入 | 丢弃的分支在模板中不实例化，但语法必须合法 |
| `constexpr` lambda | C++17 起满足条件的 lambda 隐式 `constexpr` | 可在常量表达式里调用、作为 `static_assert` 的一部分 |
| `consteval` | 立即函数（immediate function），每次调用都必须常量求值 | C++20；不能接收运行期参数，否则编译错误 |
| `constinit` | 静态存储期变量必须在编译期完成初始化 | C++20；不隐含 `const`，变量仍可修改；不能用于普通局部变量 |
| 常量初始化 vs 动态初始化 | 前者在编译期完成，后者在 `main` 前按未规定顺序执行 | SIOF 的根源就是动态初始化顺序不确定 |
| SIOF | 不同翻译单元的全局对象初始化顺序未定义 | 用 `constinit`、局部 `static` 或显式初始化函数规避 |
| `inline` 变量 | C++17 起变量也可 `inline`，全程序唯一实体 | 头文件中写 `inline constexpr` 常量，避免每 TU 一份 |
| `std::is_constant_evaluated` | 判断当前是否正在常量求值 | C++20；C++23 起优先用 `if consteval` |
| 编译期求值限制 | 不能有 UB、不能调用非 `constexpr` 函数、动态分配必须释放 | 递归/步数有实现上限，可能拖慢编译 |

## 三、语法速查

```cpp
// —— 常量变量 ——
constexpr int  kMax = 100;                    // 可用于数组大小、模板实参
constexpr auto kName = std::string_view{"cpp"};  // C++17：string_view 可用作常量表达式

// —— 函数：C++14 起可写循环与局部变量 ——
constexpr int fact(int n) {
    int r = 1;
    for (int i = 2; i <= n; ++i) r *= i;
    return r;
}
static_assert(fact(5) == 120);                // 编译期断言

// —— 字面类型（literal type）：构造函数与成员函数都是 constexpr ——
struct Point {
    constexpr Point(int x, int y) : x_(x), y_(y) {}
    constexpr int x() const { return x_; }
    int x_;
    int y_;
};

// —— if constexpr（C++17，模板中）——
template <typename T>
auto describe(T v) {
    if constexpr (std::is_integral_v<T>) return std::to_string(v);
    else                                return std::string(v);
}

// —— consteval（C++20）：必须编译期求值 ——
consteval int square(int n) { return n * n; }
constexpr int kArea = square(5);              // OK
// int bad = square(std::rand());             // 错误：不是常量表达式

// —— constinit（C++20）：常量初始化，可变 ——
constinit int kCounter = 0;                   // 编译期完成初始化
// constinit int kBad = std::rand();          // 错误：不是常量初始化
```

## 四、代码示例

### 示例 1：编译期查表与 static_assert

```cpp
#include <array>
#include <cstddef>

constexpr int fib(int n) {
    int a = 0, b = 1;
    for (int i = 0; i < n; ++i) {
        int t = a + b;
        a = b;
        b = t;
    }
    return a;
}

constexpr std::size_t kCount = 10;
constexpr std::array<int, kCount> kFib = [] {          // C++17：lambda 隐式 constexpr
    std::array<int, kCount> t{};
    for (std::size_t i = 0; i < kCount; ++i) t[i] = fib(static_cast<int>(i));
    return t;
}();

static_assert(fib(10) == 55);
static_assert(kFib[9] == 34);

int main() {
    int runtime = kFib[5];      // 运行期只是一次数组读取，没有计算
    return runtime;
}
```

**要点**：`std::array` 是聚合类型，配合 `constexpr` lambda 可在编译期把整张表算好；`static_assert` 在编译期验证结果，任何算错都会直接编译失败。

### 示例 2：C++11 与 C++14 的 constexpr 函数差异

```cpp
// C++11：函数体只能有一条 return（可附带 static_assert、using 等）
constexpr int fact11(int n) {
    return n <= 1 ? 1 : n * fact11(n - 1);
}

// C++14：允许局部变量、循环、if/switch 与多语句
constexpr int fact14(int n) {
    int r = 1;
    for (int i = 2; i <= n; ++i) r *= i;
    return r;
}

int main() {
    static_assert(fact11(5) == 120);
    static_assert(fact14(5) == 120);
}
```

**要点**：C++11 用递归表达循环，深度受编译器限制；C++14 之后直接用普通函数写法即可，可读性和编译效率都更好。

### 示例 3：if constexpr 与 constexpr lambda（C++17）

```cpp
#include <iostream>
#include <string>
#include <type_traits>

template <typename T>
std::string describe(const T& v) {
    if constexpr (std::is_integral_v<T>) {
        return "integer: " + std::to_string(v);      // 非整型时这段不实例化
    } else {
        return "other: " + std::string(v);
    }
}

int main() {
    std::cout << describe(42) << '\n';
    std::cout << describe(std::string("hi")) << '\n';

    constexpr auto twice = [](int n) { return n * 2; };  // C++17：隐式 constexpr
    static_assert(twice(21) == 42);
}
```

**要点**：`if constexpr` 的丢弃分支不会被实例化，因此 `std::to_string(v)` 在 `T = std::string` 时不会产生编译错误；这正是它取代 SFINAE / 标签分派写法的原因。

### 示例 4：consteval、constinit 与双路径求值（C++20）

```cpp
#include <iostream>
#include <type_traits>

consteval int square(int n) { return n * n; }
constexpr int kSide = square(9);          // 编译期：81
// int bad = square(std::rand());         // 错误：consteval 不能在运行期调用

constinit int kCounter = 42;              // 常量初始化，无 SIOF 风险
// constinit int kBad = std::rand();      // 错误：std::rand() 不是常量表达式

constexpr int dependOnPhase(int n) {
    if (std::is_constant_evaluated())     // C++20：当前是否在常量求值
        return n + 1;                     // 编译期路径
    return n - 1;                         // 运行期路径
}

int main() {
    static_assert(kSide == 81);
    static_assert(dependOnPhase(0) == 1); // 编译期求值：走 +1 分支
    kCounter = 7;                         // constinit 不限制修改
    int runtime = dependOnPhase(0);       // 运行期求值：走 -1 分支
    std::cout << kSide << ' ' << runtime << ' ' << kCounter << '\n';  // 81 -1 7
}
```

**要点**：`constinit` 保证 `kCounter` 在进入 `main` 之前就已完成初始化，不受其他翻译单元动态初始化顺序影响；`constexpr` 函数按「能常量求值就常量求值、否则运行期执行」工作，因此同一个函数可以写出两种路径。

## 五、常见陷阱与最佳实践

| 陷阱 | 原因 | 正确做法 |
| --- | --- | --- |
| 以为 `constexpr` 函数总在编译期执行 | `constexpr` 只是「允许」常量求值，运行期调用照常生成代码 | 用 `static_assert` 验证，或让结果存入 `constexpr` 变量 |
| 用非常量初始化 `constexpr` 变量 | 初始化器不是常量表达式 | 改用 `const`，或把依赖项也改成常量表达式 |
| 在头文件中定义非 `inline` 的 `constexpr` 全局对象 | 命名空间作用域 `const`/`constexpr` 变量具有内部链接，每个 TU 各有一份（取地址不同） | 写 `inline constexpr`，保证全程序唯一实体 |
| 类内 `static constexpr` 成员被 odr-use | C++17 前需要类外定义，否则链接错误 | C++17 起隐含 `inline`；旧标准补一条定义 |
| 对普通局部变量用 `constinit` | `constinit` 要求静态存储期 | 加 `static`，或改用 `constexpr` |
| 用 `consteval` 替换 `constexpr` | 运行期调用会直接编译失败，接口可用性变差 | 只有明确要求编译期执行时才用 `consteval` |
| 在非模板上下文指望 `if constexpr` 丢弃分支 | 丢弃分支仍要满足语法与语义检查 | 只在模板中依赖「不实例化」特性，或拆成重载 |
| 常量表达式里出现越界/除零 | 常量求值同样禁止 UB，触发即编译失败 | 在 `static_assert` 中先验证前置条件 |
| 编译期递归过深或表过大 | 编译器有步数/深度/内存上限，且显著拖慢编译 | 控制规模，必要时改为运行期 `const`/查表 |

## 六、与其他主题的关系

- **前置**：[第 1 章 基础语法与程序设计](../../1.%20基础语法与程序设计/README.md)——常量、作用域、存储期与初始化，是理解常量初始化的前提。
- **前置**：[auto、范围 for、nullptr](../auto、范围%20for、nullptr/README.md)——`constexpr auto` 的组合写法与推导规则。
- **前置**：[第 5 章 模板与泛型编程](../../5.%20模板与泛型编程/README.md)——`if constexpr` 与模板实例化、SFINAE 的替代关系。
- **延伸**：[概念与 ranges（C++20）](../概念与%20ranges（C++20）/README.md)——concepts 的约束本身要求常量表达式，编译期检查更进一步。
- **延伸**：[第 9 章 编译、调试与工程实践](../../9.%20编译、调试与工程实践/README.md)——编译期计算对编译时间、构建缓存与编译器选项的影响。
- **延伸**：[第 10 章 性能优化与底层知识](../../10.%20性能优化与底层知识/README.md)——零开销抽象与常量折叠的实际收益。

## 七、自测与面试追问

1. `constexpr`、`consteval`、`constinit` 三者在「求值时机」与「变量是否可修改」上分别有什么约束？
2. 为什么 `constexpr int x = f();` 要求 `f` 是 `constexpr`？如果 `f` 只在运行期调用，还能标 `constexpr` 吗？
3. C++11 的 `constexpr` 函数为什么常写成递归？C++14 放宽了哪些限制？
4. `consteval` 函数能不能接收运行期参数？取它的地址或在运行期调用会发生什么？
5. `constinit` 与 `constexpr` 都保证常量初始化，为什么还需要 `constinit`？举一个 `constinit` 不可替代的场景。
6. 什么是静态初始化顺序问题（SIOF）？`constinit` 如何规避它？局部 `static` 变量为什么也能规避？
7. 为什么头文件中的全局 `constexpr` 变量建议写成 `inline constexpr`？
8. `std::is_constant_evaluated()` 与 `if consteval` 的区别是什么？各自能解决什么问题？
