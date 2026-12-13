> 所属章节：[9. 编译、调试与工程实践](../README.md)｜[返回知识库总目录](../../README.md)

# 编译链接过程、头文件与源文件

## 一、定位与解决的问题

在 IDE 里点一下「运行」，C++ 工具链实际做了四件独立的事：**预处理**（展开 `#include`、宏与条件编译）、**编译**（把单个翻译单元转成汇编，做语法/类型检查与优化）、**汇编**（生成目标文件，留下机器码与符号表）、**链接**（合并目标文件、解析符号、分配地址）。四步各自有一类典型错误：预处理阶段的宏污染与循环包含、编译阶段的语法/重载/模板报错、汇编阶段的极少数内联汇编问题、链接阶段的 `undefined reference` 与 `multiple definition`。能判断错误来自哪一阶段，是排查效率的分水岭。

头文件与源文件的分工，本质是「声明与定义」的分工：头文件放**声明**（函数原型、类定义、模板、`inline` 函数、常量）供多个翻译单元共享，源文件放**唯一定义**（非内联函数体、全局变量、成员函数实现）。违反这条分工，就会掉进 ODR（One Definition Rule）的坑：轻则编译报重定义，重则链接报重复符号，最坏是「编译链接都通过，但行为未定义」。

理解本节内容还能直接换来三样工程收益。第一是**构建速度**：每个 `.cpp` 都要把它 include 的所有头文件重新预处理、重新编译，头文件里多一行 `#include <vector>`，几百个源文件就多编译几百次，前置声明与 include-what-you-use 是主要的止血手段。第二是**排错能力**：`undefined reference to 'foo'` 到底是没有定义、没有链接对应库、还是链接顺序错了，只有知道链接器如何按顺序解析符号才能快速定位。第三是**多目标工程的基础**：CMake 的静态库/动态库组织、符号可见性、插件机制，全部建立在本节的模型之上。

本节以 GCC/Clang 为主、MSVC 为辅讲解，命令与选项均可直接照抄实验；结论对三家工具链通用。

## 二、核心概念

| 概念 | 说明 | 关键要点 |
| --- | --- | --- |
| 预处理 | 展开 `#include`、`#define`、`#if` 等指令，输出纯文本 `.i` | `-E` 可单独查看；不检查语法，宏错误会在此阶段显露 |
| 翻译单元（TU） | 一个 `.cpp` 加上它直接/间接 include 的全部头文件，经预处理后的整体 | 编译器以 TU 为单位独立编译；TU 之间只能通过声明约定接口 |
| 编译单元 | 通常与 TU、与一个 `.cpp` 一一对应 | 多文件工程编译器每次只看到一个 TU |
| 编译 | 把 TU 转成汇编，执行词法、语法、语义检查与优化 | `-S`；错误多为语法、类型、重载决议、模板实例化 |
| 汇编 | 把汇编代码转成机器码，输出目标文件 | `-c`；错误只剩内联汇编/汇编器层面 |
| 目标文件 | Linux `.o`（ELF）、Windows `.obj`（COFF），含代码段、数据段、符号表、重定位表 | 用 `nm`、`objdump`、`readelf` 查看 |
| 符号表 | 每个目标文件记录「我定义了哪些符号、引用了哪些符号」 | 未定义符号记作 `U`，已定义函数在 `.text` 段记作 `T` |
| 重定位 | 编译时无法确定的地址（跨文件调用、全局变量地址）留到链接期填写 | 汇编里表现为 `R_X86_64_PLT32` 等记录 |
| 链接器 | 合并目标文件、解析符号、分配虚拟地址、生成可执行文件或共享库 | 错误分两类：符号找不到、符号重复 |
| 静态库 | 多个 `.o` 的归档（`ar`，Unix `.a`；Windows `.lib`） | 链接时按需抽取成员；库文件顺序影响符号解析 |
| ODR（唯一定义规则） | 每个实体在整个程序中只能有一个定义；类、`inline` 函数、模板允许每个 TU 各有一份但必须完全等价 | 违反常表现为重复符号或静默的未定义行为 |
| 声明 vs 定义 | `extern int x;`/函数原型是声明；`int x;`/带函数体则是定义 | 变量声明必须加 `extern`；C++17 起可在头文件写 `inline` 变量 |
| 头文件守卫 | `#ifndef/#define/#endif` 或 `#pragma once` | 防同一个 TU 内重复展开；防不了两个 TU 各定义一次 |
| 前置声明 | `class Foo;` 只声明名字、不引入定义 | 指针/引用成员、函数参数可用；需要成员访问、继承、`sizeof` 时必须 include |
| 内部链接 vs 外部链接 | `static` 或匿名命名空间内是内部链接；普通函数、`inline`、模板是外部链接 | 头文件里定义普通非 `inline` 函数会造成多个 TU 重复定义 |

## 三、语法速查

```bash
# ---------- GCC/Clang：一条 g++ 命令背后的四步，拆开执行 ----------
g++ -E hello.cpp -o hello.i           # 1. 预处理：展开头文件与宏
g++ -S hello.i   -o hello.s           # 2. 编译：生成汇编
g++ -c hello.s   -o hello.o           # 3. 汇编：生成目标文件
g++ hello.o      -o hello             # 4. 链接：生成可执行文件

g++ -c -std=c++17 -Wall -Wextra -Iinclude hello.cpp -o hello.o   # 常用写法
g++ main.o -Llib -lmymath -o app      # 链接静态库：-L 库目录，-l 库名（libmymath.a → -lmymath）
g++ -shared -fPIC a.o b.o -o libx.so # 构建共享库

# ---------- MSVC 对照 ----------
# cl /P /E hello.cpp   预处理；cl /c hello.cpp 编译+汇编；cl hello.obj 链接
# cl /std:c++17 /W4 /EHsc hello.cpp /Iinclude
# cl hello.obj /link /LIBPATH:lib mymath.lib

# ---------- 查看产物 ----------
nm -C hello.o            # 列符号：T 已定义（.text），U 未定义（待链接）
nm -C main.o | grep add  # 确认 main.o 引用的是 U add(...)，而不是自己定义
objdump -d hello.o       # 反汇编，看重定位留下的 call 占位
readelf -h hello         # ELF 头；readelf -d hello 看动态库依赖
ar rcs libmymath.a add.o mul.o    # 打包静态库；t 列出成员，x 解包
```

```cpp
// ---------- 头文件三件套：守卫、声明、inline 定义 ----------
#ifndef MATH_CONSTS_H          // 方式一：传统 include guard（可移植性最好）
#define MATH_CONSTS_H

#include <cstddef>

constexpr double kPi = 3.141592653589793;      // 隐式 internal linkage，每个 TU 一份，但合法

inline int square(int x) { return x * x; }     // inline 函数：多 TU 各一份定义，ODR 允许
inline int kDefaultBase = 10;                  // C++17 inline 变量：唯一的全局实例

extern int g_counter;                          // 声明（定义写在 .cpp）
int add(int a, int b);                         // 函数声明

// 类定义放头文件：类定义本身允许在多个 TU 出现（必须完全一致），成员函数在 .cpp 定义
class Calculator {
public:
    int add(int a, int b) const;               // 声明
    int twice(int a) const { return 2 * a; }   // 类内定义：隐式 inline
};

#endif  // MATH_CONSTS_H

// 方式二：#pragma once —— 一行搞定，主流编译器均支持，但并非 ISO 标准
// 无法处理「同一文件通过不同路径被 include」以外的复杂符号重复问题，仍需 ODR 自觉
```

## 四、代码示例

### 示例 1：最小多文件工程，逐阶段观察

```cpp
// math_utils.h
#ifndef MATH_UTILS_H
#define MATH_UTILS_H
int add(int a, int b);        // 只有声明
#endif
```

```cpp
// math_utils.cpp
#include "math_utils.h"
int add(int a, int b) { return a + b; }   // 唯一定义
```

```cpp
// main.cpp
#include <iostream>
#include "math_utils.h"
int main() {
    std::cout << add(1, 2) << '\n';
}
```

```bash
g++ -c math_utils.cpp -o math_utils.o     # 得到 T add(int, int) 与 U 若干标准库符号
g++ -c main.cpp      -o main.o            # 得到 U add(int, int)
g++ main.o math_utils.o -o app && ./app   # 链接器用 math_utils.o 里的定义补上 main.o 的引用
nm -C main.o | grep ' add'                # 输出 U add(int, int) —— 未定义，落点在链接期
```

**要点**：`main.o` 单独看并不完整，`U` 符号就是链接器要还的「欠账」。把 `math_utils.cpp` 落掉不编，立刻得到 `undefined reference to 'add(int, int)'` —— 这是链接错误，跟语法无关。

### 示例 2：头文件里写函数体，链接期重复定义

```cpp
// bad.h —— 错误示范
int add(int a, int b) { return a + b; }   // 两个 TU 各 include 一次，产生两份外部链接定义
```

```bash
# main.cpp 与 other.cpp 都 #include "bad.h"，编译都通过，链接时：
# /usr/bin/ld: other.o: multiple definition of `add(int, int)'
# main.o: first defined here
# collect2: error: ld returned 1 exit status
```

修正有三种，按推荐度排序：

```cpp
// 1) 声明放 .h，定义放 .cpp（最常用）
int add(int a, int b);                       // bad.h

// 2) 确实需要在头文件里定义（模板、constexpr 辅助）：加 inline
inline int add(int a, int b) { return a + b; }

// 3) 只在本 TU 内部使用：加 static（每个 TU 一份，浪费但安全）
static int addImpl(int a, int b) { return a + b; }
```

### 示例 3：静态库的链接顺序

```bash
# 构建：两个成员打包成静态库
g++ -c add.cpp mul.cpp
ar rcs libmath.a add.o mul.o

# 正确：使用方目标文件在前，库在后。链接器从左到右扫描，遇到 .o 先记下欠账，遇到 .a 再还账
g++ main.o -L. -lmath -o app

# 错误：库在 main.o 之前，扫描 .a 时还没有任何未定义符号，成员不会被抽取
g++ -L. -lmath main.o -o app
# /usr/bin/ld: main.o: undefined reference to `add(int, int)'
```

**深层原因**：链接器对静态库是「按需抽取」，且只扫描一遍（GNU ld）。两个静态库互相依赖时用 `-Wl,--start-group a.a b.a -Wl,--end-group` 让它们被反复扫描；想把库里所有成员都拉进来（如注册表）用 `-Wl,--whole-archive lib.a -Wl,--no-whole-archive`。

### 示例 4：前置声明与 pImpl，控制编译依赖

```cpp
// widget.h —— 只暴露接口，不 include <vector>/<string>（unique_ptr 需要 <memory>）
#pragma once
#include <memory>

class Impl;                       // 前置声明：只声明名字，不需要完整定义

class Widget {
public:
    Widget();
    ~Widget();                    // 必须显式声明并在 .cpp 定义：析构 unique_ptr<Impl> 需要完整类型
    Widget(Widget&&) noexcept;
    Widget& operator=(Widget&&) noexcept;
    Widget(const Widget&) = delete;
    Widget& operator=(const Widget&) = delete;

    void draw() const;
private:
    std::unique_ptr<Impl> impl_;
};
```

```cpp
// widget.cpp
#include "widget.h"
#include <string>
#include <vector>
#include <iostream>

class Impl {                      // 真正的实现细节只对 .cpp 可见
public:
    std::vector<std::string> layers;
};

Widget::Widget() : impl_(std::make_unique<Impl>()) {}
Widget::~Widget() = default;      // 此处 Impl 已完整，unique_ptr 才能删
Widget::Widget(Widget&&) noexcept = default;
Widget& Widget::operator=(Widget&&) noexcept = default;

void Widget::draw() const {
    for (const auto& layer : impl_->layers) std::cout << layer << '\n';
}
```

**收益**：改 `Impl` 的成员只重编 `widget.cpp`，所有 include `widget.h` 的源文件无需重编；头文件不再拖入 `<vector>/<string>` 的编译成本。代价是多一次堆分配、一次间接访问，以及忘记定义析构函数时会得到 `invalid application of 'sizeof' to incomplete type` 这类报错。

## 五、常见陷阱与最佳实践

| 陷阱 | 原因 | 正确做法 |
| --- | --- | --- |
| 头文件里定义普通函数/全局变量 | 被多个 TU include 后产生多份外部链接定义，链接报重复 | 头文件只放声明；需要定义时加 `inline`（函数/变量），或放进 `.cpp` |
| 漏写 include guard | 同一 TU 中头文件被两条路径重复展开，报重定义 | 统一 `#pragma once` 或 `#ifndef` 守卫；编码规范固定一种 |
| 模板或 `constexpr` 函数定义写在 `.cpp` | 模板在实例化点需要完整定义，其他 TU 看不到 | 定义放头文件；确需隐藏时显式实例化（`template class Foo<int>;`） |
| 用前置声明代替 include 后访问成员 | 前置声明不引入类定义，无法 `sizeof`、继承、访问成员 | 仅指针/引用/参数声明处可用前置声明，用到处 include |
| 头文件里 `using namespace std;` | 污染所有包含它的 TU，造成二义性 | 头文件用完全限定名或窄作用域 `using` |
| 链接顺序错误或漏链库 | GNU ld 只从左到右单遍扫描静态库 | 目标文件在前、库在后；循环依赖用 `--start-group` |
| 宏名与标准库/第三方冲突 | 宏无作用域，预处理阶段全局替换 | 宏名加项目前缀，优先 `constexpr`/`inline` 变量替代常量宏 |
| 只改头文件但增量构建没重编 | 手写 Makefile 未生成头文件依赖 | `g++ -MMD -MP` 生成 `.d` 并 include，或用 CMake 自动处理 |
| 跨 TU 依赖静态初始化顺序 | 不同 TU 的全局对象初始化顺序未规定 | 用函数内静态局部变量（Meyers Singleton）延迟初始化 |

## 六、与其他主题的关系

- **前置**：第 1 章——[命名空间、预处理指令、头文件](../../1.%20基础语法与程序设计/README.md)与「变量、数据类型、常量」两节给出了 `#define`、条件编译、存储期与链接性的语法基础。
- **前置**：第 1 章「函数」中的声明/定义、`inline`、ODR 是本节头文件分工的直接来源。
- **延伸**：[CMake、Makefile](../CMake、Makefile/README.md)——把本节的四阶段命令固化成可复现的构建脚本。
- **延伸**：[静态库与动态库](../静态库与动态库/README.md)——目标文件与符号表知识在库的两种形态上继续展开。
- **延伸**：[ABI、符号、链接错误排查](../ABI、符号、链接错误排查/README.md)——名字修饰、符号可见性与未定义符号的深度排查。
- **延伸**：第 10 章——[性能优化与底层知识](../../10.%20性能优化与底层知识/README.md)中的内联、LTO 与代码布局都建立在编译链接模型上。

## 七、自测与面试追问

1. 从 `.cpp` 到可执行文件要经过哪几个阶段？每个阶段做什么、产物是什么、对应哪类错误？
2. 什么是翻译单元？`#include` 在预处理阶段具体发生了什么？为什么它能影响编译时间？
3. 为什么头文件里定义普通函数会导致 `multiple definition`，而定义 `inline` 函数、类成员函数（类内）、模板却不会？
4. `undefined reference` 和「编译错误」有什么本质区别？列出三种产生 `undefined reference` 的常见原因。
5. 为什么 `g++ main.o -L. -lmath -o app` 能链接成功，而把 `-lmath` 放到 `main.o` 前面就失败？链接器的扫描过程是怎样的？
6. `extern int x;` 与 `int x;` 在链接层面分别意味着什么？为什么 C++17 可以用 `inline` 变量替代头文件里的 `static const`？
7. `#pragma once` 与 include guard 各自的优缺点？为什么它们不能防止跨 TU 的 ODR 违规？
8. 什么是前置声明？哪些场景可以代替 `#include`，哪些场景不行？pImpl 为什么必须显式定义析构函数？
