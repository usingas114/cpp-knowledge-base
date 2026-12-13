> 所属章节：[8. 并发与多线程](../README.md)｜[返回知识库总目录](../../README.md)

# future、promise、async

## 一、定位与解决的问题

手写 `std::thread` 时，线程的结果只能通过共享变量、互斥量和条件变量手工传回，异常更是无法跨线程传播。**任务式并发**（task-based concurrency）把思路换了一层：调用者拿到一个 `std::future<T>` 作为「未来某时刻会就绪的只读结果槽」，真正的计算由谁在何时执行交给运行时决定。`future` 的 `get()` 一次性地完成「等待 + 取结果 + 传播异常」三件事。

三件工具分别负责三种供给方式：`std::async` 直接提交可调用对象；`std::promise<T>` 给调用方一个手动写入结果的写端（适合回调式 API、把异步结果从别的线程塞回来）；`std::packaged_task<R(Args...)>` 把可调用对象包装成「可投递的任务」，天然适合塞进任务队列或线程池。

它们底层共享同一个概念——**共享状态**（shared state）：一个引用计数的中间对象，写端设置值/异常，读端等待并取走。理解它的「一次性」「异常存进去、`get` 时重抛」「`future` 不可拷贝但要广播就换 `shared_future`」这三条规则，就能避开本节几乎所有的坑。

## 二、核心概念

| 概念 | 说明 | 关键要点 |
| --- | --- | --- |
| `std::future<T>` | 共享状态的读端，`get()` 取结果 | 不可拷贝、只能 `get()` 一次；`get` 后 `valid()` 为 `false` |
| `std::shared_future<T>` | 可拷贝、可多次 `get()` 的读端 | 用于向多个线程广播同一结果，`get()` 返回 `const T&` |
| `future_status` | `ready` / `timeout` / `deferred` 三态 | 配合 `wait_for`/`wait_until` 做超时控制 |
| `valid()` | 是否仍关联共享状态 | 默认构造、被 `get`/`share` 移走之后为 `false` |
| `std::promise<T>` | 共享状态的写端 | `set_value`/`set_exception`/`set_value_at_thread_exit` |
| broken promise | promise 析构时仍未设置值或异常 | `future.get()` 抛 `future_error`，错误码 `broken_promise` |
| `std::async` | 提交任务并返回 `future` | 策略 `launch::async`（新线程）或 `launch::deferred`（延迟） |
| `launch::deferred` | 不创建线程，首次 `get()`/`wait()` 时才在调用线程执行 | 「异步」是假象，可能变成同步调用 |
| `launch::async` | 强制在新线程执行 | 返回的 `future` 析构时会**阻塞**等待任务结束 |
| `std::packaged_task` | 包装可调用对象，`get_future()` 暴露结果 | 可移动、可投递，是「任务」与「结果」的解耦点 |
| 共享状态 | 引用计数的中间对象 | 写端 + 读端各持一个引用，两侧都析构才释放 |
| 异常传播 | 任务内异常被捕获并存入共享状态 | 只在 `get()` 时重抛；从未被 `get` 的异常被静默丢弃 |
| 一次性语义 | 共享状态只能被设置一次、`future` 只能取一次 | 重复 `set_value`/`get` 抛 `std::future_error` |
| `std::future_error` | 违反 future 协议时抛出的异常 | 常见 `broken_promise`、`future_already_retrieved`、`no_state` |

## 三、语法速查

```cpp
#include <future>

// 1. std::async：最省事，返回 future
auto f = std::async(std::launch::async, [] (int x) { return x * x; }, 12);
int r = f.get();                          // 等待并取结果

// 2. 超时等待：不阻塞地探测
if (f.wait_for(std::chrono::milliseconds(100)) == std::future_status::timeout) {
    // 还没算完
}
f.wait();                                  // 只等，不取值

// 3. promise：手动设置值或异常
std::promise<int> p;
std::future<int> fp = p.get_future();
// 另一线程：p.set_value(42); 或 p.set_exception(std::current_exception());
fp.get();                                  // 若设置的是异常，这里重新抛出

// 4. packaged_task：可投递的任务
std::packaged_task<int(int)> task([](int x) { return x + 1; });
std::future<int> ft = task.get_future();   // 只能调用一次
std::thread t(std::move(task), 41);        // packaged_task 可移动

// 5. shared_future：多次读取
std::shared_future<int> sf = std::async([]{ return 7; }).share();
int a = sf.get();  int b = sf.get();       // 可重复调用

// 6. 异常与协议错误
try { fp.get(); }
catch (const std::future_error& e) { /* e.code() == std::future_errc::broken_promise */ }
```

## 四、代码示例

### 示例 1：async 分片求和与超时探测

```cpp
#include <chrono>
#include <future>
#include <iostream>
#include <numeric>
#include <vector>

int sum(const std::vector<int>& v, std::size_t b, std::size_t e) {
    return std::accumulate(v.begin() + b, v.begin() + e, 0);
}

int main() {
    std::vector<int> v(1000);
    std::iota(v.begin(), v.end(), 1);            // 1..1000

    auto f1 = std::async(std::launch::async, sum, std::cref(v), 0, 500);
    auto f2 = std::async(std::launch::async, sum, std::cref(v), 500, 1000);

    if (f1.wait_for(std::chrono::milliseconds(5)) == std::future_status::timeout)
        std::cout << "分片 1 还没算完\n";

    std::cout << f1.get() + f2.get() << '\n';    // 500500
}
```

**要点**：`sum` 接收 `const std::vector<int>&`，但 `async` 会把实参 decay 拷贝，要真传引用必须 `std::cref` 并用 `std::ref` 管住生命周期。`wait_for` 适合做进度探测或超时降级，但超时后**不要**再对同一个 future 反复 `get`，`get` 仍然会阻塞。

### 示例 2：promise 传递异常，以及 broken promise

```cpp
#include <exception>
#include <future>
#include <iostream>
#include <stdexcept>
#include <thread>

void worker(std::promise<int> p) {            // promise 不可拷贝，按值接收 move
    try {
        throw std::runtime_error("计算失败");
    } catch (...) {
        p.set_exception(std::current_exception());   // 异常存进共享状态
    }
}

std::future<int> abandoned() {                // broken promise 演示
    std::promise<int> p;
    auto f = p.get_future();
    return f;                                 // p 析构且未设值
}

int main() {
    std::promise<int> p;
    auto f = p.get_future();
    std::thread t(worker, std::move(p));
    try {
        std::cout << f.get() << '\n';
    } catch (const std::exception& e) {
        std::cout << "子线程异常: " << e.what() << '\n';
    }
    t.join();

    try {
        abandoned().get();                    // 抛出 future_error(broken_promise)
    } catch (const std::future_error& e) {
        std::cout << "承诺未兑现: " << e.code().message() << '\n';
    }
}
```

**要点**：异常不是「跨线程抛」，而是被存进共享状态、在 `get()` 处重抛。反过来说，**从未 `get()` 的异常会被静默丢弃**——这是任务式并发里最容易被忽略的失败路径。promise 析构时若仍未设值，`future.get()` 抛 `broken_promise`，而不是永远挂起。

### 示例 3：packaged_task 投递到线程

```cpp
#include <future>
#include <iostream>
#include <thread>
#include <utility>

int compute(int x) { return x * x; }

int main() {
    std::packaged_task<int(int)> task(compute);
    std::future<int> f = task.get_future();   // 只能调用一次

    std::thread t(std::move(task), 12);       // packaged_task 可移动，不可拷贝
    std::cout << f.get() << '\n';             // 144
    t.join();
}
```

**要点**：`packaged_task` 把「可调用对象」与「结果通道」绑定成一个可移动对象，这正是线程池 `submit` 的实现方式：`std::function` 类型擦除不方便拿返回值，而 `packaged_task` 自带 `future`。`get_future()` 对同一个任务只能调用一次，第二次抛 `future_already_retrieved`。

### 示例 4：async 的两个坑——析构阻塞与 deferred

```cpp
#include <chrono>
#include <future>
#include <iostream>

void destructorBlocks() {
    auto f = std::async(std::launch::async, [] {
        std::this_thread::sleep_for(std::chrono::seconds(1));
        return 1;
    });
    // 没有 get/wait，直接离开作用域
}   // future 析构会等待任务完成 → 此行阻塞约 1 秒

int main() {
    destructorBlocks();

    auto f = std::async(std::launch::deferred, [] {
        std::cout << "deferred 在 get 时才执行\n";
        return 42;
    });
    std::cout << "调用 get 之前不会执行\n";
    std::cout << f.get() << '\n';   // 此刻才在 main 线程执行
}
```

**要点**：`launch::async` 返回的 `future`，若尚未 `get`/`wait` 就析构，标准要求析构等待任务完成（等价于隐式同步），所以它既可能成为隐式的性能坑，也可以故意利用来做 RAII 等待。`deferred` 则相反：不 `get`/`wait` 就永远不执行，而 `get` 时是在**当前线程**同步执行——如果当前线程正持有某把任务也要用的锁，就会自锁死。

## 五、常见陷阱与最佳实践

| 陷阱 | 原因 | 正确做法 |
| --- | --- | --- |
| 对同一个 `future` 调用两次 `get()` | 共享状态被 `get` 取走后 `valid()` 变 `false` | 需要多次读取时先 `share()` 得到 `shared_future` |
| 用 `std::async` 默认策略 | 默认是 `async \| deferred`，实现可能选 delayed，于是根本没并发 | 明确传 `std::launch::async`，或接受同步语义 |
| 忘记 `get` 或 `wait` | `async` 的 `future` 析构会阻塞；`deferred` 则根本不执行 | 明确等待点，或用 RAII 包装确保加入等待 |
| promise 析构时未设值 | 共享状态未就绪，读者拿到 `broken_promise` | 所有路径（含异常路径）都 `set_value`/`set_exception` |
| 异常被静默丢弃 | 只有 `get()` 才重抛，无人 `get` 就无人知晓 | 收集所有 future 并在统一位置 `get`，或记录日志 |
| 持锁时 `get()`/`wait()` | 任务可能需要同一把锁，互相等待形成死锁 | 在锁外等待；或改用回调/事件驱动 |
| `packaged_task::get_future` 调用两次 | 协议规定只能取一次 | 保存返回的 `future`，不要重复获取 |
| 把 `future` 当可拷贝对象传参 | `future` 不可拷贝 | 传引用/指针，或换 `shared_future` |
| 在 UI/事件循环线程里 `get()` | 阻塞主循环，界面无响应 | 用 `wait_for` + 轮询，或回调/`then` 风格延续 |

## 六、与其他主题的关系

- **前置**：[线程基础](../线程基础/README.md)——`async`/`promise` 最终仍是线程在跑。
- **前置**：[condition_variable](../condition_variable/README.md)——共享状态的「等待就绪」就是用条件变量实现的。
- **前置**：[mutex、lock_guard、unique_lock](../mutex、lock_guard、unique_lock/README.md)——共享状态内部的同步机制。
- **延伸**：[线程池基础](../线程池基础/README.md)——线程池的 `submit` 正是 `packaged_task` + 任务队列。
- **延伸**：[数据竞争、死锁、并发安全](../数据竞争、死锁、并发安全/README.md)——误用同步原语是死锁主因。
- **跨章**：[异常处理与错误管理](../../7.%20异常处理与错误管理/README.md)——异常如何跨线程传播、`exception_ptr` 的用法。
- **跨章**：[现代 C++ 特性](../../6.%20现代%20C++%20特性/README.md)——移动语义是 `promise`/`packaged_task` 能投递的前提。

## 七、自测与面试追问

1. `std::future` 的 `get()` 为什么只能调用一次？想要多次读取结果该怎么办？
2. `std::async` 的三种启动策略分别意味着什么？为什么默认策略可能让程序「没有并发」？
3. `launch::async` 的 `future` 在析构时会发生什么？这算不算一个隐式同步点？
4. `std::promise` 和 `std::packaged_task` 都能产生 `future`，它们的适用场景有什么区别？
5. 子线程抛出的异常如何到达主线程？如果主线程从未 `get()`，这个异常去哪了？
6. 什么是 broken promise？在什么情况下 `future.get()` 会抛出它而不是永久阻塞？
7. `std::future` 为什么不可拷贝？`shared_future` 又是如何支持多线程共享结果的？
8. 如何用 `future` 实现「最多等 100ms，超时就降级」？超时之后还能继续等吗？
