> 所属章节：[3. 内存管理与资源管理](../README.md)｜[返回知识库总目录](../../README.md)

# 栈、堆、静态存储区、内存布局

## 一、定位与解决的问题

每一个 C++ 对象都有两个基本属性：**住在哪里**（存储位置）和**活多久**（存储期）。同一个 `int` 写在函数体里、写在全局作用域、用 `new` 创建，语义完全不同：前者随函数返回自动消失，后者要等 `delete`，全局的那份则从 `main` 之前活到 `main` 之后。不理解这一点，就无法解释悬空指针、内存泄漏、对象切片、移动语义这些后续问题。

操作系统给进程的是一整块**虚拟地址空间**（virtual address space），C++ 实现把这块空间划分成若干区域：代码段、只读数据段、数据段、BSS、堆、内存映射区、栈。需要强调：**C++ 标准只规定存储期（storage duration），不规定这些区域的具体位置和名称**，分区是「实现 + 操作系统」层面的约定。但面试、调试器、性能分析都按这个模型说话，所以必须掌握。

本节要建立三个直觉：第一，变量地址落在哪个区，决定了它的生命周期和访问权限；第二，函数调用会在栈上压出一个**栈帧**（stack frame），局部变量、参数、返回地址都在里面；第三，栈空间有限而堆空间近似无限（受物理内存与地址空间限制），「栈溢出」和「内存不足」是两类不同的故障。

常见误区是把「栈快、堆慢」当成绝对结论。栈分配确实只是移动栈指针，快得多；但真正影响性能的往往是**分配次数**和**缓存局部性**。另外，栈帧大小在编译期基本确定（`alloca`、VLA 等扩展除外），这也解释了为什么标准 C++ 不允许用变量长度定义数组。

## 二、核心概念

| 概念 | 说明 | 关键要点 |
| --- | --- | --- |
| 代码段 `.text` | 存放编译后的机器指令 | 只读、可共享；函数地址、`&main` 落在这里 |
| 只读数据段 `.rodata` | 字符串字面量、`const` 全局（实现相关） | 写入触发段错误；相同字面量可能被合并 |
| 数据段 `.data` | 已初始化且非零的全局 / 静态（static）变量 | 程序启动时从可执行文件加载初值 |
| BSS `.bss` | 零初始化或未初始化的全局 / 静态变量 | 不占可执行文件体积，加载时清零；局部变量不在此 |
| 堆 heap / 自由存储区 | `new` / `malloc` 得到的动态内存 | 由程序员或智能指针管理；典型实现向高地址增长 |
| 栈 stack | 函数参数、局部变量、返回地址、临时对象 | 自动释放；典型实现向低地址增长；大小有限 |
| 栈帧 stack frame | 一次函数调用占用的栈区域 | 由 `rbp` / `rsp` 界定，含返回地址与保存的寄存器 |
| 调用约定 calling convention | 参数传递、返回值、寄存器保存规则 | x86-64 SysV 与 Windows x64 不同，跨模块混用会崩 |
| 存储期 storage duration | 自动 / 静态 / 线程 / 动态 | 决定对象何时构造、何时析构 |
| 静态局部变量 | 函数内 `static`，首次执行时初始化 | C++11 起初始化线程安全，是 Meyers 单例的基础 |
| 线程局部存储 `thread_local` | 每个线程独立实例 | 线程结束时析构；代价接近全局变量 |
| 栈溢出 stack overflow | 递归过深或栈上局部数组过大 | 不是内存不足，而是越过栈边界，通常直接崩溃 |

## 三、语法速查

```cpp
// 1. 观察各类变量所在区域（具体地址因平台而异，仅作区域对照）
int  g_init = 42;             // .data   已初始化全局
int  g_zero;                  // .bss    零初始化全局
const int g_ro = 7;           // 可能 .rodata
static int s_static = 1;      // .data   静态存储期
const char* s_lit = "hello";  // 字面量在 .rodata，指针变量本身在 .data

void f() {
    int local = 0;            // 栈：随函数返回销毁
    static int once = 0;      // .data：首次执行时初始化，程序结束时销毁
    thread_local int tls = 0; // TLS：每线程一份
    int* heap = new int(5);   // 堆（自由存储区）
    delete heap;
}

// 2. 四种存储期速记
// 自动存储期：局部变量、函数参数、临时对象    —— 离开作用域自动销毁
// 静态存储期：全局、命名空间作用域、static 局部 —— 程序结束销毁
// 线程存储期：thread_local                    —— 线程结束销毁
// 动态存储期：new / malloc                    —— 手动或由智能指针释放

// 3. 栈帧内容（x86-64 典型布局，地址从高到低）
// [ 调用者的栈帧 ]
// [ 实参（超出寄存器传递的部分）]
// [ 返回地址 ]                 <- call 指令压入
// [ 保存的 rbp ]               <- 被调函数序言压入
// [ 局部变量 / 临时对象 / 对齐填充 ]
// [ rsp 指向当前栈顶 ]

// 4. 查看 / 调整栈大小
// Linux:  ulimit -s 8192        （单位 KB，默认通常 8 MB）
// GCC:    -fstack-usage         （生成 .su 文件，查看每个函数栈帧大小）
// MSVC:   链接器 /F 16777216    （16 MB）

// 5. 限制对象寿命的常用手段
std::unique_ptr<int> up = std::make_unique<int>(1);  // 堆对象，离开作用域释放
static const std::string& cfg();                     // 静态局部：延迟初始化
```

## 四、代码示例

### 示例 1：各存储区地址对照

```cpp
#include <cstdint>
#include <iostream>

int g_data = 1;                 // .data
int g_bss;                      // .bss
const char* g_lit = "literal";  // 指针在 .data，字面量在 .rodata

void show(const char* name, const void* p) {
    std::cout << name << ": " << p << '\n';
}

int main() {
    int local = 0;
    static int s_local = 0;
    int* heap = new int(1);
    thread_local int tls = 0;

    show("g_data ", &g_data);
    show("g_bss  ", &g_bss);
    show("g_lit  ", g_lit);
    show("s_local", &s_local);
    show("tls    ", &tls);
    show("heap   ", heap);
    show("local  ", &local);
    show("main   ", reinterpret_cast<const void*>(&main));
    delete heap;
}
```

**观察结论**：不同对象的地址先后顺序**标准未规定**，但常见平台上代码段最低、栈最高。这段代码的价值不是背地址，而是确认「字面量不在栈上」「静态变量与局部变量不在同一区域」「堆对象地址与栈相距很远」。

### 示例 2：三种生命周期

```cpp
#include <string>

const std::string& bad() {
    std::string s = "local";
    return s;                   // 未定义行为：函数返回后栈帧已销毁
}

const std::string& goodStatic() {
    static const std::string s = "static";  // 程序结束才销毁
    return s;
}

std::string goodValue() {
    std::string s = "value";
    return s;                   // 合法：返回值，且 RVO 会消除这次拷贝
}
```

**判断规则**：需要把对象「带出函数」时，返回值（首选）、返回静态对象引用、返回堆对象的所有权（`unique_ptr`）；绝不返回局部变量的引用或指针。

### 示例 3：栈溢出不是内存不足

```cpp
#include <iostream>

int depth = 0;

void recurse() {
    volatile char buffer[4096];  // 每层约消耗 4 KB 栈
    buffer[0] = 0;
    ++depth;
    if (depth % 1000 == 0) std::cout << depth << '\n';
    recurse();
    buffer[1] = buffer[0];       // 递归返回后仍使用，阻止尾调用优化
}

int main() {
    recurse();                   // Linux 默认 8 MB，约两千层即崩溃
}
```

**要点**：栈溢出的直接表现是段错误 / `stack overflow` 异常，而不是 `std::bad_alloc`。排查思路：递归深度、每帧局部数组大小、是否按值传递大对象。解决办法：改为迭代、减小栈帧、或把大缓冲区放到堆上。

### 示例 4：静态初始化顺序问题与函数内静态修复

```cpp
#include <iostream>
#include <string>

// 假想的跨翻译单元场景：
//   a.cpp: std::string config = loadConfig();   // 动态初始化
//   b.cpp: Logger logger;                       // 构造中读取 config
// 链接顺序决定初始化顺序，b.cpp 可能读到尚未构造的 config，
// 这就是「静态初始化顺序问题」（static initialization order fiasco）。

// 修复：用函数内静态变量把初始化推迟到首次使用（C++11 起线程安全）
const std::string& config() {
    static const std::string value = "production";
    return value;
}

struct Logger {
    Logger() { std::cout << "config = " << config() << '\n'; }
};

Logger logger;   // 安全：无论何时构造，config() 都会先完成初始化

int main() {
    // C++20 还可以用 constinit 强制要求常量初始化，编译期完成：
    // constinit int g = 42;
}
```

## 五、常见陷阱与最佳实践

| 陷阱 | 原因 | 正确做法 |
| --- | --- | --- |
| 返回局部变量的地址或引用 | 函数返回后栈帧销毁，指针 / 引用悬空 | 返回值；或返回静态 / 成员对象；或转移堆对象所有权 |
| 在栈上定义巨大的局部数组 | 栈通常只有 1～8 MB，直接溢出 | 改用 `std::vector` / `std::unique_ptr<T[]>` 放堆上 |
| 递归没有终止条件或深度过大 | 每层栈帧累积，越过栈边界 | 改迭代、显式栈，或限制递归深度 |
| 跨翻译单元全局对象互相依赖 | 动态初始化顺序未规定 | 函数内静态变量、`constinit`（C++20）、延迟初始化 |
| 全局对象析构顺序依赖 | 析构顺序与构造相反，跨 TU 未定义 | 全局对象析构时不要访问其他全局对象 |
| 以为堆内存会被清零 | `new T` / `malloc` 不初始化 | 用 `new T{}` 值初始化，或显式赋值 |
| 认为栈一定比堆快 | 真正差异在分配开销与缓存局部性 | 减少分配次数；热路径用对象池 / 栈上小对象 |
| 递归函数按值传递大对象 | 每层栈帧都复制一份 | 传 `const T&`，需要转移时传 `T&&` |
| 把 `static` 当作「多线程共享的全局变量」 | 静态变量本身没有同步语义 | 共享数据加锁或使用 `std::atomic`；线程私有数据用 `thread_local` |

## 六、与其他主题的关系

- **前置**：[变量、数据类型、常量、作用域、生命周期](../../1.%20基础语法与程序设计/变量、数据类型、常量、作用域、生命周期/README.md)——作用域决定可见性，存储期决定生死，两者不可混淆。
- **前置**：[数组、字符串、结构体、枚举、联合体](../../1.%20基础语法与程序设计/数组、字符串、结构体、枚举、联合体/README.md)——数组在栈上、字符串字面量在 `.rodata`，是本节最常举的例子。
- **延伸**：[new delete、malloc free 的区别](../new%20delete、malloc%20free%20的区别/README.md)——堆上的内存如何申请与归还。
- **延伸**：[内存对齐、对象模型基础](../内存对齐、对象模型基础/README.md)——对象在内存中具体怎么排布。
- **延伸**：[内存泄漏、悬空指针、循环引用](../内存泄漏、悬空指针、循环引用/README.md)——分区与生命周期理解错误带来的三类经典故障。
- **延伸**：[智能指针：unique_ptr、shared_ptr、weak_ptr](../智能指针：unique_ptr、shared_ptr、weak_ptr/README.md)——把堆对象的生命周期交给所有权语义。
- **延伸**：[RAII 思想](../../2.%20面向对象编程/RAII%20思想/README.md)——用对象生命周期管理一切资源。

## 七、自测与面试追问

1. 一个 C++ 进程的虚拟地址空间通常分成哪几段？`.data` 和 `.bss` 的区别是什么？
2. 为什么未初始化的全局变量是 0，而 `new int` 得到的是不确定值？分别对应哪一段？
3. 函数调用时栈帧里存放了什么？x86-64 下前几个整型参数通过什么传递？
4. 返回局部变量的引用为什么是未定义行为？返回局部变量的值为什么安全？
5. 栈溢出和堆内存耗尽的错误表现、检测方式、解决手段有什么不同？
6. 什么是静态初始化顺序问题？函数内静态变量为什么能修复它？C++11 的线程安全保证从何而来？
7. `thread_local` 的生命周期与析构时机是怎样的？它适合解决什么问题？
8. 如果一个对象的地址在栈上，能否把它保存到全局容器里长期使用？会出什么问题？
