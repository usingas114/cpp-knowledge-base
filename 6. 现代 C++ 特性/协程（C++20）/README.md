> 所属章节：[6. 现代 C++ 特性](../README.md)｜[返回知识库总目录](../../README.md)

# 协程（C++20）

## 一、定位与解决的问题

协程（coroutine）是「可挂起、可恢复的函数」：执行到某个点主动让出控制权，之后从该点继续。它把异步代码从「回调嵌套 / 手写状态机」还原成顺序写法——`co_await` 一个网络请求，读起来和同步阻塞调用一样，但线程不会被阻塞。对「等待 IO、逐条产出序列、把大任务拆段执行」这类场景，协程显著降低了状态管理的复杂度。

C++20 的协程是**无栈协程**（stackless coroutine）：没有独立栈，编译器把协程体改写成状态机，把跨挂起点的局部变量放到堆上的**协程帧**（coroutine frame）里。挂起时只保存少量状态并返回调用者，恢复时跳回状态机，因此挂起开销很小；代价是协程帧通常需要一次堆分配（编译器可做分配消除），且**只能在协程函数体内挂起**，不能像有栈协程（fiber）那样在任意嵌套的普通函数里暂停。

必须强调：C++20 只标准化了**语言机制**（`co_await`/`co_yield`/`co_return`、`promise_type`、`coroutine_handle`），没有提供标准调度器、事件循环或 IO 库。协程本身不会让代码「自动异步」——异步能力来自你选用的库（Asio、cppcoro、libunifex、Qt 等）或自研运行时；C++26 的 `std::execution`（P2300）才补上执行器/调度这一层。

## 二、核心概念

| 概念 | 说明 | 关键要点 |
| --- | --- | --- |
| 协程函数 | 函数体含 `co_await`/`co_yield`/`co_return` 的函数 | 编译期改造成状态机；不是线程，挂起不阻塞线程 |
| `promise_type` | 返回类型内嵌的承诺类型 | 决定挂起/恢复行为、结果存储、异常处理与新协程创建 |
| `coroutine_handle` | 指向协程帧的非拥有句柄 | `resume`/`destroy`/`done`/`promise`；拷贝安全但不管理生命周期 |
| `co_await` | 挂起等待一个 awaitable | 需要 `await_ready`/`await_suspend`/`await_resume` 三个成员 |
| `co_yield` | 产出一个值并挂起 | 等价于 `co_await promise.yield_value(x)` |
| `co_return` | 结束协程并交回结果 | 调 `return_value`/`return_void`；不能与普通 `return` 混用 |
| 协程帧 | 存放参数、局部变量、挂起点的状态块 | 参数按值拷贝进帧、引用按引用存；可被分配消除优化 |
| 无栈协程 | 没有独立栈，靠状态机挂起恢复 | 挂起成本低；但只能在协程体内挂起，不能跨普通函数暂停 |
| 对称转移 | `await_suspend` 返回下一个句柄 | 直接跳转而非递归恢复，避免深层等待导致栈增长 |
| 标准库支持 | `std::generator`（C++23）是唯一标准协程类型 | C++20 无生成器、无调度器；C++26 `std::execution` 补调度 |

## 三、语法速查

```cpp
#include <coroutine>

Task f() {
    co_await expr;       // 挂起等待 awaitable
    co_yield value;      // 产出并挂起（生成器）
    co_return value;     // 结束；co_return; 对应 return_void
}

struct Task {                             // 返回类型必须提供 promise_type
    struct promise_type {
        Task get_return_object();
        std::suspend_always initial_suspend() noexcept;  // 创建后是否立即挂起
        std::suspend_always final_suspend() noexcept;    // 结束前是否挂起（必须 noexcept）
        void return_void();                              // 或 void return_value(int);
        void unhandled_exception();                      // 协程内未捕获异常
        std::suspend_always yield_value(int v);          // co_yield v
    };
};

// awaitable 协议：表达式结果需要能拿到 awaiter
struct Awaiter {
    bool await_ready() const noexcept;                        // true = 不挂起
    void await_suspend(std::coroutine_handle<> h) noexcept;   // 可返回句柄做对称转移
    int  await_resume();                                      // 恢复后 co_await 的值
};

std::suspend_always{}; std::suspend_never{};  // 一定挂起 / 不挂起
std::noop_coroutine();                        // 空协程，对称转移的终点
auto h = std::coroutine_handle<P>::from_promise(p);
h.resume(); h.destroy(); h.done(); h.promise();
```

## 四、代码示例

### 示例 1：手写生成器——最小可用 `promise_type`

```cpp
#include <coroutine>
#include <iostream>
#include <utility>

template <typename T>
class Generator {
public:
    struct promise_type {
        T current{};
        Generator get_return_object() {
            return Generator{std::coroutine_handle<promise_type>::from_promise(*this)};
        }
        std::suspend_always initial_suspend() noexcept { return {}; }  // 惰性：调用不执行
        std::suspend_always final_suspend() noexcept { return {}; }
        void unhandled_exception() { std::terminate(); }
        void return_void() {}
        std::suspend_always yield_value(T v) { current = std::move(v); return {}; }
    };
    explicit Generator(std::coroutine_handle<promise_type> h) : handle_(h) {}
    ~Generator() { if (handle_) handle_.destroy(); }   // 帧的所有权归 Generator
    Generator(const Generator&) = delete;
    Generator(Generator&& o) noexcept : handle_(std::exchange(o.handle_, {})) {}
    bool next() {
        if (!handle_ || handle_.done()) return false;
        handle_.resume();
        return !handle_.done();
    }
    const T& value() const { return handle_.promise().current; }
private:
    std::coroutine_handle<promise_type> handle_;
};

Generator<int> range(int n) {
    for (int i = 0; i < n; ++i) co_yield i;   // 每次挂起交出一个值
}

int main() {
    auto g = range(5);
    while (g.next()) std::cout << g.value() << ' ';   // 0 1 2 3 4
}
```

**要点**：`initial_suspend` 返回 `suspend_always` 表示惰性启动；`co_yield` 把值写进 promise 并挂起；`~Generator` 销毁帧，帧内局部变量随之析构——**帧的所有权必须由某个 RAII 类型持有**。

### 示例 2：异步任务——`co_await` 串联与对称转移

```cpp
#include <coroutine>
#include <iostream>
#include <utility>

class LazyTask {
public:
    struct promise_type {
        int value = 0;
        std::coroutine_handle<> continuation{};      // 谁来恢复我
        LazyTask get_return_object() {
            return LazyTask{std::coroutine_handle<promise_type>::from_promise(*this)};
        }
        std::suspend_always initial_suspend() noexcept { return {}; }
        struct FinalAwaiter {
            bool await_ready() const noexcept { return false; }
            std::coroutine_handle<> await_suspend(std::coroutine_handle<promise_type> h) noexcept {
                auto c = h.promise().continuation;
                return c ? c : std::noop_coroutine();   // 对称转移回父协程
            }
            void await_resume() const noexcept {}
        };
        FinalAwaiter final_suspend() noexcept { return {}; }
        void return_value(int v) { value = v; }
        void unhandled_exception() { std::terminate(); }
    };
    explicit LazyTask(std::coroutine_handle<promise_type> h) : h_(h) {}
    ~LazyTask() { if (h_) h_.destroy(); }
    LazyTask(LazyTask&& o) noexcept : h_(std::exchange(o.h_, {})) {}
    LazyTask(const LazyTask&) = delete;

    bool await_ready() const noexcept { return false; }
    std::coroutine_handle<> await_suspend(std::coroutine_handle<> caller) noexcept {
        h_.promise().continuation = caller;   // 记录调用者
        return h_;                            // 直接恢复子协程
    }
    int await_resume() const { return h_.promise().value; }
    int result() { if (!h_.done()) h_.resume(); return h_.promise().value; }

private:
    std::coroutine_handle<promise_type> h_;
};

LazyTask addOne(int x) { co_return x + 1; }

LazyTask twiceAddOne(int x) {
    int r = co_await addOne(x);   // 等待子任务，读作同步代码
    co_return r * 2;
}

int main() {
    auto t = twiceAddOne(10);
    std::cout << t.result() << '\n';   // 22
}
```

**要点**：`await_suspend` 返回 `coroutine_handle<>` 构成**对称转移**——子协程结束时直接跳回父协程，不需要递归恢复调用链，因此深层嵌套等待不会增长栈。这是协程库实现高性能等待的标准手法。

### 示例 3：C++23 `std::generator`

```cpp
// C++23：<generator>
#include <generator>
#include <iostream>
#include <ranges>

std::generator<int> range(int n) {
    for (int i = 0; i < n; ++i) co_yield i;
}

std::generator<int> fib() {
    int a = 0, b = 1;
    while (true) {
        co_yield a;
        int t = a + b; a = b; b = t;
    }
}

int main() {
    for (int x : range(5)) std::cout << x << ' ';                       // 0 1 2 3 4
    for (int x : fib() | std::views::take(10)) std::cout << x << ' ';   // 0 1 1 2 3 5 8 13 21 34
}
```

**要点**：`std::generator` 是 C++23 标准库唯一的标准协程类型，同步、惰性、可直接用于 range for 与 views 管道；C++20 项目要么手写生成器（如示例 1），要么用 cppcoro 等第三方库。

**协程帧的生命周期**：帧内局部变量在 `destroy()` 或正常结束时析构，但帧里保存的**引用**不会延长被引用对象的生命周期。因此异步接口倾向于按值传参或传共享所有权，并且必须由 RAII 类型持有 `coroutine_handle`（示例 1 的 `Generator` 就是最小示范）。

## 五、常见陷阱与最佳实践

| 陷阱 | 原因 | 正确做法 |
| --- | --- | --- |
| `co_await` 引用临时对象 | 临时对象在挂起点已销毁 | 需要跨挂起的值按值移入帧 |
| 协程参数按引用传递 | 帧里存引用，调用方对象可能先亡 | 传值、`shared_ptr`，或调用者保证生命周期 |
| 忘记 `destroy()` 帧 | `final_suspend` 挂起的句柄不会自动释放 | 用 RAII 类型持有 `coroutine_handle`，析构中 `destroy` |
| `final_suspend` 不声明 `noexcept` | 标准要求其为 `noexcept` | 显式 `noexcept`，返回挂起器 |
| 误以为协程等于线程/并行 | 协程只是并发结构，不创建执行资源 | 需要调度器/线程池/IO 多路复用配合 |
| 跨线程 `resume` 无同步 | `coroutine_handle` 本身不是线程安全的 | 用队列/锁/原子把恢复权移交单一线程 |
| 在析构函数里 `co_await` | 析构函数不能是协程 | 提供显式 `close()`/`join()` |
| 对 `done()` 的协程再 `resume()` | 在已结束的协程上恢复是未定义行为 | 恢复前检查 `done()` |
| 以为标准自带生成器与调度器 | `std::generator` 是 C++23；调度器 C++26 才有 | C++20 用第三方库或手写；C++26 关注 `std::execution` |

## 六、与其他主题的关系

- **前置**：[3. 内存管理与资源管理](../../3.%20内存管理与资源管理/README.md)——协程帧的分配与析构、RAII 与所有权，是理解协程生命周期的前提。
- **前置**：[8. 并发与多线程](../../8.%20并发与多线程/README.md)——协程是并发模型，需与线程、同步原语区分清楚。
- **同章**：[智能指针](../智能指针/README.md)——异步任务常把协程句柄/帧所有权交给 RAII 包装（`unique_ptr` 形式）。
- **同章**：[概念与 ranges（C++20）](../概念与%20ranges（C++20）/README.md)——`std::generator` 可直接接入 views 管道，构成惰性数据流。
- **延伸**：[7. 异常处理与错误管理](../../7.%20异常处理与错误管理/README.md)——协程内异常的捕获与经 `promise_type` 重新抛出。
- **延伸**：[11. 应用方向进阶](../../11.%20应用方向进阶/README.md)——以 Asio、C++26 `std::execution` 为代表的异步框架落地。

## 七、自测与面试追问

1. 为什么说 C++20 协程是「无栈协程」？它和有栈协程（fiber）在挂起能力上的根本区别是什么？
2. `co_await` 的完整流程是什么？`await_ready`、`await_suspend`、`await_resume` 分别在什么时候被调用？
3. `promise_type` 的哪些成员是必需的？`initial_suspend` 和 `final_suspend` 返回 `suspend_always` 还是 `suspend_never` 分别意味着什么？
4. `co_yield`、`co_return`、`return` 三者的区别？为什么协程函数里不能混用 `return`？
5. `coroutine_handle` 拥有协程帧吗？谁负责销毁帧？`final_suspend` 挂起后忘记 `destroy()` 会发生什么？
6. 对称转移（symmetric transfer）解决了什么问题？为什么异步库大量使用它？
7. 生成器与异步任务在 `promise_type` 设计上的主要差异是什么？各适合什么场景？
8. 为什么 C++20 有协程仍然需要第三方异步库？C++26 `std::execution` 补上了哪一层？
