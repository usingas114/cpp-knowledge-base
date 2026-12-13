// =============================================================================
// 第 8 章 并发与多线程 —— 配套示例合集（单文件、仅标准库、C++17）
// 对应文档：线程基础 / mutex、lock_guard、unique_lock / condition_variable /
//           atomic 与内存序 / future、promise、async / 线程池基础 / 数据竞争、死锁、并发安全
// 构建（MSVC）：cl /nologo /std:c++17 /EHsc /utf-8 example.cpp
// 构建（GCC）  ：g++ -std=c++17 -Wall -Wextra -O2 example.cpp -o example.exe
// 运行：example（全部）｜ example --list（列出）｜ example <名称>（只跑一个）；所有线程都会 join
// =============================================================================
#include <algorithm>
#include <atomic>
#include <condition_variable>
#include <cstddef>
#include <deque>
#include <exception>
#include <functional>
#include <future>
#include <iostream>
#include <memory>
#include <mutex>
#include <queue>
#include <stdexcept>
#include <string>
#include <thread>
#include <utility>
#include <vector>

namespace {

void section(const char* title) { std::cout << "\n  --- " << title << " ---\n"; }

// =============================================================================
// 演示 1：thread 的创建与 join（对应主题「线程基础」）
// =============================================================================
void square_into(std::vector<int>& out, std::size_t index, int base) { out[index] = base * base; }
struct Squarer {
    int base = 0;
    void operator()(std::vector<int>& out, std::size_t index) const { out[index] = base * base; }
};

int demo_thread_basics() {
    section("1.1 三种线程入口：自由函数 / lambda / 函数对象");
    std::vector<int> results(3, 0);
    std::thread t1(square_into, std::ref(results), 0, 1);
    std::thread t2([&results] { results[1] = 2 * 2; });
    std::thread t3(Squarer{5}, std::ref(results), 2);
    std::cout << "  join 前 t1.joinable()=" << t1.joinable() << '\n';
    t1.join(); t2.join(); t3.join();
    std::cout << "  join 后 t1.joinable()=" << t1.joinable() << '\n';
    std::sort(results.begin(), results.end());
    std::cout << "  各线程结果（排序后）:";
    for (int value : results) std::cout << ' ' << value; std::cout << '\n';
    section("1.2 线程参数默认按值拷贝；需要引用时用 std::ref");
    std::vector<int> data = {7};
    std::thread copy_thread([](std::vector<int> local) { local.push_back(8); }, data);
    copy_thread.join();
    std::cout << "  线程内改的是副本，主线程 data.size()=" << data.size() << "（仍为 1）\n";
    return 0;
}

// =============================================================================
// 演示 2：mutex / lock_guard / unique_lock（对应主题「mutex、lock_guard、unique_lock」）
// =============================================================================
int demo_mutex_counter() {
    section("2.1 mutex + lock_guard 保护共享计数");
    const int thread_count = 4;
    const int per_thread = 10000;
    long long counter = 0;
    std::mutex mutex;
    std::vector<std::thread> threads;
    threads.reserve(thread_count);
    for (int i = 0; i < thread_count; ++i) {
        threads.emplace_back([&counter, &mutex, per_thread] {
            for (int k = 0; k < per_thread; ++k) {
                std::lock_guard<std::mutex> lock(mutex);
                ++counter;
            }
        });
    }
    for (std::thread& worker : threads) worker.join();
    const long long expected = static_cast<long long>(thread_count) * per_thread;
    std::cout << "  计数值 = " << counter << "（期望 " << expected << "）\n";
    section("2.2 unique_lock：defer_lock 延迟加锁、可提前解锁");
    std::mutex gate;
    std::unique_lock<std::mutex> lock(gate, std::defer_lock);
    std::cout << "  defer_lock 后 owns_lock=" << lock.owns_lock();
    lock.lock();
    std::cout << "，lock() 后 owns_lock=" << lock.owns_lock();
    lock.unlock();
    std::cout << "，unlock() 后 owns_lock=" << lock.owns_lock() << '\n';
    return counter == expected ? 0 : 1;
}

// =============================================================================
// 演示 3：scoped_lock 同时加锁避免死锁（对应主题「数据竞争、死锁、并发安全」）
// =============================================================================
void transfer(long long& from, long long& to, long long amount, long long& count,
              std::mutex& first, std::mutex& second) {
    std::scoped_lock lock(first, second);   // 一次锁两把，内部做死锁避免
    from -= amount;
    to += amount;
    ++count;
}

int demo_scoped_lock() {
    section("3.1 std::scoped_lock 同时锁两把锁，避免 ABBA 死锁");
    long long alice = 100, bob = 50, transfer_count = 0;
    std::mutex alice_mutex, bob_mutex;
    std::thread t1([&] {
        for (int i = 0; i < 1000; ++i)
            transfer(alice, bob, 1, transfer_count, alice_mutex, bob_mutex);
    });
    std::thread t2([&] {                    // 两线程加锁顺序相反
        for (int i = 0; i < 1000; ++i)
            transfer(bob, alice, 1, transfer_count, bob_mutex, alice_mutex);
    });
    t1.join(); t2.join();
    std::cout << "  转账后 alice + bob = " << alice + bob << "（期望恒为 150），成功转账 "
              << transfer_count << " 笔（期望 2000）\n";
    std::cout << "  若手写 lock() 且顺序相反会 ABBA 死锁；scoped_lock 等价 std::lock。\n";
    return (alice + bob == 150 && transfer_count == 2000) ? 0 : 1;
}

// =============================================================================
// 演示 4：condition_variable 生产者-消费者（对应主题「condition_variable」）
// =============================================================================
class BoundedQueue {
public:
    explicit BoundedQueue(std::size_t capacity) : capacity_(capacity) {}
    bool push(int value) {
        std::unique_lock<std::mutex> lock(mutex_);
        not_full_.wait(lock, [this] { return closed_ || queue_.size() < capacity_; });
        if (closed_) return false;
        queue_.push_back(value);
        not_empty_.notify_one();
        return true;
    }
    bool pop(int& value) {
        std::unique_lock<std::mutex> lock(mutex_);
        not_empty_.wait(lock, [this] { return closed_ || !queue_.empty(); });
        if (queue_.empty()) return false;                  // 已关闭且排空
        value = queue_.front();
        queue_.pop_front();
        not_full_.notify_one();
        return true;
    }
    void close() {
        { std::lock_guard<std::mutex> lock(mutex_); closed_ = true; }
        not_empty_.notify_all();
        not_full_.notify_all();
    }
private:
    std::mutex mutex_;
    std::condition_variable not_empty_;
    std::condition_variable not_full_;
    std::deque<int> queue_;
    std::size_t capacity_;
    bool closed_ = false;
};

int demo_condition_variable() {
    section("4.1 有界队列：有限任务 + 可靠关闭");
    BoundedQueue queue(4);
    std::vector<int> consumed;
    std::thread producer([&queue] {
        for (int value = 1; value <= 20; ++value)
            if (!queue.push(value)) return;
        queue.close();                                     // 生产完毕，通知消费者退出
    });
    std::thread consumer([&queue, &consumed] {
        int value = 0;
        while (queue.pop(value)) consumed.push_back(value);
    });
    producer.join(); consumer.join();
    std::sort(consumed.begin(), consumed.end());
    int total = 0;
    for (int value : consumed) total += value;
    std::cout << "  收到 " << consumed.size() << " 个值，排序后首/尾 = "
              << (consumed.empty() ? 0 : consumed.front()) << " / "
              << (consumed.empty() ? 0 : consumed.back()) << "，总和 = " << total << '\n';
    std::cout << "  谓词版 wait 天然处理虚假唤醒；close() 后 pop 返回 false 干净退出。\n";
    return (consumed.size() == 20 && total == 210) ? 0 : 1;
}

// =============================================================================
// 演示 5：atomic 与内存序（对应主题「atomic 与内存序」）
// =============================================================================
int demo_atomic() {
    section("5.1 原子计数：relaxed 足以保证原子性");
    std::atomic<long long> counter{0};
    std::vector<std::thread> threads;
    for (int i = 0; i < 4; ++i) {
        threads.emplace_back([&counter] {
            for (int k = 0; k < 10000; ++k) counter.fetch_add(1, std::memory_order_relaxed);
        });
    }
    for (std::thread& worker : threads) worker.join();
    std::cout << "  计数值 = " << counter.load() << "（期望 40000）\n";
    section("5.2 CAS 循环：无锁求最大值");
    std::atomic<int> maximum{0};
    threads.clear();
    for (int t = 0; t < 4; ++t) {
        threads.emplace_back([&maximum, t] {
            for (int value = t * 250 + 1; value <= (t + 1) * 250; ++value) {
                int observed = maximum.load(std::memory_order_relaxed);
                while (value > observed &&
                       !maximum.compare_exchange_weak(observed, value, std::memory_order_relaxed)) {
                }
            }
        });
    }
    for (std::thread& worker : threads) worker.join();
    std::cout << "  最大值 = " << maximum.load() << "（期望 1000）\n";
    section("5.3 release / acquire 发布数据");
    int payload = 0;
    std::atomic<bool> ready{false};
    int observed_payload = 0;
    std::thread producer([&] { payload = 42; ready.store(true, std::memory_order_release); });
    std::thread consumer([&] {
        while (!ready.load(std::memory_order_acquire)) std::this_thread::yield();
        observed_payload = payload;
    });
    producer.join(); consumer.join();
    std::cout << "  消费者看到 payload=" << observed_payload << "（期望 42）\n";
    std::cout << "  relaxed 只保证原子性；发布数据需要 release/acquire 或 seq_cst。\n";
    return (counter.load() == 40000 && maximum.load() == 1000 && observed_payload == 42) ? 0 : 1;
}

// =============================================================================
// 演示 6：future / promise / async（对应主题「future、promise、async」）
// =============================================================================
int demo_future_promise() {
    section("6.1 std::async：分片求和，future.get() 取结果");
    std::vector<std::future<long long>> futures;
    for (int part = 0; part < 4; ++part) {
        futures.push_back(std::async(std::launch::async, [part] {
            long long sum = 0;
            for (int value = part * 250 + 1; value <= (part + 1) * 250; ++value) sum += value;
            return sum;
        }));
    }
    long long total = 0;
    for (std::future<long long>& future : futures) total += future.get();
    std::cout << "  1..1000 求和 = " << total << "（期望 500500）\n";
    section("6.2 std::promise：跨线程传值 / 传异常");
    std::promise<int> value_promise;
    std::future<int> value_future = value_promise.get_future();
    std::thread setter([&value_promise] { value_promise.set_value(21 * 2); });
    std::cout << "  promise 传值 = " << value_future.get() << '\n';
    setter.join();
    std::promise<int> error_promise;
    std::future<int> error_future = error_promise.get_future();
    std::thread thrower([&error_promise] {
        try { throw std::runtime_error("任务内部失败"); }
        catch (...) { error_promise.set_exception(std::current_exception()); }
    });
    try { (void)error_future.get(); }
    catch (const std::exception& e) { std::cout << "  promise 传异常 = " << e.what() << '\n'; }
    thrower.join();
    section("6.3 任务内异常存入 future，get() 时重抛");
    std::future<int> failing = std::async(std::launch::async, []() -> int {
        throw std::logic_error("async 任务失败");
    });
    try { (void)failing.get(); }
    catch (const std::exception& e) { std::cout << "  async 异常 = " << e.what() << '\n'; }
    return total == 500500 ? 0 : 1;
}

// =============================================================================
// 演示 7：简易线程池（对应主题「线程池基础」）
// =============================================================================
class ThreadPool {
public:
    explicit ThreadPool(std::size_t worker_count) {
        if (worker_count == 0) worker_count = 1;
        workers_.reserve(worker_count);
        for (std::size_t i = 0; i < worker_count; ++i)
            workers_.emplace_back([this] { worker_loop(); });
    }
    ~ThreadPool() { shutdown(); }
    ThreadPool(const ThreadPool&) = delete;
    ThreadPool& operator=(const ThreadPool&) = delete;

    template <class F>
    std::future<int> submit(F&& task) {
        auto packaged = std::make_shared<std::packaged_task<int()>>(std::forward<F>(task));
        std::future<int> result = packaged->get_future();
        {
            std::lock_guard<std::mutex> lock(mutex_);
            if (closed_) throw std::runtime_error("线程池已关闭，拒绝新任务");
            tasks_.push([packaged] { (*packaged)(); });
        }
        not_empty_.notify_one();
        return result;
    }
    void shutdown() {                       // 优雅关闭：排空已入队任务
        {
            std::lock_guard<std::mutex> lock(mutex_);
            if (closed_) return;            // 幂等
            closed_ = true;
        }
        not_empty_.notify_all();
        for (std::thread& worker : workers_)
            if (worker.joinable()) worker.join();
        workers_.clear();
    }
private:
    void worker_loop() {
        for (;;) {
            std::function<void()> job;
            {
                std::unique_lock<std::mutex> lock(mutex_);
                not_empty_.wait(lock, [this] { return closed_ || !tasks_.empty(); });
                if (closed_ && tasks_.empty()) return;     // 排空后才退出
                job = std::move(tasks_.front());
                tasks_.pop();
            }
            try { job(); }
            catch (...) { /* 异常已由 packaged_task 存入 future */ }
        }
    }
    std::mutex mutex_;
    std::condition_variable not_empty_;
    std::queue<std::function<void()>> tasks_;
    std::vector<std::thread> workers_;
    bool closed_ = false;
};

int demo_thread_pool() {
    section("7.1 固定线程 + 任务队列 + future 取结果");
    ThreadPool pool(3);
    std::vector<std::future<int>> futures;
    futures.reserve(10);
    for (int i = 1; i <= 10; ++i) futures.push_back(pool.submit([i] { return i * i; }));
    int total = 0;
    for (std::future<int>& future : futures) total += future.get();
    std::cout << "  1..10 平方和 = " << total << "（期望 385）\n";
    section("7.2 优雅关闭：拒绝新任务，工作线程可靠 join");
    pool.shutdown();
    bool rejected = false;
    try { (void)pool.submit([] { return 0; }); }
    catch (const std::runtime_error& e) { rejected = true; std::cout << "  关闭后提交被拒绝: " << e.what() << '\n'; }
    std::cout << "  shutdown() 幂等，析构时再次调用安全。\n";
    return (total == 385 && rejected) ? 0 : 1;
}

}  // namespace

// =============================================================================
// 示例注册表与 main
// =============================================================================
struct Demo {
    const char* name;
    const char* title;
    int (*fn)();
};

int main(int argc, char** argv) {
    std::cout << std::boolalpha;
    const Demo demos[] = {
        {"thread-basics", "thread 创建、参数拷贝与 join", demo_thread_basics},
        {"mutex-counter", "mutex + lock_guard 保护计数，unique_lock 延迟加锁", demo_mutex_counter},
        {"scoped-lock", "scoped_lock 同时加锁避免死锁", demo_scoped_lock},
        {"condition-variable", "condition_variable 生产者-消费者与可靠关闭", demo_condition_variable},
        {"atomic", "atomic 操作与内存序（relaxed / acquire / release）", demo_atomic},
        {"future-promise", "future / promise / async 取结果与异常", demo_future_promise},
        {"thread-pool", "简易线程池：任务队列与干净关闭", demo_thread_pool},
    };
    const std::size_t count = sizeof(demos) / sizeof(demos[0]);
    if (argc == 2 && std::string(argv[1]) == "--list") {
        std::cout << "可用示例（共 " << count << " 个）：\n";
        for (std::size_t i = 0; i < count; ++i)
            std::cout << "  " << demos[i].name << "\t" << demos[i].title << '\n';
        return 0;
    }
    auto run_one = [](const Demo& demo) -> int {
        std::cout << "\n===== [" << demo.name << "] " << demo.title << " =====\n";
        try {
            const int rc = demo.fn();
            if (rc != 0) std::cout << "  [失败] 返回码 " << rc << '\n';
            return rc;
        } catch (const std::exception& e) {
            std::cout << "  [异常] " << e.what() << '\n';
        } catch (...) {
            std::cout << "  [异常] 未知类型\n";
        }
        return 1;
    };
    int failures = 0;
    if (argc == 2) {
        const std::string wanted = argv[1];
        bool found = false;
        for (std::size_t i = 0; i < count; ++i)
            if (wanted == demos[i].name) { found = true; failures += run_one(demos[i]); }
        if (!found) {
            std::cout << "未找到示例: " << wanted << "（用 --list 查看名称）\n";
            return 2;
        }
    } else {
        for (std::size_t i = 0; i < count; ++i) failures += run_one(demos[i]);
    }
    std::cout << "\n共 " << count << " 个示例，失败 " << failures << " 个。\n";
    return failures == 0 ? 0 : 1;
}
