> 所属章节：[3. 内存管理与资源管理](../README.md)｜[返回知识库总目录](../../README.md)

# new delete、malloc free 的区别

## 一、定位与解决的问题

`new` / `delete` 是 C++ 的**运算符**（确切说是 new 表达式、delete 表达式），`malloc` / `free` 是 C 标准库函数。二者最本质的区别一句话就能说完：**`new` 做两件事——分配内存 + 调用构造函数；`delete` 做两件事——调用析构函数 + 释放内存；而 `malloc` / `free` 只负责原始字节的分配与归还。**

这个区别决定了一系列工程后果：用 `malloc` 分配一个 `std::string`，你得到一块「看起来像 string」的字节，但它的内部指针没有初始化，任何使用都是未定义行为；用 `free` 释放 `new` 出来的对象，析构函数不会执行，析构函数里关闭的文件、释放的锁、减掉的引用计数全部丢失。语言层面这属于未定义行为，工程层面就是灾难。

除了构造 / 析构，二者在**类型安全、失败行为、大小计算、数组处理、对齐保证、可重载性、跨模块释放**上也完全不同。理解这些差异，才能读懂老代码里的 `malloc`、写出正确的内存池与自定义分配器，并在崩溃现场判断「是泄漏、是双重释放、还是分配器不匹配」。

现代 C++ 的工程建议是：**业务代码几乎不应出现裸 `new` / `delete`**，用 `std::make_unique`、`std::make_shared`、容器和 `std::string` 代替；只有实现底层设施（内存池、自定义容器、与 C 库交互）时才直接面对分配函数。但「不用」的前提是「懂」，否则连 `unique_ptr` 的自定义删除器为什么必要都说不清。

## 二、核心概念

| 概念 | 说明 | 关键要点 |
| --- | --- | --- |
| new 表达式 | `new T(args)`：分配内存并构造对象 | 失败默认抛 `std::bad_alloc`；返回类型正确的 `T*` |
| delete 表达式 | `delete p`：析构对象并释放内存 | 只能用于 `new` 得到的指针；重复 delete 是未定义行为 |
| `operator new` | 仅分配原始内存的分配函数，返回 `void*` | 可全局或类内重载；需满足对齐要求；默认由 `malloc` 类机制实现 |
| `operator delete` | 仅释放原始内存的释放函数 | 与 `operator new` 成对匹配，不调用析构 |
| placement new | `new (ptr) T(...)`，在给定地址构造 | 不分配内存；必须显式调用析构函数 |
| `new[]` / `delete[]` | 数组的分配与释放 | 可能存「cookie」记录元素个数；必须配对使用 |
| `malloc` / `free` | C 堆分配 / 释放，单位是字节 | 不构造、不析构；失败返回 `NULL`；`free(NULL)` 安全 |
| 失败行为 | new 抛异常 / `nothrow` 返回空；malloc 返回 `NULL` | 异常便于 RAII；`nothrow` 只处理分配失败，不处理构造异常 |
| 类型安全 | new 返回 `T*`；malloc 返回 `void*` | malloc 需要 `static_cast`，类型错误编译器不报错 |
| 大小计算 | new 由编译器按 `sizeof(T)` 计算 | malloc 需要手写字节数，数组要乘元素个数 |
| 对齐保证 | new 满足 `alignof(T)`，C++17 支持超额对齐 | malloc 满足 `max_align_t` 基本对齐 |
| 可重载性 | 类内重载决定该类所有实例的分配策略 | 内存池、统计、调试分配器的实现入口 |
| 数组 cookie | `new[]` 可能在对象前额外存元素个数 | `delete` 与 `delete[]` 混用时析构次数错误 |
| 自由存储区 | 标准对 new 分配区域的抽象称呼 | 标准不保证它就是 `malloc` 的堆 |

## 三、语法速查

```cpp
// 1. new / delete 的完整分工
T* p = new T(args);   // operator new(sizeof(T)) -> 构造 T -> 返回 T*
delete p;             // 析构 T -> operator delete(p)

T* a = new T[n];      // 分配 + 默认构造 n 个对象（可能存 cookie）
delete[] a;           // 逆序析构 n 个对象 + 释放整块内存

// 2. 失败行为
new T;                    // 失败抛 std::bad_alloc（需 <new> 的异常类型）
new (std::nothrow) T;     // 失败返回 nullptr，不抛异常
std::malloc(sizeof(T));   // 失败返回 NULL

// 3. placement new：只构造、不分配
void* buf = std::malloc(sizeof(T));
if (!buf) return;
T* q = new (buf) T(args);   // 在 buf 上构造
q->~T();                    // 必须显式析构
std::free(buf);

// 4. 类内重载 operator new / delete
struct X {
    static void* operator new(std::size_t n);          // 仅分配
    static void  operator delete(void* p) noexcept;    // 仅释放
    static void* operator new[](std::size_t n);
    static void  operator delete[](void* p) noexcept;
};

// 5. 全局重载（影响所有 new，慎用）
// void* operator new(std::size_t n);
// void  operator delete(void* p) noexcept;

// 6. C++17 超额对齐分配
struct alignas(64) Line { char data[64]; };
Line* l = new Line;                                  // 自动使用对齐版 operator new
void* raw = ::operator new(sizeof(Line), std::align_val_t(64));
::operator delete(raw, std::align_val_t(64));
```

## 四、代码示例

### 示例 1：new 与 malloc 的构造 / 析构差异

```cpp
#include <cstdlib>
#include <iostream>
#include <new>

struct Tracked {
    explicit Tracked(int v = 0) : value(v) {
        std::cout << "构造 " << value << '\n';
    }
    ~Tracked() { std::cout << "析构 " << value << '\n'; }
    int value;
};

int main() {
    // 1) new：分配 + 构造；delete：析构 + 释放
    Tracked* a = new Tracked(1);
    delete a;

    // 2) malloc：只有原始内存，没有对象；free：只还内存
    void* raw = std::malloc(sizeof(Tracked));
    if (!raw) return 1;
    // Tracked* b = static_cast<Tracked*>(raw);  // 危险：对象从未构造
    std::free(raw);                              // 不会打印析构

    // 3) new[]：逐个构造；delete[] 逐个析构
    Tracked* arr = new Tracked[3];
    delete[] arr;
}
```

**输出顺序**：`构造 1` → `析构 1` → `构造 0` ×3 → `析构 0` ×3。`malloc` 分支完全没有构造 / 析构输出——这就是最直观的区别。

### 示例 2：类内重载 operator new 做统计

```cpp
#include <cstdlib>
#include <iostream>
#include <new>

struct Counted {
    static std::size_t allocations;
    static std::size_t frees;

    static void* operator new(std::size_t size) {
        ++allocations;
        if (void* p = std::malloc(size)) return p;
        throw std::bad_alloc();
    }

    static void operator delete(void* p) noexcept {
        if (p) ++frees;
        std::free(p);
    }

    int payload[16]{};
};

std::size_t Counted::allocations = 0;
std::size_t Counted::frees = 0;

int main() {
    Counted* p = new Counted();
    delete p;
    Counted* q = new Counted();
    delete q;
    std::cout << Counted::allocations << ' ' << Counted::frees << '\n';  // 2 2
}
```

**要点**：类内重载只影响 `Counted`，不影响其他类型；分配函数返回 `void*`，释放函数不调用析构。若还要支持 `new Counted[n]`，必须同时提供 `operator new[]` / `operator delete[]`。

### 示例 3：placement new 在已有内存上构造对象

```cpp
#include <iostream>
#include <new>

struct Widget {
    Widget()  { std::cout << "构造\n"; }
    ~Widget() { std::cout << "析构\n"; }
    int value = 1;
};

int main() {
    alignas(Widget) unsigned char buffer[sizeof(Widget)];

    Widget* w = new (buffer) Widget();   // 只构造，不分配
    std::cout << w->value << '\n';
    w->~Widget();                        // 必须显式析构

    // delete w;   // 错误：buffer 不属于 new 分配，行为未定义
}
```

**典型用途**：`std::vector` 的未初始化缓冲区、对象池、`std::optional` 的存储、共享内存中构造对象。placement new 是标准库实现的基础设施，业务代码很少直接用。

## 五、常见陷阱与最佳实践

| 陷阱 | 原因 | 正确做法 |
| --- | --- | --- |
| `delete` 与 `delete[]` 混用 | 数组 cookie 导致析构次数与内存起点错误 | 严格配对；数组优先用 `std::vector` / `unique_ptr<T[]>` |
| `free` 一个 `new` 出来的对象 | 析构函数未执行，资源泄漏且堆元数据可能损坏 | 谁分配谁释放；C++ 对象用 `delete`，C 内存用 `free` |
| 对 `malloc` 的内存直接当对象用 | 对象从未构造，成员未初始化 | 用 new；或 placement new + 显式析构 |
| 混淆 `new T` 与 `new T()` | 前者默认初始化（标量成员未初始化），后者值初始化 | 需要零初始化时写 `new T{}` 或 `new T()` |
| 忽略 `new` 失败 | 默认抛 `bad_alloc`，未捕获则程序终止 | 用 RAII 让异常安全；嵌入式 / 禁止异常场景用 `nothrow` 并判空 |
| placement new 后忘记显式析构 | 析构函数不会自动调用 | `p->~T()`；异常路径同样要保证析构 |
| 重载了 `operator new` 却没配对的 `delete` | 分配与释放策略不一致 | 类内 new/delete/new[]/delete[] 成套提供 |
| 跨 DLL / 跨 CRT 分配与释放 | 不同模块可能使用不同堆或不同 CRT | 在同一模块内释放，或导出释放函数，或自定义删除器 |
| `delete` 后继续使用或重复 `delete` | 指针悬空 | `delete` 后置 `nullptr`；优先用智能指针 |
| 用 `malloc` 分配含构造函数的类型 | 成员（如 `std::string`）未构造 | 永远用 `new` / 容器 / 智能指针管理 C++ 对象 |

## 六、与其他主题的关系

- **前置**：[栈、堆、静态存储区、内存布局](../栈、堆、静态存储区、内存布局/README.md)——new / malloc 得到的内存位于堆（自由存储区）。
- **前置**：[构造函数、析构函数、拷贝构造、赋值运算符](../../2.%20面向对象编程/构造函数、析构函数、拷贝构造、赋值运算符/README.md)——new 的价值在于自动调用构造与析构。
- **延伸**：[内存对齐、对象模型基础](../内存对齐、对象模型基础/README.md)——分配函数必须满足对齐要求，C++17 的对齐 new 由此而来。
- **延伸**：[内存泄漏、悬空指针、循环引用](../内存泄漏、悬空指针、循环引用/README.md)——分配 / 释放不配对是泄漏与悬空的根源。
- **延伸**：[智能指针：unique_ptr、shared_ptr、weak_ptr](../智能指针：unique_ptr、shared_ptr、weak_ptr/README.md)——自定义删除器正是「分配方式与释放方式必须匹配」的抽象。
- **延伸**：[RAII 思想](../../2.%20面向对象编程/RAII%20思想/README.md)——把「配对」变成类型系统的强制约束。

## 七、自测与面试追问

1. 从一条 `new T(args)` 语句展开，编译器生成的操作按顺序是什么？`delete p` 呢？
2. 为什么 `malloc` / `free` 在 C++ 里不能用于管理有构造函数的对象？什么情况下仍必须用它们？
3. `new` 失败和 `malloc` 失败的表现有何不同？`nothrow` 版本解决了什么问题、没解决什么问题？
4. placement new 之后的对象由谁销毁？为什么不调用析构直接 `free` 缓冲区是未定义行为？
5. `new[]` 的 cookie 是什么？为什么 `new[]` / `delete[]` 不匹配是未定义行为？
6. 类内重载 `operator new` 后，`new X` 和 `new X[10]` 分别调用哪个函数？需要提供哪些配对函数？
7. 为什么「在 A 模块分配、在 B 模块释放」可能崩溃？有哪几种工程解决方案？
8. C++17 的对齐 new 解决什么问题？`alignas(64)` 的类型走普通 `operator new` 会发生什么？
