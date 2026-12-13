> 所属章节：[10. 性能优化与底层知识](../README.md)｜[返回知识库总目录](../../README.md)

# 对象模型、虚函数表

## 一、定位与解决的问题

对象模型回答的是「一个对象在内存里到底长什么样」：非静态数据成员按声明顺序与对齐要求排列，虚函数通过 **vptr（虚表指针）+ vtable（虚函数表）** 实现动态派发。理解这套布局，才能解释 `sizeof` 为什么比成员之和更大、多态对象为什么不能随便 `memcpy`、一次虚调用到底贵在哪里，以及为什么某些「加个虚函数」的改动会拖慢热路径。

标准对布局只做有限保证，具体细节由 ABI 决定（Itanium ABI 用于 GCC/Clang，MSVC 有自己的方案）。但两家的共同点是：**每个需要动态派发的类有一张 vtable**，其中按顺序存放虚函数地址与 RTTI 信息；**每个含虚函数的多态对象内部有一个不可见的 vptr**，指向所属类的 vtable。单继承通常只有一个 vptr，多继承时每个带虚函数的基类都会贡献一个 vptr 子对象，从一种基类指针转换到另一种或派生类指针需要做地址偏移调整（this 指针调整）。

虚调用的开销来源有三层：读 vptr、读 vtable 槽位、间接跳转（indirect jump）。前两者通常在 cache 里，真正昂贵的是**间接跳转让编译器无法内联**，进而阻断常量传播与向量化；分支预测器对多目标间接跳转也容易失手。RTTI 与 `dynamic_cast` 是同一套机制的应用：`dynamic_cast` 要沿类型信息做运行时检查，交叉转换与失败路径更贵。此外，构造与析构期间 vptr 会被设置/还原为当前正在构造或析构的类，因此此时调用虚函数**不会派发到派生类**——这是多态对象生命周期中必须知道的规则。

## 二、核心概念

| 概念 | 说明 | 关键要点 |
| --- | --- | --- |
| 对象布局 | 非静态成员按声明顺序排列，中间/尾部插入对齐填充 | 虚函数本身不占数据成员空间，但引入 vptr |
| vptr | 指向本类 vtable 的隐藏指针，通常放在对象起始处（ABI 相关） | 64 位平台通常占 8 字节，使对象变大 |
| vtable | 每个多态类一张静态表，存放虚函数地址与 RTTI 指针 | 同类对象共享；vtable 本身通常不是完整对象 |
| 单继承 | 基类子对象位于派生对象起始处，通常一个 vptr | 基类指针与派生类指针可直接互相转换、地址相同 |
| 多继承 | 每个带虚函数的基类各有一个 vptr 子对象 | 基类指针之间转换需偏移调整，可能产生 thunk |
| 虚调用开销 | 读 vptr → 读 vtable 槽 → 间接跳转 | 不能内联、可能分支预测失败、阻碍向量化 |
| RTTI / `dynamic_cast` | 依赖 vtable 中的 `type_info` 做运行时类型检查 | 失败返回 `nullptr`（指针）或抛 `std::bad_cast`（引用） |
| 纯虚函数 | 只有声明，派生类必须实现 | vtable 槽位通常指向库的 `__cxa_pure_virtual` 陷阱函数 |
| 虚析构 | 通过基类指针 `delete` 时需动态找到正确析构函数 | 多态基类的析构函数必须 `virtual`，否则 UB |
| EBO（空基类优化） | 空基类子对象可优化为 0 字节 | 同类型两个空基类不能都优化；C++20 用 `[[no_unique_address]]` |
| 标准布局 / 平凡类型 | standard-layout 保证成员顺序；trivially copyable 可 `memcpy` | 含虚函数的类不是标准布局/平凡类型 |
| 构造/析构中的虚调用 | vptr 在构造/析构期间指向当前类，不派发到派生类 | 多态对象不能依赖构造期间的虚调用 |

## 三、语法速查

```cpp
#include <cstddef>
#include <type_traits>

// 1. sizeof 包含 vptr 与填充
struct Empty {};
struct WithVptr { virtual ~WithVptr() = default; };
// sizeof(Empty)==1；sizeof(WithVptr)==8（64 位，一个 vptr）

// 2. 成员布局：offsetof 观察标准布局类型的偏移
struct S { char c; int i; double d; };   // 偏移 0、4、8；sizeof=16
static_assert(offsetof(S, i) == 4);

// 3. 多继承：两个带虚函数的基类 → 两个 vptr 子对象
struct A { virtual ~A() = default; int a; };
struct B { virtual ~B() = default; int b; };
struct C : A, B { int c; };              // sizeof(C) 通常 32（两个 vptr + 填充）

// 4. 空基类优化（EBO）
struct E {};
struct H : E { int x; };                 // sizeof(H)==4，空基类不占空间
struct H2 { [[no_unique_address]] E e; int x; };  // C++20 对成员做类似优化

// 5. 多态基类的虚析构：delete 基类指针时才能析构完整对象
struct Base { virtual ~Base() = default; };
struct Derived : Base { ~Derived() override = default; };

// 6. dynamic_cast 要求多态类型（至少一个虚函数）
// if (auto* p = dynamic_cast<Derived*>(base_ptr)) { /* 成功 */ }
// Derived& r = dynamic_cast<Derived&>(*base_ptr);   // 失败抛 std::bad_cast

// 7. 平凡性与标准布局：决定能否 memcpy、能否跨 ABI
static_assert(std::is_trivially_copyable_v<S>);
static_assert(std::is_standard_layout_v<S>);
```

## 四、代码示例

### 示例 1：`sizeof`、`offsetof`、EBO 与平凡性

```cpp
#include <cstddef>
#include <iostream>
#include <type_traits>

struct Empty {};
struct WithVptr { virtual ~WithVptr() = default; };
struct S { char c; int i; double d; };
struct E : Empty { int x; };              // 空基类优化

int main() {
    std::cout << "Empty=" << sizeof(Empty)             // 1
              << " WithVptr=" << sizeof(WithVptr)      // 8（vptr）
              << " S=" << sizeof(S)                    // 16（含填充）
              << " E=" << sizeof(E) << '\n';           // 4
    std::cout << "offsets: c=" << offsetof(S, c)
              << " i=" << offsetof(S, i)
              << " d=" << offsetof(S, d) << '\n';      // 0 4 8
    std::cout << "trivially_copyable(S)=" << std::is_trivially_copyable_v<S>
              << " standard_layout(S)=" << std::is_standard_layout_v<S> << '\n';
}
```

**要点**：`sizeof` 不是「成员大小之和」，填充与隐藏的 vptr 都要算。空类至少 1 字节（保证不同对象地址不同），空基类作为基类时可被优化为 0；`WithVptr` 加一个虚析构就凭空多了 8 字节，这就是多态在内存上的代价。`offsetof` 只能用于标准布局类型。

### 示例 2：多继承下的多个 vptr 与指针调整

```cpp
#include <iostream>

struct A { virtual ~A() = default; virtual int fa() { return 1; } int a = 1; };
struct B { virtual ~B() = default; virtual int fb() { return 2; } int b = 2; };
struct C : A, B {
    int fa() override { return 10; }
    int fb() override { return 20; }
    int c = 3;
};

int main() {
    C obj;
    A* pa = &obj;
    B* pb = &obj;
    std::cout << "sizeof(C)=" << sizeof(C) << '\n';
    std::cout << "fa=" << pa->fa() << " fb=" << pb->fb() << '\n';
    std::cout << "A subobject=" << static_cast<void*>(pa)
              << " B subobject=" << static_cast<void*>(pb) << '\n';
    std::cout << "B* from A* adjusted: "
              << (dynamic_cast<B*>(pa) == pb ? "yes" : "no") << '\n';
    // 典型 64 位 ABI：sizeof(C)=32；B 子对象地址比 A 子对象大 16
}
```

**要点**：`C` 同时继承 `A` 和 `B`，对象内包含两个带 vptr 的子对象，因此指针值不同。`A*` 转 `B*` 需要地址调整，编译器会生成 thunk 或调整常量；`dynamic_cast<B*>(pa)` 会正确返回调整后的地址。这就是「多继承下指针转换不是零成本」的具体含义。

### 示例 3：构造与析构期间的虚调用不会派发

```cpp
#include <iostream>

struct Base {
    Base()  { std::cout << "Base ctor f()=" << f() << '\n'; }
    virtual ~Base() { std::cout << "Base dtor f()=" << f() << '\n'; }
    virtual int f() const { return 1; }
};

struct Derived : Base {
    Derived()  { std::cout << "Derived ctor\n"; }
    ~Derived() override { std::cout << "Derived dtor\n"; }
    int f() const override { return 2; }
};

int main() { Derived d; }
// 输出顺序：Base ctor f()=1 → Derived ctor → Derived dtor → Base dtor f()=1
// 构造/析构期间 vptr 指向当前类，调用的是 Base::f，不是 Derived::f
```

**要点**：对象在基类构造完成前还不是派生类，`vptr` 按「当前正在构造的类」设置；析构时同理逐步还原。这保证了不会调用到尚未初始化或已经销毁的派生部分，也意味着**依赖构造期虚调用的设计是错的**，应改用两阶段初始化或工厂函数。

### 示例 4：`dynamic_cast` 与 `static_cast` 的运行时成本

```cpp
#include <chrono>
#include <iostream>

struct Base { virtual ~Base() = default; };
struct Derived : Base { int payload[8]{}; };

int main() {
    constexpr int N = 10'000'000;
    Derived d;
    Base* base = &d;
    long long hits = 0;

    auto t0 = std::chrono::steady_clock::now();
    for (int i = 0; i < N; ++i)
        hits += dynamic_cast<Derived*>(base) ? 1 : 0;   // 运行时类型检查
    auto t1 = std::chrono::steady_clock::now();

    Derived* known = &d;
    for (int i = 0; i < N; ++i)
        hits += (static_cast<Derived*>(base) == known) ? 1 : 0;  // 无检查
    auto t2 = std::chrono::steady_clock::now();

    std::cout << "dynamic_cast=" << std::chrono::duration<double, std::milli>(t1 - t0).count()
              << "ms  static_cast=" << std::chrono::duration<double, std::milli>(t2 - t1).count()
              << "ms  hits=" << hits << '\n';
    // 示意：dynamic_cast 单次为纳秒级、比 static_cast 贵；在循环里累积不可忽略
    // 注意优化器可能把不变量循环外提，真实基准应避免可被消除的模式
}
```

**要点**：`dynamic_cast` 需要读取 RTTI 并沿继承图检查，多继承、交叉转换与失败路径更贵；`static_cast` 在编译期完成（必要时调整偏移），零运行时检查，但对象类型不匹配时是 UB。设计上应尽量用封闭的类层次 + `final`、访问者或 `std::variant` 替代频繁的运行时类型判断。

## 五、常见陷阱与最佳实践

| 陷阱 | 原因 | 正确做法 |
| --- | --- | --- |
| 基类析构函数未声明 `virtual` | 通过基类指针 `delete` 是未定义行为，派生部分不析构 | 多态基类一律声明 `virtual ~Base() = default;` |
| 在构造函数里调用虚函数 | 此时只会派发到当前正在构造的类 | 用两阶段初始化或工厂函数，构造完成后再调用 |
| 依赖 vtable 布局或 vptr 位置 | 布局由 ABI 决定，跨编译器/平台不同 | 只用标准保证；跨 ABI 边界传标准布局、平凡类型 |
| 误以为 `sizeof` 等于成员之和 | 填充与 vptr 都计入 | 用 `sizeof`/`offsetof` 实测，必要时调整成员顺序 |
| 多继承中随意 `static_cast` 交叉转换 | 需要指针偏移调整，目标类型错误即 UB | 用 `dynamic_cast` 做运行时检查，或重构继承关系 |
| 对所有类都加虚函数 | 对象变大、拷贝变贵、破坏平凡性、阻碍内联 | 只给真正需要多态的类型加，接口要收敛 |
| 期待两个同类型空基类都做 EBO | 标准要求不同子对象地址不同 | 改用单继承、组合，或 C++20 `[[no_unique_address]]` |
| 对含虚函数的类 `memcpy` | 不是 trivially copyable，vptr 会被错误复制 | 用 `std::is_trivially_copyable_v` 判断，禁止位拷贝 |

## 六、与其他主题的关系

- **前置**：[第 2 章 面向对象编程](../../2.%20面向对象编程/README.md)——继承、多态、虚函数与访问控制的语言规则。
- **前置**：[第 3 章 内存管理与资源管理](../../3.%20内存管理与资源管理/README.md)——对象大小、对齐、构造析构与 `delete` 的语义。
- **延伸**：[内联、编译优化](../内联、编译优化/README.md)——虚函数为何阻碍内联，`final`/CRTP 如何帮助去虚化。
- **延伸**：[缓存友好、数据布局](../缓存友好、数据布局/README.md)——vptr 与对象大小决定每条缓存行能放多少对象。
- **延伸**：[拷贝开销与移动优化](../拷贝开销与移动优化/README.md)——多态对象的切片、拷贝与移动需要注意的规则。
- **延伸**：[性能测试与剖析](../性能测试与剖析/README.md)——用基准与汇编确认虚调用与去虚化的实际效果。

## 七、自测与面试追问

1. 一个含虚函数的对象在内存中由哪些部分组成？`sizeof` 为什么比成员总和更大？
2. vtable 和 vptr 分别是什么？它们各存在几份？存放在哪里（通常）？
3. 单继承与多继承下对象布局有什么区别？多继承为什么需要 this 指针调整？
4. 一次虚函数调用的开销由哪几部分组成？为什么「不能内联」比间接跳转本身更贵？
5. `dynamic_cast` 是如何实现的？指针版与引用版失败时行为有什么不同？
6. 为什么多态基类的析构函数必须是 `virtual`？如果不虚会发生什么？
7. 什么是空基类优化（EBO）？为什么两个同类型的空基类子对象不能都优化为 0 字节？
8. 标准布局（standard-layout）与平凡可拷贝（trivially copyable）对性能与 ABI 兼容性分别意味着什么？
