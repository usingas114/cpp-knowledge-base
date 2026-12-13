> 所属章节：[6. 现代 C++ 特性](../README.md)｜[返回知识库总目录](../../README.md)

# auto、范围 for、nullptr

## 一、定位与解决的问题

这三个特性同属 C++11 的「语法减负」。在它们出现之前，遍历 `std::map` 要写出 `std::map<std::string, int>::const_iterator` 这样的完整类型，判空要在 `NULL`、`0`、`'\0'` 之间小心区分，而一旦重构类型别名，所有出现处都要同步修改。`auto` 把「推导类型」交给编译器，范围 for 把迭代器协议折叠成一行，`nullptr` 给空指针一个独立的类型。

减少样板代码只是表面收益。真正的难点在于三者的**推导规则与展开形式**：`auto` 遵循模板实参推导，会丢掉顶层 `const`、把数组退化成指针；范围 for 是编译器展开的隐藏迭代器循环，隐藏的拷贝与临时对象生命周期决定了它安全与否；`nullptr` 参与重载决议的方式与 `NULL` 截然不同。把这些规则吃透，写模板、写 lambda、写移动语义时才不会被「类型去哪儿了」绊住。

本主题的定位：**能准确预测 `auto`、范围 for、`nullptr` 在任何上下文中的类型与行为**，并据此设计接口、写出零拷贝且无悬空的循环。

## 二、核心概念

| 概念 | 说明 | 关键要点 |
| --- | --- | --- |
| `auto` 按值推导 | 遵循模板实参推导：去掉顶层 `const`/`volatile`，数组退化为指针，函数退化为函数指针 | `auto x = constInt;` 的 `x` 是可写的 `int` |
| `auto&` / `const auto&` | 引用不退化、不丢 `const`，可绑定数组并保留长度 | 只读访问大对象一律用 `const auto&` |
| `auto&&` | 转发引用（forwarding reference）：实参是左值则推导为 `T&`，右值则推导为 `T&&` | 只有发生类型推导时才是转发引用，`std::vector<int>&&` 不是 |
| `decltype` | 按表达式的**声明类型**推导：未加括号的 id 表达式取声明类型，其余按值类别（左值得 `T&`） | `decltype(x)` 与 `decltype((x))` 常常不同 |
| `decltype(auto)` | 变量/返回值用 `decltype` 规则推导，保留引用与 `const` | 泛型代码中转发返回值时必备 |
| 列表初始化与 `auto` | `auto x = {1, 2}` 推导为 `std::initializer_list<int>`；C++17 起 `auto x{1}` 推导为 `int` | 花括号写法前后不一致，工程中少用 `auto` 接 `{}` |
| 函数返回类型推导 | C++14 起 `auto f() { return expr; }`，按 `return` 语句推导 | 多个 `return` 类型必须一致；不能用于虚函数 |
| 范围 for 展开 | 隐藏 `auto&& __range`、`__begin`、`__end`，逐元素执行 `*__begin` | C++17 起 `begin`/`end` 类型可以不同 |
| 范围 for 的循环变量 | `auto` 拷贝、`auto&` 引用、`const auto&` 只读、`auto&&` 转发引用 | 修改容器元素必须用引用 |
| 临时对象生命周期 | 直接绑定到范围 for 的临时对象存活到循环结束；通过函数返回的引用指向的临时对象不延长 | `for (auto& x : makeVec())` 安全，`A{}.getVec()` 悬空 |
| `nullptr` | 类型为 `std::nullptr_t` 的空指针字面量，可转换为任意指针类型与 `bool` | 不能转换为整数，`int n = nullptr;` 编译错误 |
| `NULL` / `0` | `NULL` 是宏，通常展开为 `0` 或编译器内建空指针常量 | 参与重载/模板推导时可能选中整数版本 |

## 三、语法速查

```cpp
// —— auto 基础 ——
auto i   = 42;            // int
auto d   = 3.14;          // double
const int ci = 1;
auto a1  = ci;            // int（顶层 const 被丢弃）
auto& a2 = ci;            // const int&
int  raw[3] = {1, 2, 3};
auto  decayed = raw;      // int*：数组退化
auto& ref     = raw;      // int(&)[3]：引用保留数组类型
int*  p  = new int[3];
auto  ap = p;             // int*（new 表达式返回指针）
// auto x;                // 错误：没有初始化器无法推导
// auto a = 1, b = 2.0;   // 错误：同一声明只能推导出一种类型

// —— decltype 与 decltype(auto) ——
decltype(i)    x1 = 0;    // int
decltype((i))  x2 = i;    // int&（加括号后是左值表达式）
decltype(auto) f1() { return i; }    // int：return 表达式按值推导
decltype(auto) f2() { return (i); }  // int&

// —— 范围 for 的四种循环变量 ——
std::vector<std::string> v{"a", "b"};
for (auto s : v)         { }        // 拷贝一份 string
for (auto& s : v)        { s += "!"; }  // 改原元素
for (const auto& s : v)  { }        // 只读、零拷贝
for (auto&& s : v)       { }        // 转发引用，通用写法

// —— 空指针 ——
std::nullptr_t np = nullptr;      // 需要 <cstddef>
int* p1 = nullptr;                // 任意指针类型均可
// int  n = nullptr;              // 错误：不能转换为整数
bool b = nullptr;                 // false
if (p1 == nullptr) { }            // 推荐判空写法
// 重载：f(int) 与 f(void*)
// f(0)       -> f(int)
// f(nullptr) -> f(void*)
```

## 四、代码示例

### 示例 1：auto 的推导规则与 decltype 的差异

```cpp
#include <cstddef>
#include <iostream>
#include <type_traits>

int main() {
    const int ci = 7;
    int arr[4] = {1, 2, 3, 4};

    auto  a = ci;       // int：顶层 const 被丢弃
    auto& b = ci;       // const int&
    auto  c = arr;      // int*：数组退化
    auto& d = arr;      // int(&)[4]：引用保留数组类型

    static_assert(std::is_same_v<decltype(a), int>);
    static_assert(std::is_same_v<decltype(b), const int&>);
    static_assert(std::is_same_v<decltype(c), int*>);
    static_assert(std::is_same_v<decltype(d), int(&)[4]>);

    std::cout << sizeof(c) << ' ' << sizeof(d) << '\n';  // 8 16（64 位平台）
    a = 100;                    // 只改副本，ci 仍是 7
    std::cout << ci << ' ' << a << '\n';
}
```

**要点**：`auto` 丢失的是**顶层** `const`；指针指向常量的底层 `const` 会保留（`const int*` 推导后仍是 `const int*`）。`decltype(c)` 得到指针类型，`decltype(d)` 保留数组引用，这正是「按值 vs 按引用」的差别。

### 示例 2：auto 与花括号、initializer_list 的坑

```cpp
#include <initializer_list>
#include <iostream>
#include <vector>

int main() {
    auto x = {1, 2, 3};             // std::initializer_list<int>
    // auto y = {1, 2.0};           // 错误：元素类型不一致
    auto z{42};                     // C++17：int；C++11/14：initializer_list<int>
    std::cout << x.size() << ' ' << z << '\n';   // 3 42

    std::vector<int> v1{3};         // 1 个元素，值为 3
    std::vector<int> v2(3);         // 3 个元素，值为 0（size 构造）
    std::cout << v1.size() << ' ' << v2.size() << '\n';  // 1 3
}
```

**要点**：`auto` 遇到 `=` 加 `{}` 得到 `std::initializer_list`；直接花括号在 C++17 中只允许单个元素并推导为该元素类型。两者类型完全不同，后续 `sizeof`、重载决议都会受影响。

### 示例 3：范围 for 的展开、引用与生命周期

```cpp
#include <iostream>
#include <vector>

std::vector<int> makeVec() { return {1, 2, 3}; }

int main() {
    std::vector<int> v{1, 2, 3};
    for (auto x : v) x *= 10;                        // 改的是副本，v 不变
    for (auto& x : v) x *= 10;                       // 改原元素
    for (const auto& x : v) std::cout << x << ' ';   // 10 20 30
    std::cout << '\n';

    // 直接绑定 makeVec() 的返回值：临时 vector 生命周期延长到循环结束，安全
    for (int x : makeVec()) std::cout << x << ' ';   // 1 2 3
    std::cout << '\n';
}
```

**要点**：范围 for 展开后是 `auto&& __range = 表达式;`，只有**直接绑定**的临时对象才会被延长。若 range 表达式经函数返回引用间接指回临时对象（例如成员函数返回 `A{}.getVec()` 中的引用），临时对象在进入循环前就已销毁，循环体悬空——这类代码不要写。

### 示例 4：nullptr 与重载决议

```cpp
#include <cstddef>
#include <iostream>
#include <type_traits>

void f(int)   { std::cout << "int\n"; }
void f(void*) { std::cout << "pointer\n"; }

template <typename T>
void show(T) {
    std::cout << (std::is_same_v<T, std::nullptr_t> ? "nullptr_t" : "other") << '\n';
}

int main() {
    f(0);                // int：0 是整数字面量
    f(nullptr);          // pointer：nullptr 只能转换为指针类型
    // f(NULL);          // 取决于 NULL 的定义，可能选中 int，甚至产生二义性
    std::nullptr_t np = nullptr;
    int* p = np;         // 可转换为任意指针类型
    show(nullptr);       // nullptr_t
    show(0);             // int（模板推导出的是 int，不是指针）
    bool b = nullptr;    // false
    std::cout << b << ' ' << (p == nullptr) << '\n';
}
```

**要点**：`NULL` 在 C++ 中通常就是 `0`（GCC 用 `__null`），模板推导会把它当整数；`nullptr` 有独立类型 `std::nullptr_t`，因此能精确选出指针重载，也能安全地存入需要指针语义的模板容器。

## 五、常见陷阱与最佳实践

| 陷阱 | 原因 | 正确做法 |
| --- | --- | --- |
| 范围 for 里用 `auto` 改元素 | 循环变量是副本，修改不生效 | 要修改用 `auto&`，只读用 `const auto&` |
| 用 `auto` 接收 `const T&` 的返回值 | 丢掉引用与 `const`，产生一次拷贝 | 需要引用语义时写 `const auto&` 或 `decltype(auto)` |
| `auto p = array;` 后 `sizeof(p)` 变小 | 数组退化为指针，长度信息丢失 | 用 `auto&` 绑定数组，或改用 `std::array`/`std::span` |
| `decltype((x))` 得到引用 | 加括号后是左值表达式，按引用类别推导 | 想要声明类型就别加括号，想要引用才加 |
| `decltype(auto)` 返回 `(局部变量)` | 推导出 `T&`，返回悬空引用 | 返回局部变量时直接写 `return 局部变量;` |
| 传 `0` 或 `NULL` 给指针重载 | 整数选择与指针重载竞争，可能选错 | 一律传 `nullptr` |
| 把 `nullptr` 与整数混用 | 禁止 `nullptr` 到整数的隐式转换 | 判空统一用 `p == nullptr`，不要写 `p == 0` 之外的花样 |
| 范围 for 中增删容器元素 | 迭代器/引用失效，未定义行为 | 先收集要删的元素，循环结束后再统一处理 |
| 范围 for 遍历临时对象的子对象引用 | 临时对象在循环前销毁 | 先把临时对象保存到局部变量，再遍历它 |

## 六、与其他主题的关系

- **前置**：[第 1 章 基础语法与程序设计](../../1.%20基础语法与程序设计/README.md)——类型、引用、`const`、值类别与类型转换，是理解推导结果的地基。
- **前置**：[统一初始化](../统一初始化/README.md)——`{}` 与 `initializer_list` 的优先级决定了 `auto` + 花括号的推导结果。
- **延伸**：[结构化绑定](../结构化绑定/README.md)——范围 for 中 `for (auto& [k, v] : map)` 的解包写法。
- **延伸**：[lambda 与闭包](../lambda%20与闭包/README.md)——C++20 泛型 lambda 的 `auto` 形参，以及 `auto&&` 在转发中的角色。
- **延伸**：[第 5 章 模板与泛型编程](../../5.%20模板与泛型编程/README.md)——`auto` 推导就是模板实参推导，转发引用与完美转发在此展开。
- **延伸**：[第 10 章 性能优化与底层知识](../../10.%20性能优化与底层知识/README.md)——避免拷贝、利用编译期信息优化。

## 七、自测与面试追问

1. `auto x = const int{1};` 的 `x` 类型是什么？换成 `auto&` 呢？
2. `decltype(x)`、`decltype((x))`、`auto` 三者在推导上有哪些本质区别？
3. 为什么 `auto x{1}` 在 C++11 与 C++17 中推导结果不同？`auto x = {1}` 呢？
4. 范围 for 展开后的隐藏变量是什么？什么时候会意外拷贝？如何写出零拷贝的遍历？
5. `for (auto& x : makeVec())` 与 `for (auto& x : obj.getVec())`（返回引用）在生命周期上有什么区别？
6. `nullptr` 为什么能解决 `f(NULL)` 的重载二义性？`nullptr` 能转换为 `bool` 吗？
7. `std::nullptr_t` 作为函数参数类型有什么用？举一个模板推导中 `0` 与 `nullptr` 产生差异的例子。
8. 为什么 `auto` 不能用于函数参数（C++20 之前）？C++20 的 `auto` 形参等价于什么？
