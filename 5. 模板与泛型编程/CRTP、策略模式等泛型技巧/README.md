> 所属章节：[5. 模板与泛型编程](../README.md)｜[返回知识库总目录](../../README.md)

# CRTP、策略模式等泛型技巧

## 一、定位与解决的问题

模板的最终用途不是「写一个泛型 `max`」，而是**用类型系统表达设计**。本篇汇总库与框架中反复出现的泛型技巧：**CRTP** 用「派生类作为基类模板实参」实现静态多态与混入（mixin）；**policy-based design** 把可替换行为提升为模板参数，用组合替代继承；**type erasure（类型擦除）** 在隐藏具体类型的同时保留统一接口；**工厂**把「创建对象」与「使用对象」解耦。它们共同回答一个问题：**该用编译期已知的类型（零开销），还是运行期隐藏的类型（灵活）？**

CRTP 与策略选择「编译期已知」，类型擦除选择「运行期隐藏」，工厂则是二者的粘合层。理解这些取舍，才能判断何时用 `virtual`、何时用模板。本篇还串起 `std::decay` / `std::common_type` 两个类型清洗工具与标签分发（tag dispatch）这一经典编译期分派手段。

## 二、核心概念

| 概念 | 说明 | 关键要点 |
| --- | --- | --- |
| CRTP | `class D : public Base<D>`，基类静态转换为派生类 | 静态多态，无虚表；基类可复用派生类实现 |
| 混入（mixin） | 基类模板为派生类「生成」一组成员 / 运算符 | 常用于自动生成比较运算符、计数器、单例 |
| 策略（policy） | 可替换行为作为模板参数传入 | 组合优于继承，是「编译期插件」；多个正交策略可自由组合 |
| 类型擦除 | 外部统一接口，内部虚函数 / 函数指针分派 | 典型实现：`std::function`、`std::any`、自写 `AnyX` |
| 标签分发 | 用标签类型的重载选择实现 | 标签的继承关系会影响重载优先级 |
| `std::decay` | 去引用、去顶层 cv、数组 / 函数退化 | 泛型接口「按值存储」时的标准清洗工具 |
| `std::common_type` | 求跨类型运算的公共结果类型 | 混合类型累加时避免截断；可为自定义类型特化 |
| 工厂 | 按名字（运行期）或类型 / 索引（编译期）创建对象 | 运行期用注册表，编译期用类型列表 + `static_assert` |

## 三、语法速查

```cpp
// 1. CRTP：基类静态分派到派生类实现
template <typename Derived> struct Base {
    void interface() { static_cast<Derived*>(this)->impl(); }
};
struct Impl : Base<Impl> { void impl() { /* ... */ } };
// 2. 混入：为派生类生成 !=、> 等运算符
template <typename Derived> struct Comparable {
    friend bool operator!=(const Derived& a, const Derived& b) { return !(a == b); }
};
// 3. 策略组合
struct ConsoleWriter { void write(const std::string& s) const; };
struct NoLock { void lock() {} void unlock() {} };
template <typename Writer, typename Lock> class Logger;
// 4. 类型擦除骨架
class AnyDrawable {
    struct Concept { virtual ~Concept() = default; virtual void draw() const = 0; };
    template <typename T> struct Model : Concept { /* 转发到 T::draw */ };
    std::unique_ptr<Concept> p_;
};
// 5. 类型清洗与公共类型
using Stored = std::decay_t<const std::string&>;          // std::string
using Acc = std::common_type_t<int, long long>;           // long long
// 6. 标签分发
template <typename T> void f(T, std::true_type);
template <typename T> void f(T, std::false_type);
// 7. 工厂
using Creator = std::function<std::unique_ptr<Shape>()>;  // 运行期注册表
template <std::size_t I, typename... Ts>                  // 编译期按索引创建
auto createAt() { return std::make_unique<std::tuple_element_t<I, std::tuple<Ts...>>>(); }
```

## 四、代码示例

### 示例 1：CRTP 静态多态与混入

```cpp
#include <iostream>
template <typename Derived>
class ShapeBase {                                        // CRTP：基类知道派生类
public:
    void draw() const { static_cast<const Derived*>(this)->drawImpl(); }
};
class Circle : public ShapeBase<Circle> {
public:
    void drawImpl() const { std::cout << "circle\n"; }
};
template <typename Derived>
struct Comparable {                                      // 混入：自动生成比较运算符
    friend bool operator!=(const Derived& a, const Derived& b) { return !(a == b); }
    friend bool operator>(const Derived& a, const Derived& b) { return b < a; }
};
struct Version : Comparable<Version> {
    Version(int ma, int mi) : major(ma), minor(mi) {}
    int major, minor;
    bool operator==(const Version& o) const { return major == o.major && minor == o.minor; }
    bool operator<(const Version& o) const { return major != o.major ? major < o.major : minor < o.minor; }
};
int main() {
    Circle{}.draw();
    Version a{1, 2}, b{1, 3};
    std::cout << std::boolalpha << (a != b) << ' ' << (a > b) << '\n';  // true false
}
```

**要点**：基类在编译期就知道派生类类型，`static_cast` 零开销、可内联，比虚函数更快、对象更小；代价是不能通过基类指针做运行期多态。不要在基类构造 / 析构中调用 `draw()`——此时派生类尚未构造完或已析构，访问派生成员是未定义行为。

### 示例 2：policy-based design 组合策略

```cpp
#include <iostream>
#include <mutex>
#include <string>
struct ConsoleWriter { void write(const std::string& s) const { std::cout << s << '\n'; } };
struct NoLock { void lock() {} void unlock() {} };
template <typename Writer, typename Lock>                // 策略作为模板参数
class Logger {
public:
    void log(const std::string& msg) {
        std::lock_guard<Lock> guard(mutex_);
        writer_.write(msg);
    }
private:
    Writer writer_{};
    Lock mutex_{};
};
int main() {
    Logger<ConsoleWriter, std::mutex> safe;
    safe.log("hello");
    Logger<ConsoleWriter, NoLock> fast;                 // 同一套代码，不同策略组合
    fast.log("world");
}
```

**要点**：策略把「变化的部分」变成模板参数，最终类型由编译器拼装，调用可全部内联；组合是编译期的，不能在运行期切换策略——需要运行期切换时应回到虚函数或 `std::function`。真实库常用 `static_assert` 或 concepts 校验策略接口。

### 示例 3：类型擦除（对比 `std::function` 与虚函数）

```cpp
#include <functional>
#include <iostream>
#include <memory>
#include <type_traits>
#include <utility>
class AnyDrawable {
    struct Concept {
        virtual ~Concept() = default;
        virtual void draw() const = 0;
    };
    template <typename T> struct Model : Concept {
        explicit Model(T v) : value(std::move(v)) {}
        void draw() const override { value.draw(); }
        T value;
    };
public:
    template <typename T, typename = std::enable_if_t<!std::is_same_v<std::decay_t<T>, AnyDrawable>>>
    AnyDrawable(T v) : p_(std::make_unique<Model<T>>(std::move(v))) {}
    void draw() const { p_->draw(); }
private:
    std::unique_ptr<Concept> p_;
};
struct Circle { void draw() const { std::cout << "circle\n"; } };
int main() {
    AnyDrawable a{Circle{}};                             // 不要求 Circle 继承基类
    a.draw();
    std::function<void()> f = [] { std::cout << "std::function\n"; };
    f();
}
```

**要点**：类型擦除 =「外部统一接口 + 内部虚函数 / 函数指针分派」，不要求被包装类型继承基类（对比虚函数），但每个对象通常一次堆分配、调用多一次间接跳转。`std::function` 对小型可调用对象做 SBO 避免堆分配。构造函数用 `enable_if` 排除自身类型，否则模板构造函数会劫持拷贝构造；需要拷贝语义时在 `Concept` 中加入 `clone()` 钩子。

### 示例 4：标签分发 + `std::decay` / `std::common_type`

```cpp
#include <iostream>
#include <type_traits>
// 标签分发：用 true_type / false_type 在编译期选择实现
template <typename T> void showImpl(T, std::true_type)  { std::cout << "integral\n"; }
template <typename T> void showImpl(T, std::false_type) { std::cout << "other\n"; }
template <typename T> void show(T v) { showImpl(v, std::is_integral<T>{}); }
// decay 清洗类型，common_type 决定跨类型运算的结果类型
template <typename A, typename B>
auto add(A a, B b) {
    using R = std::common_type_t<std::decay_t<A>, std::decay_t<B>>;
    return static_cast<R>(a) + static_cast<R>(b);
}
int main() {
    show(1);                                        // integral
    show(1.5);                                      // other
    auto r = add(1, 2.5);                           // R = double
    static_assert(std::is_same_v<decltype(r), double>);
    std::cout << r << '\n';                         // 3.5
}
```

**要点**：标签分发把编译期已知的性质编码成重载参数，只编译被选中的实现；`std::decay_t` 把 `const int&` 清洗成 `int`，`std::common_type_t<int, double>` 得到 `double`，避免混合类型运算截断。C++17 起标签分发大多可被 `if constexpr` 替代，concepts 则进一步把「满足什么条件」写进签名。

### 示例 5：运行期工厂注册与编译期工厂

```cpp
#include <functional>
#include <iostream>
#include <map>
#include <memory>
#include <string>
#include <tuple>
struct Shape { virtual ~Shape() = default; virtual void draw() const = 0; };
struct Circle : Shape { void draw() const override { std::cout << "circle\n"; } };
struct Square : Shape { void draw() const override { std::cout << "square\n"; } };
class ShapeFactory {                                     // 运行期工厂：名字 -> 创建函数
public:
    using Creator = std::function<std::unique_ptr<Shape>()>;
    static ShapeFactory& instance() { static ShapeFactory f; return f; }
    void add(const std::string& n, Creator c) { creators_[n] = std::move(c); }
    std::unique_ptr<Shape> create(const std::string& n) const {
        auto it = creators_.find(n);
        return it == creators_.end() ? nullptr : it->second();
    }
private:
    std::map<std::string, Creator> creators_;
};
template <std::size_t I, typename... Ts>                 // 编译期工厂：按索引创建
std::unique_ptr<Shape> createAt() {
    static_assert(I < sizeof...(Ts), "index out of range");
    return std::make_unique<std::tuple_element_t<I, std::tuple<Ts...>>>();
}
int main() {
    auto& f = ShapeFactory::instance();
    f.add("circle", [] { return std::make_unique<Circle>(); });
    if (auto s = f.create("circle")) s->draw();          // circle
    createAt<1, Circle, Square>()->draw();               // square
}
```

**要点**：运行期工厂用 `std::function` 保存创建函数，适合插件、反序列化与配置驱动，代价是一次间接调用与查找；注册若依赖全局静态对象，会撞上静态初始化顺序问题（SIOF），推荐函数内静态 + 显式注册。编译期工厂把索引写进模板实参，零运行期查找但创建目标必须编译期确定。

## 五、常见陷阱与最佳实践

| 陷阱 | 原因 | 正确做法 |
| --- | --- | --- |
| 在 CRTP 基类构造 / 析构中调用派生实现 | 派生类尚未构造或已析构，访问其成员是未定义行为 | 静态分派调用移到对象完整构造之后，析构中不要调用 |
| CRTP 的 `static_cast` 目标写错 | 基类无法验证 `Derived` 真是派生类 | 由使用者保证；可加 `static_assert(std::is_base_of_v<...>)` 辅助 |
| 策略类型缺少要求的接口 | 错误发生在实例化深处，难以定位 | 用 concepts / `static_assert` 在入口显式校验策略接口 |
| 类型擦除只做移动、忘记拷贝钩子 | 默认拷贝导致悬空指针或双重释放 | 实现 `clone()` 并提供拷贝构造 / 赋值，或明确禁用拷贝 |
| 类型擦除构造函数劫持自身拷贝 | 贪婪模板构造函数对非 `const` 左值更优 | 用 `enable_if` 排除 `std::decay_t<T>` 等于自身的类型 |
| 全局静态对象自注册工厂 | 跨翻译单元静态初始化顺序未定义 | 函数内静态单例 + `main` 中显式注册 |
| `std::common_type` 对自定义类型失效 | 需要特化或可推导的公共类型 | 显式特化 `std::common_type`，或改用自定义 trait |

## 六、与其他主题的关系

- **前置**：[函数模板、类模板](../函数模板、类模板/README.md)——CRTP、策略、类型擦除都以类模板与成员函数模板为基础。
- **前置**：[SFINAE、类型萃取](../SFINAE、类型萃取/README.md)——检测策略接口、`has_reserve` 标签分发依赖检测惯用法。
- **前置**：[模板元编程基础](../模板元编程基础/README.md)——CRTP 与编译期工厂本质是编译期类型计算与分派。
- **延伸**：[concepts 与约束（C++20）](../concepts%20与约束（C++20）/README.md)——用 concepts 约束策略接口，替代 `static_assert` 与 SFINAE。
- **延伸**：[第 2 章 面向对象编程](../../2.%20面向对象编程/README.md)——虚函数、对象切片与运行期多态是本章静态多态与类型擦除的对照基线。

## 七、自测与面试追问

1. CRTP 如何实现静态多态？它和虚函数在开销、灵活性、对象大小上有什么区别？
2. 为什么在 CRTP 基类的构造 / 析构函数里调用派生类实现是危险的？
3. 策略模式与继承式的模板方法模式有什么区别？策略为什么能在编译期组合？
4. 类型擦除的实现步骤是什么？为什么需要 `clone()`？`std::function` 的小对象优化解决什么问题？
5. 类型擦除、虚函数、模板静态多态三者分别适合什么场景？从性能、扩展性、使用门槛比较。
6. 标签分发、`if constexpr`、concepts 在编译期分派上如何取舍？`std::decay` / `std::common_type` 各解决什么问题？
