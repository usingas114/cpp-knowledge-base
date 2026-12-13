> 所属章节：[7. 异常处理与错误管理](../README.md)｜[返回知识库总目录](../../README.md)

# noexcept

## 一、定位与解决的问题

`noexcept` 是 C++11 引入的异常规范（exception specification），用来在接口上声明「这个函数不抛异常」。它首先是一份**契约**：调用方可以据此决定不写 `try/catch`，标准库可以据此选择更高效的实现路径；一旦函数违反契约抛出异常，程序会直接调用 `std::terminate`，而不是像普通异常那样沿调用栈寻找处理器。C++17 起异常规范成为函数类型的一部分，于是它还影响函数指针之间的转换与重载决议中的匹配优劣。

工程中 `noexcept` 最重要的作用是**影响移动语义与容器行为**：`std::vector` 扩容时，只有当元素的移动构造是 `noexcept`（或元素不可拷贝）才会真正移动元素，否则退化为拷贝；`std::move_if_noexcept` 就是这条规则的具象化。给移动构造、移动赋值、`swap` 正确标注 `noexcept`，是「移动语义真正生效」的前提，也是实现强异常保证的关键（见 [异常安全](../异常安全/README.md)）。同时要纠正三个误解：`noexcept` 不会让函数明显变快，它主要是语义与契约；它不是编译器的优化提示；它也不保证函数「不会失败」，只保证失败不能通过异常表达。

## 二、核心概念

| 概念 | 说明 | 关键要点 |
| --- | --- | --- |
| `noexcept` 说明符 | `noexcept` / `noexcept(true)` / `noexcept(常量表达式)` | 编译期确定；承诺不抛 |
| `noexcept` 运算符 | `noexcept(expr)`，编译期得到 `bool` | 只检查表达式可能抛出的声明，不实际求值 |
| 默认 `noexcept` | 析构函数、`operator delete`、部分隐式特殊成员函数 | 隐式规则依成员/基类而定 |
| 条件 `noexcept` | `noexcept(std::is_nothrow_..._v<T>)` | 泛型代码中让契约随类型传播 |
| `noexcept(false)` | 显式声明「可能抛异常」 | 普通函数默认如此，主要用于显式契约与覆盖 |
| 违反契约 | 异常从 `noexcept` 函数逃出 → `std::terminate` | 不保证展开栈，现场难查 |
| 函数类型（C++17） | 异常规范属于函数类型（type），不属于函数签名（signature） | 函数指针转换只能从「不抛」到「可能抛」 |
| 函数指针匹配 | 指向 `noexcept` 函数的指针是更精确的匹配 | 相关标准修订（CWG 2815）仍在演进，勿写依赖它的重载 |
| 仅 `noexcept` 不同不能重载 | 异常规范不属于函数签名 | `void f() noexcept; void f();` 是重定义错误 |
| 虚函数覆盖 | 派生类覆盖函数的异常规范不能放宽 | 基类声明 `noexcept` 时派生类也必须 `noexcept` |
| 移动与容器 | `std::move_if_noexcept`、`vector` 重分配策略 | move 不 `noexcept` → 退回拷贝 |
| 类型特征 | `std::is_nothrow_move_constructible`、`is_nothrow_swappable` 等 | 用它们写条件 `noexcept` 与 `static_assert` |
| 接口与兼容性 | 改 `noexcept` 会改变函数类型与调用方约定 | 视作接口变更，评审后再动 |

## 三、语法速查

```cpp
#include <type_traits>
#include <utility>
// 1. 三种写法
void f() noexcept;                    // 承诺不抛
void g() noexcept(true);              // 等价
void h() noexcept(false);             // 显式可能抛（普通函数默认就是这种）
// 2. 条件 noexcept：契约随所调用函数的契约变化；noexcept 运算符不求解操作数
void k() noexcept(noexcept(call()));
static_assert(noexcept(f()));
static_assert(!noexcept(h()));
// 3. 移动构造/赋值标 noexcept，容器才会在扩容时选择移动
struct Widget {
    Widget(Widget&&) noexcept;
    Widget& operator=(Widget&&) noexcept;
};
static_assert(std::is_nothrow_move_constructible_v<Widget>);
static_assert(std::is_nothrow_destructible_v<Widget>);   // 析构默认 noexcept
// 4. 泛型 swap 的条件 noexcept（C++17）
template <class T>
void swapValues(T& a, T& b)
    noexcept(std::is_nothrow_move_constructible_v<T> &&
             std::is_nothrow_move_assignable_v<T>);
// 5. lambda 的 operator() 也能声明 noexcept；析构函数默认 noexcept
auto twice = [](int x) noexcept { return x * 2; };
struct Bad { ~Bad() noexcept(false); };   // 显式改成可能抛要格外小心
```

## 四、代码示例

### 示例 1：用条件 noexcept 传播契约

```cpp
#include <iostream>
#include <type_traits>
#include <utility>
struct ThrowingMove {           // 移动可能抛
    ThrowingMove() = default;
    ThrowingMove(const ThrowingMove&) {}
    ThrowingMove(ThrowingMove&&) {}
    ThrowingMove& operator=(const ThrowingMove&) { return *this; }
    ThrowingMove& operator=(ThrowingMove&&) { return *this; }
};
struct NoThrowMove {            // 移动不抛
    NoThrowMove() = default;
    NoThrowMove(const NoThrowMove&) {}
    NoThrowMove(NoThrowMove&&) noexcept {}
    NoThrowMove& operator=(const NoThrowMove&) { return *this; }
    NoThrowMove& operator=(NoThrowMove&&) noexcept { return *this; }
};
template <class T>
void swapValues(T& a, T& b)
    noexcept(std::is_nothrow_move_constructible_v<T> &&
             std::is_nothrow_move_assignable_v<T>) {
    T tmp = std::move(a);
    a = std::move(b);
    b = std::move(tmp);
}
// declval 在不求值语境中构造表达式
static_assert(noexcept(swapValues(std::declval<NoThrowMove&>(),
                                  std::declval<NoThrowMove&>())));
static_assert(!noexcept(swapValues(std::declval<ThrowingMove&>(),
                                   std::declval<ThrowingMove&>())));
int main() {
    NoThrowMove a, b;
    swapValues(a, b);    // 被标记为 noexcept，可用于提交步骤
    std::cout << std::boolalpha
              << std::is_nothrow_move_constructible_v<ThrowingMove> << ' '
              << std::is_nothrow_move_constructible_v<NoThrowMove> << '\n';
}
```

条件 `noexcept` 是写泛型容器、泛型算法的标准做法：`std::vector`、`std::swap` 的异常规范都是这样推导出来的。注意 `noexcept(expr)` 只对表达式做「异常规范检查」，不会真的执行它。

### 示例 2：移动是否 `noexcept` 决定 vector 扩容的行为

```cpp
#include <iostream>
#include <type_traits>
#include <vector>
struct LoudCopy {
    LoudCopy() = default;
    LoudCopy(const LoudCopy&) { std::cout << "copy\n"; }
    LoudCopy(LoudCopy&&) { std::cout << "move\n"; }        // 未标 noexcept
};
struct QuietMove {
    QuietMove() = default;
    QuietMove(const QuietMove&) { std::cout << "copy\n"; }
    QuietMove(QuietMove&&) noexcept { std::cout << "move\n"; }
};
static_assert(!std::is_nothrow_move_constructible_v<LoudCopy>);
static_assert(std::is_nothrow_move_constructible_v<QuietMove>);
int main() {
    std::vector<LoudCopy> a;
    a.reserve(1);
    a.emplace_back();
    a.emplace_back();     // 扩容：move 可能抛，vector 用 move_if_noexcept → copy
    std::vector<QuietMove> b;
    b.reserve(1);
    b.emplace_back();
    b.emplace_back();     // 扩容：move 是 noexcept → move
}
```

`std::move_if_noexcept` 的规则是：若 `T` 可拷贝且移动构造不保证 `noexcept`，返回左值引用（让容器拷贝），否则返回右值引用（允许移动）。这样旧缓冲区在新缓冲区构造失败时仍保持完整，`vector` 才能提供强异常保证。给移动构造加 `noexcept` 是「双赢」：既拿到移动的性能，又让容器愿意在异常安全的前提下使用它。

### 示例 3：违反 noexcept 会直接 terminate

```cpp
#include <cstdlib>
#include <exception>
#include <iostream>
#include <stdexcept>
void onTerminate() {
    std::cerr << "terminate: noexcept 函数抛出了异常\n";
    std::abort();     // 处理器不能返回，也不能再抛异常
}
void mayThrow() { throw std::runtime_error("内部错误"); }
void promiseNoThrow() noexcept { mayThrow(); }   // 违反契约
int main() {
    std::set_terminate(onTerminate);
    promiseNoThrow();   // 不会走到外层 catch，直接终止
}
```

异常在 `noexcept` 边界处就被交给 `std::terminate`，而且多数实现不会展开调用栈。所以「随手标 `noexcept`」很危险：看似让接口更「强」，实际把可恢复错误变成了不可捕获的崩溃。

### 示例 4：函数指针类型与重载（C++17）

```cpp
#include <iostream>
void safe() noexcept { std::cout << "safe\n"; }
void unsafe() { std::cout << "unsafe\n"; }
// 参数分别是「不抛」与「可能抛」的函数指针类型
void invoke(void (*fn)() noexcept) { std::cout << "noexcept 版本: "; fn(); }
void invoke(void (*fn)())          { std::cout << "普通版本: "; fn(); }
int main() {
    invoke(&safe);     // C++17：到 noexcept 指针是恒等转换，优先选中 noexcept 版本
    invoke(&unsafe);   // 只能匹配普通版本
}
```

C++17 起异常规范是函数类型的一部分：`void (*)() noexcept` 与 `void (*)()` 是不同类型，前者可隐式转换成后者（丢掉 `noexcept`），反向不行。重载决议中「丢掉 `noexcept`」的转换不如恒等转换，因此 `&safe` 选中 `noexcept` 版本。注意：**两个函数仅靠 `noexcept` 不同不能重载**（异常规范不属于函数签名），引用绑定场景的排序还有标准修订在讨论，工程上不要设计依赖该差别的接口。

### 示例 5：虚函数覆盖与析构函数的默认 noexcept

```cpp
#include <type_traits>
struct Base {
    virtual void run() noexcept = 0;   // 契约：实现不得抛
    virtual ~Base() = default;         // 隐式 noexcept
};
struct Derived : Base {
    void run() noexcept override {}    // 必须保持不抛
    // void run() override {}          // 错误：放宽 noexcept 会被拒绝
};
struct ThrowingDtor {
    ~ThrowingDtor() noexcept(false) {}   // 不推荐：栈展开中抛会 terminate
};
struct Wrapper {
    ThrowingDtor member;   // 隐式析构的异常规范由成员决定 → noexcept(false)
};
static_assert(std::is_nothrow_destructible_v<Base>);
static_assert(!std::is_nothrow_destructible_v<Wrapper>);
int main() {
    Derived d;
    d.run();
}
```

虚函数覆盖时异常规范只能「收紧不能放宽」：基类承诺 `noexcept`，派生类就不能抛。析构函数默认 `noexcept`，但只要某个成员的析构是 `noexcept(false)`，外层类的隐式析构也会变成 `noexcept(false)`——排查这类问题可以用 `std::is_nothrow_destructible`。

## 五、常见陷阱与最佳实践

| 陷阱 | 原因 | 正确做法 |
| --- | --- | --- |
| 给可能抛异常的函数硬加 `noexcept` | 异常在边界处直接 `terminate`，且不保证展开栈 | 用 `noexcept(expr)` 让契约随实现推导 |
| 移动构造/移动赋值不标 `noexcept` | `vector` 扩容退回拷贝、`swap` 不再是「不抛」 | 确认成员支持后标 `noexcept`，或用 `= default` |
| 以为 `noexcept` 是优化提示 | 它主要是契约与语义，误用代价远大于收益 | 关注契约正确性；性能靠 benchmark 验证 |
| 在 `noexcept` 函数里调用可能抛的库函数 | 契约被破坏，错误变成崩溃 | 内部 `try/catch` 转换，或不要标 `noexcept` |
| 析构函数显式 `noexcept(false)` | 栈展开中第二次异常 → `terminate` | 保持默认 `noexcept`，内部处理失败 |
| 派生类覆盖时放宽 `noexcept` | 编译错误，且违反基类契约 | 派生类只能保持或收紧 |
| 用 `noexcept` 区分同名重载 | 异常规范不属于函数签名 | 用参数类型、标签类型区分 |
| 依赖引用绑定场景的 `noexcept` 重载排序 | 相关标准缺陷（CWG 2815）仍在演进 | 不要写这类重载 |
| 把改 `noexcept` 当成小事 | 函数类型与调用约定变化，可能影响兼容性 | 当作接口变更，评审 + 全量回归 |
| 以为 `noexcept` 保证函数不会失败 | 失败可以以返回值、断言、abort 等形式出现 | 错误处理语义与 `noexcept` 分开设计 |

## 六、与其他主题的关系

- **前置**：[第 3 章 内存管理与资源管理](../../3.%20内存管理与资源管理/README.md)——移动语义、拷贝控制是理解 `noexcept` 移动的前提。
- **前置**：[第 4 章 标准库与 STL](../../4.%20标准库与%20STL/README.md)——容器的扩容、`swap`、`std::move_if_noexcept` 直接依赖异常规范。
- **前置**：[try/catch/throw](../try、catch、throw/README.md)——`std::terminate` 与栈展开是 `noexcept` 违例的后果。
- **同章**：[异常安全](../异常安全/README.md)——强保证与「提交步骤不抛」依赖 `noexcept` 的移动与 `swap`。
- **延伸**：[错误码、optional、expected 等错误处理方式](../错误码、optional、expected%20等错误处理方式/README.md)——`noexcept` 接口通常配合错误码/`expected` 报告失败。
- **延伸**：[断言与日志](../断言与日志/README.md)——违反契约时如何留下现场信息。
- **延伸**：[第 9 章 编译、调试与工程实践](../../9.%20编译、调试与工程实践/README.md)——异常规范与 ABI、编译选项、接口兼容性。
- **延伸**：[第 10 章 性能优化与底层知识](../../10.%20性能优化与底层知识/README.md)——用 benchmark 验证标注带来的真实收益。

## 七、自测与面试追问

1. `noexcept` 与 `throw()`（C++98 动态异常规范）在语义上有什么本质区别？为什么后者被废弃？
2. `noexcept(expr)` 运算符会在运行时执行 `expr` 吗？它返回什么？
3. 为什么移动构造函数应该标 `noexcept`？不标时 `std::vector` 扩容会发生什么？
4. `std::move_if_noexcept` 的决策规则是什么？它和强异常保证有什么关系？
5. C++17 之后 `noexcept` 对函数类型、函数指针转换、重载决议分别有什么影响？
6. 为什么两个只差 `noexcept` 的函数不能构成重载？虚函数覆盖对异常规范有什么限制？
7. 析构函数默认是 `noexcept` 吗？什么情况下会变成 `noexcept(false)`？后果是什么？
8. 什么情况下应显式写 `noexcept(false)`？接口设计中如何权衡契约强度与可用性？
