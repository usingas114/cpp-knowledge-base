> 所属章节：[4. 标准库与 STL](../README.md)｜[返回知识库总目录](../../README.md)

# lambda 表达式、函数对象

## 一、定位与解决的问题

在 C++ 里，「能像函数一样被调用」的东西不止一种：普通函数、函数指针、重载了 `operator()` 的类（函数对象 / 仿函数）、lambda 表达式、`std::bind` 的产物，以及类型擦除后的 `std::function`。它们被统称为**可调用对象**（callable object）。标准库的算法、容器、并发设施、回调接口都以「可调用对象」为参数——把比较规则、过滤条件、回调动作作为值传进去，是 STL 泛型设计的核心用法，也是现代 C++ 异步与事件驱动代码的接口货币。

lambda 表达式解决的是「**就地定义、就近使用**」的问题。C 语言时代给 `qsort` 传比较函数必须另写顶层函数，逻辑被拆散、还要靠命名表达意图；lambda 让比较规则、过滤谓词直接写在调用点，既可读又能捕获上下文。从语义上看，lambda 是**编译器生成的匿名类**：捕获列表变成类的成员变量，函数体变成 `const` 的 `operator()`，调用 lambda 就是调用该对象——所以它既能内联，又没有函数指针的类型限制。

但「捕获」也是悬空引用与悬空 `this` 的高发区：`[&]` 捕获的局部变量、`[this]` 捕获的对象一旦先于 lambda 销毁，调用时就是未定义行为。`std::function` 则用**类型擦除**换来统一存储与传递，代价是可能的堆分配、间接调用与丢失内联。理解这些开销与风险，才能写出既优雅又不拖慢程序的回调代码。本篇目标是把各种可调用对象纳入同一个心智模型：**它们没有本质区别，都可以被调用、被拷贝或移动，差别只在类型、开销与生命周期**。

## 二、核心概念

| 概念 | 说明 | 关键要点 |
| --- | --- | --- |
| 可调用对象 | 支持 `f(args...)` 语法的对象 | 算法与回调接口统一按「可调用」约束，不关心具体类型 |
| 函数对象 / 仿函数 | 重载了 `operator()` 的类实例，如 `std::less<T>` | 可携带状态、可内联、无运行期开销 |
| lambda 表达式 | 匿名就地函数：`[捕获](参数) -> 返回类型 { 函数体 }` | 本质是编译器生成的类，捕获列表即成员变量 |
| 闭包 | lambda 求值产生的对象 | 闭包类型唯一且匿名；无捕获 lambda 可转函数指针 |
| 值捕获 | 拷贝变量当前值进闭包 | 拷贝发生在 lambda **创建**时；之后与外部解耦 |
| 引用捕获 | 保存变量引用，读的是调用时的值 | 生命周期必须长于闭包；异步回调的悬空重灾区 |
| `mutable` | 允许修改值捕获的副本 | 不加时 `operator()` 为 `const`，修改副本会编译失败 |
| 初始化捕获（C++14） | `[p = std::move(ptr)]` 用任意表达式初始化成员 | 让只可移动类型进入闭包，替代 `bind` 的移动缺陷 |
| 泛型 lambda（C++14） | 参数写 `auto`，`operator()` 变成模板 | 一个 lambda 适配多种参数类型 |
| `std::function` | 通用可调用包装器，`function<R(Args...)>` | 类型擦除：统一存储、可空、可复制；可能堆分配 |
| `std::bind` / `std::mem_fn` | 绑定参数 / 把成员函数指针转成可调用对象 | `bind` 已被 lambda 全面替代；`mem_fn` 仍有使用场景 |
| `std::invoke`（C++17） | 统一调用入口：普通函数、仿函数、成员函数 / 成员变量指针 | 泛型代码统一写 `std::invoke(f, args...)` |

## 三、语法速查

```cpp
#include <functional>

// 1. 基本形态
auto f1 = [] { return 42; };                      // 无参无捕获
auto f2 = [](int a, int b) { return a + b; };     // 返回类型自动推导

// 2. 捕获方式
int x = 1;
auto f3 = [x](int y)  { return x + y; };          // 值捕获：拷贝一份
auto f4 = [&x](int y) { x += y; return x; };      // 引用捕获：改外部变量
auto f5 = [=]        { return x; };               // 隐式值捕获
auto f6 = [&]        { ++x; };                    // 隐式引用捕获
auto f7 = [=, &x]    { x = 2; };                  // 混合：默认值捕获，x 除外
auto f8 = [x = x + 10] { return x; };             // C++14 初始化捕获

// 3. 成员函数中捕获 this
struct Widget {
    int value = 7;
    auto byPtr()  { return [this]  { return value; }; }   // 保存 this 指针
    auto byCopy() { return [*this] { return value; }; }   // C++17：拷贝整个对象
};

// 4. mutable：修改值捕获的副本，operator() 变为非 const
auto counter = [n = 0]() mutable { return ++n; };
counter(); counter();                              // 返回 1、2

// 5. 泛型 lambda（C++14）与模板 lambda（C++20）
auto add  = [](auto a, auto b) { return a + b; };
auto twice = []<typename T>(T v) { return v + v; };

// 6. std::function：统一存储，可空
std::function<int(int, int)> op = [](int a, int b) { return a + b; };

// 7. bind / mem_fn / invoke
// using namespace std::placeholders;
// auto addTen = std::bind([](int a, int b) { return a + b; }, 10, _1);
// std::invoke(addTen, 5);                        // 统一调用入口
```

## 四、代码示例

### 示例 1：值捕获、引用捕获与 `mutable`

```cpp
#include <algorithm>
#include <iostream>
#include <vector>

int main() {
    std::vector<int> v{5, 2, 8, 1};
    int threshold = 3;

    // 值捕获：拷贝的是 lambda 创建时的 threshold（3）
    auto greaterThan = [threshold](int x) { return x > threshold; };
    threshold = 100;                                  // 再改外部变量不影响闭包
    std::cout << std::count_if(v.begin(), v.end(), greaterThan) << '\n';   // 2

    // 引用捕获：读取调用时的 threshold（已是 100）
    std::cout << std::count_if(v.begin(), v.end(),
                               [&threshold](int x) { return x > threshold; })
              << '\n';                                // 0

    // mutable：修改的是闭包内部副本，外部 counter 不受影响
    int counter = 0;
    std::for_each(v.begin(), v.end(), [counter](int) mutable { ++counter; });
    std::cout << "外部 counter=" << counter << '\n';  // 0

    // 同一个 lambda 对象的多次调用共享同一份副本状态
    auto acc = [n = 0](int x) mutable { return n += x; };
    std::cout << acc(1) << ' ' << acc(2) << ' ' << acc(3) << '\n';   // 1 3 6
}
```

**判断规则**：需要「快照」或闭包会活得更久 → 值捕获；只在调用点附近同步使用且外部变量确定存活 → 引用捕获。不确定时一律值捕获，需要转移所有权时用初始化捕获 + `std::move`。另外，`std::for_each` 按值接收仿函数，算法内部修改的是那份副本，函数返回后状态即丢失。

### 示例 2：初始化捕获与 `this` 的生命周期

```cpp
#include <iostream>
#include <memory>
#include <string>

struct Widget {
    int value = 42;
    auto byPtr()  { return [this]  { return value; }; }   // 保存 this 指针
    auto byCopy() { return [*this] { return value; }; }   // C++17：拷贝整个对象
};

int main() {
    // C++14 初始化捕获：只可移动对象的所有权进入闭包
    auto msg = std::make_unique<std::string>("hello");
    auto print = [p = std::move(msg)] { std::cout << *p << '\n'; };
    print();                                  // hello；此时 msg 已为 nullptr

    // [this]：闭包只保存指针，对象销毁后调用即未定义行为
    auto w = std::make_unique<Widget>();
    auto f = w->byPtr();
    std::cout << f() << '\n';                 // 42
    w.reset();
    // std::cout << f();                      // 未定义行为：this 悬空

    // [*this]：按值拷贝对象本身，原对象销毁后仍可安全调用
    auto w2 = std::make_unique<Widget>();
    auto g = w2->byCopy();
    w2.reset();
    std::cout << g() << '\n';                 // 42
}
```

**结论**：捕获 `this` 不等于拷贝对象，`*this` 才是按值拷贝。异步回调、事件注册时如果捕获了 `this`，必须保证对象活到回调被注销或执行完毕，否则用 `weak_ptr` / `shared_from_this()` 做生命周期守卫。

### 示例 3：`std::function` 的类型擦除与开销

```cpp
#include <functional>
#include <iostream>
#include <vector>

int add(int a, int b) { return a + b; }

struct Sub {
    int operator()(int a, int b) const { return a - b; }
};

int main() {
    // 同一类型的 std::function 能保存任意可调用对象 —— 这就是类型擦除
    std::vector<std::function<int(int, int)>> ops;
    ops.push_back(add);                                   // 函数指针
    ops.push_back([](int a, int b) { return a * b; });    // 无捕获 lambda
    ops.push_back(Sub{});                                 // 仿函数
    int base = 100;
    ops.push_back([base](int a, int b) { return base + a + b; });  // 有状态闭包

    for (const auto& op : ops) std::cout << op(6, 3) << ' ';   // 9 18 3 109
    std::cout << '\n';

    std::cout << "sizeof(function)="
              << sizeof(std::function<int(int, int)>) << '\n';  // 实现相关，通常 32/64 字节
    // 捕获状态超过内部小对象缓冲区 → 堆分配；调用经间接跳转 → 通常无法内联
    // 空 function 被调用时抛 std::bad_function_call
}
```

**取舍**：需要「同一容器 / 接口保存不同种类的可调用对象」或跨二进制边界传递时用 `std::function`；只是把回调传给模板函数、没有类型擦除需求时，用 `auto` / 模板参数接收 lambda，能内联、零分配。

### 示例 4：`std::bind`、`std::mem_fn` 与 `std::invoke`

```cpp
#include <functional>
#include <iostream>
#include <string>

int add(int a, int b) { return a + b; }

struct Person {
    std::string name;
    int age;
    int grow(int by) { age += by; return age; }
};

int main() {
    using namespace std::placeholders;

    // bind：固定第一个参数，剩下的用占位符 _1 接收
    auto addTen = std::bind(add, 10, _1);
    std::cout << addTen(5) << '\n';                 // 15
    std::cout << std::invoke(addTen, 5) << '\n';    // 15：统一调用入口

    // 现代写法优先 lambda：可读、可内联、捕获方式明确
    auto addTenLambda = [](int x) { return add(10, x); };
    std::cout << addTenLambda(5) << '\n';           // 15

    // mem_fn：把成员函数指针包装成可调用对象
    Person p{"ann", 30};
    auto grow = std::mem_fn(&Person::grow);
    grow(p, 5);                                     // 等价于 p.grow(5)
    std::cout << p.age << '\n';                     // 35

    // std::invoke：普通函数、仿函数、成员函数 / 成员变量指针统一写法
    std::cout << std::invoke(&Person::age, p) << ' '         // 35
              << std::invoke(&Person::grow, p, 3) << '\n';   // 38
}
```

**建议**：新代码不要再用 `std::bind`——它按值拷贝实参、难以移动捕获、占位符嵌套后可读性极差；用 lambda + 初始化捕获替代。只有在「把成员函数 / 成员变量指针当作值传递」的泛型场景才保留 `mem_fn` / `invoke`。

## 五、常见陷阱与最佳实践

| 陷阱 | 原因 | 正确做法 |
| --- | --- | --- |
| `[&]` 捕获局部变量后把 lambda 存起来异步调用 | 引用指向的变量已销毁，调用即未定义行为 | 值捕获，或用 `shared_ptr` 管理生命周期 |
| 值捕获 `this` 却以为拷贝了对象 | 成员函数中 `[this]` 与 `[=]` 都只捕获指针 | 用 `[*this]`（C++17）显式拷贝，或确保对象存活 |
| 想修改值捕获的副本却漏写 `mutable` | 闭包的 `operator()` 默认是 `const` | 加 `mutable`，或改用引用捕获 |
| 把 `std::function` 放进热路径 / 每帧调用 | 类型擦除导致堆分配与间接调用，难以内联 | 模板参数 / `auto` 接收；C++23 可用 `move_only_function` |
| 调用空的 `std::function` | 没有目标可调用对象，抛 `std::bad_function_call` | 调用前 `if (f)`，或保证初始化 |
| `std::bind` 嵌套、占位符错位 | `_1` 在外层重新编号，绑定顺序与阅读顺序不一致 | 用 lambda 替代 |
| `bind` 捕获只可移动对象 | C++11 的 `bind` 内部按值拷贝，无法移动 | 用初始化捕获 `[p = std::move(p)]` |
| 隐式 `[=]` 后用 `this` 却没察觉 | 捕获依赖被隐藏，生命周期风险不可见；C++20 起成员函数中 `[=]` 捕获 `this` 被弃用 | 显式写每个被捕获变量，成员函数写 `[this]` / `[*this]` |
| 泛型 lambda 中按值接收大对象 | 每个 `auto` 参数都是独立副本 | 只读用 `const auto&`，转发用 `auto&&` + `std::forward` |

## 六、与其他主题的关系

- **前置**：[第 1 章 基础语法与程序设计](../../1.%20基础语法与程序设计/README.md)——函数、函数指针、作用域与生命周期是理解捕获语义的前提。
- **前置**：[第 2 章 面向对象编程](../../2.%20面向对象编程/README.md)——`operator()` 重载、`this` 指针、成员函数指针是 lambda 与 `mem_fn` 的底层机制。
- **前置**：[容器：vector、list、deque、map、set、unordered_map、unordered_set](../容器：vector、list、deque、map、set、unordered_map、unordered_set/README.md)——自定义比较器、哈希函数是函数对象最直接的用途。
- **延伸**：[算法：排序、查找、遍历、变换](../算法：排序、查找、遍历、变换/README.md)——谓词、比较器、变换函数的统一入口就是可调用对象。
- **延伸**：[第 5 章 模板与泛型编程](../../5.%20模板与泛型编程/README.md)——泛型 lambda 是简写的模板函数对象，其约束用概念表达。
- **延伸**：[第 6 章 现代 C++ 特性](../../6.%20现代%20C++%20特性/README.md)——`constexpr` lambda、模板 lambda、`std::move_only_function` 持续扩展可调用对象的边界。

## 七、自测与面试追问

1. lambda 表达式在编译后是什么？捕获列表、函数体、`mutable` 分别对应生成类型的哪些部分？
2. 值捕获与引用捕获在对象生命周期上有什么本质差别？哪种更容易产生悬空引用？
3. `mutable` 到底改变了什么？为什么默认情况下不能修改值捕获的变量？
4. 如何在 lambda 中捕获 `std::unique_ptr`？为什么 `std::bind` 做不到这件事？
5. `std::function` 的类型擦除如何实现？它的主要开销有哪些？什么场景应避免使用？
6. 既然 `std::bind` 能做的事 lambda 都能做，为什么标准还保留它？新代码应该用哪个？
7. 成员函数里 `[this]` 与 `[*this]` 有何区别？C++20 为什么弃用在成员函数中用 `[=]` 隐式捕获 `this`？
