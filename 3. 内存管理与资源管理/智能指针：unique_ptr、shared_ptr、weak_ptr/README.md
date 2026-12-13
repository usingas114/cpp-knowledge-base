> 所属章节：[3. 内存管理与资源管理](../README.md)｜[返回知识库总目录](../../README.md)

# 智能指针：unique_ptr、shared_ptr、weak_ptr

## 一、定位与解决的问题

裸 `new` / `delete` 的最大问题不是语法，而是**所有权不明确**：这段代码创建了对象，它该由谁、在什么时候、以什么方式释放？只要答案依赖人的记忆，就会在异常、提前返回、多个持有者之间出错。智能指针把「谁拥有对象」这件事编码进类型系统，让析构函数自动完成释放，这就是 **RAII** 在堆对象上的具体落地。

三种智能指针对应三种所有权语义：`std::unique_ptr` 表示**独占**——同一时刻只有一个所有者，不可拷贝、只能移动；`std::shared_ptr` 表示**共享**——通过引用计数让多个所有者共同决定对象何时销毁；`std::weak_ptr` 表示**观察**——能看到 `shared_ptr` 管理的对象，但不延长它的生命周期，专门用来打破循环引用、实现缓存与回调。

现代 C++ 的默认策略非常明确：**能用值/容器就不用指针；必须用堆对象时，默认 `unique_ptr`；确实需要共享所有权时才用 `shared_ptr`；需要观察共享对象时用 `weak_ptr`。** `shared_ptr` 不是「更安全的指针」，它有控制块、原子计数和额外间接访问的开销，滥用会把简单问题复杂化。

本节同时关注实现要点：控制块里到底有什么、`make_shared` 为什么高效、自定义删除器如何管理 `FILE*` 之类非内存资源、`enable_shared_from_this` 为什么存在、以及「引用计数线程安全」到底保证了什么、没保证什么。

## 二、核心概念

| 概念 | 说明 | 关键要点 |
| --- | --- | --- |
| `unique_ptr` | 独占所有权的智能指针 | 不可拷贝、可移动；默认大小等于裸指针；`make_unique`（C++14） |
| `shared_ptr` | 共享所有权的智能指针 | 拷贝增加强引用计数，归零时销毁对象 |
| `weak_ptr` | 不拥有对象的弱引用 | 由 `shared_ptr` 构造；`lock()` 提升，`expired()` 判断失效 |
| 控制块 control block | 存放强/弱引用计数、删除器、分配器等 | `shared_ptr` 通常含「对象指针 + 控制块指针」两个指针 |
| `make_shared` | 一次分配同时容纳对象与控制块 | 少一次分配、缓存更友好；但无法指定自定义删除器 |
| `make_unique` | 安全创建 `unique_ptr` | 避免 `f(std::unique_ptr<T>(new T), g())` 的求值顺序泄漏 |
| 引用计数 | 强引用计数归零即析构对象 | 计数操作是原子的；指针 *实例* 的读写不是线程安全的 |
| 自定义删除器 | 指定释放资源的方式 | `unique_ptr` 删除器是类型的一部分；`shared_ptr` 不是 |
| `enable_shared_from_this` | 让对象安全地获得指向自己的 `shared_ptr` | 依赖已有控制块；直接 `shared_ptr<T>(this)` 会双重释放 |
| 所有权语义 | 谁负责释放、能否转移、能否共享 | 函数参数用 `T*` / `T&` 表示「不拥有」，`unique_ptr<T>` 表示「接管」 |
| 循环引用 | 对象通过 `shared_ptr` 互指，计数永不归零 | 一方改 `weak_ptr`；按「拥有 / 观察」语义选择方向 |
| 线程安全边界 | 不同 `shared_ptr` 实例可并发操作 | 同一实例的读写需同步；对象本身不受保护 |

## 三、语法速查

```cpp
#include <memory>

// 1. 创建
auto u = std::make_unique<int>(42);          // C++14，独占
auto s = std::make_shared<std::string>("hi");// 一次分配对象 + 控制块
std::unique_ptr<int[]> arr = std::make_unique<int[]>(10);  // 数组特化

// 2. 所有权转移（unique_ptr 不可拷贝）
std::unique_ptr<int> v = std::move(u);       // u 变为空
// std::unique_ptr<int> w = v;               // 编译错误

// 3. 常用接口
u.get();          // 取裸指针，不转移所有权
u.release();      // 放弃所有权，返回裸指针（需自行 delete）
u.reset(new int); // 释放旧对象并接管新对象

// 4. shared_ptr
s.use_count();            // 当前强引用数（含自身）
s.reset();                // 放弃一份强引用
std::weak_ptr<std::string> w = s;
if (auto locked = w.lock()) { /* locked 是 shared_ptr，安全使用 */ }
w.expired();              // 对象是否已销毁

// 5. 自定义删除器
std::unique_ptr<std::FILE, decltype(&std::fclose)> f(std::fopen("a.txt", "r"), &std::fclose);
std::shared_ptr<std::FILE> g(std::fopen("b.txt", "r"),
                             [](std::FILE* p) { if (p) std::fclose(p); });

// 6. enable_shared_from_this
struct S : std::enable_shared_from_this<S> {
    std::shared_ptr<S> self() { return shared_from_this(); }
};
```

## 四、代码示例

### 示例 1：unique_ptr 的独占所有权与自定义删除器

```cpp
#include <cstdio>
#include <iostream>
#include <memory>
#include <vector>

struct FileCloser {
    void operator()(std::FILE* f) const {
        if (f) { std::fclose(f); std::cout << "文件已关闭\n"; }
    }
};
using FilePtr = std::unique_ptr<std::FILE, FileCloser>;

int main() {
    auto p = std::make_unique<int>(42);
    std::cout << *p << '\n';

    std::unique_ptr<int> q = std::move(p);       // 转移所有权
    std::cout << "p 为空: " << (p == nullptr) << '\n';

    std::vector<std::unique_ptr<int>> vec;
    vec.push_back(std::move(q));                 // 容器持有独占所有权

    FilePtr file(std::fopen("demo.txt", "w"));   // 自定义删除器管理 C 资源
    if (file) std::fputs("hello", file.get());
}
```

**要点**：`unique_ptr` 是零开销抽象——默认删除器为空类，经过 EBO 后大小与裸指针相同。函数返回 `unique_ptr`、容器存 `unique_ptr` 都是正确用法；需要「借用」时传 `T*` 或 `T&`，不要传 `const unique_ptr<T>&` 再取 `get()`。

### 示例 2：shared_ptr、控制块与 make_shared

```cpp
#include <iostream>
#include <memory>

struct Widget {
    Widget()  { std::cout << "构造\n"; }
    ~Widget() { std::cout << "析构\n"; }
    int value = 7;
};

int main() {
    auto a = std::make_shared<Widget>();       // 一次分配：对象 + 控制块
    std::cout << a.use_count() << '\n';        // 1
    {
        auto b = a;                            // 拷贝：强引用 +1
        std::cout << a.use_count() << '\n';    // 2
    }                                          // b 析构，计数回到 1

    auto d = std::shared_ptr<Widget>(new Widget);  // 两次分配
    std::cout << a.use_count() << ' ' << d.use_count() << '\n';  // 1 1
}   // 先析构 d，再析构 a
```

**要点**：控制块通常包含强引用计数、弱引用计数、删除器、分配器和 `type_info` 等。`make_shared` 一次分配把对象与控制块放在同一块内存，既快又对缓存友好；代价是弱引用存在时整块内存（含对象空间）要等弱引用也归零才能释放。

### 示例 3：weak_ptr 打破循环引用并安全观察

```cpp
#include <iostream>
#include <memory>
#include <string>

struct Node {
    std::string name;
    std::shared_ptr<Node> next;    // 强引用：拥有
    std::weak_ptr<Node>   prev;    // 弱引用：观察，不增加计数
    ~Node() { std::cout << "析构 " << name << '\n'; }
};

int main() {
    auto a = std::make_shared<Node>();
    auto b = std::make_shared<Node>();
    a->name = "A";
    b->name = "B";
    a->next = b;                   // A 拥有 B
    b->prev = a;                   // B 观察 A，不形成环

    std::cout << a.use_count() << ' ' << b.use_count() << '\n';  // 1 2

    if (auto locked = b->prev.lock())            // 提升为 shared_ptr
        std::cout << "prev = " << locked->name << '\n';

    a.reset();                                   // A 销毁，b->prev 失效
    std::cout << "expired: " << b->prev.expired() << '\n';     // 1
    std::cout << "lock: " << (b->prev.lock() ? "ok" : "null") << '\n';
}
```

**要点**：`weak_ptr` 不参与强引用计数，因此不会延长对象寿命；`lock()` 是线程安全地「提升并检查」的唯一正确方式，不要写成 `if (!w.expired()) w.lock()->...`——两步之间对象可能已被销毁。

### 示例 4：enable_shared_from_this 安全地返回自身

```cpp
#include <iostream>
#include <memory>

class Session : public std::enable_shared_from_this<Session> {
public:
    void start() {
        // 错误写法：std::shared_ptr<Session>(this) 会创建第二个控制块，导致双重释放
        auto self = shared_from_this();          // 正确：共享已有控制块
        std::cout << "use_count = " << self.use_count() << '\n';  // 2
    }                                            // self 析构，计数回到 1
};

int main() {
    auto s = std::make_shared<Session>();        // 对象必须已由 shared_ptr 管理
    s->start();
    // Session 不能是栈对象：shared_from_this() 会抛 std::bad_weak_ptr
}
```

**要点**：`enable_shared_from_this` 内部持有一个 `weak_ptr`，在 `shared_ptr` 构造时被初始化。因此对象必须**先**被 `shared_ptr` 接管（`make_shared` 或 `shared_ptr<T>(new T)`），再调用 `shared_from_this()`；异步回调、观察者注册等场景中，用它把 `this` 安全地传出去。

## 五、常见陷阱与最佳实践

| 陷阱 | 原因 | 正确做法 |
| --- | --- | --- |
| 用同一个裸指针构造两个 `shared_ptr` | 产生两个独立控制块，双重释放 | 从 `make_shared` 开始，或只从一个 `shared_ptr` 拷贝 |
| `shared_ptr<T>(this)` 返回自身 | 同上，第二个控制块 | 继承 `enable_shared_from_this`，用 `shared_from_this()` |
| 双向关系两边都用 `shared_ptr` | 循环引用，计数永不归零 | 按语义一方用 `weak_ptr` |
| `unique_ptr` 按值传参 / 拷贝 | 独占语义不允许拷贝 | 转移用 `std::move`；借用传 `T*` / `T&` |
| 用 `unique_ptr<T>` 管理 `new T[]` | 释放方式不匹配 | 用 `unique_ptr<T[]>` 或 `std::vector` |
| 每次调用都按值传 `shared_ptr` | 原子计数增减，开销可观 | 只读借用传 `const shared_ptr<T>&` |
| 多线程读写同一个 `shared_ptr` 实例 | 计数原子，但指针本身不是原子的 | 每个线程持有自己的副本；共享实例加锁或 `atomic<shared_ptr>`（C++20） |
| 认为 `shared_ptr` 线程安全等于对象线程安全 | 计数安全，对象访问无保护 | 对象内部同步由使用者负责 |

## 六、与其他主题的关系

- **前置**：[new delete、malloc free 的区别](../new%20delete、malloc%20free%20的区别/README.md)——智能指针最终仍通过 `delete` 或自定义删除器释放资源。
- **前置**：[RAII 思想](../../2.%20面向对象编程/RAII%20思想/README.md)——智能指针是 RAII 在堆对象上的标准实现。
- **延伸**：[内存泄漏、悬空指针、循环引用](../内存泄漏、悬空指针、循环引用/README.md)——`weak_ptr` 与所有权设计正是为解决这些问题。
- **延伸**：[拷贝控制：拷贝构造、拷贝赋值、移动构造、移动赋值](../拷贝控制：拷贝构造、拷贝赋值、移动构造、移动赋值/README.md)——智能指针的拷贝 / 移动语义是五法则的范例。
- **延伸**：[右值引用、移动语义、完美转发](../右值引用、移动语义、完美转发/README.md)——`unique_ptr` 的转移依赖移动语义。

## 七、自测与面试追问

1. `unique_ptr` 为什么不能拷贝？它的默认大小是多少？自定义删除器会改变大小吗？
2. `shared_ptr` 的控制块包含哪些内容？`make_shared` 与 `shared_ptr<T>(new T)` 在分配次数和性能上有什么差别？
3. `weak_ptr` 如何知道对象是否还活着？为什么 `lock()` 比 `expired()` + 解引用更安全？
4. 循环引用是如何形成的？请给出父子关系、观察者模式中强弱引用的选择依据。
5. `enable_shared_from_this` 的实现原理是什么？什么情况下调用 `shared_from_this()` 会抛异常？
6. `shared_ptr` 的线程安全边界在哪里？多线程同时拷贝「不同实例」为什么安全，同时读写「同一实例」为什么不安全？
7. 如何用 `shared_ptr` 管理 `FILE*`、socket、锁等非内存资源？`unique_ptr` 的自定义删除器与它有何不同？
