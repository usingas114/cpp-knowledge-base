> 所属章节：[1. 基础语法与程序设计](../README.md)｜[返回知识库总目录](../../README.md)

# 命名空间、预处理指令、头文件

## 一、定位与解决的问题

当程序从「一个 `.cpp`」长成「几十个源文件 + 第三方库」时，两类工程问题会立刻出现：**名字冲突**（两个库里都有 `log()`）和**重复声明 / 定义**（同一份声明被多个编译单元看到）。C++ 给出的答案是三件套：**命名空间**给名字划作用域，**头文件**存放共享的声明，**预处理指令**在编译之前完成文本级的包含、条件编译与宏替换。

命名空间解决的是「名字属于谁」：`std::string` 与第三方库的 `string` 可以共存，因为前缀不同。它不只是装饰——`using` 声明与 `using` 指令的区别、匿名命名空间与 `static` 的内部链接、ADL（参数依赖查找）都会实际影响重载决议的结果。

头文件解决的是「声明怎么共享」：一个实体在整个程序里只能定义一次（ODR），所以头文件通常只放声明、模板、`inline` 函数和 `inline` 变量。头文件保护（include guard）与 `#pragma once` 防止同一翻译单元重复展开，但它们**不能**解决跨翻译单元的定义冲突——那是 `inline` 与 ODR 的职责，二者常被混为一谈。

预处理指令是 C 遗留的文本处理工具：`#define` 做的是字符串替换，没有类型检查、没有作用域，参数可能被多次求值。现代 C++ 用 `constexpr`、`inline` 函数、模板和 `if constexpr` 取代了绝大多数宏；条件编译则仍是平台适配、调试开关与头文件兼容的主要手段。C++20 的模块（modules）则试图从根上替代「`#include` 文本拼接」这一模型，可以了解但不必作为基线。

## 二、核心概念

| 概念 | 说明 | 关键要点 |
| --- | --- | --- |
| 命名空间 | 给名字加一层作用域 | 用 `::` 访问；避免与全局作用域混淆 |
| 嵌套命名空间 | 命名空间可以嵌套 | C++17 可写 `namespace a::b { }` 简化定义 |
| 匿名命名空间 | 无名字，成员具有内部链接 | 替代文件作用域的 `static`，推荐写法 |
| `using` 声明 | 只引入一个名字 | `using std::cout;` 精确、安全，可放头文件 |
| `using` 指令 | 引入整个命名空间的所有名字 | 只影响非限定查找；**禁止**放头文件与全局作用域 |
| 命名空间别名 | 给长名字起短名 | `namespace fs = std::filesystem;` 可跨版本兼容 |
| ADL | 参数依赖查找：按实参类型所在命名空间找函数 | 运算符重载与 `swap` 惯用法的基础 |
| 头文件保护 | `#ifndef` / `#define` / `#endif` | 防止同一 TU 内重复展开 |
| `#pragma once` | 编译器扩展，保证只包含一次 | 主流编译器均支持，但不是标准 |
| `inline` 变量 | 允许在头文件定义、全程序唯一（C++17） | `inline constexpr int kMax = 100;` |
| `constexpr` 变量链接性 | 命名空间作用域 `constexpr` 变量默认内部链接 | 每个 TU 一份，取地址结果可能不同 |
| 宏 `#define` | 预处理阶段的文本替换 | 无类型检查、参数可能多次求值；优先用 `constexpr` |
| 条件编译 | `#if` / `#ifdef` / `#else` / `#error` | 平台适配与调试开关；`defined()` 判断宏是否存在 |
| 前置声明 | 只声明类型，不 `#include` | 减少头文件依赖；不能用于需要完整类型的场景 |

## 三、语法速查

```cpp
// 1. 命名空间定义、嵌套、内联、匿名
namespace app {
    namespace detail { int helper(); }     // 嵌套
    // C++17: namespace app::detail { }
    inline namespace v1 { int f(); }       // 内联命名空间：app::f() 可用
}
namespace { int internalCounter = 0; }     // 匿名命名空间：内部链接
// 2. using 声明 vs 指令 vs 别名
using app::detail::helper;                 // 声明：只引入一个名字
using namespace app;                       // 指令：引入整个命名空间（仅 .cpp / 局部）
namespace fs = std::filesystem;            // 别名
// 3. 头文件保护
#ifndef MY_HEADER_H
#define MY_HEADER_H
// 声明、inline 函数、模板、inline 变量
#endif  // MY_HEADER_H
// 4. 或使用 #pragma once（非标准但通用）
// #pragma once
// 5. inline 变量（C++17）：头文件中定义、全程序唯一
inline constexpr int kMaxConnections = 100;
// 6. 宏：文本替换（注意参数括号）
#define SQUARE(x) ((x) * (x))
// 7. 条件编译
#ifdef _WIN32
constexpr const char* kPlatform = "Windows";
#elif defined(__linux__)
constexpr const char* kPlatform = "Linux";
#else
#error "unsupported platform"
#endif
// 8. 前置声明（不能用于需要完整类型的场景）
struct Widget;                             // 只声明
Widget* makeWidget();
```

## 四、代码示例

### 示例 1：一个最小多文件工程

```cpp
// ===== math_utils.h =====
#ifndef MATH_UTILS_H
#define MATH_UTILS_H
#include <string>
int add(int a, int b);                       // 声明
inline constexpr int kMaxValue = 1000;       // C++17：inline 变量，全程序唯一
#endif  // MATH_UTILS_H
```

```cpp
// ===== math_utils.cpp =====
#include "math_utils.h"
int add(int a, int b) { return a + b; }      // 定义只出现一次
```

```cpp
// ===== main.cpp =====
#include "math_utils.h"
#include "math_utils.h"                      // 重复包含被头文件保护挡住
#include <iostream>
int main() {
    std::cout << add(1, 2) << ' ' << kMaxValue << '\n';
}
```

**要点**：头文件放声明、`inline` 函数 / 变量、模板与类型定义；`.cpp` 放定义。同一个头文件被多个 TU 包含时，普通函数定义会在链接期报「重复定义」，而 `inline` 变量 / 函数允许每个 TU 各有一份且链接器合并为一份。

### 示例 2：`using` 声明 vs `using` 指令

```cpp
#include <iostream>
#include <string>
namespace lib {
    int value = 1;
    void print() { std::cout << "lib::print\n"; }
}
namespace app { int value = 2; }
void useDeclaration() {
    using lib::print;                    // 只引入 print，作用域限于本函数
    print();
}
void useDirective() {
    using namespace lib;                 // 引入 lib 中所有名字
    std::cout << value << '\n';          // 1：lib::value
    std::cout << app::value << '\n';     // 2：显式限定不受影响
    int value = 3;                       // 局部声明遮蔽 using 指令引入的名字
    std::cout << value << '\n';          // 3
    std::cout << lib::value << '\n';     // 1
}
int main() {
    useDeclaration();
    useDirective();
}
```

**要点**：`using` 声明像「精确导入」，`using` 指令像「打开命名空间」。头文件里绝不能写 `using namespace std;`，否则所有包含它的 TU 都会被污染，且重载决议可能改变。

### 示例 3：`inline` 变量与 `constexpr` 的链接性

```cpp
// ===== config.h =====
#pragma once
#include <string>
#include <string_view>
// C++17：inline 变量全程序唯一，可在头文件安全定义
inline constexpr int kBufferSize = 4096;
inline std::string_view kAppName = "demo";
// C++17 前的写法：constexpr 变量默认内部链接，每个 TU 各有一份
constexpr int kLegacySize = 1024;
// 若确实需要全局唯一且可修改，用 inline
inline int g_counter = 0;
```

```cpp
// ===== a.cpp / b.cpp =====
#include "config.h"
#include <iostream>
void reportA() { std::cout << &kBufferSize << '\n'; }   // 两个 TU 地址相同
void reportB() { std::cout << &kLegacySize << '\n'; }    // 地址可能不同
```

**要点**：命名空间作用域的 `const` / `constexpr` 变量默认具有内部链接，放头文件不会冲突，但「同一个变量」在每个 TU 是不同实体；C++17 的 `inline` 变量才提供真正的全程序唯一实体。

### 示例 4：宏的陷阱与替代

```cpp
#include <iostream>
// 错误 1：参数不加括号
#define BAD_SQUARE(x) x * x
// BAD_SQUARE(1 + 2) 展开为 1 + 2 * 1 + 2，结果为 5
// 错误 2：参数被多次求值
#define BAD_MAX(a, b) ((a) > (b) ? (a) : (b))
// BAD_MAX(i++, j++) 会自增多次
// 正确：用 constexpr 函数 / 模板替代
constexpr int square(int x) { return x * x; }
template <typename T>
constexpr T maxOf(T a, T b) { return a > b ? a : b; }
int main() {
    std::cout << BAD_SQUARE(1 + 2) << '\n';   // 5：暴露文本替换本质
    std::cout << square(1 + 2) << '\n';       // 9
    std::cout << maxOf(3, 5) << '\n';         // 5
    // int i = 1; std::cout << BAD_MAX(i++, 10);  // UB：i++ 被替换两次
}
```

**要点**：宏没有类型、作用域和求值规则。能用 `constexpr` / `inline` 函数 / 模板解决的，不要用宏。必须用宏时：参数全部加括号、避免副作用、多语句宏用 `do { ... } while (0)` 包裹。

## 五、常见陷阱与最佳实践

| 陷阱 | 原因 | 正确做法 |
| --- | --- | --- |
| 头文件中写 `using namespace std;` | 污染所有包含它的 TU，改变重载决议 | 头文件只用 `using` 声明或完全限定名 |
| 头文件里定义普通函数 / 变量 | 每个 TU 各有一个定义，链接期重复定义 | 声明放头文件，定义放 `.cpp`；需要时用 `inline` |
| 头文件保护宏重名 | 两个头文件用了同一个宏，第二个被整体跳过 | 宏名带项目 / 路径前缀，如 `PROJ_UTIL_LOG_H` |
| 以为 include guard 能解决 ODR | 它只防止同一 TU 内重复展开 | 跨 TU 唯一性靠 `inline` / 单一定义规则 |
| 混用 `#pragma once` 与保护宏 | 同一文件两种机制不一致 | 二选一，团队统一；多数项目用 `#pragma once` |
| `constexpr` 变量放在头文件并取地址 | 默认内部链接，每个 TU 是不同实体 | C++17 起改用 `inline constexpr` |
| 宏参数未加括号 / 带副作用 | 文本替换，优先级与求值次数失控 | 用 `constexpr` / 模板，或严格加括号并只传无副作用表达式 |
| 用宏定义常量 | 无类型、无作用域，调试器看不到 | 用 `constexpr` / `inline constexpr` |
| 循环 `#include` | 两个头文件相互包含，类型不完整 | 用前置声明，或调整依赖方向 |
| 头文件依赖未显式包含 | 依赖其他头文件的间接包含，重构即断 | 头文件自包含：用到什么就 `#include` 什么 |

## 六、与其他主题的关系

- **前置**：[变量、数据类型、常量、作用域、生命周期](../变量、数据类型、常量、作用域、生命周期/README.md)——链接性、存储期与 ODR 的基础。
- **前置**：[函数](../函数/README.md)——声明 / 定义分离、`inline` 与默认参数。
- **延伸**：[数组、字符串、结构体、枚举、联合体](../数组、字符串、结构体、枚举、联合体/README.md)——类型定义放入头文件。
- **延伸**：[输入输出](../输入输出/README.md)——标准库头文件的包含与命名空间使用。
- **延伸**：[类与对象、成员变量或成员函数](../../2.%20面向对象编程/类与对象、成员变量或成员函数/README.md)——类定义与内联成员函数写在头文件。
- **延伸**：[静态成员、常成员函数](../../2.%20面向对象编程/静态成员、常成员函数/README.md)——`static` 成员的类内声明与类外定义。
- **延伸**：[内存管理与资源管理](../../3.%20内存管理与资源管理/README.md)——头文件依赖与编译期耦合。
- **延伸**：[第 4 章 标准库与 STL](../../4.%20标准库与%20STL/README.md)——标准库的组织方式与命名空间约定。

## 七、自测与面试追问

1. 命名空间解决了什么问题？为什么头文件里不能写 `using namespace std;`？
2. `using` 声明与 `using` 指令在名字查找上有何区别？各自适合什么场景？
3. include guard 与 `#pragma once` 各自的作用和局限是什么？
4. 为什么普通函数定义不能直接放头文件，而 `inline` 函数却可以？
5. C++17 的 `inline` 变量解决了什么历史问题？`constexpr` 变量在头文件里有什么坑？
6. 宏相比 `constexpr` / 模板有哪些固有缺陷？举出两个宏引发 bug 的例子。
7. 什么是 ADL？它如何影响 `swap`、运算符重载与 `std::cout << obj`？
