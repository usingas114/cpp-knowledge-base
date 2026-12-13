> 所属章节：[8. 并发与多线程](../README.md)｜[返回知识库总目录](../../README.md)

# condition_variable

## 一、定位与解决的问题

线程之间除了「互斥地访问数据」，还需要「等一个事件发生再继续」。最朴素的做法是忙等（busy-waiting）或固定 `sleep` 轮询：前者空烧 CPU、后者要么延迟过大要么仍未同步。**条件变量**（condition variable）把「检查条件」和「睡眠」合并成一个原子动作：`wait` 在释放互斥量的同时让线程睡眠，被 `notify` 唤醒后再重新加锁、重新检查条件。

它解决的正是**等待/通知**（wait/notify）这一对语义，典型场景是生产者-消费者队列、任务分发、初始化屏障、关闭通知。但条件变量有三个必须同时理解的坑：**虚假唤醒**（spurious wakeup，没有通知也可能醒）、**丢失唤醒**（notify 发生在 wait 之前，通知直接丢弃）、**关闭语义**（生产结束后消费者如何退出）。这三者共同决定了唯一正确的写法——**谓词 + 共享状态 + 同一个互斥量**。

## 二、核心概念

| 概念 | 说明 | 关键要点 |
| --- | --- | --- |
| `std::condition_variable` | 只能配合 `std::unique_lock<std::mutex>` 使用 | 接口被标准限定，不能配 `lock_guard` |
| `std::condition_variable_any` | 可配任意满足 BasicLockable 的锁（如 `shared_lock`） | 更通用，内部多一层间接，开销更大 |
| `wait(lock)` | 原子地「释放锁 + 睡眠」，醒来重新加锁 | 裸用一定会踩虚假唤醒，禁止单独使用 |
| `wait(lock, pred)` | 等价于 `while (!pred()) wait(lock);` | 谓词重载是唯一推荐用法 |
| 虚假唤醒 | 操作系统/实现允许无通知地唤醒等待者 | 必须靠谓词循环复查条件，不能假设「醒了就是条件成立」 |
| `notify_one` | 唤醒一个等待者（具体哪个不确定） | 无等待者时通知被丢弃，不排队 |
| `notify_all` | 唤醒全部等待者 | 关闭、状态整体切换时必须用它 |
| 丢失唤醒 | 通知早于 `wait`，且没有检查状态 | 谓词 + 持锁修改状态可修复：状态本身就是「通知记录」 |
| 等待谓词 | 在持锁状态下被反复求值的可调用对象 | 只做内存判断，禁止耗时/阻塞操作 |
| `wait_for` / `wait_until` | 带超时的等待，返回 `cv_status` 或 `bool` | 超时不是错误，要按返回值分支处理 |
| 关闭语义 | 用 `done`/`closed` 标志 + `notify_all` 终止消费者 | 谓词写成 `!queue.empty() \|\| closed` |
| 生产者-消费者 | 队列 + 两个条件变量（非空/非满） | 单条件变量容易把「队列满」的等待者错误唤醒 |

## 三、语法速查

```cpp
#include <condition_variable>
#include <mutex>
#include <queue>

std::mutex m;
std::condition_variable cv;
std::queue<int> q;
bool done = false;

// 等待方：谓词重载，内部自动 while 循环
{
    std::unique_lock<std::mutex> lk(m);
    cv.wait(lk, [] { return !q.empty() || done; });   // 醒来后条件仍不成立会继续睡
    // 此时持锁，条件成立
}

// 通知方：先在锁内改状态，再通知（通知本身可不持锁）
{
    std::lock_guard<std::mutex> g(m);
    q.push(42);
}                                                      // 先改状态
cv.notify_one();                                       // 再唤醒，避免「唤醒后抢不到锁」

// 超时等待：带谓词返回 bool，不带谓词返回 std::cv_status
// bool ok = cv.wait_for(lk, std::chrono::milliseconds(100),
//                       [] { return ready; });
// auto st = cv.wait_until(lk, std::chrono::steady_clock::now() + 1s);
// st == std::cv_status::timeout ? ... : ...;

// C++20：jthread + stop_token 的协作式取消
// while (!stop.stop_requested()) { cv.wait_for(lk, 100ms, pred); }
```

## 四、代码示例

### 示例 1：有界队列的生产者-消费者

```cpp
#include <condition_variable>
#include <iostream>
#include <mutex>
#include <queue>
#include <thread>
#include <vector>

template <typename T>
class BoundedQueue {
public:
    explicit BoundedQueue(std::size_t cap) : cap_(cap) {}

    bool push(T v) {
        std::unique_lock<std::mutex> lk(m_);
        notFull_.wait(lk, [&] { return q_.size() < cap_ || closed_; });
        if (closed_) return false;          // 已关闭，拒绝接收
        q_.push(std::move(v));
        lk.unlock();                        // 先解锁再通知，避免被唤醒者空等锁
        notEmpty_.notify_one();             // 只唤醒一个消费者
        return true;
    }

    bool pop(T& out) {
        std::unique_lock<std::mutex> lk(m_);
        notEmpty_.wait(lk, [&] { return !q_.empty() || closed_; });
        if (q_.empty()) return false;       // 已关闭且排空 → 消费者退出
        out = std::move(q_.front());
        q_.pop();
        lk.unlock();
        notFull_.notify_one();              // 腾出空位
        return true;
    }

    void close() {
        {
            std::lock_guard<std::mutex> g(m_);
            closed_ = true;
        }
        notEmpty_.notify_all();             // 关闭必须唤醒全部
        notFull_.notify_all();
    }

private:
    std::mutex m_;
    std::condition_variable notEmpty_, notFull_;
    std::queue<T> q_;
    std::size_t cap_;
    bool closed_ = false;
};

int main() {
    BoundedQueue<int> q(4);
    std::vector<std::thread> producers, consumers;

    for (int p = 0; p < 2; ++p)
        producers.emplace_back([&q, p] {
            for (int i = 0; i < 5; ++i) q.push(p * 100 + i);
        });
    for (int c = 0; c < 2; ++c)
        consumers.emplace_back([&q] {
            int v = 0;
            while (q.pop(v)) std::cout << "消费 " << v << '\n';
        });

    for (auto& t : producers) t.join();    // 生产者先结束
    q.close();                             // 再关闭，通知消费者退出
    for (auto& t : consumers) t.join();
}
```

**要点**：`notEmpty_` 与 `notFull_` 共用一把互斥量但语义分离；关闭时 `notify_all`，否则部分消费者会永远停在 `wait` 上；`pop` 返回 `false` 是消费者的正常退出条件，不是错误。

### 示例 2：丢失唤醒——通知不会排队

```cpp
#include <chrono>
#include <condition_variable>
#include <mutex>
#include <thread>

std::mutex m;
std::condition_variable cv;
bool ready = false;

void notifierFirst() {                     // 错误示范
    {
        std::lock_guard<std::mutex> g(m);
        ready = true;
    }
    cv.notify_one();                       // 此刻没有等待者 → 通知被直接丢弃
}

void badWaiter() {
    std::this_thread::sleep_for(std::chrono::milliseconds(10));
    std::unique_lock<std::mutex> lk(m);
    cv.wait(lk);                           // 永远等不到第二次通知，且无法排除虚假唤醒
}

void goodWaiter() {                        // 正确写法
    std::unique_lock<std::mutex> lk(m);
    cv.wait(lk, [] { return ready; });     // 若 ready 已为 true，立即返回
}
```

**要点**：条件变量**没有记忆**，`notify` 不会为将来的 `wait` 记账。真正记住状态的是受互斥量保护的共享变量，谓词只是「查账」。同理，先 `wait` 后 `notify` 也不是正确性来源，正确性只来自「状态 + 谓词」。

### 示例 3：`condition_variable_any` 配合读写锁

```cpp
#include <condition_variable>
#include <mutex>
#include <shared_mutex>

std::shared_mutex rw;
std::condition_variable_any cvAny;
bool dataReady = false;

void reader() {
    std::shared_lock<std::shared_mutex> rl(rw);      // 共享锁，不是 unique_lock
    cvAny.wait(rl, [] { return dataReady; });        // 只有 _any 版本能接受它
    // 读数据……
}

void writer() {
    {
        std::unique_lock<std::shared_mutex> wl(rw);
        dataReady = true;
    }
    cvAny.notify_all();
}
```

**要点**：`std::condition_variable` 的类型擦除是「固定为 `unique_lock<std::mutex>`」，所以需要配合 `shared_lock`、`timed_mutex` 等其它锁类型时只能用 `condition_variable_any`。代价是 `_any` 内部要额外分配/管理以完成原子唤醒，比普通版本慢。

## 五、常见陷阱与最佳实践

| 陷阱 | 原因 | 正确做法 |
| --- | --- | --- |
| 裸 `wait(lk)` 不写谓词 | 虚假唤醒后误以为条件成立，处理脏数据 | 一律用 `wait(lk, pred)`，等价于 `while(!pred()) wait(lk);` |
| 先 `notify` 后 `wait` | 条件变量不保存通知，唤醒丢失 | 把状态写进受锁保护的变量，用谓词查询状态 |
| 改状态时不持锁 | 谓词读取与写者没有 happens-before，数据竞争 | 在**同一把互斥量**下修改被谓词检查的状态 |
| 关闭时只 `notify_one` | 其他消费者永远阻塞在等待中 | 关闭/整体状态变化用 `notify_all` |
| 谓词里做耗时操作 | 谓词在持锁状态下反复执行，阻塞所有等待者 | 谓词只做简单内存判断 |
| 持锁调用 `notify` | 被唤醒线程醒来先抢锁，产生额外唤醒抖动 | 先解锁（或缩小锁范围）再 `notify`，正确性不受影响 |
| `wait` 醒后不重新检查队列 | `notify_one` 唤醒的未必是能推进工作的线程 | 用谓词把「什么条件下可继续」写完整 |
| 用一个条件变量承载多种事件 | 唤醒语义混淆，出现「醒了但不能干活」 | 按事件拆多个条件变量，或每次 `notify_all` + 完整谓词 |
| 把条件变量当一次性事件用 | 需自己管理状态与生命周期 | 一次性事件优先用 `std::future`/`std::promise` |

## 六、与其他主题的关系

- **前置**：[线程基础](../线程基础/README.md)——等待与通知至少涉及两条线程。
- **前置**：[mutex、lock_guard、unique_lock](../mutex、lock_guard、unique_lock/README.md)——`wait` 的原子「解锁+睡眠」建立在 `unique_lock` 之上。
- **延伸**：[atomic 与内存序](../atomic%20与内存序/README.md)——理解通知为什么能建立可见性，需要 happens-before。
- **延伸**：[future、promise、async](../future、promise、async/README.md)——`promise`/`future` 内部就是条件变量之上的更高层封装。
- **延伸**：[线程池基础](../线程池基础/README.md)——任务队列 + 条件变量是线程池的最小骨架。
- **延伸**：[数据竞争、死锁、并发安全](../数据竞争、死锁、并发安全/README.md)——关闭时序与等待队列是死锁高发区。
- **跨章**：[标准库与 STL](../../4.%20标准库与%20STL/README.md)——`std::queue`/`std::deque` 是任务队列的常用容器。

## 七、自测与面试追问

1. `wait` 为什么必须与互斥量配合？它在睡眠期间锁处于什么状态？
2. 什么是虚假唤醒？为什么 `wait(lk, pred)` 能处理它，而裸 `wait(lk)` 不能？
3. 条件变量会「记住」之前的 `notify` 吗？如果不会，先通知后等待为什么会出问题？
4. `notify_one` 和 `notify_all` 分别适用什么场景？关闭队列时为什么必须用后者？
5. 生产者-消费者模型中，为什么通常需要两个条件变量？只用一个会出什么错？
6. 为什么推荐在解锁之后调用 `notify`？在持锁时调用会不会导致错误？
7. `std::condition_variable` 与 `std::condition_variable_any` 的区别是什么？后者的性能代价从何而来？
8. 如何实现「队列关闭后消费者干净退出，且不丢已入队任务」？请写出谓词与关闭流程。
