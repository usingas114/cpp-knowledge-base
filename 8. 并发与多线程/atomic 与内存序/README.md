> 所属章节：[8. 并发与多线程](../README.md)｜[返回知识库总目录](../../README.md)

# atomic 与内存序

## 一、定位与解决的问题

`std::atomic` 位于 `<atomic>`，它把「对某个变量的读、写、读-改-写」声明为**原子操作**：其他线程观察到的要么是操作前的值，要么是操作后的值，绝不会看到中间态，也不会构成数据竞争。对单个计数器、标志位、指针这类小对象，原子操作可以避免加锁的开销，是构建无锁数据结构（lock-free data structure）的基石。

但原子性只解决「不会撕裂」，不解决「何时可见、以什么顺序可见」。现代编译器和 CPU 都会重排指令（instruction reordering），x86 相对保守，ARM/PowerPC 的弱内存模型会暴露更多重排。**内存序**（memory order）就是告诉编译器和 CPU「这次原子操作前后允不允许越界重排」的契约：`relaxed` 只保证原子性；`release`/`acquire` 配对建立 happens-before，用于发布数据；`seq_cst` 提供全局单一总顺序，最直观也最贵。

本节的目标不是让你手写无锁队列，而是让你能读懂并正确使用这三种模式：**计数器用 relaxed**、**发布/订阅用 release-acquire**、**拿不准就用默认 seq_cst**。同时要建立一个反直觉的认知：原子变量**不等于**无锁——多个原子操作组合成的「先检查再修改」仍然不是原子的，必须用 CAS 循环或直接加锁。

## 二、核心概念

| 概念 | 说明 | 关键要点 |
| --- | --- | --- |
| `std::atomic<T>` | 对可平凡复制（trivially copyable）类型的原子封装 | 不可拷贝、不可移动，不能直接放进 `std::vector` 值语义容器 |
| `std::atomic_flag` | 标准保证无锁的最简原子布尔 | `test_and_set`/`clear`，可实现自旋锁 |
| `is_lock_free()` | 该类型的操作是否由单条原子指令完成 | 大结构可能退化为内部加锁，性能与语义都值得关注 |
| `load` / `store` | 原子读 / 原子写 | 默认 `seq_cst`；只有它们能带 `relaxed`/`acquire`/`release` |
| `exchange` | 原子替换并返回旧值 | 常用于「取走并复位」、自旋锁释放 |
| `fetch_add` / `fetch_sub` | 原子读-改-写并返回旧值 | `++`/`--`/`+=` 是它们的语法糖 |
| CAS（比较并交换） | 当前值等于期望值时才写入；`weak` 允许伪失败 | `compare_exchange_weak/strong`，失败时把期望值更新为实际值；循环用 `weak` |
| `memory_order_relaxed` | 只保证原子性，不约束前后顺序 | 计数器、统计量、无依赖的独立变量 |
| `memory_order_acquire` | 读操作，之后的读写不能上移到它前面 | 与 release 配对建立 happens-before，订阅数据 |
| `memory_order_release` | 写操作，之前的读写不能下移到它后面 | 与 acquire 配对，发布数据 |
| `memory_order_acq_rel` | 读-改-写操作同时具备两者语义 | 引用计数递减、无锁栈的 push/pop |
| `memory_order_seq_cst` | 默认值，所有原子操作存在全局单一总序 | 最安全也最慢；并发逻辑拿不准就用它 |
| `memory_order_consume` | 依赖序，标准自 C++17 起不推荐使用 | 不要用，用 acquire 代替 |
| ABA 问题 | 值从 A 变 B 又变回 A，CAS 误判没变化 | 指针无锁结构高发，需版本号/ hazard pointer |
| 原子 ≠ 无锁 | 单个操作原子，组合逻辑不原子 | `if (x==0) x=1;` 仍是竞态，需 CAS 或锁 |

## 三、语法速查

```cpp
#include <atomic>

std::atomic<int> counter{0};

// 1. 基本操作
counter.store(10);                        // 原子写
int v = counter.load();                   // 原子读
int old = counter.exchange(0);            // 原子替换，返回旧值
counter.fetch_add(1);                     // 读-改-写，返回旧值
counter.fetch_sub(2, std::memory_order_relaxed);
++counter;  counter += 3;                 // 语法糖，注意仍返回旧值语义

// 2. CAS：失败时 expected 被写成当前值
int expected = 5;
bool ok = counter.compare_exchange_strong(expected, 7);
// ok == false 时 expected 已更新为实际值

// 3. CAS 循环（weak 可能伪失败，因此必须放在循环里）
int cur = counter.load(std::memory_order_relaxed);
while (cur < 100 && !counter.compare_exchange_weak(cur, 100,
                                                   std::memory_order_relaxed)) {}

// 4. 发布/订阅：release 写与 acquire 读配对
std::atomic<bool> ready{false};
std::atomic<int> data{0};
// 生产者：data.store(42, std::memory_order_relaxed);
//         ready.store(true, std::memory_order_release);
// 消费者：while (!ready.load(std::memory_order_acquire)) {}
//         assert(data.load(std::memory_order_relaxed) == 42);

// 5. atomic_flag 自旋锁
std::atomic_flag flag = ATOMIC_FLAG_INIT;     // C++20 起默认就是 clear
while (flag.test_and_set(std::memory_order_acquire)) { /* 自旋 */ }
flag.clear(std::memory_order_release);

// 6. 是否无锁 / 原子指针
bool lf = std::atomic<int>::is_lock_free();
std::atomic<Node*> head{nullptr};
```

## 四、代码示例

### 示例 1：原子计数器

```cpp
#include <atomic>
#include <iostream>
#include <thread>
#include <vector>

std::atomic<long long> counter{0};

int main() {
    std::cout << "is_lock_free: " << counter.is_lock_free() << '\n';

    std::vector<std::thread> ts;
    for (int i = 0; i < 8; ++i)
        ts.emplace_back([] {
            for (int k = 0; k < 100000; ++k)
                counter.fetch_add(1, std::memory_order_relaxed);  // 只计数，无需顺序
        });
    for (auto& t : ts) t.join();

    std::cout << counter.load() << '\n';   // 稳定输出 800000
}
```

**要点**：普通 `long long` 上的 `++` 是「读-改-写」三步，并发时必然丢失更新；`fetch_add` 由硬件保证原子。`relaxed` 已足够，因为这里不需要任何跨变量顺序，只需要计数准确。

### 示例 2：用 atomic_flag 实现自旋锁

```cpp
#include <atomic>
#include <mutex>
#include <thread>

class SpinLock {
public:
    void lock() {
        while (flag_.test_and_set(std::memory_order_acquire)) {
            // 自旋等待；真实实现常插入 __builtin_ia32_pause() 或 yield
        }
    }
    void unlock() {
        flag_.clear(std::memory_order_release);
    }
private:
    std::atomic_flag flag_ = ATOMIC_FLAG_INIT;
};

int main() {
    SpinLock sl;
    int value = 0;
    std::thread t1([&] { std::lock_guard<SpinLock> g(sl); ++value; });
    std::thread t2([&] { std::lock_guard<SpinLock> g(sl); ++value; });
    t1.join();
    t2.join();
    // value == 2
}
```

**要点**：`test_and_set` 用 `acquire`、`clear` 用 `release`，保证临界区内外的读写不被重排出去。自旋锁只适合**临界区极短**的场景；一旦持锁线程被抢占，其他线程会空烧 CPU，通常还不如 `std::mutex`。`SpinLock` 满足 BasicLockable，所以能直接配 `lock_guard`。

### 示例 3：CAS 循环实现无锁最大值

```cpp
#include <atomic>
#include <iostream>

int atomicMax(std::atomic<int>& a, int candidate) {
    int cur = a.load(std::memory_order_relaxed);
    while (cur < candidate &&
           !a.compare_exchange_weak(cur, candidate,
                                    std::memory_order_relaxed)) {
        // 失败时 cur 已被更新为当前最新值，直接进入下一轮比较
    }
    return a.load(std::memory_order_relaxed);
}

int main() {
    std::atomic<int> a{0};
    atomicMax(a, 5);
    atomicMax(a, 3);     // 不变
    std::cout << a.load() << '\n';   // 5
}
```

**要点**：`compare_exchange_weak` 可能「明明相等却失败」，所以必须放在循环里；它的好处是失败时自动把 `cur` 更新为最新值，循环因此不需要重新 `load`。`strong` 版本不会伪失败，适合不需要重试的场景。

### 示例 4：relaxed 的错误与 release/acquire 的修复

```cpp
#include <atomic>
#include <cassert>
#include <thread>

int payload = 0;                                  // 普通变量
std::atomic<bool> ready{false};

void producer() {
    payload = 42;
    ready.store(true, std::memory_order_release); // 之前的所有写对它可见
}

void consumer() {
    while (!ready.load(std::memory_order_acquire)) {} // 之后的所有读不会被上移
    assert(payload == 42);                        // 保证成立
}

int main() {
    std::thread p(producer);
    std::thread c(consumer);
    p.join();
    c.join();
}
```

**要点**：若把两处都换成 `relaxed`，编译器或 CPU 可以把 `payload = 42` 重排到 `ready.store` 之后，消费者就可能看到 `ready == true` 而 `payload == 0`，同时构成数据竞争（未定义行为）。release/acquire 配对恰好建立「写 payload → 写 ready」与「读 ready → 读 payload」之间的顺序。

## 五、常见陷阱与最佳实践

| 陷阱 | 原因 | 正确做法 |
| --- | --- | --- |
| 以为原子变量让复合操作也原子 | `if (x == 0) x = 1;` 是「读+写」两次原子操作 | 用 CAS 循环，或直接加锁 |
| 用 `volatile` 做线程同步 | `volatile` 不提供原子性，也不建立 happens-before | 用 `std::atomic`，必要时加 `atomic_thread_fence` |
| 所有原子操作都堆 `seq_cst` | 全局总序需要内存栅栏，高竞争下开销明显 | 计数用 relaxed，发布/订阅用 release/acquire |
| 过早使用 `relaxed` | 看不到重排导致的偶发 bug，测试机难以复现 | 先用 seq_cst 保证正确，再按需放松并配 TSan 验证 |
| CAS 不放在循环里 | `weak` 允许伪失败，一次失败就丢更新 | 一律 `while (!cas(...)) {}`，`cur` 由 CAS 自动更新 |
| 无锁结构忽略 ABA | 值变成旧值后 CAS 误判「没变过」 | 加版本号（tagged pointer）、用 hazard pointer/RCU |
| 对含指针的大结构用 `atomic` | 需要内部锁，且指针语义不等于对象生命周期安全 | 用锁保护结构，或使用成熟的无锁库 |
| 认为原子指针能安全删除对象 | 读线程可能正在解引用，删除即悬空 | 用 `shared_ptr` + `atomic_load/atomic_store`（C++20 的 `atomic<shared_ptr>`） |
| 自旋锁用于长临界区 | 空转消耗 CPU，还会拖慢持锁线程 | 临界区短或线程数少时才自旋，否则用 `std::mutex` |

## 六、与其他主题的关系

- **前置**：[线程基础](../线程基础/README.md)——先有并发执行流，才需要原子性。
- **前置**：[mutex、lock_guard、unique_lock](../mutex、lock_guard、unique_lock/README.md)——锁与原子是两条互补的同步路径，先理解互斥再理解无锁。
- **延伸**：[future、promise、async](../future、promise、async/README.md)——标准库内部用原子与条件变量实现共享状态。
- **延伸**：[线程池基础](../线程池基础/README.md)——原子计数器常用于统计已完成任务数。
- **延伸**：[数据竞争、死锁、并发安全](../数据竞争、死锁、并发安全/README.md)——数据竞争的定义、可见性与重排的系统化讨论。
- **跨章**：[现代 C++ 特性](../../6.%20现代%20C++%20特性/README.md)——移动语义与 `atomic<shared_ptr>` 等新设施。
- **跨章**：[性能优化与底层知识](../../10.%20性能优化与底层知识/README.md)——缓存一致性协议、内存屏障与伪共享的硬件基础。

## 七、自测与面试追问

1. 为什么对普通 `int` 的 `++` 在并发下会丢失更新，而 `std::atomic<int>` 的 `++` 不会？
2. `std::atomic` 能保证「检查后再设置」这类逻辑原子吗？请举反例并给出修复方案。
3. `compare_exchange_weak` 和 `strong` 的区别是什么？为什么循环里推荐用 `weak`？失败时 `expected` 会怎样？
4. 六种 `memory_order` 分别适用于什么场景？`relaxed` 到底保证了什么、没保证什么？
5. release/acquire 为什么能建立 happens-before？请用一个「发布数据」的例子说明。
6. 什么是 ABA 问题？它在无锁栈中如何触发，有哪些常见解法？
7. `volatile` 和 `std::atomic` 的本质区别是什么？为什么 `volatile` 不能用于线程同步？
8. 既然原子操作比锁轻，为什么工程中仍大量使用 `std::mutex`？
