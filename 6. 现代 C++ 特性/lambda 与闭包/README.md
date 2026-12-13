> 所属章节：[6. 现代 C++ 特性](../README.md)｜[返回知识库总目录](../../README.md)

# lambda 与闭包

## 一、定位与解决的问题

lambda 是 C++11 引入的「就地定义匿名函数对象」语法。它解决的问题是：算法和回调往往只需要一小段逻辑，为它单独写一个具名类或函数太重，而函数指针又无法携带状态。lambda 表达式在编译期生成一个独有的**闭包类型**（closure type），把捕获的变量存成该类型的成员，因此「逻辑 + 状态」被封装成一个可调用对象，能直接传给 `std::sort`、`std::thread`、回调注册接口等。

理解 lambda 的关键是把语法糖还原成类：捕获列表对应成员变量，函数体对应 `operator()`，`mutable` 对应去掉 `operator()` 的 `const` 限定。一旦这样看，很多问题就有答案——为什么按引用捕获会悬空（成员是指向已销毁对象的引用）、为什么 lambda 不能互相赋值（每个 lambda 表达式类型唯一）、为什么转 `std::function` 有开销（类型擦除 + 可能的堆分配 + 间接调用）。

工程上 lambda 已经取代了绝大多数手写函数对象和函数指针。但要避开两个高频坑：**捕获的生命周期**（异步回调、延迟执行、返回 lambda）与**捕获 `this` 的悬空**。C++14/17/20 又持续加码：泛型 lambda、`constexpr` lambda、初始化捕获、模板参数列表、`*this` 捕获，让 lambda 越来越像「可内联的轻量模板函数」。

## 二、核心概念

| 概念 | 说明 | 关键要点 |
| --- | --- | --- |
| 闭包 / 闭包类型 | lambda 表达式生成的唯一匿名类 | 每个 lambda 表达式类型唯一，不能互赋；无捕获时可转函数指针 |
| 值捕获 `[=]` | 拷贝被使用的变量到闭包成员 | 捕获发生在 lambda **创建时**；之后原变量变化不影响副本 |
| 引用捕获 `[&]` | 以引用方式访问外部变量 | lambda 比变量活得久即悬空；禁止把它存到超出变量作用域的地方 |
| 初始化捕获 | C++14，`[x = expr]` 用任意表达式初始化成员 | 支持移动捕获 `[p = std::move(p)]`，也可捕获得出计算结果 |
| `mutable` | 允许修改值捕获的成员 | 不加时 `operator()` 为 `const`；对引用捕获的变量语义无影响 |
| 泛型 lambda | C++14，参数可用 `auto` | 等价于模板 `operator()`；C++20 可显式写模板参数列表 |
| `constexpr` lambda | C++17，可在常量表达式中求值 | 满足条件时自动 `constexpr`，也可显式加关键字 |
| 立即调用 lambda | 定义后立即加 `()` 调用（IIFE） | 做复杂初始化、把语句块变成表达式；常配合 `const` |
| `std::function` 转换 | 闭包可转成类型擦除的可调用包装 | 要求可拷贝；有堆分配与间接调用开销；C++23 有 `move_only_function` |
| `this` 捕获 | `[this]` 捕获指针而非对象副本 | 对象销毁后悬空；C++17 `[*this]` 捕获对象副本 |
| 递归 lambda | lambda 无法直接引用自身 | 用 `std::function`、Y 组合子或 C++23 显式对象参数 `this auto& self` |

## 三、语法速查

```cpp
int a = 1, b = 2;

auto f1 = [=]  { return a + b; };        // 值捕获所有用到的外部变量
auto f2 = [&]  { ++a; };                 // 引用捕获，可改外部变量
auto f3 = [a, &b] { return a + b; };     // 混合捕获
auto f4 = [=, &b] { b = a; };            // 默认值捕获 + 例外引用
auto f5 = [p = std::make_unique<int>(1)] { return *p; };  // C++14 初始化捕获（移动）
auto f6 = [this] { member(); };          // 类内：捕获 this 指针
auto f7 = [*this] { return member(); };  // C++17：捕获对象副本

auto g = [](auto x, auto y) { return x + y; };   // C++14 泛型 lambda
auto h = []<typename T>(T x) { return x; };       // C++20 模板参数列表
auto c = [](int x) constexpr { return x * 2; };   // constexpr lambda（C++17）
auto m = [n = 0]() mutable { return ++n; };       // mutable：可改值捕获成员

// 立即调用（IIFE）：把多语句初始化变成表达式
const int v = [&] { int t = a * 3; return t + 1; }();

// 无捕获 lambda 可转函数指针；有捕获则不行
int (*pf)(int) = [](int x) { return x + 1; };

// 递归：借助 std::function
std::function<int(int)> fact = [&fact](int n) { return n <= 1 ? 1 : n * fact(n - 1); };
```

## 四、代码示例

### 示例 1：捕获方式与生命周期

```cpp
#include <functional>
#include <iostream>
#include <memory>
#include <string>
std::function<void()> makeDangling() {
    int local = 42;
    return [&] { std::cout << local << '\n'; };   // 错误：返回后 local 已销毁
}

std::function<void()> makeSafe() {
    int local = 42;
    return [local] { std::cout << local << '\n'; };  // 值捕获，副本随闭包存活
}
int main() {
    auto fast = makeSafe();
    fast();                                       // 42，安全

    // 移动捕获：把 unique_ptr 所有权交给闭包
    auto p = std::make_unique<std::string>("moved");
    auto fn = [q = std::move(p)] { std::cout << *q << '\n'; };
    fn();
    std::cout << std::boolalpha << (p == nullptr) << '\n';   // true

    // auto bad = makeDangling(); bad();  // 未定义行为：悬空引用
}
```

**判断规则**：先问「lambda 对象活多久」。如果它只用于立即传给某个同步算法，引用捕获最快；如果它被存储、被返回、被异步执行，一律用值捕获或初始化捕获移入。

### 示例 2：`mutable`、泛型 lambda 与谓词

```cpp
#include <algorithm>
#include <iostream>
#include <numeric>
#include <vector>

int main() {
    // mutable：值捕获成员可被修改，状态保存在闭包对象里
    auto counter = [n = 0]() mutable { return ++n; };
    std::cout << counter() << counter() << counter() << '\n';   // 123
    // 泛型 lambda：参数用 auto，等价于模板 operator()
    auto sum = [](const auto& v) {
        return std::accumulate(v.begin(), v.end(), 0);
    };
    std::vector<int> vi{1, 2, 3};
    std::vector<double> vd{1.5, 2.5};
    std::cout << sum(vi) << ' ' << sum(vd) << '\n';
    // 泛型 + 完美转发：不拷贝，保留值类别
    auto passthrough = [](auto&& x) { return std::forward<decltype(x)>(x); };
    // 值捕获做谓词：remove_if 后接 erase，注意别把 lambda 用在无效迭代器区间
    std::vector<int> v{3, 1, 2, 4};
    int pivot = 2;
    v.erase(std::remove_if(v.begin(), v.end(),
                           [pivot](int x) { return x < pivot; }),
            v.end());
    for (int x : v) std::cout << x << ' ';      // 3 2 4
    std::cout << passthrough(7) << '\n';
}
```

### 示例 3：`constexpr` lambda 与立即调用

```cpp
#include <iostream>

int main() {
    // C++17：满足条件时 lambda 自动 constexpr，可用于常量表达式
    constexpr auto square = [](int x) { return x * x; };
    static_assert(square(5) == 25);

    // IIFE：把「多语句初始化」写成表达式，配合 const 做一次性构造
    int base = 7;
    const int v = [&] {
        int t = base * 3;        // 可以做多步计算
        return t + 1;
    }();
    std::cout << v << '\n';      // 22

    // 局部 struct 只能在 lambda 体内定义时，这种写法尤其顺手
    const auto config = [] {
        struct Cfg { int port; bool tls; };
        return Cfg{8080, true};
    }();
    std::cout << config.port << '\n';
}
```

### 示例 4：递归 lambda 的三种写法

```cpp
#include <functional>
#include <iostream>

int main() {
    // 写法 1：std::function + 引用捕获自身（C++11 起可用，有类型擦除开销）
    std::function<int(int)> fact = [&fact](int n) {
        return n <= 1 ? 1 : n * fact(n - 1);
    };
    std::cout << fact(5) << '\n';               // 120

    // 写法 2：Y 组合子式——把「自己」作为参数传进去，零额外开销
    auto gcd = [](auto self, int a, int b) -> int {
        return b == 0 ? a : self(self, b, a % b);
    };
    std::cout << gcd(gcd, 48, 18) << '\n';      // 6

    // 写法 3（C++23）：显式对象参数
    // auto fib = [](this auto const& self, int n) -> int {
    //     return n < 2 ? n : self(n - 1) + self(n - 2);
    // };
    // std::cout << fib(10) << '\n';
}
```

**取舍**：调试期与可读性优先用 `std::function` 版本；高频路径用 Y 组合子或 C++23 显式对象参数，避免间接调用与堆分配。

### 示例 5：转 `std::function` 的开销与捕获 `this` 的陷阱

```cpp
#include <functional>
#include <iostream>
#include <memory>
#include <vector>

class Service : public std::enable_shared_from_this<Service> {
public:
    void start() {
        // 错误示范：捕获 this，回调可能在对象销毁后执行
        // handlers_.push_back([this] { onEvent(); });

        // 正确：捕获 shared_ptr，回调期间延长对象生命周期
        handlers_.push_back([self = shared_from_this()] { self->onEvent(); });
    }
    void onEvent() { std::cout << "event\n"; }

private:
    std::vector<std::function<void()>> handlers_{};
};

int main() {
    auto s = std::make_shared<Service>();
    s->start();
    s->onEvent();

    // 泛型 lambda 无法直接转 std::function：参数类型不唯一
    // std::function<void(int)> f = [](auto x) { std::cout << x; };

    // 小闭包通常能放进 std::function 的内联缓冲，但调用仍是间接调用；
    // 热路径优先用 auto 接收 lambda，让编译器内联
    auto twice = [](int x) { return x * 2; };
    std::function<int(int)> erased = twice;      // 类型擦除
    std::cout << erased(21) << '\n';             // 42
}
```

## 五、常见陷阱与最佳实践

| 陷阱 | 原因 | 正确做法 |
| --- | --- | --- |
| 返回或存储引用捕获的 lambda | 闭包成员是指向已销毁局部变量的引用 | 改为值捕获，或 `[p = std::move(p)]` 移动捕获 |
| 类内用 `[=]` 以为拷贝了成员变量 | 实际只捕获了 `this` 指针 | 需要副本用 `[*this]`（C++17），或显式捕获成员 |
| 异步回调捕获 `this` | 对象先于回调销毁，调用时悬空 | 捕获 `weak_ptr` 并 `lock()`，或 `shared_from_this()` |
| 值捕获大对象后频繁创建 lambda | 每次创建都复制一份 | 移动捕获、捕获引用/指针，或干脆传参数 |
| 把泛型 lambda 赋给 `std::function` | 参数类型未定，无法实例化 | 先绑定具体参数类型，或改用模板参数 |
| 捕获 `unique_ptr` 后转 `std::function` | `std::function` 要求可拷贝 | C++23 用 `std::move_only_function`，或直接传 lambda |
| 在 `[=]` 里修改被捕获变量 | `operator()` 默认 `const`，编译失败 | 加 `mutable`；但优先考虑显式参数或状态对象 |
| 热路径上使用 `std::function` | 间接调用阻止内联，可能堆分配 | 用 `auto`/模板参数接收 lambda（如 `std::sort` 谓词） |

## 六、与其他主题的关系

- **前置**：[1. 基础语法与程序设计](../../1.%20基础语法与程序设计/README.md)——函数、函数指针与回调的基础。
- **前置**：[4. 标准库与 STL](../../4.%20标准库与%20STL/README.md)——函数对象与 `std::function` 是 lambda 的直接上位概念。
- **同章**：[智能指针](../智能指针/README.md)——自定义删除器、回调中捕获 `shared_ptr`/`weak_ptr`。
- **同章**：[概念与 ranges（C++20）](../概念与%20ranges（C++20）/README.md)——lambda 常作为 `views::filter`/`views::transform` 的谓词与投影。
- **延伸**：[5. 模板与泛型编程](../../5.%20模板与泛型编程/README.md)——泛型 lambda 的 `auto` 参数本质是模板 `operator()`。
- **延伸**：[8. 并发与多线程](../../8.%20并发与多线程/README.md)——`std::thread`、`std::async` 的启动函数与异步回调。
- **延伸**：[3. 内存管理与资源管理](../../3.%20内存管理与资源管理/README.md)——闭包对象本身的存储与移动语义。

## 七、自测与面试追问

1. 编译器把 lambda 变成什么样的类？捕获列表、函数体、`mutable` 分别对应类里的什么？
2. 值捕获和引用捕获分别在什么时刻发生？为什么返回引用捕获的 lambda 会悬空？
3. 成员函数内用 `[=]` 为什么也可能悬空？`[this]`、`[*this]`、`[self = shared_from_this()]` 有何区别？
4. `mutable` 改变了什么？它能让引用捕获的外部变量变成可修改的吗？为什么？
5. 为什么两个 lambda 不能互相赋值？无捕获 lambda 又特殊在哪？
6. lambda 转 `std::function` 有哪些开销？C++23 的 `std::move_only_function` 解决了什么问题？
7. 实现递归 lambda 有哪三种写法？各自的开销与限制是什么？
8. 泛型 lambda 的 `auto` 参数在底层如何实现？为什么它无法直接赋给 `std::function`？
