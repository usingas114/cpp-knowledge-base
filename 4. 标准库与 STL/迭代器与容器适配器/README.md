> 所属章节：[4. 标准库与 STL](../README.md)｜[返回知识库总目录](../../README.md)

# 迭代器与容器适配器

## 一、定位与解决的问题

迭代器（iterator）是 STL 的「通用游标」：它抽象出「指向某个元素、能移动到下一个元素」的能力，让算法不必知道数据存在 `vector` 还是 `list`、在内存里连续还是分散。`std::sort` 只要求**随机访问迭代器**，`std::find` 只要求**输入迭代器**，`std::copy` 只要求输入 + 输出迭代器——算法对能力的要求通过类别（category）表达，容器对能力的供给也通过类别声明，两者在编译期匹配。这就是 STL 能做到「N 个容器 × M 个算法」而不写 N×M 份代码的根本机制。

迭代器的第二个价值是把「位置」变成可传递的值：`begin()` / `end()` 划出半开区间 `[first, last)`，算法、范围 `for`、`erase` 都对区间操作。理解「`end()` 是尾后位置、不可解引用」与「区间左闭右开」，是正确使用所有标准算法和容器成员函数的前提。

迭代器也是 C++ 里**最容易踩坑**的地方：容器扩容、插入、删除都可能让旧迭代器、指针、引用失效，而失效后继续使用是未定义行为——可能崩溃、可能读到垃圾、也可能看似正常。本篇把失效规则讲清楚，这是工程代码与面试的共同重点。容器适配器（`stack` / `queue` / `priority_queue`）则展示了另一类设计：不新建数据结构，而用底层容器 + 受限接口包装出栈、队列、优先队列。

## 二、核心概念

| 概念 | 说明 | 关键要点 |
| --- | --- | --- |
| 迭代器本质 | 支持 `*it`、`++it`、`it != end` 的「类指针」对象 | 不是所有迭代器都能 `+n`、`--` 或比较大小 |
| 半开区间 | `[first, last)`：包含 `first`，不含 `last` | 空区间即 `first == last`；`end()` 不可解引用 |
| 输入迭代器 | 只能单遍读：`*it`、`++it`、可比较 | 如 `istream_iterator`；算法只能遍历一次 |
| 前向迭代器 | 可多遍遍历，只能前进 | `forward_list`、`unordered_*` 的迭代器 |
| 双向迭代器 | 可 `++` 也可 `--` | `list`、`map`、`set` 的迭代器 |
| 随机访问迭代器 | 支持 `it + n`、`it[n]`、`it2 - it1`、大小比较 | `vector`、`deque`、`array`、`string` |
| 连续迭代器 | C++20 新增：随机访问且元素物理连续 | `vector`、`array`、`string`；`deque` 不算 |
| `begin` / `end` / `cbegin` | 首元素、尾后、只读版本 | 范围 `for` 展开即 `auto b = begin(x), e = end(x)` |
| 反向迭代器 | `rbegin` / `rend` 从尾向头遍历 | `rit.base()` 指向 `rit` 所指元素的下一个位置 |
| `iterator_traits` | 萃取 `value_type`、`difference_type`、`iterator_category` | 泛型代码据此做标签分发或 `if constexpr` 选择实现 |
| 迭代器失效 | 容器修改后旧迭代器 / 指针 / 引用可能悬空 | `vector` 扩容失效全部；`erase` 失效被删及之后 |
| 适配器 `stack` | 后进先出，默认底层 `deque` | 只暴露 `push` / `pop` / `top`，不提供迭代器 |
| 适配器 `queue` | 先进先出，默认底层 `deque` | 暴露 `front` / `back` / `push` / `pop`，不可遍历 |
| 适配器 `priority_queue` | 堆，默认底层 `vector`，`top()` 为最大元素 | 默认 `less` → 大顶堆；`top()` 返回 `const` 引用 |

## 三、语法速查

```cpp
#include <iterator>
#include <list>
#include <map>
#include <queue>
#include <stack>
#include <vector>

// 1. 获取迭代器
std::vector<int> v{10, 20, 30};
auto b  = v.begin();        // iterator
auto cb = v.cbegin();       // const_iterator（C++11）
auto rb = v.rbegin();       // reverse_iterator，指向 30
auto re = v.rend();

// 2. 通用移动：不要对 list 手写 it + 1
std::list<int> lst{1, 2, 3};
auto lit = lst.begin();
std::advance(lit, 2);       // 双向迭代器，O(n)
auto nit = std::next(lit);  // 前进一位的副本
auto n = std::distance(lst.begin(), lst.end());   // 元素个数，O(n)

// 3. 解引用与修改
*it = 42;                   // 解引用赋值
it->member;                 // 等价于 (*it).member

// 4. 删除：erase 返回下一个有效迭代器（C++11 起）
for (auto i = v.begin(); i != v.end(); ) {
    if (*i % 2 == 0) i = v.erase(i);
    else ++i;
}

// 5. 范围 for 的真实展开
for (int x : v) { /* ... */ }
// { auto __b = v.begin(), __e = v.end();
//   for (; __b != __e; ++__b) { int x = *__b; /* ... */ } }

// 6. 容器适配器
std::stack<int> st;          // 底层 deque，LIFO
st.push(1); st.top(); st.pop();

std::queue<int> q;           // 底层 deque，FIFO
q.push(1); q.front(); q.back(); q.pop();

std::priority_queue<int> pq; // 底层 vector + less → 大顶堆
pq.push(3); pq.top();        // top 是最大元素

// 小顶堆：换比较器，底层仍要求随机访问
std::priority_queue<int, std::vector<int>, std::greater<int>> minHeap;
```

## 四、代码示例

### 示例 1：迭代器类别与「类指针」本质

```cpp
#include <forward_list>
#include <iostream>
#include <iterator>
#include <list>
#include <type_traits>
#include <vector>

// 判断 It 的类别是否至少达到「双向」
template <typename It>
constexpr bool is_bidirectional() {
    using C = typename std::iterator_traits<It>::iterator_category;
    return std::is_base_of_v<std::bidirectional_iterator_tag, C>;
}

int main() {
    std::cout << std::boolalpha
              << is_bidirectional<std::vector<int>::iterator>() << ' '       // true
              << is_bidirectional<std::list<int>::iterator>() << ' '         // true
              << is_bidirectional<std::forward_list<int>::iterator>() << '\n'; // false

    std::vector<int> v{1, 2, 3};
    auto mid = v.begin() + v.size() / 2;      // 只有随机访问迭代器支持 it + n
    std::cout << *mid << ' ' << (v.begin() < v.end()) << '\n';
}
```

**要点**：`std::iterator_traits` 是泛型代码的「能力查询表」。C++20 起可直接用概念（`std::bidirectional_iterator<It>`）表达同样的约束，把错误提前到编译期。

### 示例 2：范围 `for`、反向迭代器与 `const_iterator`

```cpp
#include <iostream>
#include <string>
#include <vector>

int main() {
    std::vector<std::string> names{"ann", "bob", "cid"};
    for (auto& s : names) s += "!";                  // 引用遍历，原地修改
    for (const auto& s : names) std::cout << s << ' ';
    std::cout << '\n';                               // ann! bob! cid!

    for (auto it = names.rbegin(); it != names.rend(); ++it)   // 反向遍历
        std::cout << *it << ' ';                     // cid! bob! ann!
    std::cout << '\n';

    auto rit = names.rbegin();                       // 指向最后一个元素
    auto fwd = std::prev(rit.base());                // 反向转正向：base() 偏后一位
    std::cout << *rit << ' ' << *fwd << '\n';        // 同一个元素
}
```

**提醒**：`rit.base()` 指向 `rit` 所指元素的下一个位置，所以「反向转正向」必须 `std::prev(rit.base())`。这个偏移一位的陷阱在面试中很常见。

### 示例 3：迭代器失效的三种典型场景

```cpp
#include <iostream>
#include <map>
#include <vector>

int main() {
    // 场景 1：vector 扩容 → 全部迭代器 / 指针 / 引用失效
    std::vector<int> v{1, 2, 3};
    v.reserve(100);                    // 提前预留：之后 push_back 不会重分配
    v.push_back(4);                    // 注意 reserve 本身也会使旧迭代器失效

    // erase 返回下一个有效位置，循环删除必须用它接住
    std::vector<int> nums{1, 2, 3, 4, 5, 6};
    for (auto i = nums.begin(); i != nums.end(); ) {
        if (*i % 2 == 0) i = nums.erase(i);
        else ++i;
    }
    for (int x : nums) std::cout << x << ' ';     // 1 3 5
    std::cout << '\n';

    // 场景 2：map 插入新节点，已有迭代器依然有效（节点不移动）
    std::map<int, int> m{{1, 10}, {2, 20}};
    auto mIt = m.find(1);
    m[3] = 30;                         // 新节点
    std::cout << mIt->second << '\n';  // 10

    // 场景 3：map 删除只失效被删元素
    for (auto i = m.begin(); i != m.end(); ) {
        if (i->first == 2) i = m.erase(i);
        else ++i;
    }
    std::cout << "map size=" << m.size() << '\n';   // 2
}
```

**关键区分**：`vector` 的失效范围取决于是否发生重分配；`list` / `map` / `set` 只有被删的那个迭代器失效；`unordered_*` 的 `erase` 只失效被删元素，但一次 `rehash` 会让**全部**迭代器失效。

### 示例 4：三种容器适配器

```cpp
#include <functional>
#include <iostream>
#include <queue>
#include <stack>
#include <vector>

int main() {
    std::stack<int> st;                  // 默认底层 deque，LIFO
    st.push(1);
    st.push(2);
    std::cout << "stack top=" << st.top() << '\n';    // 2
    st.pop();

    std::queue<int> q;                   // 默认底层 deque，FIFO
    q.push(1);
    q.push(2);
    std::cout << "queue " << q.front() << ' ' << q.back() << '\n';  // 1 2
    q.pop();

    std::priority_queue<int> maxHeap;    // 默认大顶堆
    for (int x : {3, 1, 4, 1, 5}) maxHeap.push(x);
    std::cout << "max=" << maxHeap.top() << '\n';     // 5

    // 小顶堆：比较器换成 std::greater，底层容器仍需随机访问（vector）
    std::priority_queue<int, std::vector<int>, std::greater<int>> minHeap;
    for (int x : {3, 1, 4, 1, 5}) minHeap.push(x);
    std::cout << "min=" << minHeap.top() << '\n';     // 1
}
```

**底层选型**：`stack` / `queue` 默认 `deque`，两端操作都是摊还 O(1)，且不会像 `vector` 那样一次扩容搬全部元素；`priority_queue` 默认 `vector`，因为堆操作需要随机访问与末尾增删。`priority_queue` 的 `top()` 返回 `const` 引用——要改堆顶必须先 `pop` 再改再 `push`。

**自定义迭代器要点（简要）**：需要提供 5 个 traits 类型别名（`value_type`、`difference_type`、`pointer`、`reference`、`iterator_category`），实现 `*`、`++`、`==` / `!=`，并如实声明类别；类别「虚报」会让算法调用不存在的能力。

## 五、常见陷阱与最佳实践

| 陷阱 | 原因 | 正确做法 |
| --- | --- | --- |
| `vector` 扩容后继续用旧迭代器 / 指针 / 引用 | 缓冲区已重新分配，旧地址释放 | 提前 `reserve`；或插入后重新 `begin()` / `find` |
| 循环中 `v.erase(it); ++it;` | `it` 已失效，自增是未定义行为 | `it = v.erase(it);` 用返回值继续 |
| 对 `map` / `set` 用 `std::remove_if` | 只重排不删除，且关联容器不满足其迭代器要求 | 成员 `erase(it++)` 或 C++20 `std::erase_if(m, pred)` |
| 比较来自不同容器的迭代器 | 标准未定义该比较的含义 | 只比较同一容器内的区间 |
| 把 `rbegin()` 与 `begin()` 直接混用，或忘掉 `base()` 偏移 | 反向迭代器与正向对应关系差一位 | 用 `std::prev(rit.base())` 转换 |
| `priority_queue` 想取最小却直接 `top()` | 默认 `less` 是大顶堆 | 传 `std::greater<T>` 变最小堆 |
| 通过 `priority_queue::top()` 修改元素 | 返回 `const_reference`，改堆顶会破坏堆序 | 先 `pop`，修改后重新 `push` |
| `deque` 中间插入 / 删除后继续用旧迭代器 | 中间操作使全部迭代器与引用失效 | 操作后重新获取；两端插入时引用仍有效 |

## 六、与其他主题的关系

- **前置**：[容器：vector、list、deque、map、set、unordered_map、unordered_set](../容器：vector、list、deque、map、set、unordered_map、unordered_set/README.md)——迭代器由容器提供，先理解内存布局才能理解失效规则。
- **前置**：[第 3 章 内存管理与资源管理](../../3.%20内存管理与资源管理/README.md)——失效的迭代器本质是悬空指针，其生命周期依附于容器缓冲区。
- **前置**：[第 1 章 基础语法与程序设计](../../1.%20基础语法与程序设计/README.md)——运算符重载让迭代器「像指针一样」使用。
- **延伸**：[算法：排序、查找、遍历、变换](../算法：排序、查找、遍历、变换/README.md)——算法的迭代器类别要求与本篇一一对应。
- **延伸**：[第 5 章 模板与泛型编程](../../5.%20模板与泛型编程/README.md)——`iterator_traits` 与标签分发是模板元编程的入门范例。
- **延伸**：[第 6 章 现代 C++ 特性](../../6.%20现代%20C++%20特性/README.md)——C++20 概念、`ranges`、`contiguous_iterator` 把迭代器契约写进类型系统。

## 七、自测与面试追问

1. 为什么 STL 用迭代器而不是直接用指针作为算法接口？迭代器比指针多了哪些能力与约束？
2. 五种迭代器类别各自的「能力清单」是什么？`std::sort` 与 `std::find` 分别要求哪一档，为什么？
3. `begin()` / `end()` 为什么设计成半开区间？这样设计给哪些算法实现带来了便利？
4. 分别说明 `vector` 的 `push_back`、`insert`、`erase`、`reserve` 之后迭代器的失效范围；`deque`、`list`、`map`、`unordered_map` 又如何？
5. `erase(it)` 在 C++11 前后返回值有何变化？循环删除的两种写法分别是什么？
6. `reverse_iterator` 的 `base()` 指向哪里？如何用 `base()` 得到与 `rit` 指向同一元素的 `iterator`？
7. `stack`、`queue`、`priority_queue` 的默认底层容器分别是什么？如何用 `priority_queue` 实现小顶堆？
