> 所属章节：[8. 并发与多线程](../README.md)｜[返回知识库总目录](../../README.md)

# 线程池基础

## 一、定位与解决的问题

「来一个任务就 `std::thread` 一个线程」在小规模演示里没问题，在工程里会迅速失控：每创建一个线程要分配栈空间（Windows 默认 1MB、Linux 默认 8MB）、登记内核对象、参与调度，创建和回收成本远高于执行一个短任务；任务数一旦超过核数，多出来的线程只是在抢 CPU 时间片，上下文切换反而拖慢整体吞吐。

**线程池**（thread pool）用固定数量的工作线程反复消费一个任务队列：任务来了就入队，空闲线程自己取走执行，执行完继续等下一个。它把「线程生命周期」与「任务生命周期」解耦，带来三个直接收益——**复用线程**（摊销创建销毁成本）、**限制并发度**（避免资源耗尽与过度切换）、**天然负载均衡**（谁空谁取）。

工程实现里真正难的不是「并发执行」，而是**关闭**：析构函数被调用时，还有线程在跑、还有任务在队列里，此时应该先停接收、再决定排空还是丢弃、最后 join，顺序错一步就是丢任务、死锁或者 `std::terminate`。

## 二、核心概念

| 概念 | 说明 | 关键要点 |
| --- | --- | --- |
| 任务队列 | 存放待执行任务的 `std::queue` | 必须与条件变量共用一把互斥量 |
| 工作线程 | 固定数量的消费者循环 | 数量通常接近硬件并发数，按阻塞比例调整 |
| 任务类型 | `std::function<void()>` 类型擦除 | C++23 可用 `std::move_only_function` 支持仅移动任务 |
| `submit` | 模板接口：打包任务入队并返回 `future` | 用 `std::packaged_task` 保留返回值与异常 |
| 条件变量 | 唤醒空闲线程，避免忙等 | 关闭时用 `notify_all`，新任务用 `notify_one` |
| 停止标志 | 受互斥量保护的 `bool`（或 `atomic<bool>`） | 锁外无同步地读它就是数据竞争 |
| 优雅关闭 | 停止接收 → 排空剩余任务 → join | 已入队任务不丢，最符合直觉 |
| 立即关闭 | 停止接收 → 丢弃队列 → join | 未执行任务的 `future` 变为 `broken_promise` |
| 关闭顺序 | 先 `join` 再销毁互斥量/队列等成员 | 成员先死而线程还在用 → 未定义行为 |
| 背压 | 有界队列 + 提交方阻塞等待空位 | 防止生产速度远超消费导致内存暴涨 |
| 嵌套死锁 | 池内任务等待同池中尚未执行的任务 | 线程被占满、无线程取新任务 → 永久等待 |
| 任务饥饿 | 长任务或优先级不均导致某些任务久等 | 分池、优先级队列或限制单任务时长 |
| 上下文切换 | 线程数超过核数时的时间片竞争 | 线程池规模是主要调节旋钮 |
| 伪共享 | 多线程写同一缓存行内的不同计数器 | `alignas(64)` 填充、或每线程独立计数后汇总 |

## 三、语法速查

```cpp
class ThreadPool {
public:
    explicit ThreadPool(std::size_t n);
    ~ThreadPool();                                     // 析构中执行优雅关闭

    template <class F, class... Args>
    auto submit(F&& f, Args&&... args) -> std::future<std::invoke_result_t<F, Args...>>;

    void shutdown();                                   // 幂等
private:
    void workerLoop();                                 // 工作线程主循环

    std::mutex m_;
    std::condition_variable cv_;
    std::queue<std::function<void()>> tasks_;
    std::vector<std::thread> workers_;
    bool stop_ = false;                                // 始终在 m_ 保护下读写
};
// 提交任务：packaged_task 负责把返回值/异常搬进 future
// auto fut = pool.submit([](int x) { return x * x; }, 12);
// int r = fut.get();
// 任务内绝不能抛异常到线程函数之外：
// try { job(); } catch (...) { /* 记录并吞掉 */ }
```

## 四、代码示例

### 示例 1：一个可用的固定大小线程池

```cpp
#include <condition_variable>
#include <functional>
#include <future>
#include <iostream>
#include <mutex>
#include <queue>
#include <stdexcept>
#include <thread>
#include <type_traits>
#include <vector>

class ThreadPool {
public:
    explicit ThreadPool(std::size_t n) {
        if (n == 0) n = 1;
        for (std::size_t i = 0; i < n; ++i)
            workers_.emplace_back([this] { workerLoop(); });
    }
    ~ThreadPool() { shutdown(); }
    ThreadPool(const ThreadPool&) = delete;
    ThreadPool& operator=(const ThreadPool&) = delete;

    template <class F, class... Args>
    auto submit(F&& f, Args&&... args)
        -> std::future<std::invoke_result_t<F, Args...>> {
        using R = std::invoke_result_t<F, Args...>;
        // 用 packaged_task 保存返回值，shared_ptr 让任务可拷贝进 std::function
        auto task = std::make_shared<std::packaged_task<R()>>(
            std::bind(std::forward<F>(f), std::forward<Args>(args)...));
        std::future<R> fut = task->get_future();
        {
            std::lock_guard<std::mutex> lk(m_);
            if (stop_) throw std::runtime_error("线程池已关闭");
            tasks_.emplace([task] { (*task)(); });
        }
        cv_.notify_one();
        return fut;
    }

    void shutdown() {                       // 优雅关闭：排空已入队任务
        {
            std::lock_guard<std::mutex> lk(m_);
            if (stop_) return;              // 幂等
            stop_ = true;
        }
        cv_.notify_all();
        for (auto& w : workers_)
            if (w.joinable()) w.join();
        workers_.clear();
    }

private:
    void workerLoop() {
        for (;;) {
            std::function<void()> job;
            {
                std::unique_lock<std::mutex> lk(m_);
                cv_.wait(lk, [this] { return stop_ || !tasks_.empty(); });
                if (stop_ && tasks_.empty()) return;   // 排空后才退出
                job = std::move(tasks_.front());
                tasks_.pop();
            }
            try { job(); }
            catch (...) { /* 兜底：异常已由 packaged_task 存进 future */ }
        }
    }

    std::mutex m_;
    std::condition_variable cv_;
    std::queue<std::function<void()>> tasks_;
    std::vector<std::thread> workers_;
    bool stop_ = false;
};

int main() {
    ThreadPool pool(std::thread::hardware_concurrency());
    std::vector<std::future<long long>> fs;
    for (int i = 0; i < 8; ++i)
        fs.push_back(pool.submit([](int base) {
            long long s = 0;
            for (int k = 0; k < 100000; ++k) s += base + k;
            return s;
        }, i));
    long long total = 0;
    for (auto& f : fs) total += f.get();    // 异常会在 get() 处重抛
    std::cout << total << '\n';
}
```

**要点**：三个关键决策——任务用 `std::function` 擦除类型、用 `packaged_task` 保留结果、`shared_ptr` 让「仅移动」的 `packaged_task` 能塞进可拷贝的 `std::function`。`workerLoop` 的退出条件是「已停止**且**队列为空」，保证优雅关闭时不丢已入队任务。

### 示例 2：任务抛异常时，future 是唯一出口

```cpp
#include <future>
#include <iostream>
#include <stdexcept>
#include <thread>

int main() {
    std::packaged_task<int()> task([]() -> int { throw std::runtime_error("任务内部失败"); });
    std::future<int> f = task.get_future();
    std::thread worker(std::move(task));    // 工作线程执行
    try {
        f.get();                            // 异常在这里被重新抛出
    } catch (const std::exception& e) {
        std::cout << "主线程捕获: " << e.what() << '\n';
    }
    worker.join();
}
```

**要点**：异常绝不能跨越线程函数边界（会导致 `std::terminate`），所以工作线程必须用 `packaged_task` 或 try/catch 接住。只要提前 `catch` 住并调用 `set_exception`，调用方就能在 `future.get()` 处拿到原始异常，信息不丢。

### 示例 3：关闭语义与析构顺序

```cpp
#include <condition_variable>
#include <iostream>
#include <mutex>
#include <thread>
#include <vector>

class EchoPool {
public:
    EchoPool() {
        for (int i = 0; i < 2; ++i)
            workers_.emplace_back([this] {
                std::unique_lock<std::mutex> lk(m_);
                cv_.wait(lk, [this] { return stop_; });
                std::cout << "工作线程退出\n";     // 关闭通知的接收点
            });
    }
    ~EchoPool() {
        {
            std::lock_guard<std::mutex> lk(m_);
            stop_ = true;                        // 1. 置停止标志
        }
        cv_.notify_all();                        // 2. 唤醒所有等待者
        for (auto& w : workers_)                 // 3. join，必须在成员销毁前
            if (w.joinable()) w.join();
    }
private:
    std::mutex m_;                               // 析构时按逆序销毁：
    std::condition_variable cv_;                 // workers_ 先死 → 所以必须在此之前 join
    std::vector<std::thread> workers_;
    bool stop_ = false;
};
```

**要点**：成员按声明的逆序销毁，`workers_` 会先于 `m_`/`cv_` 被销毁；如果线程还在循环里访问 `m_`、`cv_`，就构成访问已销毁对象的未定义行为。因此析构函数必须「先停、再唤醒、再 join」，且 join 要发生在任何成员被销毁之前；把 `EchoPool` 对象放进作用域，离开时即可观察到这条关闭链路。

## 五、常见陷阱与最佳实践

| 陷阱 | 原因 | 正确做法 |
| --- | --- | --- |
| 析构函数里直接 `clear()`/让成员先死 | 工作线程仍在访问互斥量与队列，未定义行为 | 析构中先置停止标志、`notify_all`、`join` 全部线程 |
| 工作线程不接异常 | 异常逃出线程函数 → `std::terminate` | `try/catch(...)` 兜底，或统一用 `packaged_task` |
| 关闭只置标志不唤醒 | 工作线程在 `wait` 上永远睡下去，`join` 卡死 | 停止后 `notify_all` |
| 丢弃队列却不处理 `future` | 未执行任务的 `future` 变为 `broken_promise` | 明确关闭语义：优雅关闭就排空，立即关闭需在文档中说明 |
| 无界队列 | 生产速度远超消费，内存持续增长 | 有界队列 + 提交方阻塞等待空位（背压） |
| 池内任务同步等待同池任务 | 线程全被占住，新任务无人执行 → 死锁 | 避免嵌套阻塞等待；必要时用独立池或延续式接口 |
| 关闭标志在锁外裸读写 | `bool` 的读写与其他线程无同步 → 数据竞争 | 与队列共用互斥量，或用 `std::atomic<bool>` |
| 线程数拍脑袋定 | 过少导致任务排队，过多导致切换开销 | 以 `hardware_concurrency()` 为起点，按阻塞比例实测 |

## 六、与其他主题的关系

- **前置**：[线程基础](../线程基础/README.md)——工作线程的创建、join 与生命周期管理。
- **前置**：[mutex、lock_guard、unique_lock](../mutex、lock_guard、unique_lock/README.md)——队列与停止标志的互斥保护。
- **前置**：[condition_variable](../condition_variable/README.md)——空闲等待与关闭通知的核心机制。
- **延伸**：[future、promise、async](../future、promise、async/README.md)——`std::packaged_task` 是 `submit` 返回 `future` 的实现基础。
- **延伸**：[数据竞争、死锁、并发安全](../数据竞争、死锁、并发安全/README.md)——嵌套等待与关闭时序是死锁高发点。
- **跨章**：[编译、调试与工程实践](../../9.%20编译、调试与工程实践/README.md) 与 [性能优化与底层知识](../../10.%20性能优化与底层知识/README.md)——线程数/队列容量应按实测配置，并关注切换与伪共享开销。

## 七、自测与面试追问

1. 为什么不应该「一个任务创建一个线程」？线程池分别摊销了哪些成本？
2. 线程池的线程数应该怎么定？任务以 I/O 阻塞为主时应该调大还是调小，为什么？
3. 工作线程的循环为什么用 `wait(lk, pred)` 而不是 `wait(lk)`？谓词如何同时表达「有新任务」和「已关闭」？
4. 优雅关闭与立即关闭的区别是什么？各自对未执行任务的 `future` 有什么影响？
5. 为什么析构函数里必须「先 join 再销毁成员」？如果顺序反过来会发生什么？
6. 工作线程里任务抛异常会怎样？如何让异常安全地传回提交方？
7. 什么是线程池的嵌套死锁？举一个池内任务等待同池任务导致卡死的例子。
8. 如何给线程池加背压？有界队列满时提交方应该阻塞、失败还是降级？
