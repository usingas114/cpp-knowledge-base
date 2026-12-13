> 所属章节：[6. 现代 C++ 特性](../README.md)｜[返回知识库总目录](../../README.md)

# 智能指针

## 一、定位与解决的问题

智能指针是 C++ 用 RAII 解决「谁负责 `delete`、什么时候 `delete`」这一核心问题的标准工具。裸指针同时承担「指向」与「拥有」两种语义，调用方无法从类型上看出是否需要释放；异常、提前 `return`、容器中途抛错都会绕过手写 `delete`，造成泄漏。智能指针把「所有权」编码进类型系统：`unique_ptr` 表示独占所有权，`shared_ptr` 表示共享所有权，`weak_ptr` 表示不拥有但可观察。

第 3 章已经从实现角度剖析过控制块、引用计数与删除器；本篇不是实现细节的复述，而是**工程视角的选型与用法总结**：什么场景选哪种指针、怎么在接口签名里表达所有权、工厂函数为什么优先、循环引用怎么破、`enable_shared_from_this` 该在什么时候用。把这些约定固定下来，代码审查时就能用「类型即文档」判断资源归属。

一个实用的判断链：默认用 `unique_ptr`；确实需要多个业主共享生命周期时才升级为 `shared_ptr`；只需要观察、不参与生命周期管理就用裸指针/引用或 `weak_ptr`。绝大多数「智能指针用错」的案例，都是把 `shared_ptr` 当默认选项、或把 `unique_ptr` 在接口里按值乱传。

## 二、核心概念

| 概念 | 说明 | 关键要点 |
| --- | --- | --- |
| `unique_ptr` | 独占所有权，不可拷贝只可移动 | 默认零开销（与裸指针同大小，无状态删除器经空基类优化）；`unique_ptr<T[]>` 用 `delete[]` |
| `shared_ptr` | 共享所有权，强引用计数归零时析构 | 大小通常是裸指针两倍（对象指针 + 控制块指针）；拷贝/析构触发原子操作 |
| `weak_ptr` | 不增加强引用计数的弱引用 | 必须 `lock()` 成 `shared_ptr` 才能访问；用于破环、缓存 |
| 控制块 | 存放强/弱计数、删除器、分配器 | `make_shared` 把对象与控制块一次分配；`weak_ptr` 未过期前内存不释放 |
| 工厂函数 | `make_unique`（C++14）/`make_shared` | 不写 `new`，异常安全；`make_shared` 一次分配且**不能**指定删除器（用 `allocate_shared`） |
| 自定义删除器 | 替代 `delete` 的清理动作 | `unique_ptr` 的删除器是类型的一部分；`shared_ptr` 的删除器被类型擦除 |
| 循环引用 | 两个 `shared_ptr` 互相持有，计数永不归零 | 一端改 `weak_ptr`；单向所有权才是常态 |
| `enable_shared_from_this` | 让对象内部安全地获得指向自己的 `shared_ptr` | 必须公有继承；对象已由 `shared_ptr` 管理后才能调用 |
| 别名构造 | `shared_ptr<T>(sp, ptr)` 共享控制块但指向子对象 | 指向成员或数组元素，不额外管理生命周期 |
| 所有权语义 | 类型签名表达谁负责释放 | 观察用 `T*`/`T&`；转移用 `unique_ptr<T>`；共享入参用 `shared_ptr<T>` |

## 三、语法速查

```cpp
#include <cstdio>
#include <memory>

// 1. 创建：优先工厂函数
auto u1 = std::make_unique<Widget>(args...);   // C++14，独占
auto s1 = std::make_shared<Widget>(args...);   // 共享，对象与控制块一次分配
std::unique_ptr<Widget> u2(new Widget);        // 需要自定义删除器时才手写 new

// 2. 所有权转移（移动，不拷贝）
std::unique_ptr<Widget> u3 = std::move(u1);    // u1 变为 nullptr
sink(std::move(u3));                           // 按值传参表达「交出所有权」
std::shared_ptr<Widget> s2 = s1;               // 拷贝，强计数 +1

// 3. 观察与解引用：get() 只借不拥有，绝不 delete
u2->method();
Widget& ref = *u2;
Widget* raw = u2.get();

// 4. 自定义删除器
std::unique_ptr<FILE, int (*)(FILE*)> fp(std::fopen("a.txt", "r"), &std::fclose);
std::shared_ptr<Widget> sd(new Widget, [](Widget* w) { delete w; });  // 删除器不进类型

// 5. weak_ptr：先 lock 再访问
std::weak_ptr<Widget> w = s1;
if (auto locked = w.lock()) { locked->method(); }   // 成功则临时延长生命周期

// 6. enable_shared_from_this：见示例 4
```

## 四、代码示例

### 示例 1：`unique_ptr` 表达独占与所有权转移

```cpp
#include <iostream>
#include <memory>
#include <vector>
class Buffer {
public:
    explicit Buffer(std::size_t n) : data_(new char[n]), size_(n) {}
    ~Buffer() { delete[] data_; }
    Buffer(const Buffer&) = delete;
    std::size_t size() const { return size_; }
private:
    char* data_;
    std::size_t size_;
};
std::unique_ptr<Buffer> makeBuffer(std::size_t n) { return std::make_unique<Buffer>(n); }
void consume(std::unique_ptr<Buffer> b) { std::cout << "consume " << b->size() << '\n'; }
int main() {
    std::vector<std::unique_ptr<Buffer>> pool;      // 容器存 unique_ptr 完全合法
    pool.push_back(makeBuffer(16));
    pool.emplace_back(std::make_unique<Buffer>(32));
    auto b = makeBuffer(8);
    consume(std::move(b));                          // 转移后 b 为空
    std::cout << std::boolalpha << (b == nullptr) << '\n';
}
```

**要点**：`unique_ptr` 的移动就是「指针 + 置空」，成本可忽略；放进容器、按值返回、按值传参都是推荐写法。

### 示例 2：`shared_ptr` + `weak_ptr` 打破循环引用

```cpp
#include <iostream>
#include <memory>
#include <string>
#include <vector>
class Child;
class Parent {
public:
    std::string name;
    std::vector<std::shared_ptr<Child>> children;
    ~Parent() { std::cout << "Parent 析构: " << name << '\n'; }
};
class Child {
public:
    std::string name;
    std::weak_ptr<Parent> parent;        // 弱引用：不增加强计数
    ~Child() { std::cout << "Child 析构: " << name << '\n'; }
};
int main() {
    {
        auto p = std::make_shared<Parent>();
        p->name = "P";
        auto c = std::make_shared<Child>();
        c->name = "C";
        p->children.push_back(c);        // Parent 强引用 Child
        c->parent = p;                   // Child 弱引用 Parent，无环
        if (auto locked = c->parent.lock())
            std::cout << "父节点: " << locked->name << '\n';
    }                                    // 作用域结束，两个对象都正确析构
    std::cout << "done\n";
}
```

**对照**：若 `parent` 也写成 `shared_ptr<Parent>`，强计数互相支撑，离开作用域后两个析构函数都不会被调用——这就是循环引用泄漏。

### 示例 3：`make_shared`、别名构造与自定义删除器

```cpp
#include <iostream>
#include <memory>
#include <string>
struct Config { std::string host; int port = 0; };
int main() {
    auto cfg = std::make_shared<Config>();      // 对象 + 控制块一次分配
    cfg->host = "0.0.0.0";
    cfg->port = 8080;
    // 别名构造：共享 cfg 的控制块与生命周期，但指向其成员
    std::shared_ptr<std::string> hostAlias(cfg, &cfg->host);
    std::cout << *hostAlias << " use_count=" << cfg.use_count() << '\n';   // 2

    // 自定义删除器：被类型擦除，不改变类型
    std::shared_ptr<Config> watched(new Config{"127.0.0.1", 9000},
        [](Config* p) { std::cout << "custom delete " << p->port << '\n'; delete p; });
    std::cout << watched->host << '\n';
}
```

**代价**：`make_shared` 只有一个内存块，`weak_ptr` 存在期间整块内存要等弱计数也归零才释放；「对象很大 + 存在长寿命 `weak_ptr`」时，`shared_ptr<T>(new T)` 反而能更早归还对象内存。

### 示例 4：`enable_shared_from_this` 注册回调

```cpp
#include <functional>
#include <iostream>
#include <memory>
#include <vector>
class Subscriber : public std::enable_shared_from_this<Subscriber> {
public:
    void subscribe(std::vector<std::function<void()>>& bus) {
        // 交出 shared_ptr 而不是裸 this，回调期间对象不会被销毁
        bus.push_back([self = shared_from_this()] { self->onEvent(); });
    }
    void onEvent() { std::cout << "event\n"; }
};
int main() {
    std::vector<std::function<void()>> bus;
    auto s = std::make_shared<Subscriber>();
    s->subscribe(bus);                  // 必须在 shared_ptr 建立之后调用
    for (auto& f : bus) f();
    bus.clear();                        // 回调释放对 s 的强引用
    std::cout << "count=" << s.use_count() << '\n';   // 1
}
```

### 示例 5：接口设计——观察、转移、共享三种约定

```cpp
#include <iostream>
#include <memory>
#include <string>
class Device {
public:
    virtual ~Device() = default;                  // 多态基类：虚析构
    virtual std::string name() const = 0;
};
class NullDevice : public Device {
public:
    std::string name() const override { return "null"; }
};
// 1) 工厂：返回 unique_ptr，调用方独占（可隐式升级为 shared_ptr）
std::unique_ptr<Device> makeDevice(int id) {
    return id < 0 ? nullptr : std::make_unique<NullDevice>();
}
// 2) 观察者：只借不拥有，不可空用引用、可空用指针
void render(const Device& d) { std::cout << "render " << d.name() << '\n'; }
// 3) 转移所有权：按值接收 unique_ptr
void install(std::unique_ptr<Device> d) { std::cout << "install " << d->name() << '\n'; }
// 4) 共享：确实要共享时才按值接收 shared_ptr
void share(const std::shared_ptr<Device>& d) { std::cout << "share " << d->name() << '\n'; }

int main() {
    auto d = makeDevice(1);
    render(*d);
    std::shared_ptr<Device> shared = std::move(d);   // unique_ptr -> shared_ptr
    share(shared);
    install(makeDevice(2));
}
```

**要点**：函数签名应让调用方一眼看出谁负责释放——这是上面四个签名的共同设计目标。

## 五、常见陷阱与最佳实践

| 陷阱 | 原因 | 正确做法 |
| --- | --- | --- |
| 把 `shared_ptr` 当默认选择 | 共享所有权意味着生命周期耦合与原子计数开销 | 默认 `unique_ptr`；确需多方共享或观察再升级 |
| 两个 `shared_ptr` 各自由同一裸指针构造 | 各自建控制块，双重析构 | 一次 `new` 只交给一个 `shared_ptr`，其余用拷贝或 `weak_ptr` |
| 用 `shared_ptr<T>(this)` 包装自身 | 生成新控制块，与原业主重复析构 | 公有继承 `enable_shared_from_this`，用 `shared_from_this()` |
| 强引用成环 | 强计数互相持有，永不归零 | 一端改 `weak_ptr`，访问时 `lock()` |
| 接口无条件传 `const shared_ptr<T>&` | 暗示共享所有权，原子计数开销也未必省 | 观察用 `T*`/`T&`；需要共享时按值传 `shared_ptr` |
| `unique_ptr` 删除器写成函数指针 | 删除器是类型的一部分，对象从 8 字节变 16 字节 | 无状态删除器用 lambda；性能敏感处避免函数指针 |
| 在构造函数中调用 `shared_from_this()` | 控制块尚未建立，抛 `bad_weak_ptr` | 把「注册自身」延迟到构造完成后（工厂函数里做） |
| 在头文件析构 `unique_ptr<Impl>` | `Impl` 不完整，析构函数需要完整类型 | 析构函数在 `.cpp` 中定义（pimpl 惯用法） |
| 用 `make_shared` 搭配自定义删除器 | `make_shared` 不接受删除器参数 | 用 `shared_ptr<T>(new T, deleter)` 或 `allocate_shared` |

## 六、与其他主题的关系

- **前置**：[3. 内存管理与资源管理](../../3.%20内存管理与资源管理/README.md)——RAII、`new`/`delete` 配对、控制块与引用计数的实现细节。
- **前置**：[2. 面向对象编程](../../2.%20面向对象编程/README.md)——多态基类必须有虚析构，才能安全地经基类指针释放。
- **同章**：[lambda 与闭包](../lambda%20与闭包/README.md)——自定义删除器、回调捕获 `shared_ptr` 的常见写法。
- **延伸**：[4. 标准库与 STL](../../4.%20标准库与%20STL/README.md)——容器存 `unique_ptr` 元素、`std::function` 捕获所有权。
- **延伸**：[7. 异常处理与错误管理](../../7.%20异常处理与错误管理/README.md)——异常安全保证与「构造失败不泄漏」。
- **延伸**：[8. 并发与多线程](../../8.%20并发与多线程/README.md) / [9. 编译、调试与工程实践](../../9.%20编译、调试与工程实践/README.md)——控制块计数的线程安全边界与 pimpl 惯用法。

## 七、自测与面试追问

1. `unique_ptr` 与裸指针的大小关系？自定义删除器为什么会改变 `unique_ptr` 的类型和大小，而 `shared_ptr` 不会？
2. 为什么 `make_shared` 通常比 `shared_ptr<T>(new T)` 更优？它又有什么代价（提示：`weak_ptr` 与内存回收时机）？
3. 写出一个父对象持子对象 `shared_ptr`、子对象回指父对象的循环引用泄漏例子，并用 `weak_ptr` 修复。
4. `enable_shared_from_this` 的原理是什么？为什么在构造函数里调用 `shared_from_this()` 会抛异常？`std::shared_ptr<T>(this)` 错在哪？
5. `shared_ptr` 的引用计数是线程安全的，是否意味着它指向的对象也是线程安全的？为什么？
6. 接口设计：函数参数写成 `const std::shared_ptr<T>&`、`std::shared_ptr<T>`、`T*`、`T&` 分别表达什么语义？工厂函数为什么返回 `unique_ptr` 更好？
7. 别名构造（aliasing constructor）解决什么问题？给一个必须用它的场景。
8. pimpl 里用 `std::unique_ptr<Impl>` 为什么可能编译失败？怎么修？
