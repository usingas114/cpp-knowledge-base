> 所属章节：[3. 内存管理与资源管理](../README.md)｜[返回知识库总目录](../../README.md)

# 内存对齐、对象模型基础

## 一、定位与解决的问题

`sizeof(std::string)` 为什么不是 32？一个只有 `char` 和 `int` 成员的结构体为什么占 8 字节而不是 5？为什么 `std::vector` 的 `data()` 返回的地址总是 8 或 16 的倍数？这些问题都指向同一个底层机制：**内存对齐**（memory alignment）与**对象模型**（object model）。

对齐是硬件与编译器的契约。CPU 访问自然对齐的地址通常一条指令完成；访问未对齐地址可能被拆成多次访问，在部分架构（ARM、RISC-V）上甚至直接触发异常。因此编译器会在结构体成员之间插入**填充字节**（padding），并保证 `new`、`malloc`、栈分配的地址满足类型要求。理解对齐规则，才能算准结构体大小、设计缓存友好的数据布局、正确使用 SIMD 与原子操作。

对象模型回答另一个问题：**一个对象在内存里究竟由什么组成**。对非多态类型，它是成员（可能带填充）的排列；对多态类型，实现通常在最前面放一个**虚表指针**（vptr），指向该类型的**虚函数表**（vtable），虚调用通过它完成动态绑定。此外，`this` 指针在多重继承下可能需要调整，空基类可能被优化掉，虚继承会引入额外的偏移表——这些都是「对象布局」的一部分。

需要强调：C++ 标准只规定了尺寸、对齐、布局的**部分**规则，vptr 的位置、vtable 的内容、空基类优化是否发生，都属于 ABI（应用二进制接口）层面的实现细节，常见实现为 Itanium C++ ABI（GCC / Clang）与 MSVC ABI。因此本节代码的结论以「典型 x86-64 实现」为准，写代码时应使用 `sizeof`、`alignof`、`offsetof` 而不是硬编码数字。

## 二、核心概念

| 概念 | 说明 | 关键要点 |
| --- | --- | --- |
| 对齐 alignment | 对象地址必须是某个值的整数倍 | 自然对齐 = `alignof(T)`；`char` 为 1，`int` 通常 4，`double` 通常 8 |
| `alignof` | 查询类型 / 变量的对齐要求 | C++11 起可用；不要求表达式求值 |
| `alignas` | 指定类型或变量的对齐值 | 只能加强不能削弱自然对齐；常用于 SIMD、缓存行 |
| 填充 padding | 为满足对齐而插入的无名字节 | 结构体末尾也可能有尾部填充，使总大小为对齐的整数倍 |
| 结构体布局规则 | 成员按声明顺序排列，偏移满足自身对齐 | 编译器可重排访问权限不同的成员（C++11 起），标准布局下顺序稳定 |
| 标准布局 standard-layout | 成员访问权限一致、无虚函数、无虚基类等 | `offsetof` 只对标准布局类型有定义；可安全与 C 结构互操作 |
| 平凡可拷贝 trivially copyable | 拷贝等价于按字节复制 | 可 `memcpy`；`std::is_trivially_copyable` 可检测 |
| vptr | 指向虚函数表的隐藏指针 | 多态对象通常置于起始处（实现相关），占一个指针大小 |
| vtable | 每类型一张的虚函数地址表 | 含虚函数槽位；常带 offset-to-top 与 `type_info`（RTTI）指针 |
| 对象模型 object model | 对象在内存中的组成与语义 | 成员 + 填充 + 隐藏指针（vptr / 虚基偏移） |
| 空类大小 | 不含任何成员的类型 | `sizeof` 至少为 1，保证不同对象地址不同 |
| EBO 空基类优化 | 空基类作为基类时不额外占空间 | 标准允许不强制；C++20 可用 `[[no_unique_address]]` 对成员做类似优化 |
| 多重继承指针调整 | 基类子对象在派生对象中有偏移 | 基类指针与派生指针的值可能不同，`this` 需要调整 |
| 缓存行 cache line | CPU 与内存交换数据的最小单位 | 通常 64 字节；跨线程写同一缓存行会「伪共享」 |
| 对齐分配 | 分配满足超额对齐要求的内存 | C++17 提供 `align_val_t` 版 `operator new` / `aligned_alloc` |

## 三、语法速查

```cpp
// 1. 查询与指定对齐（C++11）
static_assert(alignof(int) == 4);
struct alignas(16) Vec4 { float x, y, z, w; };   // 16 字节对齐
alignas(32) unsigned char buffer[32];            // 变量也可指定

// 2. 结构体大小计算（典型 x86-64）
// 规则一：每个成员的偏移是其对齐的整数倍
// 规则二：结构体对齐 = 成员最大对齐
// 规则三：结构体大小 = 对齐的整数倍（尾部填充）
struct A { char c; int i; };   // c@0, padding@1-3, i@4，sizeof = 8

// 3. 成员偏移（要求标准布局）
#include <cstddef>
// offsetof(A, i) == 4

// 4. 类型特征判断
// std::is_standard_layout_v<T>
// std::is_trivially_copyable_v<T>
// std::has_virtual_destructor_v<T>

// 5. 缓存行常量（C++17，可选实现，值通常 64）
// std::hardware_destructive_interference_size
// std::hardware_constructive_interference_size

// 6. 超额对齐分配
// void* p = ::operator new(n, std::align_val_t(64));
// ::operator delete(p, std::align_val_t(64));
```

## 四、代码示例

### 示例 1：结构体填充与成员重排

```cpp
#include <cstddef>
#include <iostream>

struct A { char c; int i; char d; };   // c@0, pad, i@4, d@8, 尾部填充到 12
struct B { char c; char d; int i; };   // c@0, d@1, pad, i@4，sizeof = 8
struct C { char c; double d; };        // c@0, pad, d@8，sizeof = 16
struct D { char c; };                  // sizeof = 1

int main() {
    std::cout << sizeof(A) << ' ' << sizeof(B) << ' '
              << sizeof(C) << ' ' << sizeof(D) << '\n';   // 12 8 16 1
    std::cout << offsetof(A, c) << ' ' << offsetof(A, i) << ' '
              << offsetof(A, d) << '\n';                  // 0 4 8
}
```

**结论**：把「大对齐」成员排在前面、小成员集中放在后面，通常能减少填充。示例中同样的成员 `B` 比 `A` 小 4 字节；海量对象场景（如粒子、图元）值得按 `sizeof` 重排成员。

### 示例 2：alignas 与缓存行

```cpp
#include <cstddef>
#include <cstdint>
#include <iostream>

struct alignas(16) Vec4 { float x, y, z, w; };   // 16 字节对齐，便于 SIMD 加载
struct Plain { float x, y, z, w; };

struct PaddedCounters {          // 避免两个线程写同一缓存行（伪共享）
    alignas(64) std::int64_t a = 0;
    alignas(64) std::int64_t b = 0;
};

int main() {
    std::cout << alignof(Vec4) << ' ' << sizeof(Vec4) << '\n';    // 16 16
    std::cout << alignof(Plain) << ' ' << sizeof(Plain) << '\n';  // 4 16
    std::cout << sizeof(PaddedCounters) << '\n';                  // 128

    alignas(64) std::byte buffer[64];
    std::cout << reinterpret_cast<std::uintptr_t>(buffer) % 64 << '\n';  // 0
}
```

**要点**：`alignas` 不能把对齐改得比自然对齐更小，`alignas(1) int` 是编译错误。缓存行对齐常用于避免**伪共享**（false sharing）——两个线程各写一个计数器，若落在同一缓存行，会互相使缓存行失效，性能急剧下降。

### 示例 3：vptr 与 vtable 布局观察

```cpp
#include <cstring>
#include <iostream>

struct Base {
    int a = 1;
    virtual void f() { std::cout << "Base::f\n"; }
    virtual void g() { std::cout << "Base::g\n"; }
    virtual ~Base() = default;
};

struct Derived : Base {
    int b = 2;
    void f() override { std::cout << "Derived::f\n"; }
};

// 读取对象起始处的 vptr：实现相关，仅用于观察，不要用于生产代码
void** vptr_of(Base& obj) {
    void* vptr = nullptr;
    std::memcpy(&vptr, &obj, sizeof vptr);
    return static_cast<void**>(vptr);
}

int main() {
    std::cout << sizeof(Base) << '\n';      // 通常 16：vptr 8 + int 4 + padding 4
    std::cout << sizeof(Derived) << '\n';   // 通常 24：再 + int b + padding

    Base b;
    Derived d;
    void** vb = vptr_of(b);
    void** vd = vptr_of(d);
    std::cout << "f 槽位不同: " << (vb[0] != vd[0]) << '\n';  // 1，被覆盖
    std::cout << "g 槽位相同: " << (vb[1] == vd[1]) << '\n';  // 1，未覆盖
}
```

**说明**：Itanium ABI 中 vtable 通常以 offset-to-top、`type_info` 指针开头，其后按声明顺序排虚函数；虚析构会占两个槽位。MSVC 布局不同。这个示例只用于建立直觉：**多态对象比同成员的普通对象多一个指针，虚调用是一次间接跳转**。

### 示例 4：空类大小、EBO 与 [[no_unique_address]]

```cpp
#include <iostream>

struct Empty {};
struct HasInt { int x; };

struct EBO : Empty { int x; };            // 空基类优化：Empty 不额外占空间
struct NoEBO { Empty e; int x; };         // 成员必须占 1 字节并对齐，sizeof = 8

struct NoUnique {
    [[no_unique_address]] Empty e;        // C++20：允许 e 与 x 共享地址
    int x;
};

int main() {
    std::cout << sizeof(Empty) << '\n';     // 1
    std::cout << sizeof(EBO) << '\n';       // 4（常见实现）
    std::cout << sizeof(NoEBO) << '\n';     // 8
    std::cout << sizeof(NoUnique) << '\n';  // 4（C++20）
}
```

**要点**：空类大小为 1 是语言要求（保证 `new Empty` 返回不同地址、数组元素可区分）。EBO 让「空标签基类 + 成员」不付出空间代价，是标准库迭代器标签、分配器、`std::unique_ptr` 删除器的常用技巧。

## 五、常见陷阱与最佳实践

| 陷阱 | 原因 | 正确做法 |
| --- | --- | --- |
| 认为 `sizeof(T)` 等于成员大小之和 | 成员之间存在填充，尾部也可能补齐 | 用 `sizeof` 实测；按对齐从大到小排列成员 |
| 把结构体 `memcpy` 到文件 / 网络 | 填充字节内容不确定，跨编译器布局不同 | 定义显式序列化格式，逐字段读写 |
| 对非平凡类型使用 `memcpy` | `std::string` 等有内部指针，浅拷贝导致双重释放 | 用拷贝构造 / 赋值；确认 `is_trivially_copyable` 才用 `memcpy` |
| 对非标准布局类型使用 `offsetof` | 标准未定义，编译器可能给警告或错误结果 | 只在标准布局类型上使用，或用 `&T::member` 配合对象 |
| 假设 vptr 一定在对象起始处 | 不同 ABI 布局不同 | 不依赖 vptr 布局；用虚函数而非手工偏移 |
| 用 `void*` 保存多态对象指针 | 丢失静态类型，无法做 `this` 调整 | 用基类指针或 `std::variant` / `std::any` |
| 忽视伪共享 | 两个变量共享缓存行，跨线程写互相拖慢 | 热点计数器按缓存行对齐或填充 |
| 超额对齐类型的分配方式不匹配 | 普通 `malloc` / 自定义分配器未满足对齐 | C++17 对齐 new，或 `aligned_alloc` / `posix_memalign` |
| 用 `#pragma pack` 强行紧凑布局 | 破坏自然对齐，可能降低性能甚至触发异常 | 仅在协议结构上使用，并确认目标平台支持非对齐访问 |

## 六、与其他主题的关系

- **前置**：[变量、数据类型、常量、作用域、生命周期](../../1.%20基础语法与程序设计/变量、数据类型、常量、作用域、生命周期/README.md)——不同基础类型的大小与对齐是布局规则的输入。
- **前置**：[数组、字符串、结构体、枚举、联合体](../../1.%20基础语法与程序设计/数组、字符串、结构体、枚举、联合体/README.md)——结构体成员排列与 `sizeof` 语义。
- **延伸**：[new delete、malloc free 的区别](../new%20delete、malloc%20free%20的区别/README.md)——分配函数必须满足对齐要求，C++17 对齐 new 解决超额对齐。
- **延伸**：[虚函数、纯虚函数、抽象类、虚析构](../../2.%20面向对象编程/虚函数、纯虚函数、抽象类、虚析构/README.md)——vptr / vtable 是实现动态绑定的机制。
- **延伸**：[智能指针：unique_ptr、shared_ptr、weak_ptr](../智能指针：unique_ptr、shared_ptr、weak_ptr/README.md)——`unique_ptr` 的大小依赖空删除器与 EBO。
- **延伸**：[第 4 章 标准库与 STL](../../4.%20标准库与%20STL/README.md)——容器内存布局、迭代器标签、缓存友好性。

## 七、自测与面试追问

1. 说出结构体大小的三条计算规则，并解释 `struct { char c; int i; char d; }` 为什么是 12。
2. `alignof` 和 `sizeof` 分别测什么？`alignas` 能否把 `int` 的对齐改成 1？
3. 空类为什么大小是 1？空基类优化解决了什么问题？C++20 的 `[[no_unique_address]]` 与它有何异同？
4. 多态对象的内存布局通常是什么样的？虚调用在汇编层面怎样完成？
5. 为什么多重继承下 `A*` 和 `B*` 指向同一对象却可能有不同的地址值？转换时发生了什么？
6. `offsetof` 对哪些类型有定义？为什么对含虚函数的类型使用它不安全？
7. 什么是伪共享？如何用对齐解决？它和「缓存行」是什么关系？
8. 一个 `alignas(64)` 的类型用 `malloc` 分配会有什么问题？C++17 如何保证超额对齐？
