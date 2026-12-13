> 所属章节：[1. 基础语法与程序设计](../README.md)｜[返回知识库总目录](../../README.md)

# 数组、字符串、结构体、枚举、联合体

## 一、定位与解决的问题

前面几章处理的是单个值，这一章处理**聚合数据**：把多个值组合成一个对象。C++ 提供了两条路线——

- **C 遗留路线**：C 风格数组、`char` 字符数组（C 字符串）、`struct`、普通 `enum`、`union`。它们直接映射内存布局，是理解对象模型和与 C / 系统 API 交互的基础，但缺少长度信息与类型安全。
- **现代 C++ 路线**：`std::array`、`std::vector`、`std::string`、`std::string_view`、`enum class`、`std::variant`。它们在保留性能的同时补上了边界、生命周期与类型检查。

两条路线必须都懂：读老代码、写系统接口要用前者；写业务代码应优先用后者。本章的核心线索是**内存布局**——C 风格数组退化为指针、结构体成员按声明顺序排列并插入填充字节、`union` 的成员共享同一段存储。布局决定了 `sizeof`、序列化格式、缓存友好性，也决定了哪些写法是未定义行为。

最后是**类型安全**：`enum class` 与 `std::variant` 存在的意义，就是替代「用 `int` 当枚举」「用 `union` 做类型双关」这些 C 时代惯用法。理解 union 的类型双关为什么在 C++ 中是 UB，是面试中区分「会用」与「懂标准」的常见分界线。

## 二、核心概念

| 概念 | 说明 | 关键要点 |
| --- | --- | --- |
| C 风格数组 | `T arr[N]`，长度是类型的一部分 | 作函数实参时退化为 `T*`，`sizeof` 丢失长度 |
| 数组越界 | 下标不检查，越界是 UB | 用 `std::array` / `std::vector` 的 `.at()` 或迭代器 |
| `std::array` | 固定长度、栈上、可拷贝（C++11） | 不退化，`.size()` 编译期可知，零开销 |
| `std::vector` | 动态长度、堆上连续存储 | 扩容会使指针 / 迭代器 / 引用失效 |
| C 字符串 | 以 `'\0'` 结尾的 `char` 数组 | 长度靠扫描，容易忘记结尾或越界 |
| `std::string` | 拥有字符缓冲的字符串类 | `c_str()` 返回只读 C 字符串；短字符串优化（SSO）由实现决定 |
| `std::string_view` | 非拥有只读视图（C++17） | 不拷贝，但源字符串必须活得更久 |
| 结构体 / 聚合 | 把多个成员组合为一个对象 | 聚合初始化 `T{...}`；成员按声明顺序排列 |
| 内存布局 / 填充 | 成员间按对齐要求插入 padding | 标准不保证跨平台布局；序列化要显式处理 |
| 标准布局 | 满足严格布局要求的结构体 | 可安全 `memcpy`；`offsetof` 对标准布局类型可用 |
| 位域 | 用位数声明成员 | 布局由实现定义，不适合跨平台协议 |
| 普通枚举 `enum` | 具名整数常量 | 名字泄漏到外层作用域，可隐式转 `int` |
| 枚举类 `enum class` | 强类型、作用域受限（C++11） | 不隐式转 `int`；可指定底层类型 |
| `union` | 所有成员共享同一段存储 | 同一时刻只有一个活跃成员，读非活跃成员是 UB |
| `std::variant` | 类型安全的联合体（C++17） | 用 `std::get` / `std::visit` 访问，替代 union |

## 三、语法速查

```cpp
#include <array>
#include <cstdint>
#include <string>
#include <string_view>
#include <variant>
#include <vector>
// 1. 数组三种形态
int raw[3]{1, 2, 3};                        // C 风格
std::array<int, 3> arr{1, 2, 3};            // 固定长度，可拷贝
std::vector<int> vec{1, 2, 3};              // 动态长度
// 2. 字符串
std::string s = "hello";
std::string_view sv = s;                    // 只读视图，不拷贝
const char* cstr = s.c_str();
// 3. 结构体：聚合初始化与内存布局
struct Point { int x; int y; };
Point p{1, 2};
struct Mixed { char tag; int value; };      // 成员间可能有填充字节
// 4. 普通枚举 vs 枚举类
enum Legacy { kRed, kGreen };               // kRed、kGreen 泄漏到外层
enum class Color : std::uint8_t { Red, Green, Blue };  // 指定底层类型
// 5. 联合体 vs variant
union U { int i; float f; };
std::variant<int, float> v = 1.5f;
// 6. 访问与遍历
for (const auto& e : vec) { (void)e; }
int first = arr.front();
char ch = s[0];
```

## 四、代码示例

### 示例 1：C 风格数组的退化

```cpp
#include <array>
#include <cstddef>
#include <iostream>
#include <vector>
void printSize(int arr[]) {                 // 等价于 int* arr
    std::cout << sizeof(arr) << '\n';       // 指针大小，不是数组长度
}
int main() {
    int raw[4]{1, 2, 3, 4};
    std::array<int, 4> arr{1, 2, 3, 4};
    std::vector<int> vec{1, 2, 3, 4};
    std::cout << sizeof(raw) / sizeof(raw[0]) << '\n';  // 4，仅同作用域内有效
    std::cout << arr.size() << '\n';                    // 4
    std::cout << vec.size() << '\n';                    // 4
    printSize(raw);                                     // 常见 8（64 位平台指针大小）
}
```

**要点**：数组作为函数参数会退化为指针，长度信息全部丢失。现代写法直接传 `std::array` / `std::vector` 的引用，或用 `std::size(raw)`（C++17）。

### 示例 2：`std::string` 与 `std::string_view`

```cpp
#include <iostream>
#include <string>
#include <string_view>
std::string_view firstWord(std::string_view sv) {
    auto pos = sv.find(' ');
    return sv.substr(0, pos);               // 返回视图，不拷贝
}
int main() {
    std::string s = "hello world";
    std::string_view sv = firstWord(s);     // 合法：s 仍然存活
    std::cout << sv << '\n';                // hello
    std::string_view bad = firstWord(std::string("temp str"));  // 危险
    // std::cout << bad;                    // UB：临时字符串已销毁，视图悬空
}
```

**要点**：`string_view` 不拥有数据，只是 `(指针, 长度)`。用于函数参数很高效，但绝不能把它存起来指向临时对象。

### 示例 3：结构体内存布局

```cpp
#include <cstddef>
#include <iostream>
#include <type_traits>
struct A { char a; int b; char c; };   // 1 + 3 填充 + 4 + 1 + 3 填充 = 12
struct B { int b; char a; char c; };   // 4 + 1 + 1 + 2 填充 = 8
int main() {
    std::cout << sizeof(A) << ' ' << sizeof(B) << '\n';   // 常见 12 8
    std::cout << offsetof(A, b) << '\n';                  // 常见 4
    static_assert(std::is_standard_layout_v<A>);
    static_assert(alignof(A) == alignof(int));
}
```

**要点**：成员顺序影响大小。标准保证成员按声明顺序排列，但填充字节的数量与位置由对齐规则决定；跨平台传输时要显式序列化，不要直接 `memcpy` 整个结构体。

### 示例 4：枚举类与位标志

```cpp
#include <cstdint>
#include <iostream>
enum class Color : std::uint8_t { Red = 1, Green = 2, Blue = 4 };
constexpr Color operator|(Color a, Color b) {
    return static_cast<Color>(static_cast<std::uint8_t>(a) |
                              static_cast<std::uint8_t>(b));
}
constexpr bool has(Color set, Color bit) {
    return (static_cast<std::uint8_t>(set) &
            static_cast<std::uint8_t>(bit)) != 0;
}
int main() {
    Color c = Color::Red | Color::Blue;
    std::cout << std::boolalpha << has(c, Color::Blue) << '\n';  // true
    // int x = Color::Red;                  // 错误：enum class 不隐式转 int
    // std::cout << Color::Red;             // 错误：没有匹配的 operator<<
}
```

**要点**：`enum class` 把名字关进作用域，并禁止隐式转整数；需要位标志时显式定义 `\|` / `&` 运算符，底层类型选无符号类型。

### 示例 5：`union` 的类型双关与替代方案

```cpp
#include <cstdint>
#include <cstring>
#include <iostream>
#include <variant>
union U { int i; float f; };
int main() {
    U u;
    u.f = 1.0f;
    // std::cout << u.i;          // UB：读取非活跃成员，属于类型双关
    // 另一个常见错误写法（同为 UB，切勿运行）：
    // U u2; u2.f = 1.0f; std::cout << u2.i << '\n';
    std::variant<int, float> v = 1.5f;          // 类型安全
    std::cout << std::get<float>(v) << '\n';    // 1.5
    std::cout << std::holds_alternative<float>(v) << '\n';
    float f = 1.0f;
    std::int32_t bits = 0;
    static_assert(sizeof(bits) == sizeof(f));
    std::memcpy(&bits, &f, sizeof(bits));       // 按字节复制：有定义
    std::cout << bits << '\n';
}
```

**要点**：C++ 中通过 union 读非活跃成员是 UB（C 中是实现定义）。需要「多位模式解释」用 `std::memcpy`，C++20 可用 `std::bit_cast`；需要「多选一」用 `std::variant`。

## 五、常见陷阱与最佳实践

| 陷阱 | 原因 | 正确做法 |
| --- | --- | --- |
| 数组作为参数后 `sizeof` 求长度 | 数组退化为指针 | 传 `std::array` / `std::vector` 引用，或额外传长度 |
| 数组下标越界 | 无边界检查，UB | 用 `.at()` / 迭代器 / range-for |
| 字符串忘记 `'\0'` 结尾 | C 字符串依赖终止符扫描 | 用 `std::string`；必须用 C 接口时显式补 `'\0'` |
| 保存指向临时字符串的 `string_view` | 视图不拥有数据 | 确保源对象生命周期覆盖视图使用期 |
| 假设结构体大小等于成员大小之和 | 对齐会插入填充字节 | 用 `sizeof` 计算；跨平台协议逐字段序列化 |
| 直接 `memcpy` 非标准布局类型 | 布局不保证，UB / 链接错误风险 | 只对可平凡复制类型 `memcpy`，或逐字段读写 |
| 普通枚举名字冲突 | 枚举名泄漏到外层作用域 | 用 `enum class` |
| 读取 `union` 的非活跃成员 | 类型双关，C++ 中是 UB | `std::variant`、`std::memcpy` 或 `std::bit_cast`（C++20） |
| 用 `#pragma pack` 压缩结构体 | 布局平台相关，访问未对齐数据可能崩溃 | 显式序列化，不要依赖压缩布局 |
| 遍历 `std::vector` 时保存元素地址 | 扩容后指针失效 | 预留 `reserve` 或改用索引 / 迭代器 |

## 六、与其他主题的关系

- **前置**：[变量、数据类型、常量、作用域、生命周期](../变量、数据类型、常量、作用域、生命周期/README.md)——对象大小、对齐与生命周期。
- **前置**：[运算符、表达式、类型转换](../运算符、表达式、类型转换/README.md)——数组下标、指针算术与枚举转换。
- **延伸**：[函数](../函数/README.md)——数组参数退化、结构体按值 / 引用传递。
- **延伸**：[流程控制](../流程控制/README.md)——range-for 遍历聚合类型。
- **延伸**：[命名空间、预处理指令、头文件](../命名空间、预处理指令、头文件/README.md)——结构体与枚举的声明放入头文件。
- **延伸**：[类与对象、成员变量或成员函数](../../2.%20面向对象编程/类与对象、成员变量或成员函数/README.md)——`struct` 与 `class` 只差默认访问权限。
- **延伸**：[内存对齐、对象模型基础](../../3.%20内存管理与资源管理/内存对齐、对象模型基础/README.md)——填充、对齐与标准布局的底层规则。
- **延伸**：[栈、堆、静态存储区、内存布局](../../3.%20内存管理与资源管理/栈、堆、静态存储区、内存布局/README.md)——数组与动态容器分别位于哪里。
- **延伸**：[第 4 章 标准库与 STL](../../4.%20标准库与%20STL/README.md)——容器、迭代器与算法全面替代裸数组。

## 七、自测与面试追问

1. C 风格数组作为函数参数时发生了什么？为什么 `sizeof` 得不到长度？
2. `std::array`、`std::vector`、C 风格数组三者在存储位置、长度信息和拷贝语义上有何不同？
3. `std::string_view` 为什么高效？在什么情况下会悬空？
4. 结构体的 `sizeof` 为什么可能大于成员大小之和？成员顺序如何影响它？
5. 什么是标准布局类型？为什么只有这类类型才能安全地 `memcpy`？
6. `enum` 和 `enum class` 的区别是什么？`enum class` 如何做位标志？
7. 为什么通过 `union` 读另一个成员是 UB？有哪些安全替代方案？
8. `std::vector` 扩容后哪些东西会失效？如何在循环中安全地增删元素？
