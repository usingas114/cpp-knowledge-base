> 所属章节：[8. 并发与多线程](../README.md)｜[返回知识库总目录](../../README.md)

# 数据竞争、死锁、并发安全

## 一、定位与解决的问题

前面几节给了工具：线程、互斥量、条件变量、原子操作、任务式并发、线程池。这一节把它们收束成一张**错误分类表**与一套**设计原则**。并发 bug 的共同特点是「概率性、难复现、单核测试机掩盖问题」：数据竞争是未定义行为，可能表现成随机崩溃、读到一半的数据、甚至看似正常；死锁可能几个月才在现场触发一次；可见性缺失在 x86 上几乎测不出来，换到 ARM 立刻崩。

因此核心认知是：**并发正确性无法靠测试保证**，只能靠设计约束（不共享 / 只读共享 / 消息传递）、协议约束（锁顺序、原子操作规范）和工具辅助（ThreadSanitizer、压力测试）。本节按「识别 → 定位 → 防御」的顺序覆盖五类问题：数据竞争与竞态条件、可见性与重排、死锁/活锁/饥饿、伪共享，以及并发安全的设计原则。

## 二、核心概念

| 概念 | 说明 | 关键要点 |
| --- | --- | --- |
| 数据竞争 | 两线程并发访问同一内存位置、至少一个写、且无同步 | 标准规定为**未定义行为**，不是「偶尔读错」 |
| 竞态条件 | 结果依赖不可控的执行时序 | 不等于数据竞争：`check-then-act` 即使每步原子也有竞态 |
| 原子性 | 操作不可被观察到中间态 | 复合逻辑需锁或 CAS 循环保护 |
| 可见性 | 一个线程的写何时对另一线程可见 | 无同步时可能永远读到旧值 |
| 指令重排 | 编译器与 CPU 调整执行顺序 | 用 `memory_order` 或锁建立顺序约束 |
| happens-before | 跨线程的偏序关系 | 锁的释放→获取、release→acquire 都能建立 |
| 死锁 | 各方互相等待资源，均无法推进 | 四条件同时成立才可能发生 |
| 死锁四条件 | 互斥、持有并等待、不可抢占、循环等待 | 破坏任意一条即可预防 |
| 活锁 | 线程不断重试却无法推进 | 随机退避、优先级或公平调度 |
| 饥饿 | 某线程长期得不到 CPU/锁 | 公平锁、FIFO 队列、限制任务时长 |
| 伪共享 | 不同变量的写落在同一缓存行 | 缓存行间无效化风暴，`alignas(64)` 缓解 |
| 不可变数据 | 发布后不再修改的共享数据 | 只读共享无需同步，最彻底的安全 |
| 消息传递 | 线程间传值而不共享内存 | 队列/channel 把共享变为所有权转移 |
| 线程安全等级 | 不可变、线程安全、条件安全、非线程安全 | 对外文档必须写明属于哪一级 |
| 竞态检测 | ThreadSanitizer、Helgrind、压力测试 | 动态检测有漏报，不能替代设计 |

## 三、语法速查

```cpp
#include <atomic>
#include <mutex>

// 1. 固定锁序：给资源编号，永远按编号从小到大加锁
// std::scoped_lock lk(m_low, m_high);   // 一次锁多把，内部避免死锁

// 2. 超时退让：等不到就放弃，避免无限等待
// std::unique_lock<std::timed_mutex> lk(tm, std::defer_lock);
// if (!lk.try_lock_for(std::chrono::milliseconds(50))) { /* 退让重试 */ }

// 3. 伪共享：让热点计数器各自独占缓存行
struct alignas(64) PaddedCounter {
    std::atomic<long long> value{0};
};

// 4. 只读共享：发布后不再修改，读取无需加锁
// auto cfg = std::make_shared<const Config>(...);

// 5. 一次性初始化（替代易错的 double-checked locking）
// std::once_flag flag;
// std::call_once(flag, [] { init(); });
// C++11 起函数内 static 局部变量的初始化本身就是线程安全的

// 6. 原子变量保护的是单个操作，不是一段逻辑
// if (x.load() > 0) x.fetch_sub(1);   // 仍有 check-then-act 竞态
```

## 四、代码示例

### 示例 1：数据竞争与 check-then-act 竞态

```cpp
#include <iostream>
#include <mutex>
#include <thread>
#include <vector>

int counter = 0;                       // 错误示范：无同步的共享变量
std::mutex m;

int stock = 1;                         // 库存

void raceIncrement() {
    for (int i = 0; i < 100000; ++i) ++counter;   // 数据竞争 → 未定义行为
}

bool buyUnsafe() {
    if (stock > 0) {                   // 检查
        --stock;                       // 使用：两步之间可能被其他线程插入
        return true;
    }
    return false;
}

bool buySafe() {                       // 正确：检查与修改在同一临界区内
    std::lock_guard<std::mutex> g(m);
    if (stock > 0) {
        --stock;
        return true;
    }
    return false;
}

int main() {
    std::vector<std::thread> ts;
    for (int i = 0; i < 4; ++i) ts.emplace_back(raceIncrement);
    for (auto& t : ts) t.join();
    std::cout << counter << '\n';      // 结果不确定，可能小于 400000
}
```

**要点**：`++counter` 是「读-改-写」三步，并发交错导致丢失更新，且属于未定义行为（不只是结果偏小）。`buyUnsafe` 的每一步单独看都很快，但「检查」与「使用」之间的间隙足以让另一线程插入，形成超卖——即使把 `stock` 换成 `std::atomic<int>`，这个竞态仍然存在。

### 示例 2：死锁与两种修复

```cpp
#include <chrono>
#include <mutex>
#include <thread>

std::mutex m1, m2;

void deadlockA() {
    std::lock_guard<std::mutex> a(m1);
    std::this_thread::sleep_for(std::chrono::milliseconds(1));   // 放大时间窗口
    std::lock_guard<std::mutex> b(m2);    // 等 B 释放 m2
}

void deadlockB() {
    std::lock_guard<std::mutex> b(m2);
    std::this_thread::sleep_for(std::chrono::milliseconds(1));
    std::lock_guard<std::mutex> a(m1);    // 等 A 释放 m1 → 循环等待
}

// 修复 1：一次锁多把，内部 try-and-back-off，顺序无关
void safeTwoLocks() {
    std::scoped_lock lk(m1, m2);
}

// 修复 2：全局固定锁序（按地址/编号排序），所有路径一致
void safeOrdered() {
    std::mutex& low  = (&m1 < &m2) ? m1 : m2;
    std::mutex& high = (&m1 < &m2) ? m2 : m1;
    std::lock_guard<std::mutex> a(low);
    std::lock_guard<std::mutex> b(high);
}

int main() {
    std::thread t1(safeTwoLocks);        // 换成 deadlockA/deadlockB 会永久卡住
    std::thread t2(safeOrdered);
    t1.join();
    t2.join();
}
```

**要点**：死锁四条件——互斥、持有并等待、不可抢占、循环等待——同时成立才会发生。`scoped_lock` 用「全部 `try_lock`，失败就全释放后重试」破坏「持有并等待」；固定锁序直接破坏「循环等待」。两种修复都要求**所有代码路径统一**，只改一处等于没改。

### 示例 3：伪共享的代价与缓解

```cpp
#include <atomic>
#include <chrono>
#include <iostream>
#include <thread>

struct Adjacent {                      // 两个原子变量很可能在同一缓存行
    std::atomic<long long> a{0};
    std::atomic<long long> b{0};
};

struct Padded {                        // 各占一个缓存行
    alignas(64) std::atomic<long long> a{0};
    alignas(64) std::atomic<long long> b{0};
};

template <class S>
long long bench(const char* name) {
    S s;
    auto t0 = std::chrono::steady_clock::now();
    std::thread t1([&] { for (int i = 0; i < 20000000; ++i) s.a.fetch_add(1, std::memory_order_relaxed); });
    std::thread t2([&] { for (int i = 0; i < 20000000; ++i) s.b.fetch_add(1, std::memory_order_relaxed); });
    t1.join(); t2.join();
    auto ms = std::chrono::duration_cast<std::chrono::milliseconds>(
                  std::chrono::steady_clock::now() - t0).count();
    std::cout << name << ": " << ms << " ms\n";
    return ms;
}

int main() {
    bench<Adjacent>("同缓存行");
    bench<Padded>("填充后");
}
```

**要点**：两个线程写的是**不同变量**，不存在数据竞争；但若两个变量落在同一 64 字节缓存行，CPU 会反复把整行在核间转移（缓存行乒乓），性能可能差数倍。修复手段是让热点字段独占缓存行（`alignas(64)`、填充数组），或改用「每线程本地累加，最后汇总」。

### 示例 4：以不可变数据换取免锁共享

```cpp
#include <iostream>
#include <memory>
#include <string>
#include <thread>
#include <vector>

struct Config {
    std::string name;
    int threads;
};

int main() {
    // 构造后不再修改：多个线程同时读天然安全
    auto cfg = std::make_shared<const Config>(Config{"server", 4});
    std::vector<std::thread> ts;
    for (int i = 0; i < 4; ++i)
        ts.emplace_back([cfg] { std::cout << cfg->name << ':' << cfg->threads << '\n'; });
    for (auto& t : ts) t.join();
}
```

**要点**：`shared_ptr` 的引用计数是原子的，但**它指向的对象**不是线程安全的——`shared_ptr<Config>` 多线程读写同一对象仍有数据竞争。所以这里用的是 `shared_ptr<const Config>`：对象不可变，只读共享，问题从「同步」退化为「所有权」。比它更进一步的是消息传递：线程之间只传值（投递到队列），完全不共享内存。

## 五、常见陷阱与最佳实践

| 陷阱 | 原因 | 正确做法 |
| --- | --- | --- |
| 认为「测试通过就线程安全」 | 竞态依赖时序，测试覆盖不到所有交错 | 设计上消除共享，用 TSan 做动态检测，压力测试跑多轮 |
| 以为原子变量能解决所有竞态 | 原子只保证单个操作，复合逻辑仍需同步 | `check-then-act` 用锁或 CAS 循环 |
| 锁顺序因代码路径而异 | 循环等待形成死锁 | 全局统一锁序，或一律 `std::scoped_lock` |
| `try_lock` 失败后立即重试 | 多个线程反复互让，形成活锁、空烧 CPU | 随机/指数退避，或用 `try_lock_for` 超时 |
| 持锁调用外部回调 | 回调可能重入同一把锁或长时间阻塞 | 锁内只操作数据，回调放到锁外执行 |
| 共享可变全局状态 | 隐式耦合、访问点散落，审计困难 | 优先消息传递/不可变数据，或把状态收敛进一个类 |
| 忽略伪共享 | 高频写相邻小对象，性能断崖式下降 | 热点字段对齐到缓存行、每线程独立累加 |
| 过度同步 | 大临界区把并发退化为串行 | 只保护必要数据，耗时逻辑移出锁外 |
| 浅拷贝持有指针的「线程安全类」 | 两个对象共享同一块堆内存，析构 double free | 明确所有权（值语义/`shared_ptr`/禁用拷贝） |
| 手写双重检查锁初始化单例 | 缺少同步时读到未构造完成的对象 | 函数内 `static` 局部变量或 `std::call_once` |

## 六、与其他主题的关系

- **前置**：[线程基础](../线程基础/README.md)——先理解并发执行流，才谈得上竞争。
- **前置**：[mutex、lock_guard、unique_lock](../mutex、lock_guard、unique_lock/README.md)——互斥与锁顺序是防死锁的主要手段。
- **前置**：[atomic 与内存序](../atomic%20与内存序/README.md)——可见性、重排与 happens-before 的形式化定义。
- **应用**：[线程池基础](../线程池基础/README.md)——任务队列把共享从「数据」转移到「队列」，是消息传递的工程化形态。
- **应用**：[future、promise、async](../future、promise、async/README.md)——用结果槽代替共享变量，天然消除多数竞争。
- **跨章**：[性能优化与底层知识](../../10.%20性能优化与底层知识/README.md) 与 [编译、调试与工程实践](../../9.%20编译、调试与工程实践/README.md)——缓存行/内存屏障的硬件解释，以及 ThreadSanitizer 与压力测试的定位流程。

## 七、自测与面试追问

1. 数据竞争与竞态条件有什么区别？为什么说数据竞争是未定义行为，而竞态条件不一定？
2. 一段 `if (x.load() > 0) x.fetch_sub(1);` 用的是原子变量，为什么仍然可能出错？如何修复？
3. 死锁的四个必要条件分别是什么？请为每一条各给出一种破坏手段。
4. 为什么「固定锁序」和 `std::scoped_lock` 都能避免死锁？它们破坏的是同一个条件吗？
5. 活锁与死锁的区别是什么？`try_lock` 轮询不加退避为什么会产生活锁？
6. 什么是伪共享？它会造成数据竞争吗？为什么 `alignas(64)` 能缓解它？
7. 如何设计一个「多线程只读访问、单线程偶尔更新」的配置对象？
8. 你会如何向团队证明一段并发代码是安全的？工具、评审和设计三层各自负责什么？
