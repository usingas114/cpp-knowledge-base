> 所属章节：[8. 并发与多线程](../README.md)｜[返回知识库总目录](../../README.md)

# mutex、lock_guard、unique_lock

## 一、定位与解决的问题

多个线程读写同一块数据时，只要没有同步措施，就会构成**数据竞争**（data race），而 C++ 标准明确规定数据竞争是未定义行为。互斥量（mutex，mutual exclusion）是标准库给出的第一层保护：同一时刻只允许一条线程进入临界区（critical section），并且加锁/解锁之间隐式建立 happens-before 关系，让一个线程的写入对另一个线程可见。

裸 `lock()`/`unlock()` 有两个致命缺陷：一是在异常或提前 `return` 的路径上容易漏解锁；二是多把锁的获取顺序不当时会死锁。于是标准库提供了三种 RAII 包装——`std::lock_guard`（最简，构造加锁析构解锁）、`std::unique_lock`（可移动、可延迟、可手动解锁，是条件变量的搭档）、`std::scoped_lock`（C++17，一次锁多把并内置死锁避免算法）。

本节要解决的核心问题其实是四个：**怎么保证一定解锁**、**怎么避免多锁死锁**、**锁该保护多大范围**、**怎么不把保护漏到锁外**。最后一点最隐蔽——返回一个受保护对象的引用，锁在返回的瞬间就失效了，等于白锁。

## 二、核心概念

| 概念 | 说明 | 关键要点 |
| --- | --- | --- |
| `std::mutex` | 最基本的互斥量，提供 `lock`/`unlock`/`try_lock` | 不可重入、不可拷贝；重复加锁即死锁 |
| `std::recursive_mutex` | 同一线程可重复加锁，内部计数 | 能不用就不用，它通常掩盖了调用链设计问题 |
| `std::timed_mutex` | 支持 `try_lock_for`/`try_lock_until` | 用于「等不到就退让」的场景，可打破死锁 |
| `std::shared_mutex` | C++17 读写锁，`shared`/`exclusive` 两种模式 | 读多写少才有收益；写锁仍是独占 |
| `std::lock_guard` | 构造即加锁、析构即解锁的最简 RAII | 不可移动、不能提前解锁、不能 `defer` |
| `std::unique_lock` | 更灵活的锁守卫，独占所有权 | 可移动、可延迟加锁、可手动解锁；条件变量强制要求 |
| `std::scoped_lock` | C++17 变参 RAII，一次锁多把互斥量 | 内部调用 `std::lock` 的算法避免死锁，多锁首选 |
| 死锁避免算法 | 先全部 `try_lock`，失败则全部释放后重试 | `std::scoped_lock`/`std::lock` 的标准实现思路 |
| 锁粒度 | 临界区覆盖的代码与数据范围 | 只保护必要数据，耗时 IO 与分配应放在锁外 |
| 保护逃逸 | 把受保护对象的引用/指针暴露到锁外 | 锁随作用域结束，外部访问不再受保护 |
| 锁与 `const` | `const` 成员函数也可能修改缓存/统计量 | 互斥量成员声明为 `mutable`，读写都加锁 |
| RAII | 资源的获取即初始化，析构自动释放 | 保证异常路径同样解锁，这是守卫唯一不可替代的价值 |

## 三、语法速查

```cpp
#include <mutex>
#include <shared_mutex>   // C++17

// 1. lock_guard：最简守卫，构造加锁、析构解锁
std::mutex m;
{
    std::lock_guard<std::mutex> g(m);   // C++17 可简写 std::lock_guard g(m);
    // 临界区
}                                       // 离开作用域自动解锁，异常路径也安全

// 2. unique_lock：可延迟、可移动、可手动控制
std::unique_lock<std::mutex> ul1(m);                    // 立即加锁
std::unique_lock<std::mutex> ul2(m, std::defer_lock);   // 先不加锁
ul2.lock();                                             // 稍后手动加
ul2.unlock();                                           // 提前解锁（换锁顺序/降粒度）
std::unique_lock<std::mutex> ul3(std::move(ul2));       // 可移动，锁所有权随之转移

// 3. 非阻塞尝试
if (m.try_lock()) { /* 拿到了 */ m.unlock(); }
std::unique_lock<std::mutex> ul4(m, std::try_to_lock);
if (ul4.owns_lock()) { /* 拿到锁 */ }

// 4. C++17 scoped_lock：一次锁多个，自动规避死锁
std::mutex m1, m2;
{
    std::scoped_lock lk(m1, m2);   // 等价于 std::lock(m1, m2) + RAII 守卫
}

// 5. 超时锁：等不到就放弃
std::timed_mutex tm;
std::unique_lock<std::timed_mutex> ul5(tm, std::defer_lock);
if (ul5.try_lock_for(std::chrono::milliseconds(100))) { /* ... */ }

// 6. C++17 读写锁
std::shared_mutex rw;
// 读：std::shared_lock<std::shared_mutex> rl(rw);
// 写：std::unique_lock<std::shared_mutex> wl(rw);
```

## 四、代码示例

### 示例 1：lock_guard 保护共享计数器

```cpp
#include <iostream>
#include <mutex>
#include <thread>
#include <vector>

class Counter {
public:
    void increment() {
        std::lock_guard<std::mutex> g(m_);   // 异常安全：析构必解锁
        ++value_;
    }
    int value() const {
        std::lock_guard<std::mutex> g(m_);   // const 函数也要加锁 → m_ 声明为 mutable
        return value_;
    }
private:
    mutable std::mutex m_;
    int value_ = 0;
};

int main() {
    Counter c;
    std::vector<std::thread> ts;
    for (int i = 0; i < 8; ++i)
        ts.emplace_back([&] { for (int k = 0; k < 10000; ++k) c.increment(); });
    for (auto& t : ts) t.join();
    std::cout << c.value() << '\n';          // 稳定输出 80000
}
```

**要点**：不加锁时 `++value_` 是「读-改-写」三步，两条线程交错就可能丢失更新；加锁后结果确定。`mutable` 是因为 `value() const` 也要修改互斥量的加锁状态。

### 示例 2：unique_lock 的延迟加锁与提前解锁

```cpp
#include <mutex>
#include <vector>

std::mutex mtx;
std::vector<int> data;

void pushAll(const std::vector<int>& in) {
    std::unique_lock<std::mutex> lk(mtx, std::defer_lock); // 先创建，后加锁
    std::vector<int> staging = in;                          // 锁外做可能抛异常的拷贝
    lk.lock();                                             // 只保护必要部分
    data.insert(data.end(), staging.begin(), staging.end());
    lk.unlock();                                           // 提前释放，缩短临界区
    // 锁外继续做后处理
}
```

**要点**：`defer_lock` 把「构造」和「加锁」拆开，让你能在加锁前完成准备工作，或按固定顺序加多把锁。`unlock()` 之后 `unique_lock` 仍析构但不重复解锁（`owns_lock() == false`）。

### 示例 3：scoped_lock 一次锁两把，避免死锁

```cpp
#include <mutex>
#include <stdexcept>
#include <string>

class Account {
public:
    explicit Account(int balance) : balance_(balance) {}
    int balance() const {
        std::lock_guard<std::mutex> g(m_);   // 读也要加锁
        return balance_;
    }

    static void transfer(Account& from, Account& to, int amount) {
        if (&from == &to) return;
        std::scoped_lock lk(from.m_, to.m_);   // 内部用 try-and-back-off，顺序无关
        if (from.balance_ < amount) throw std::runtime_error("余额不足");
        from.balance_ -= amount;
        to.balance_ += amount;
    }
private:
    mutable std::mutex m_;
    int balance_;
};
```

**要点**：若手工 `lock(from.m_); lock(to.m_);`，两个方向的转账并发执行就会互相等待，形成死锁。`std::scoped_lock`（或 C++11 的 `std::lock`）用「全部 try_lock，失败就全释放重试」的算法打破循环等待；`std::scoped_lock` 还要求你传入的互斥量类型不一致也行（变参模板）。

### 示例 4：保护逃逸——锁白加了

```cpp
#include <mutex>
#include <string>
#include <vector>

class BadStore {
public:
    std::string& name() {                    // 错误：引用逃出锁外
        std::lock_guard<std::mutex> g(m_);
        return name_;                        // 锁在 return 后立刻失效
    }
private:
    std::mutex m_;
    std::string name_ = "default";
};

class GoodStore {
public:
    std::string name() const {               // 正确：返回值拷贝
        std::lock_guard<std::mutex> g(m_);
        return name_;
    }
    void setName(std::string v) {
        std::lock_guard<std::mutex> g(m_);
        name_ = std::move(v);
    }
private:
    mutable std::mutex m_;
    std::string name_;
};

// 用法对比：bad.name() = "x"; 这条写入完全不受锁保护
```

**要点**：判断保护是否逃逸，看函数返回的是**值的拷贝**还是**引用/指针/迭代器**。返回 `const T&`、`T*`、`std::vector<T>::iterator` 都属于逃逸；如果确实要暴露，就必须让调用方自己持锁，或改用回调式接口（在锁内把处理逻辑执行完）。

## 五、常见陷阱与最佳实践

| 陷阱 | 原因 | 正确做法 |
| --- | --- | --- |
| 手工 `lock`/`unlock` 漏路径 | 异常、提前 `return` 导致漏解锁，其他线程永久阻塞 | 一律用 `lock_guard`/`unique_lock`/`scoped_lock` |
| 返回受保护对象的引用 | 锁在返回瞬间失效，外部读写完全无保护 | 返回值拷贝；必须暴露时改用「持锁回调」接口 |
| 同一把非递归锁重复加锁 | `std::mutex` 不可重入，同线程二次加锁即死锁 | 缩小临界区、拆分 `_locked` 私有函数；不要靠 `recursive_mutex` 掩盖 |
| 多把锁加锁顺序不一致 | 循环等待形成，A 等 B、B 等 A | 用 `std::scoped_lock`/`std::lock`，或全局固定加锁顺序 |
| 持锁执行耗时操作 | 阻塞 IO、日志刷盘、大对象拷贝都拖长临界区 | 锁外准备数据，锁内只做内存写入 |
| 只给写加锁、读不加锁 | 读到撕裂值（torn read）或未定义行为 | 所有访问路径统一加锁，读也要加 |
| 用 `recursive_mutex` 解决所有重入 | 计数式锁掩盖了调用链不清晰的问题 | 重构为「公开函数加锁 + 私有函数假定已加锁」 |
| `const` 成员函数忘了加锁 | 只读函数也可能读并发写的数据 | `mutable std::mutex` + 读写都加锁 |
| 把 `lock_guard` 按值传参 | `lock_guard` 不可拷贝、不可移动 | 传引用 `lock_guard&`，或用 `unique_lock` 移动 |

## 六、与其他主题的关系

- **前置**：[线程基础](../线程基础/README.md)——先理解线程的创建与 join，才谈得上共享数据。
- **前置**：[内存管理与资源管理](../../3.%20内存管理与资源管理/README.md)——RAII 是三种锁守卫的共同原理。
- **延伸**：[condition_variable](../condition_variable/README.md)——条件变量的 `wait` 必须接收 `unique_lock`，这是它不可替代的接口约束。
- **延伸**：[atomic 与内存序](../atomic%20与内存序/README.md)——当临界区只是单个计数器时，原子操作可以免锁。
- **延伸**：[线程池基础](../线程池基础/README.md)——任务队列本质上是「互斥量 + 条件变量」的组合。
- **延伸**：[数据竞争、死锁、并发安全](../数据竞争、死锁、并发安全/README.md)——死锁四条件与锁顺序的系统化讨论。
- **跨章**：[性能优化与底层知识](../../10.%20性能优化与底层知识/README.md)——锁竞争、缓存行乒乓与伪共享的开销来源。

## 七、自测与面试追问

1. `lock_guard` 与 `unique_lock` 的核心区别是什么？什么场景必须用 `unique_lock`？
2. 为什么条件变量只能配 `unique_lock`，不能配 `lock_guard`？
3. `std::scoped_lock` 是如何在不规定加锁顺序的前提下避免死锁的？请描述其算法。
4. 举一个「保护逃逸」的例子，并说明为什么 `return` 一个引用时锁就失效了。
5. `std::recursive_mutex` 能解决什么问题？为什么大多数场合应该避免使用它？
6. 什么是锁的粒度？临界区过大和过小分别有什么代价？
7. `try_lock` 与 `lock` 在实现和使用语义上有什么不同？如何用 `try_lock_for` 实现退让式防死锁？
8. `std::shared_mutex` 在读多写少场景一定更快吗？举出它反而更慢的情形。
