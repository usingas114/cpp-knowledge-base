// ============================================================================
// 第 2 章 面向对象编程 —— 配套示例合集（example.cpp）
// 对应文档：本章 README.md 与 7 个主题子目录的 README：
//   类与对象/this/成员初始化、构造析构拷贝赋值、封装继承多态、
//   虚函数/纯虚函数/抽象类/虚析构、运算符重载/友元、静态成员/const 成员函数、RAII。
// 构建（MSVC）: cl /nologo /std:c++17 /EHsc /utf-8 example.cpp
// 构建（GCC）:  g++ -std=c++17 -Wall -Wextra example.cpp -o example
// 运行方式：无参数运行全部安全示例；--list 列出全部示例；<名称> 只运行指定示例。
// 仅使用 C++17 标准库；输出确定、总运行时间远小于 3 秒；UB 写法只用注释说明。
// ============================================================================

#include <iomanip>
#include <iostream>
#include <memory>
#include <stdexcept>
#include <string>
#include <string_view>
#include <utility>
#include <vector>

namespace {

void print_header(const char* title)
{
    std::cout << "\n== " << title << " ==\n";
}

// 演示 1：类与对象、this、成员初始化（主题 1）
class Counter {
public:
    Counter() = default;  // 使用类内成员初始化 value_{0}
    explicit Counter(int start) : value_(start) {}
    Counter& add(int delta) { value_ += delta; return *this; }  // 返回 *this 支持链式调用
    int value() const { return value_; }
    Counter* self() { return this; }  // 成员函数有一个隐藏的 this 参数
private:
    int value_{0};  // 类内成员默认初始化（C++11）
};

int demo_class_basics()
{
    print_header("演示 1：类与对象、this、成员初始化");
    const Counter zero;  // 按类（图纸）创建对象，value_ 用类内初始化 = 0
    Counter counter{10};
    counter.add(5).add(7);  // 每次 add 返回 *this，可继续链式调用
    std::cout << "  默认成员初始化 value=" << zero.value()
              << "，链式调用后 value=" << counter.value() << '\n';
    std::cout << "  this 指针: &counter == counter.self() -> " << std::boolalpha
              << (&counter == counter.self()) << std::noboolalpha << '\n';
    return 0;
}

// 演示 2：构造、析构、拷贝构造、赋值运算符（主题 2）
class Tracked {
public:
    explicit Tracked(std::string name, int value) : name_(std::move(name)), value_(value)
    {
        std::cout << "  构造 " << name_ << " value=" << value_ << '\n';
    }
    Tracked(const Tracked& other) : name_(other.name_), value_(other.value_)
    {
        std::cout << "  拷贝构造 " << name_ << '\n';
    }
    Tracked& operator=(const Tracked& other)
    {
        std::cout << "  拷贝赋值 " << other.name_ << " -> " << name_ << '\n';
        value_ = other.value_;  // 只复制数据，保留对象自己的名字标签
        return *this;
    }
    ~Tracked() { std::cout << "  析构 " << name_ << " value=" << value_ << '\n'; }
private:
    std::string name_;
    int value_ = 0;
};

void take_by_value(Tracked) { std::cout << "  函数参数按值传递（发生一次拷贝）\n"; }

int demo_special_members()
{
    print_header("演示 2：构造、析构、拷贝构造、赋值运算符");
    {
        Tracked a{"A", 1};      // 构造
        Tracked b = a;          // 拷贝构造（copy constructor）
        Tracked c{"C", 3};      // 构造
        c = a;                  // 拷贝赋值（copy assignment）
        take_by_value(a);       // 值传递再拷贝一次，函数返回时析构临时参数
        std::cout << "  块结束，析构顺序与构造相反：c、b、a\n";
    }
    // 拷贝赋值三步：自赋值检查 -> 释放旧资源 -> 深拷贝；返回 *this 以支持链式赋值。
    return 0;
}

// 演示 3：封装、继承、多态与对象切片（主题 3）
class Shape {
public:
    Shape() = default;
    Shape(const Shape&) = default;
    Shape& operator=(const Shape&) = default;
    virtual ~Shape() = default;
    virtual std::string name() const { return "Shape"; }
    virtual double area() const { return 0.0; }
};

class Rectangle : public Shape {
public:
    Rectangle(double width, double height) : width_(width), height_(height) {}
    std::string name() const override { return "Rectangle"; }
    double area() const override { return width_ * height_; }
private:
    double width_;
    double height_;
};

int demo_inheritance_polymorphism()
{
    print_header("演示 3：封装、继承、多态与对象切片");
    const Rectangle rect{3.0, 4.0};
    const Shape& base_ref = rect;  // 基类引用指向派生对象：动态绑定
    std::cout << "  基类引用调用: " << base_ref.name() << " area=" << base_ref.area()
              << '\n';
    // 对象切片（object slicing）：按值拷贝到基类对象，派生部分被丢弃。
    const Shape sliced = rect;
    std::cout << "  对象切片: " << sliced.name() << " area=" << sliced.area()
              << " sizeof(Shape)=" << sizeof(Shape)
              << " sizeof(Rectangle)=" << sizeof(Rectangle) << '\n';
    // 切片后对象只有基类子对象（含基类 vptr），因此失去多态行为。
    return 0;
}

// 演示 4：虚函数、纯虚函数、抽象类、虚析构（主题 4）
class Animal {
public:
    virtual ~Animal() { std::cout << "  ~Animal" << '\n'; }
    virtual std::string speak() const = 0;  // 纯虚函数（pure virtual）→ 抽象类
};

class Dog : public Animal {
public:
    ~Dog() override { std::cout << "  ~Dog" << '\n'; }
    std::string speak() const override { return "Woof"; }
};

class Cat : public Animal {
public:
    ~Cat() override { std::cout << "  ~Cat" << '\n'; }
    std::string speak() const override { return "Meow"; }
};

int demo_virtual_dispatch()
{
    print_header("演示 4：虚函数、纯虚函数、抽象类、虚析构");
    // Animal 含纯虚函数，是抽象类，不能实例化：Animal a; 会编译失败。
    {
        std::vector<std::unique_ptr<Animal>> animals;
        animals.push_back(std::make_unique<Dog>());
        animals.push_back(std::make_unique<Cat>());
        for (const auto& animal : animals)
            std::cout << "  多态调用 speak(): " << animal->speak() << '\n';
        std::cout << "  容器销毁：虚析构保证派生类析构被调用\n";
    }
    // 若基类析构函数不是 virtual，通过基类指针 delete 派生对象是 UB。
    return 0;
}

// 演示 5：运算符重载与友元（主题 5）
class Vec2 {
public:
    Vec2(double x, double y) : x_(x), y_(y) {}
    Vec2 operator+(const Vec2& rhs) const { return Vec2(x_ + rhs.x_, y_ + rhs.y_); }
    Vec2& operator+=(const Vec2& rhs) { x_ += rhs.x_; y_ += rhs.y_; return *this; }
    bool operator==(const Vec2& rhs) const { return x_ == rhs.x_ && y_ == rhs.y_; }
    friend std::ostream& operator<<(std::ostream& os, const Vec2& v);
    friend Vec2 operator*(double k, const Vec2& v);  // 左操作数不是 Vec2，用非成员
private:
    double x_;
    double y_;
};

std::ostream& operator<<(std::ostream& os, const Vec2& v)
{
    return os << '(' << v.x_ << ", " << v.y_ << ')';
}

Vec2 operator*(double k, const Vec2& v) { return Vec2(k * v.x_, k * v.y_); }

int demo_operator_friend()
{
    print_header("演示 5：运算符重载与友元");
    const Vec2 a{1.0, 2.0}, b{3.0, 4.0};
    Vec2 sum = a + b;
    Vec2 accumulator = a;
    accumulator += b;
    std::cout << "  a+b=" << sum << " a+=b -> " << accumulator
              << " 2*b=" << 2.0 * b << '\n';
    std::cout << "  相等比较: sum == Vec2{4,6} -> " << std::boolalpha
              << (sum == Vec2{4.0, 6.0}) << std::noboolalpha << '\n';
    // 友元（friend）允许非成员函数 operator<< / operator* 访问私有成员 x_、y_。
    return 0;
}

// 演示 6：静态成员与 const 成员函数（主题 6）
class Instance {
public:
    static constexpr int kMaxCount = 100;  // 编译期常量，属于类而非对象
    Instance() { ++count_; }
    ~Instance() { --count_; }
    static int count() { return count_; }  // 静态成员函数：没有 this 指针
    int reads() const { return reads_; }   // const 成员函数：this 类型为 const Instance*
    void read() const { ++reads_; }        // mutable 成员允许在 const 函数中修改
private:
    static int count_;  // 静态成员：属于类，所有对象共享
    mutable int reads_{0};
};

int Instance::count_ = 0;  // 静态成员在类外定义（C++17 也可写 inline static）

int demo_static_const()
{
    print_header("演示 6：静态成员与 const 成员函数");
    std::cout << "  静态常量 kMaxCount=" << Instance::kMaxCount << '\n';
    {
        const Instance first;
        Instance second;
        first.read();  // 只读对象也能调用 const 成员函数
        second.read();
        std::cout << "  存活对象数（静态成员）=" << Instance::count()
                  << "，只读接口统计 reads=" << first.reads() << '\n';
    }
    std::cout << "  块结束后对象数=" << Instance::count() << '\n';
    return 0;
}

// 演示 7：RAII 资源管理（主题 7）
class Resource {
public:
    explicit Resource(std::string name) : name_(std::move(name))
    {
        std::cout << "  获取资源 " << name_ << '\n';
    }
    ~Resource() { std::cout << "  释放资源 " << name_ << '\n'; }
    void use() const { std::cout << "  使用资源 " << name_ << '\n'; }
private:
    std::string name_;
};

void process(bool should_throw)
{
    Resource guard{"function-scope"};  // 栈展开时析构仍会被调用
    if (should_throw) throw std::runtime_error("模拟失败");
    guard.use();
}

int demo_raii()
{
    print_header("演示 7：RAII 资源管理");
    {
        Resource block_resource{"block-scope"};
        block_resource.use();
    }  // 离开作用域自动释放
    std::cout << "  异常路径（栈展开时析构仍会被调用）:\n";
    try {
        process(true);
    } catch (const std::exception& e) {
        std::cout << "  捕获异常: " << e.what() << '\n';
    }
    process(false);
    {   // 智能指针也是 RAII：申请即持有，离开作用域自动 delete。
        const auto holder = std::make_unique<Resource>("unique_ptr");
        holder->use();
    }
    return 0;
}

// 演示注册表：支持 --list / 全部运行 / 单个运行
struct Demo { const char* name; const char* title; int (*fn)(); };

const Demo kDemos[] = {
    {"class_basics", "类与对象、this、成员初始化", demo_class_basics},
    {"special_members", "构造、析构、拷贝构造、赋值运算符", demo_special_members},
    {"inheritance", "封装、继承、多态与对象切片", demo_inheritance_polymorphism},
    {"virtual_dispatch", "虚函数、纯虚函数、抽象类、虚析构", demo_virtual_dispatch},
    {"operator_friend", "运算符重载与友元", demo_operator_friend},
    {"static_const", "静态成员与 const 成员函数", demo_static_const},
    {"raii", "RAII 资源管理", demo_raii},
};

constexpr std::size_t kDemoCount = sizeof(kDemos) / sizeof(kDemos[0]);

void list_demos()
{
    std::cout << "第 2 章配套示例（共 " << kDemoCount << " 个）：\n";
    for (const Demo& demo : kDemos)
        std::cout << "  " << std::left << std::setw(20) << demo.name << demo.title << '\n';
}

const Demo* find_demo(std::string_view name)
{
    for (const Demo& demo : kDemos) {
        if (name == demo.name) return &demo;
    }
    return nullptr;
}

int run_demo(const Demo& demo)
{
    try {
        return demo.fn() == 0 ? 0 : 1;
    } catch (const std::exception& e) {
        std::cerr << "示例 \"" << demo.name << "\" 抛出异常: " << e.what() << '\n';
        return 1;
    }
}

}  // namespace

int main(int argc, char* argv[])
{
    if (argc > 2) {
        std::cerr << "用法: " << argv[0] << " [--list | 示例名称]\n";
        return 2;
    }
    if (argc == 2) {
        const std::string_view arg{argv[1]};
        if (arg == "--list") { list_demos(); return 0; }
        const Demo* demo = find_demo(arg);
        if (demo == nullptr) {
            std::cerr << "未找到示例或选项: " << arg << '\n';
            list_demos();
            return 2;
        }
        return run_demo(*demo);
    }
    std::cout << "第 2 章 面向对象编程 —— 配套示例合集\n";
    int failures = 0;
    for (const Demo& demo : kDemos) failures += run_demo(demo);
    std::cout << "\n== 运行结束：共 " << kDemoCount << " 个示例，失败 " << failures
              << " 个 ==\n";
    return failures == 0 ? 0 : 1;
}
