> 所属章节：[7. 异常处理与错误管理](../README.md)｜[返回知识库总目录](../../README.md)

# 异常安全

## 一、定位与解决的问题

「异常安全」（exception safety）回答的不是「怎样不抛异常」，而是：**一个操作中途抛出异常时，程序还剩下什么**。合格的目标有三条：不泄漏资源、不破坏对象的不变式（invariant）、不留下「改了一半」的中间状态。C++ 把这种性质分成三个保证级别——基本保证（basic guarantee）、强保证（strong guarantee）、不抛保证（nothrow guarantee），它们是评价每个函数、每个容器异常行为的统一语言。

异常安全不依赖 `catch` 写得多，而依赖资源管理方式：只要资源由 RAII 对象持有、多步修改按「先构造后提交」组织，即使调用栈被异常展开，程序也能保持合格状态。反过来，裸 `new`、手写 `delete`、先释放后分配、在构造函数体里申请多个资源，都是反面教材。本篇的三个关键词是：**RAII**（谁持有资源，谁负责在展开时释放）、**copy-and-swap**（一次拷贝 + 一次不抛的交换实现赋值强保证）、**事务式修改**（把可能失败的工作放在临时对象上，最后用 `swap` 提交）。

## 二、核心概念

| 概念 | 说明 | 关键要点 |
| --- | --- | --- |
| 异常安全 | 异常抛出后，对象与程序仍满足的一组性质 | 是设计目标，不等于「不抛异常」 |
| 基本保证 | 失败后对象仍有效、无资源泄漏，但状态可能已改变 | 最低要求；每个操作都应至少达到 |
| 强保证 | 操作要么成功，要么回到调用前状态（commit-or-rollback） | 事务语义；赋值、插入常用 |
| 不抛保证 | 操作承诺不抛异常 | 析构、`swap`、`noexcept` 移动 |
| RAII | 资源由局部对象持有，生命周期与作用域绑定 | 栈展开时自动清理，是异常安全的基石 |
| 先构造后提交 | 在临时对象/副本上完成可能失败的工作，最后用不抛操作交换 | 把「失败点」集中在提交之前 |
| copy-and-swap | 先拷贝出副本，再与 `*this` 交换 | 赋值强保证 + 自赋值安全 |
| `swap` 与 `noexcept` | `swap` 只交换内部指针/成员，本身不应失败 | 必须标 `noexcept`，否则提交步骤可能抛 |
| 事务式修改 | 把多步修改组织成 prepare / commit 两段 | 避免「部分更新」被外部观察到 |
| 容器的异常保证 | 不同操作、不同元素类型下保证不同，如 `vector` 重分配 | 与元素的 `noexcept` 移动强相关 |
| 构造函数中抛异常 | 已构造成员按逆序析构；对象本身未构造；`new` 内存自动释放 | 成员用 RAII，避免构造函数体内裸 `new` |
| 析构函数抛异常 | C++11 起默认 `noexcept`；展开中抛出 → `std::terminate` | 内部捕获并记录，不要外抛 |
| 赋值与自赋值 | 先释放自身资源再读源对象，自赋值会读已释放内存 | copy-and-swap 或先做自检 |

## 三、语法速查

```cpp
#include <utility>
#include <vector>
// 1. 用文档承诺每个函数的保证级别
class Widget {
public:
    Widget(const Widget&);              // 强保证：失败则 *this 不变、无泄漏
    Widget& operator=(const Widget&);   // 强保证
    void transform();                   // 基本保证：失败后仍有效，内容可能变化
    void commit() noexcept;             // 不抛保证
    ~Widget() noexcept;                 // 析构默认就是 noexcept
private:
    std::vector<int> data_;
};
// 2. copy-and-swap：一次可能失败的拷贝 + 一次不抛的交换
Widget& Widget::operator=(const Widget& other) {
    Widget tmp(other);      // ① 可能抛：*this 未动
    swap(tmp);              // ② noexcept：提交
    return *this;
}
// 3. 事务式修改：在副本上做全部可能失败的工作
void update() {
    auto next = data_;              // ① 可能抛 bad_alloc
    next.push_back(compute());      // ② 可能抛 bad_alloc
    data_.swap(next);               // ③ noexcept 提交
}
```

## 四、代码示例

### 示例 1：copy-and-swap 实现赋值强保证

```cpp
#include <iostream>
#include <string>
#include <utility>
class Widget {
public:
    explicit Widget(std::string name, int value = 0)
        : name_(std::move(name)), value_(value) {}
    Widget(const Widget&) = default;
    Widget(Widget&&) noexcept = default;
    Widget& operator=(const Widget& other) {
        Widget tmp(other);   // ① 拷贝失败时 *this 完全不变
        swap(tmp);           // ② 只做 noexcept 交换
        return *this;
    }
    Widget& operator=(Widget&& other) noexcept { swap(other); return *this; }
    void swap(Widget& other) noexcept {
        using std::swap;
        swap(name_, other.name_);
        swap(value_, other.value_);
    }
    const std::string& name() const { return name_; }
private:
    std::string name_;
    int value_ = 0;
};
int main() {
    Widget a("a", 1), b("b", 2);
    a = a;                                // 自赋值也安全
    a = b;
    std::cout << a.name() << '\n';
}
```

传统写法「先清空自己的资源，再拷贝对方」有两个坑：自赋值时源对象可能就是自己，资源已经没了；拷贝中途抛异常时 `*this` 处于半销毁状态，连基本保证都不满足。copy-and-swap 把可能失败的步骤全部提前到临时对象，真正修改 `*this` 的只有不抛的 `swap`。

### 示例 2：构造函数抛异常不会泄漏已构造成员

```cpp
#include <memory>
#include <stdexcept>
#include <string>
class Connection {
public:
    explicit Connection(std::string host) : host_(std::move(host)) {
        if (host_.empty())
            throw std::invalid_argument("host 不能为空");   // host_ 已构造，会被析构
        handle_ = std::make_unique<int>(42);                 // 资源交给 RAII 成员
        if (*handle_ != 42)
            throw std::runtime_error("握手失败");            // handle_ 自动释放
    }
private:
    std::string host_;                // 已构造 → 异常时自动析构
    std::unique_ptr<int> handle_;     // 已构造 → 异常时自动释放
};
```

构造函数抛异常时，对象本身没有构造完成，但**已经构造完成的成员**会按逆序析构，`operator new` 拿到的内存也会自动释放。真正危险的是在构造函数体内裸 `new`：第二个资源申请失败时，第一个资源没有 RAII 保护，就泄漏了。

### 示例 3：事务式修改保证「全做或全不做」

```cpp
#include <cstddef>
#include <stdexcept>
#include <vector>
class Inventory {
public:
    // 强保证：要么全部打折成功，要么价格表保持原样
    void applyDiscount(double rate) {
        if (rate < 0.0 || rate > 1.0)          // ① 先校验，再修改
            throw std::invalid_argument("rate 越界");
        std::vector<int> next = prices_;       // ② 可能抛 bad_alloc，prices_ 未变
        for (int& p : next)
            p = static_cast<int>(p * (1.0 - rate));
        prices_.swap(next);                    // ③ noexcept 提交
    }
    // 先预留容量，再填充；填充阶段对 int 不抛
    void reserveThenFill(std::size_t n) {
        prices_.reserve(n);                    // ① reserve 自身提供强保证
        for (std::size_t i = 0; i < n; ++i)
            prices_.push_back(static_cast<int>(i));
    }
private:
    std::vector<int> prices_{100, 200, 300};
};
```

两种写法是同一思路：把可能失败的操作全部放在「提交」之前。注意 `reserveThenFill` 的强保证依赖元素类型 `int` 的 `push_back` 不抛；对会抛异常的元素类型，第二步就可能失败，此时只能退化为基本保证或需要额外的回滚逻辑。

### 示例 4：元素移动是否 `noexcept` 决定容器的强保证代价

```cpp
#include <iostream>
#include <vector>
struct ThrowingMove {
    ThrowingMove() = default;
    ThrowingMove(const ThrowingMove&) { std::cout << "copy\n"; }
    ThrowingMove(ThrowingMove&&) { std::cout << "move\n"; }        // 未标 noexcept
};
struct NoThrowMove {
    NoThrowMove() = default;
    NoThrowMove(const NoThrowMove&) { std::cout << "copy\n"; }
    NoThrowMove(NoThrowMove&&) noexcept { std::cout << "move\n"; } // 承诺不抛
};
int main() {
    std::vector<ThrowingMove> a;
    a.reserve(1);
    a.emplace_back();
    a.emplace_back();    // 扩容：move 可能抛，实现改用 copy 维持强保证 → 输出 copy
    std::vector<NoThrowMove> b;
    b.reserve(1);
    b.emplace_back();
    b.emplace_back();    // 扩容：move 是 noexcept → 输出 move
}
```

`vector` 重分配要把旧元素搬到新内存。若移动构造可能抛异常，搬到一半失败会让旧缓冲区处于「元素已被部分移走」的状态而无法回滚；因此标准库实现用 `std::move_if_noexcept` 选择拷贝（拷贝失败时旧缓冲区完好）。给移动构造加 `noexcept` 不只是性能问题，它直接决定容器能否廉价地维持强保证（见 [noexcept](../noexcept/README.md)）。

### 示例 5：析构函数中抛异常会终止程序

```cpp
#include <iostream>
#include <stdexcept>
class GoodDestructor {
public:
    ~GoodDestructor() noexcept {
        try {
            flush();                 // 可能失败的操作
        } catch (const std::exception& e) {
            // 析构函数不能把异常交给调用方：记录后吞掉
            std::cerr << "析构时忽略异常: " << e.what() << '\n';
        }
    }
private:
    void flush() { throw std::runtime_error("磁盘写失败"); }
};
class BadDestructor {
public:
    ~BadDestructor() {
        // throw std::runtime_error("flush 失败");   // 错误：默认 noexcept，抛即 terminate
    }
};
int main() {
    { GoodDestructor g; }    // 输出忽略信息，正常退出
    // BadDestructor b;      // 若启用上面的 throw，程序直接 std::terminate
}
```

析构函数默认是 `noexcept` 的。若它向外抛异常，异常从 `noexcept` 边界逃出会直接 `std::terminate`；如果这个析构发生在栈展开途中（已有异常正在传播），等于第二个异常同时存在，同样终止。正确做法是在析构内部处理失败：记录、降级、吞掉，绝不外抛。

## 五、常见陷阱与最佳实践

| 陷阱 | 原因 | 正确做法 |
| --- | --- | --- |
| 先释放自身资源再申请新资源 | 申请失败后对象既没有旧资源也没有新资源 | 先构造临时对象，再 `swap`/替换指针 |
| 构造函数体内裸 `new` 多个资源 | 后一个失败时前一个没有 RAII 保护 | 成员用 `unique_ptr`，或局部守卫持有 |
| 在析构函数中抛异常 | 默认 `noexcept`；栈展开中二次异常 → `terminate` | 内部 `try/catch`，记录后吞掉 |
| 赋值运算符不处理自赋值 | 先销毁自己再读源对象 → 未定义行为 | copy-and-swap 或先判 `this != &other` |
| `swap` 没有标 `noexcept` | 提交步骤可能抛，强保证破功 | 实现成员 `swap` 并标 `noexcept` |
| 依赖 `vector` 的强保证，但元素 move 非 `noexcept` | 实现退回拷贝（性能）或只给基本保证 | 给移动构造/赋值补 `noexcept` |
| 把「有效但未指定」的状态当正常状态继续用 | 基本保证不承诺具体内容 | 失败后立即 `reset`/重建不变式 |
| 多步全局/成员状态逐条修改 | 中途异常留下不一致 | 组织成 prepare/commit，最后一步不抛 |
| 认为「不抛异常的函数」就异常安全 | 没有失败路径也可能破坏状态 | 明确每个函数的保证级别并测试异常路径 |

## 六、与其他主题的关系

- **前置**：[第 2 章 面向对象编程](../../2.%20面向对象编程/README.md)——特殊成员函数、RAII 思想、继承与虚析构。
- **前置**：[第 3 章 内存管理与资源管理](../../3.%20内存管理与资源管理/README.md)——智能指针、拷贝控制、移动语义是异常安全的实现工具。
- **前置**：[第 4 章 标准库与 STL](../../4.%20标准库与%20STL/README.md)——容器的异常保证由标准规定，使用前要查清级别。
- **前置**：[try/catch/throw](../try、catch、throw/README.md)——栈展开是 RAII 在异常路径上生效的机制。
- **延伸**：[noexcept](../noexcept/README.md)——移动构造的 `noexcept` 决定容器强保证的代价。
- **延伸**：[错误码、optional、expected 等错误处理方式](../错误码、optional、expected%20等错误处理方式/README.md)——不抛异常的错误处理同样要保证状态可控。
- **延伸**：[第 8 章 并发与多线程](../../8.%20并发与多线程/README.md)——锁守卫（`lock_guard`）的异常安全与临界区回滚。

## 七、自测与面试追问

1. 异常安全的基本保证、强保证、不抛保证分别是什么？各举一个标准库操作作为例子。
2. 为什么说 RAII 是异常安全的基础？栈展开时哪些对象会被析构、哪些不会？
3. copy-and-swap 为什么能同时解决自赋值和「赋值中途失败」？它对 `swap` 有什么要求？
4. 构造函数抛异常时，已构造的成员、正在构造的对象本身、`operator new` 的内存分别会怎样？
5. 为什么析构函数里抛异常会导致 `std::terminate`？如果确实要记录失败该怎么做？
6. `vector` 重分配时为什么有时移动、有时拷贝？这与元素的 `noexcept` 移动构造有什么关系？
7. 一个函数只提供基本保证，调用方该如何安全使用？如何把基本保证升级为强保证？
8. 多步修改（例如两个容器同时更新）如何做到事务式提交？失败时如何回滚？
