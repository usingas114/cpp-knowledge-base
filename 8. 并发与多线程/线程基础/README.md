> 所属章节：[8. 并发与多线程](../README.md)｜[返回知识库总目录](../../README.md)

# std::thread 线程基础

## 一、定位与解决的问题

`std::thread` 是 C++11 引入于 `<thread>` 的标准线程抽象：它把操作系统线程（POSIX 的 `pthread_create`、Windows 的 `CreateThread`）封装成一个 C++ 类，让「启动一条并发执行流」变成一次普通构造，让「等待它结束」变成一次 `join()` 调用。它解决的问题不是「线程怎么实现」，而是「线程的**所有权**与**生命周期**如何用类型系统表达」。

在 `std::thread` 之前，线程句柄要手工创建、手工回收，异常路径上极易泄漏。`std::thread` 用 RAII 接管了句柄，但没有接管同步策略：它只负责启动和等待，不负责保护共享数据、不负责调度公平性、也不替你决定什么时候该结束。所以本节要回答三个问题——**怎么创建并传参**、**由谁负责 join**、**线程对象析构时到底发生了什么**。

这是本章一切内容的地基：互斥量保护的是「多条线程」的共享数据，条件变量等待的是「另一条线程」的通知，线程池复用的是「一批已经存在的线程」。不理解 `join` 与 `detach` 的语义，后面的锁和条件变量就只能靠背 API。

## 二、核心概念

| 概念 | 说明 | 关键要点 |
| --- | --- | --- |
| 可连接状态 | `joinable() == true` 表示对象关联着一条尚未结束、也未分离的线程 | `join()`/`detach()` 都把它变回 `false` |
| `join()` | 阻塞当前线程，直到目标线程执行完毕 | 最多调用一次；不能 join 自己 |
| `detach()` | 让线程与对象脱钩，转后台运行 | 之后无法等待结果，外部数据生命周期需自行保证 |
| 可移动不可拷贝 | 线程所有权唯一，移动即转移 | `std::thread t2 = std::move(t1);` |
| `std::terminate` | 析构时若仍 `joinable()`，标准规定直接终止进程 | 不是抛异常，没有栈展开，不给你挽救机会 |
| 线程函数参数 | 实参被 `decay` 拷贝进线程内部存储 | 要真引用必须 `std::ref`/`std::cref` |
| 线程标识 | `std::thread::id`，默认构造值表示「无关联线程」 | 可比较、可哈希、可打日志 |
| `hardware_concurrency()` | 返回可用硬件线程数（逻辑核数） | 允许返回 0，只能当参考值 |
| `std::jthread` | C++20 的可自动 join 线程，携带 `stop_token` | 析构自动 `join()`，移动赋值会先 `request_stop()` |
| `main` 返回 | 等价于调用 `std::exit`，会销毁静态存储期对象并终止进程 | 返回前必须 `join`；`detach` 也不保证在静态对象销毁前结束 |
| 主线程与子线程 | `main` 结束不代表子线程结束，进程退出会强杀所有线程 | 线程里访问全局/静态对象时尤其要小心 |

## 三、语法速查

```cpp
#include <thread>
#include <chrono>

// 1. 创建：任意可调用对象（普通函数 / lambda / 成员函数 / 函数对象）
std::thread t1(func, arg1, arg2);           // 普通函数 + 参数
std::thread t2([]{ /* ... */ });            // lambda
std::thread t3(&Worker::run, &worker, 42);  // 成员函数：对象在前，参数在后
std::thread t4(std::move(otherThread));     // 移动构造，转移所有权

// 2. 生命周期：join 或 detach，二选一，且只能做一次
t1.join();                    // 阻塞等待结束
t2.detach();                  // 脱钩，后台运行
bool alive = t3.joinable();   // 是否仍关联着线程
std::thread::id id = t3.get_id();

// 3. 传参：实参默认按值 decay 拷贝到线程存储
std::thread t5(f, std::ref(x));    // 真引用（x 必须活到线程结束）
std::thread t6(g, std::cref(y));   // 只读引用

// 4. 线程内部
std::this_thread::get_id();
std::this_thread::sleep_for(std::chrono::milliseconds(10));
std::this_thread::yield();          // 让出时间片，提示调度器

// 5. 规模与 C++20 可选写法
unsigned n = std::thread::hardware_concurrency();  // 可能为 0
// std::jthread jt([]{ /* ... */ });   // C++20：析构自动 join
// jt.request_stop();                   // C++20：协作式取消信号
```

## 四、代码示例

### 示例 1：三种线程入口

```cpp
#include <iostream>
#include <thread>

void freeFunction(int id) { std::cout << "函数入口 " << id << '\n'; }

struct Worker {
    int base = 0;
    void run(int id) const { std::cout << "成员函数入口 " << base + id << '\n'; }
};

int main() {
    std::thread t1(freeFunction, 1);

    std::thread t2([](int id) { std::cout << "lambda 入口 " << id << '\n'; }, 2);

    Worker w{100};
    std::thread t3(&Worker::run, &w, 3);   // 成员函数：对象地址 + 参数

    t1.join();
    t2.join();
    t3.join();                             // 三条线程都结束后 main 才返回
}
```

**要点**：成员函数的第一个实参是**对象指针**（也可传 `std::ref(w)`）；lambda 的捕获在构造线程对象时就已完成，捕获引用时要保证被捕获对象活到线程结束。

### 示例 2：参数是按值拷贝的

```cpp
#include <functional>
#include <iostream>
#include <string>
#include <thread>

void byValue(std::string s) { std::cout << "副本: " << s << '\n'; }
void byRef(int& x)          { x = 42; }

int main() {
    std::string s = "hello";
    std::thread t1(byValue, s);        // 拷贝一份进线程存储
    s = "changed";                     // 不影响 t1 收到的副本

    int v = 0;
    std::thread t2(byRef, std::ref(v));// 不加 std::ref 会编译失败：int 副本无法绑定 int&

    t1.join();
    t2.join();
    std::cout << "v = " << v << '\n';  // 42
}
```

**要点**：`std::thread` 的构造函数把实参 `decay-copy` 后存进内部元组，再以左值形式传给线程函数。因此「传引用」必须显式 `std::ref`，而 `const T&` 形参可以直接绑定这些副本。

### 示例 3：异常安全地 join

```cpp
#include <thread>
#include <utility>

class ThreadGuard {                     // 经典 RAII 守卫
public:
    explicit ThreadGuard(std::thread& t) : t_(t) {}
    ~ThreadGuard() { if (t_.joinable()) t_.join(); }
    ThreadGuard(const ThreadGuard&) = delete;
    ThreadGuard& operator=(const ThreadGuard&) = delete;
private:
    std::thread& t_;
};

void mayThrow(std::thread& t) {
    ThreadGuard g(t);                   // 无论正常返回还是抛异常，都会 join
    // ... 中途抛出 std::runtime_error ...
}

// C++20 的等价写法，且额外支持协作式取消：
// std::jthread jt([]{ /* ... */ });    // 析构自动 join，忘了 join 也不会 terminate
```

**要点**：守卫只能解决「一定 join」，解决不了「一定不抛出」；若线程函数会抛异常，异常不会跨线程传播，必须在线程函数内部捕获并转存。

### 示例 4：joinable 与 main 返回语义

```cpp
#include <iostream>
#include <thread>
#include <chrono>

int main() {
    std::cout << "硬件并发数: " << std::thread::hardware_concurrency() << '\n';

    std::thread t([] {
        std::this_thread::sleep_for(std::chrono::milliseconds(100));
        std::cout << "子线程完成\n";
    });

    std::cout << "join 前 joinable: " << t.joinable() << '\n';   // 1
    t.join();
    std::cout << "join 后 joinable: " << t.joinable() << '\n';   // 0

    // 若把 t.join() 去掉，t 析构时 joinable() 仍为 true → std::terminate
    // 若改成 t.detach()，主线程可能先销毁静态对象再退出，子线程可能访问已销毁对象
}
```

**要点**：`main` 的 `return 0` 会触发 `std::exit`，进程终止会强制结束所有线程。因此任何仍 `joinable` 的线程对象在 `main` 栈帧销毁时都会走 `std::terminate`，绝不能用「主线程先返回」来偷懒。

## 五、常见陷阱与最佳实践

| 陷阱 | 原因 | 正确做法 |
| --- | --- | --- |
| 线程对象析构时仍 `joinable` | 标准规定调用 `std::terminate`，无异常、无栈展开 | 所有路径显式 `join`/`detach`，或用 RAII 守卫、C++20 `std::jthread` |
| `detach` 后线程访问栈变量/成员 | 线程与对象已脱钩，宿主对象可能先销毁 | `detach` 前把需要的数据**按值拷进**线程；能 join 就别 detach |
| 传引用参数忘记 `std::ref` | 实参被 decay 拷贝，`T&` 无法绑定到右值副本 | 显式 `std::ref`/`std::cref`，并保证目标对象活得更久 |
| 把 `char buf[N]` 交给 detach 线程 | 数组退化为指针，且可能在启动前就析构 | 先转成 `std::string` 按值传 |
| 以为 `main` 返回会等所有线程 | `main` 返回等于 `std::exit`，进程退出强杀线程 | 返回前 join 全部线程 |
| 用 `hardware_concurrency()` 硬定业务线程数 | 返回逻辑核数，可能为 0，且任务常含 I/O 阻塞 | 只作初始参考，按负载与阻塞比例实测调整 |
| 在析构函数里不 join 自有线程 | 子线程可能访问半销毁的 `this` | 析构中先停线程再拆成员，保证 join 在所有成员销毁之前 |
| 一任务一线程 | 线程栈默认 1~8MB，创建/切换开销大 | 线程数接近核数，重任务改用线程池 |

## 六、与其他主题的关系

- **前置**：[内存管理与资源管理](../../3.%20内存管理与资源管理/README.md)——RAII 是线程守卫与 `jthread` 的设计基础。
- **前置**：[现代 C++ 特性](../../6.%20现代%20C++%20特性/README.md)——lambda 捕获、移动语义决定线程入口与所有权转移的写法。
- **延伸**：[mutex、lock_guard、unique_lock](../mutex、lock_guard、unique_lock/README.md)——线程跑起来后，第一件事就是保护共享数据。
- **延伸**：[condition_variable](../condition_variable/README.md)——线程间的等待/通知比 `sleep` 轮询可靠得多。
- **延伸**：[线程池基础](../线程池基础/README.md)——工程中不直接 `new` 线程，而是复用一个池。
- **延伸**：[数据竞争、死锁、并发安全](../数据竞争、死锁、并发安全/README.md)——系统化识别并发错误。
- **跨章**：[性能优化与底层知识](../../10.%20性能优化与底层知识/README.md)——上下文切换与缓存一致性解释了线程数的上限。

## 七、自测与面试追问

1. 线程对象析构时 `joinable()` 为 `true` 会发生什么？标准为什么选择 `std::terminate`，而不是隐式 `join` 或隐式 `detach`？
2. `join()` 与 `detach()` 分别把线程对象变成什么状态？`join()` 之后还能再 `join()` 吗？能 `join` 自己吗？
3. `std::thread t(f, x)` 中 `x` 是如何到达子线程的？为什么 `void f(int&)` 直接传 `int` 会编译失败？
4. 把局部 `char buf[64]` 传给 `detach` 的线程为什么危险？给出两种修正方式。
5. 主线程从 `main` 返回之后，`detach` 的子线程还能安全运行吗？为什么访问全局对象尤其危险？
6. 如何写出异常安全的 join？`std::jthread` 相比手写 RAII 守卫多解决了哪些问题？
7. `hardware_concurrency()` 返回 0 意味着什么？实际项目里线程数应该怎么确定？
8. 为什么 `std::thread` 可移动却不可拷贝？这个设计对容器和返回值优化有什么影响？
