> 所属章节：[5. 模板与泛型编程](../README.md)｜[返回知识库总目录](../../README.md)

# 可变参数模板

## 一、定位与解决的问题

可变参数模板（variadic templates，C++11）让模板接受**任意数量、任意类型**的实参，是「类型安全的 `printf`」：`std::make_shared<T>(args...)`、`std::vector::emplace_back(args...)`、`std::tuple`、`std::function`、日志库、反射库都建立在这一机制上。它替代了 C 风格可变参数（`va_list`）的「运行期取参、类型全靠调用方约定」模式，把参数个数与类型全部交给编译器检查。

核心抽象是**参数包（parameter pack）**：`typename... Ts` 是类型包，`Ts... args` 是函数参数包。参数包不能整体参与运算，必须通过**包展开（pack expansion）**把模式（pattern）对包中每个元素分别展开，例如 `f(args...)`、`std::forward<Ts>(args)...`、`(args + ...)`。理解「包 + 展开模式」是掌握一切可变参数代码的钥匙。

展开方式有两代：C++11 的**递归展开**（头元素 + 尾包递归，需要终止重载）和 C++17 的**折叠表达式**（fold expression，一行完成归约）。现代代码优先用折叠表达式，它更短、编译更快、且天然处理空包；递归仍广泛存在于 `tuple`、`variant` 等需要「逐元素不同类型处理」的场景。

## 二、核心概念

| 概念 | 说明 | 关键要点 |
| --- | --- | --- |
| 类型参数包 | `typename... Ts` | 可匹配 0 个或多个类型，是「类型列表」 |
| 函数参数包 | `Ts... args` | 个数与类型由实参决定，`sizeof...(args)` 可数 |
| 包展开 | 对含包的模式逐元素展开 | 模式里必须至少出现一个包；`f(args...)`、`g(args * 2)...` |
| `sizeof...` | 编译期求包中元素个数 | 结果是 `std::size_t` 常量，可参与 `static_assert` / `if constexpr` |
| 递归展开 | 处理首个元素，用剩余包递归 | 需要空包终止重载；终止函数应声明在递归模板之前 |
| 折叠表达式（C++17） | 对包做一元 / 二元归约 | 四种形式：`(... op pack)`、`(pack op ...)`、`(init op ... op pack)`、`(pack op ... op init)` |
| 逗号折叠 | `(expr, ...)` 依次求值 | 保证从左到右顺序，替代 `initializer_list` 展开技巧 |
| 逻辑折叠 | `(pred && ...)`、`(pred \|\| ...)` | 空包时 `&&` 为 `true`、`\|\|` 为 `false` |
| 逐个转发 | `std::forward<Ts>(args)...` | 每个实参保持原值类别，是 `emplace` 的基础 |
| `emplace` 风格 | 把构造参数原样传给目标构造函数 | 避免临时对象与一次移动 / 拷贝 |
| `tuple` 实现思路 | 递归继承或递归成员，按索引取元素 | 空包是递归终点；`get<I>` 通过索引递归下降 |
| 包展开位置 | 可在实参、初始化列表、基类列表、模板实参中展开 | `std::vector<Ts>...` 是类型包展开的常见写法 |

## 三、语法速查

```cpp
// 1. 声明参数包
template <typename... Ts> void f(Ts... args);
template <typename... Ts> struct TypeList {};

// 2. 包展开：包出现在模式中
f(args...);                          // 逐个实参
g((args * 2)...);                    // 每个元素加 2 再展开
h(std::forward<Ts>(args)...);        // 逐个完美转发
std::tuple<Ts...> t;                 // 类型包展开

// 3. sizeof...
static_assert(sizeof...(Ts) == 3);
constexpr std::size_t n = sizeof...(args);

// 4. C++17 折叠表达式
auto s1 = (... + args);              // 一元左折叠
auto s2 = (args + ...);              // 一元右折叠
auto s3 = (0 + ... + args);          // 二元左折叠（带初值，空包安全）
auto s4 = (args + ... + 0);          // 二元右折叠
((std::cout << args << ' '), ...);   // 逗号折叠
static_assert((std::is_integral_v<Ts> && ...));  // 逻辑折叠，空包为 true

// 5. 递归展开的经典形状
void print() {}                        // 终止重载（空包）
template <typename T, typename... Rest>
void print(const T& first, const Rest&... rest) {
    std::cout << first;
    print(rest...);                    // 递归：包少一个元素
}

// 6. 逐个转发
template <typename T, typename... Args>
T* create(Args&&... args) { return new T(std::forward<Args>(args)...); }
```

## 四、代码示例

### 示例 1：递归展开与折叠表达式对比

```cpp
#include <iostream>
#include <string>
// C++11 风格：头元素 + 尾包递归，需要空包终止重载
void print() { std::cout << '\n'; }
template <typename T, typename... Rest>
void print(const T& first, const Rest&... rest) {
    std::cout << first;
    if constexpr (sizeof...(rest) > 0) std::cout << ", ";
    print(rest...);                             // 包少一个元素后递归
}
// C++17 风格：一条逗号折叠，无需终止重载
template <typename... Ts>
void printFold(const Ts&... args) {
    ((std::cout << args << ' '), ...);          // 从左到右依次求值
    std::cout << '\n';
}
int main() {
    print(1, 2.5, std::string("hi"));            // 1, 2.5, hi
    printFold(1, 2.5, std::string("hi"));        // 1 2.5 hi
    print();                                     // 空包：调用非模板重载
}
```

**要点**：递归版本每展开一层就实例化一个新函数，n 个实参要实例化 n 份代码，编译期开销与递归深度都随参数增长；折叠版本只实例化一个模板。但递归版本能对**每个元素做不同类型**的处理（如取第 1 个、第 2 个），折叠表达式要求元素适用于同一个运算。

### 示例 2：`sizeof...` 与各类折叠表达式

```cpp
#include <cstddef>
#include <iostream>
#include <type_traits>
// 二元折叠带初值：空包时返回 0，不会产生空表达式
template <typename... Ts>
auto sum(const Ts&... args) {
    return (0 + ... + args);
}
// sizeof...：编译期常量，可用于返回类型或 static_assert
template <typename... Ts>
constexpr std::size_t count(const Ts&...) { return sizeof...(Ts); }
// 逻辑折叠：所有元素都满足条件才为 true；空包默认为 true
template <typename... Ts>
constexpr bool allIntegral() {
    return (std::is_integral_v<Ts> && ...);
}
// 逗号折叠：按顺序输出
template <typename... Ts>
void printEach(const Ts&... args) {
    ((std::cout << args << ' '), ...);
    std::cout << '\n';
}
int main() {
    std::cout << sum(1, 2, 3) << '\n';        // 6
    std::cout << sum() << '\n';               // 0（空包 + 初值）
    static_assert(count(1, 2.5, "x") == 3);
    static_assert(allIntegral<int, long>());
    static_assert(!allIntegral<int, double>());
    printEach("a", 1, 2.5);                   // a 1 2.5
}
```

**要点**：一元折叠对空包是**编译错误**（空表达式无法求值），二元折叠用初值兜底，这是 `sum()` 能处理空包的原因。`sizeof...` 是常量表达式，可放心用在 `static_assert`、`if constexpr` 与数组边界中，注意它数的是「包中元素个数」而不是字节数。

### 示例 3：完美转发与 `emplace` 风格接口

```cpp
#include <iostream>
#include <memory>
#include <string>
#include <utility>
#include <vector>
struct Widget {
    std::string name;
    int size;
    Widget(std::string n, int s) : name(std::move(n)), size(s) {}
};
template <typename T, typename... Args>
std::unique_ptr<T> makeUnique(Args&&... args) {
    return std::unique_ptr<T>(new T(std::forward<Args>(args)...));
}
template <typename T, typename... Args>
void emplaceBack(std::vector<T>& v, Args&&... args) {
    v.emplace_back(std::forward<Args>(args)...);  // 原地构造，省一次移动
}
int main() {
    auto p = makeUnique<Widget>("box", 10);       // "box" 直接构造 std::string
    std::cout << p->name << ' ' << p->size << '\n';
    std::vector<Widget> v;
    v.reserve(2);
    emplaceBack(v, "a", 1);                       // 避免 Widget 临时对象
    emplaceBack(v, std::string("b"), 2);          // 左值也能正确转发
    std::cout << v[1].name << '\n';               // b
}
```

**要点**：`Args&&...` 中每个 `Args` 独立推导，`std::forward<Args>(args)...` 逐个还原值类别——漏写 `forward` 会导致所有实参按左值传递、产生额外拷贝。`emplace` 系列接口正是靠这套机制把参数直接交给目标构造函数。

### 示例 4：`tuple` 的实现思路（递归成员 + 索引下降）

```cpp
#include <cstddef>
#include <iostream>
#include <string>
#include <utility>
template <typename... Ts>
struct MyTuple;                             // 主模板声明
template <>
struct MyTuple<> {};                        // 空包：递归终点
template <typename T, typename... Rest>
struct MyTuple<T, Rest...> {                // 头元素 + 尾元组
    T head;
    MyTuple<Rest...> tail;
    MyTuple(T h, Rest... r) : head(std::move(h)), tail(r...) {}
};
template <std::size_t I>
struct getter {
    template <typename T, typename... Rest>
    static auto& get(MyTuple<T, Rest...>& t) {
        return getter<I - 1>::get(t.tail);  // 索引递归下降
    }
};
template <>
struct getter<0> {
    template <typename T, typename... Rest>
    static T& get(MyTuple<T, Rest...>& t) { return t.head; }
};
template <std::size_t I, typename... Ts>
auto& myGet(MyTuple<Ts...>& t) { return getter<I>::get(t); }
int main() {
    MyTuple<int, std::string> t(1, std::string("two"));
    std::cout << myGet<0>(t) << ' ' << myGet<1>(t) << '\n';  // 1 two
}
```

**要点**：标准库 `tuple` 的实现思路与此一致：把「N 个类型」递归拆成「头 + 尾」，空包作为递归终点；`get<I>` 通过索引递归下降到目标层，再用继承或成员访问取出。真实实现还会用**多重继承 + 空基类优化**压缩空类型成员的开销，并处理 `const` / 右值重载与 `std::get` 的 ADL。

## 五、常见陷阱与最佳实践

| 陷阱 | 原因 | 正确做法 |
| --- | --- | --- |
| 递归展开缺少空包终止重载 | 包为空时找不到可调用的函数 | 提供 `void print()` 这类非模板重载，且声明在递归模板之前 |
| 一元折叠用于可能为空的包 | 空包展开成空表达式，编译错误 | 改用带初值的二元折叠 `(init op ... op args)` |
| 折叠表达式漏写外层括号 | 运算符优先级导致解析错误 | 折叠整体加括号，如 `(std::cout << ... << args)` |
| 转发时漏写 `std::forward` | 所有实参退化为左值，多一次拷贝 | `std::forward<Ts>(args)...` 逐个转发 |
| 混淆 `sizeof...(Ts)` 与 `sizeof(Ts)...` | 前者数个数，后者是逐元素 `sizeof` 展开 | 数个数用 `sizeof...`；求字节和用 `(0 + ... + sizeof(Ts))` |
| 以为包展开有固定求值顺序 | 函数实参求值顺序未指定 | 需要顺序时用逗号折叠或 `initializer_list` 展开技巧 |
| 递归展开层数过深 | 每层都实例化新函数，编译期栈与代码量增长 | 优先折叠表达式、`constexpr` 循环或分治展开 |
| 参数包无法整体当成一个类型用 | `std::vector<Ts>` 中 `Ts` 是包 | 用 `std::common_type_t<Ts...>` 或 `std::tuple<Ts...>` 收敛 |
| `emplace` 接口过度转发导致意外转换 | 任意实参都能匹配，可能选中非预期构造函数 | 必要时用 concepts / `enable_if` 收窄参数，或用具名构造函数 |

## 六、与其他主题的关系

- **前置**：[函数模板、类模板](../函数模板、类模板/README.md)——参数包是模板参数的扩展，包展开仍遵循实例化规则。
- **前置**：[模板参数推导、特化、偏特化](../模板参数推导、特化、偏特化/README.md)——每个包元素独立推导 `Args`，转发引用规则决定了 `Args&&` 的形态。
- **前置**：[第 3 章 内存管理与资源管理](../../3.%20内存管理与资源管理/README.md)——`std::forward` 与移动语义是逐参数完美转发的语义基础。
- **延伸**：[SFINAE、类型萃取](../SFINAE、类型萃取/README.md)——对包中每个类型做条件检查（如「全部可打印」）需要 type traits 与 `enable_if`。
- **延伸**：[concepts 与约束（C++20）](../concepts%20与约束（C++20）/README.md)——用 `requires (sizeof...(Ts) > 0)` 或折叠约束直接表达对参数包的要求。
- **延伸**：[第 4 章 标准库与 STL](../../4.%20标准库与%20STL/README.md)——`std::tuple`、`std::variant`、`emplace` 系列是可变参数模板的工业级实现。

## 七、自测与面试追问

1. 参数包与普通模板参数的本质区别是什么？为什么参数包不能整体参与类型运算？
2. 递归展开为什么需要空包终止重载？终止重载的声明位置为什么重要？
3. C++17 折叠表达式有哪四种形式？一元与二元折叠在空包时的行为有何不同？
4. 如何保证包展开中每个元素的处理顺序？C++17 前后各用什么手段？
5. `std::forward<Args>(args)...` 中的省略号作用在哪个模式上？漏写 `forward` 会发生什么？
6. `emplace_back` 相比 `push_back` 少做了什么？为什么它依赖可变参数模板？
7. 请描述 `std::tuple` 的一种实现思路，`get<I>` 如何在编译期定位到第 I 个元素？
8. 如果要求「所有实参都可打印」才启用某个函数，分别用 C++17 和 C++20 如何实现？

> 下一篇：[SFINAE、类型萃取](../SFINAE、类型萃取/README.md)
