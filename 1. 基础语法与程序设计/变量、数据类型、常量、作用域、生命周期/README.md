> 所属章节：[1. 基础语法与程序设计](../README.md)｜[返回知识库总目录](../../README.md)

# 变量、数据类型、常量、作用域、生命周期

## 一、定位与解决的问题

程序由「数据」和「对数据的操作」两部分组成，而变量是数据在内存中的具名表示：一块存储区，加上一套解释这块存储区的类型规则。C++ 是静态类型语言，编译器必须在编译期知道每个对象的类型，才能决定它占几个字节、如何对齐、支持哪些操作、取值范围是多少。把这件事想清楚，后面所有语法（表达式求值、函数传参、对象布局）才有落脚点。

类型系统回答三个问题：**占多大**（`sizeof`）、**怎么解释这段位模式**（`int` 还是 `float`）、**允许做什么操作**（`int` 能取模，指针不能，类类型能调用成员函数）。C 语言已有基本类型和 `const`，C++ 则补上了引用、`auto`、列表初始化、`constexpr`、定宽整数与 `std::numeric_limits`，让「类型」从单纯的存储规格变成可参与编译期计算的信息。

初学者最容易混淆的是**作用域（scope）**与**生命周期（lifetime）**。作用域是「名字在源码哪个范围可见」，生命周期是「对象在运行时从构造到析构的时间段」，二者互不决定：块作用域的对象通常在离开块时销毁，但 `static` 局部变量活到程序结束，堆对象活到 `delete`，而一个名字完全可能指向已经销毁的对象。

本章的实践目标很具体：知道每种类型的大小与范围、用对初始化、不读未初始化的值、不制造悬空引用、理解 `const` / `constexpr` 的边界，并能解释「有符号整数溢出为什么是未定义行为（UB, undefined behavior）」，而不是笼统地说「溢出会变成负数」。

## 二、核心概念

| 概念 | 说明 | 关键要点 |
| --- | --- | --- |
| 对象 / 变量 | 对象是内存中的存储区（含类型），变量是它的具名引用 | 引用不是对象；对象有类型、地址、生命周期 |
| 声明 vs 定义 | 声明引入名字，定义分配存储或给出函数体 | 声明可重复，定义只能一次（ODR） |
| 基本类型 | `bool`、`char`、`int`、`float`、`double` 等 | 大小由实现定义；`sizeof(int)` 常见为 4，但不是标准保证 |
| 定宽整数 | `<cstdint>` 中的 `std::int32_t` 等 | 跨平台协议、序列化、位运算优先使用 |
| 有符号 / 无符号 | 最高位是否作符号位 | 无符号回绕有定义；有符号溢出是 UB |
| 初始化方式 | 拷贝 `=`、直接 `()`、列表 `{}`、`auto` 推导 | 列表初始化禁止窄化；局部变量不初始化则值不确定 |
| `auto` | 从初始化表达式推导类型（C++11） | 丢弃顶层 `const` 与引用；需要引用时写 `auto&` |
| `const` | 运行期只读承诺 | 只保证不可通过该名字修改，不等价于编译期常量 |
| `constexpr` | 编译期可求值（C++11） | 可用于数组长度、模板实参；`consteval`（C++20）强制编译期 |
| `constinit` | 保证静态初始化（C++20） | 不要求 `const`，用于规避静态初始化顺序问题 |
| 引用 / 指针 | 引用是别名，指针保存地址 | 引用必须初始化且不可改绑；解引用空指针是 UB |
| 作用域 | 名字可见的源码范围 | 块 / 函数 / 类 / 命名空间作用域；内层可遮蔽外层 |
| 存储期与生命周期 | 自动、静态、线程、动态四种存储期 | 生命周期结束后的访问是 UB，与名字是否可见无关 |
| `static` | 随出现位置改变含义 | 函数内：唯一且长命；文件作用域：内部链接；类内：属于类 |
| ODR | 一个实体全程序只能有一个定义 | 头文件里定义非 `inline` 变量会导致链接错误 |

## 三、语法速查

```cpp
#include <cstdint>
#include <limits>
// 1. 初始化：优先使用列表初始化
int a;                  // 默认初始化：局部变量值不确定，读取即 UB
int b = 42;             // 拷贝初始化
int c(42);              // 直接初始化
int d{42};              // 列表初始化（C++11，推荐）
int e{};                // 值初始化：e == 0
// int f{3.14};         // 错误：列表初始化禁止 double -> int 的窄化
// 2. auto 与引用、顶层 const
const int& r = b;
auto x = r;             // int：丢弃引用与顶层 const
auto& y = r;            // const int&：保留引用与 const
const auto& z = b;      // const int&：只读绑定，避免拷贝
// 3. 常量家族
const int kRuntime = 10;                 // 运行期只读
constexpr int kCompile = kRuntime * 2;   // 编译期常量，可作数组长度
// C++20: constinit int g = 0;           // 保证静态初始化
// C++20: consteval int sq(int n) { return n * n; }  // 必须编译期调用
// 4. 引用 vs 指针
int& ref = b;           // 别名，必须初始化，不可改绑
int* ptr = &b;          // 可为空、可改指向，使用前需判空
// 5. 作用域与遮蔽
int value = 1;
void scopeDemo() {
    int value = 2;      // 遮蔽全局 value
    int global = ::value;   // 用 :: 访问全局
    (void)global;
}
// 6. static：函数内唯一、长命
void tick() {
    static int counter = 0;   // 只初始化一次，程序结束时销毁
    ++counter;
}
// 7. 大小与范围（不要假设 int 一定是 4 字节）
static_assert(sizeof(int) >= 2);
static_assert(sizeof(std::int32_t) == 4);
constexpr int kIntMax = std::numeric_limits<int>::max();
```

## 四、代码示例

### 示例 1：四种初始化与 auto 推导

```cpp
#include <iostream>
#include <string>
#include <vector>
int main() {
    int a = 10;
    int b(20);
    int c{30};
    int d{};                    // 值初始化，d == 0
    std::string s{"hello"};
    std::vector<int> v{1, 2, 3};
    const int& cr = a;
    auto x = cr;                // int：拷贝，丢掉 const 与引用
    auto& y = cr;               // const int&：仍绑定 a
    decltype(cr) z = a;         // const int&：decltype 保留完整类型
    std::cout << a << ' ' << b << ' ' << c << ' ' << d << ' '
              << x << ' ' << y << ' ' << z << ' '
              << s.size() << ' ' << v.size() << '\n';
}
```

**要点**：`auto` 按值推导，会剥离引用和顶层 `const`；`decltype` 则保留类型原貌。需要「只读地观测」时统一写 `const auto&`。

### 示例 2：`const`、`constexpr` 与函数内 `static`

```cpp
#include <array>
#include <iostream>
constexpr int square(int n) { return n * n; }   // 编译期可求值
void tick() {
    static int calls = 0;       // 首次调用时初始化，之后不再初始化
    ++calls;
    std::cout << "calls = " << calls << '\n';
}
int main() {
    const int runtime = 5;                    // 常量表达式初始化的 const int
    constexpr int compile = square(runtime);  // 编译期算出 25
    std::array<int, compile> arr{};           // 模板实参必须是常量表达式
    tick();
    tick();
    std::cout << arr.size() << '\n';          // 25
}
```

**要点**：`const` 只是「只读」，`constexpr` 才承诺「编译期可求值」。函数内 `static` 变量从 C++11 起初始化是线程安全的（magic statics）。

### 示例 3：作用域遮蔽与生命周期

```cpp
#include <iostream>
int main() {
    int x = 1;
    {
        std::cout << x << '\n';   // 1：外层 x 可见
        int x = 2;                // 从声明点起遮蔽外层 x
        std::cout << x << '\n';   // 2
    }
    std::cout << x << '\n';       // 1：内层 x 已销毁
    int* p = nullptr;
    {
        int local = 42;
        p = &local;               // local 的生命周期绑定到该块
    }
    // std::cout << *p;          // UB：local 已销毁，p 是悬空指针
}
```

**要点**：作用域回答「名字能不能用」，生命周期回答「对象还在不在」。二者错位就是悬空指针 / 引用的根源。

### 示例 4：有符号溢出与无符号回绕

```cpp
#include <cstdint>
#include <iostream>
#include <limits>
int main() {
    int imax = std::numeric_limits<int>::max();
    // imax + 1 是未定义行为（UB）：编译器可以假设它不会发生
    std::cout << "int max = " << imax << '\n';
    unsigned u = 0;
    --u;                          // 有定义：回绕为 UINT_MAX
    std::cout << "0u - 1 = " << u << '\n';
    std::uint8_t byte = 255;      // 定宽无符号类型
    ++byte;                       // 提升为 int 加 1，赋回时对 256 取模得到 0
    std::cout << static_cast<int>(byte) << '\n';
}
```

**要点**：标准只对无符号回绕给出定义；有符号溢出是 UB，优化后可能得到任何结果。定宽类型让位宽不再依赖平台。

## 五、常见陷阱与最佳实践

| 陷阱 | 原因 | 正确做法 |
| --- | --- | --- |
| 读取未初始化的局部变量 | 默认初始化的 `int x;` 值不确定，读取是 UB | 定义时就初始化，如 `int x{};` |
| 有符号整数溢出 | 标准规定 UB，优化器可假设不溢出 | 运算前检查边界；位运算/哈希用无符号；必要时用更宽类型 |
| 无符号减法下溢 | 结果回绕成极大值，比较逻辑全错 | 先比较再减，或转 `std::int64_t` 计算 |
| 误以为 `const` 是编译期常量 | `const` 只承诺只读，值可能来自运行期 | 需要编译期值就用 `constexpr` |
| 返回局部变量的引用或指针 | 函数结束对象销毁，调用方拿到悬空引用 | 返回值（依赖 RVO），或返回静态 / 成员对象 |
| `auto` 丢失 `const` 与引用 | `auto` 按值推导并剥离顶层修饰 | 需要绑定就写 `auto&` 或 `const auto&` |
| 跨编译单元全局变量初始化顺序不确定 | 静态初始化顺序问题（SIOF） | 用函数内 `static`（Meyers 单例）或 C++20 `constinit` |
| 头文件中定义非 `inline` 变量 | 每个 TU 各有一份定义，违反 ODR | 用 `inline constexpr`（C++17），或 `extern` 声明 + 单一定义 |
| 混淆 `static` 的三种含义 | 函数内 / 文件作用域 / 类内语义不同 | 函数内=长命局部；文件作用域=内部链接；类内=类成员 |
| 生命周期结束后仍访问对象 | 悬空指针 / 引用，UB | 用 RAII 与智能指针管理对象存活期，及时置空 |

## 六、与其他主题的关系

- **前置**：本章起点，无独立前置文档；章节定位见 [第 1 章索引](../README.md)。
- **延伸**：[运算符、表达式、类型转换](../运算符、表达式、类型转换/README.md)——类型决定运算符如何提升与转换。
- **延伸**：[流程控制](../流程控制/README.md)——块作用域与自动变量的销毁时机由控制流决定。
- **延伸**：[函数](../函数/README.md)——形参是独立变量，引用 / 值传递的差别从此而来。
- **延伸**：[数组、字符串、结构体、枚举、联合体](../数组、字符串、结构体、枚举、联合体/README.md)——聚合类型的初始化与内存布局。
- **延伸**：[命名空间、预处理指令、头文件](../命名空间、预处理指令、头文件/README.md)——ODR、内部链接与 `inline` 变量。
- **延伸**：[类与对象、成员变量或成员函数](../../2.%20面向对象编程/类与对象、成员变量或成员函数/README.md)——成员变量的生命周期由对象决定。
- **延伸**：[构造函数、析构函数、拷贝构造、赋值运算符](../../2.%20面向对象编程/构造函数、析构函数、拷贝构造、赋值运算符/README.md)——构造 / 析构界定对象生命周期。
- **延伸**：[栈、堆、静态存储区、内存布局](../../3.%20内存管理与资源管理/栈、堆、静态存储区、内存布局/README.md)——存储期在内存区域上的映射。
- **延伸**：[内存对齐、对象模型基础](../../3.%20内存管理与资源管理/内存对齐、对象模型基础/README.md)——对齐要求如何影响对象大小。

## 七、自测与面试追问

1. `sizeof` 的返回类型是什么？为什么不能假设 `int` 一定是 4 字节？
2. 声明和定义的区别是什么？哪些定义可以安全地放在头文件里？
3. `const` 与 `constexpr` 有什么区别？`const int n = 5;` 能否用作数组长度？
4. 有符号整数溢出为什么是 UB，而无符号回绕有定义？这给了编译器哪些优化空间？
5. 作用域和生命周期分别指什么？各举一个「名字可见但对象已死」的例子。
6. 函数内 `static` 局部变量何时初始化？C++11 之后它的初始化是否线程安全？
7. `auto` 推导会丢掉哪些修饰？`decltype(auto)` 与 `auto` 有何不同？
8. 什么是静态初始化顺序问题（SIOF）？为什么函数内 `static` 能规避它？
