> 所属章节：[4. 标准库与 STL](../README.md)｜[返回知识库总目录](../../README.md)

# 容器：vector、list、deque、map、set、unordered_map、unordered_set

## 一、定位与解决的问题

STL 由六部分组成：**容器**、**迭代器**、**算法**、**仿函数**、**适配器**、**分配器**。容器负责「数据放在哪里、怎么组织」，迭代器负责「怎么遍历」，算法负责「怎么加工」。三者通过泛型解耦：算法不关心数据存在哪，只要求迭代器满足某一类别；容器不实现算法，只提供迭代器。这正是「数据结构 + 算法」能自由组合的原因，也是本篇作为第 4 章总览的位置。

容器要解决的是最基础的问题：**同一批数据，在不同访问模式下如何组织才最优**。选型不是背表格，而是理解三件事：**复杂度**（O(1) 还是 O(log n) 还是 O(n)）、**内存布局**（连续还是节点式，决定缓存局部性与单元素开销）、**失效规则**（插入删除后旧迭代器 / 指针 / 引用还能不能用）。这三者互相牵制：链表插入 O(1) 但每节点带两个指针、缓存不友好；`vector` 扩容 O(n) 但摊还 O(1)，且连续内存对遍历极其友好。

因此本篇的目标是建立「容器全景图」：知道有哪些容器、各自代价、怎么选、扩容与哈希扩容会发生什么、什么时候旧迭代器必须重新获取。迭代器失效的完整规则、`vector` 扩容时机的深入分析留给下一篇「迭代器与容器适配器」，本篇只讲到「知道会失效、知道怎么避免」。

## 二、核心概念

| 概念 | 说明 | 关键要点 |
| --- | --- | --- |
| STL 体系 | 容器、迭代器、算法、仿函数、适配器、分配器 | 算法只依赖迭代器类别，容器只提供迭代器 |
| `vector` | 单块连续内存；尾部增删摊还 O(1)，中间插入删除 O(n) | 缓存友好；扩容使全部迭代器 / 指针 / 引用失效 |
| `deque` | 分段连续 + 中控数组；两端增删 O(1)，中间 O(n) | 不保证整体连续；两端插入不失效引用，迭代器仍失效 |
| `list` | 双向链表；任意位置插入删除 O(1)，按值查找 O(n) | 每节点两个指针且独立分配；仅被删元素迭代器失效 |
| `map` / `set` | 红黑树；增删查 O(log n) | 遍历有序；插入不失效迭代器；元素为独立节点 |
| `unordered_map` / `unordered_set` | 哈希表；平均 O(1)，最坏 O(n) | 遍历顺序不定；`rehash` 使全部迭代器失效 |
| 容器适配器 | `stack` / `queue` 默认底层 `deque`，`priority_queue` 默认 `vector` | 不提供迭代器，只暴露受限接口 |
| 连续存储 vs 节点存储 | 连续：缓存友好、无单元素指针开销；节点：稳定但分散 | 遍历性能差异可达数倍，默认先选连续 |
| `size` / `capacity` | 元素个数 / 已分配可容纳的元素数 | 只有 `vector`、`string` 暴露 `capacity`；`reserve` 只改容量 |
| 摊还复杂度 | `push_back` 单次最坏 O(n)（扩容），均摊 O(1) | 扩容因子 2（libstdc++）或 1.5（MSVC），标准未规定 |
| 负载因子 / `rehash` | `size() / bucket_count()`，默认 `max_load_factor` 为 1.0 | 超过阈值触发 `rehash`，桶数增加，全部迭代器失效 |
| 严格弱序 | 关联容器比较器必须满足的数学性质：非自反、传递 | 写 `a < b`；写 `a <= b` 会导致排序相关未定义行为 |
| `value_type` | `map` 的元素类型是 `std::pair<const Key, T>` | 键为 `const`，不能通过迭代器修改 |
| 迭代器失效（概述） | 修改容器后，旧迭代器 / 指针 / 引用可能悬空 | `vector` 扩容、`erase`、`rehash` 的规则各不相同 |

## 三、语法速查

```cpp
#include <deque>
#include <list>
#include <map>
#include <set>
#include <string>
#include <unordered_map>
#include <vector>

// 1. 序列容器
std::vector<int> v{1, 2, 3};
v.reserve(100);                     // 预留容量，size 仍为 3，但不再扩容
v.push_back(4);                     // 摊还 O(1)
v.emplace_back(5);                  // 原地构造，少一次临时对象
v.insert(v.begin() + 1, 9);         // 中间插入 O(n) 移动
v.erase(v.begin());                 // 返回下一个元素迭代器

std::deque<int> dq{2, 3};
dq.push_front(1);                   // 双端摊还 O(1)，vector 做不到

std::list<int> lst{1, 2, 3};
auto pos = lst.begin();
std::advance(pos, 1);               // list 迭代器只能 ++/--，不能 pos + 1
std::list<int> other{7, 8};
lst.splice(pos, other);             // O(1) 拼接节点，不拷贝元素
lst.sort();                         // 成员 sort；std::sort 要求随机访问，不适用

// 2. 关联容器
std::map<std::string, int> m;
m["a"] = 1;                         // 不存在则插入「值初始化」的 0，再赋值
m.insert({"b", 2});                 // 键已存在则插入失败，不覆盖
m.try_emplace("c", 3);              // C++17：键存在则连 value 都不构造
m.insert_or_assign("a", 10);        // C++17：有则赋值，无则插入
auto it = m.find("a");              // 只查，不修改容器
m.at("missing");                    // 不存在抛 std::out_of_range，不插入

std::set<int> s{3, 1, 2};           // 去重 + 升序
auto [ipos, ok] = s.insert(4);      // ok 表示是否真的插入

// 3. 无序容器
std::unordered_map<std::string, int> um;
um.reserve(1000);                   // 预留桶，减少 rehash
um.max_load_factor(0.7f);           // 更小负载因子：更快查找、更费内存
double load = um.load_factor();     // 当前负载因子
um.rehash(2048);                    // 强制指定桶数，全部迭代器失效

// 4. C++20 统一删除接口
// std::erase(v, 3);                             // 删除所有等于 3 的元素
// std::erase_if(m, [](const auto& kv) { return kv.second < 0; });
```

## 四、代码示例

### 示例 1：`vector` 的扩容节奏与 `reserve`

```cpp
#include <iostream>
#include <vector>

int main() {
    std::vector<int> v;                          // 空 vector：size=0，capacity 通常为 0
    std::size_t cap = v.capacity();
    for (int i = 0; i < 100; ++i) {
        v.push_back(i);
        if (v.capacity() != cap) {               // 只在容量变化时打印
            cap = v.capacity();
            std::cout << "size=" << v.size() << " capacity=" << cap << '\n';
        }
    }
    // libstdc++：1,2,4,8,16,32,64,128（因子 2）；MSVC 因子约 1.5。标准不规定因子。

    std::vector<int> r;
    r.reserve(100);                              // 一次性分配，后续 push_back 不再扩容
    for (int i = 0; i < 100; ++i) r.push_back(i);
    std::cout << "reserved size=" << r.size()
              << " capacity=" << r.capacity() << '\n';
}
```

**结论**：已知元素数量上界时，`reserve` 把「多次 O(n) 扩容」压成「一次 O(n) 分配」，同时避免扩容导致迭代器 / 指针 / 引用失效。但它只改容量，`size()` 仍为 0，不能靠它创建元素。

### 示例 2：`map` 的四组查找与插入接口

```cpp
#include <iostream>
#include <map>
#include <string>

int main() {
    std::map<std::string, int> score;
    score["alice"] = 90;                 // operator[]：不存在则插入 0，再赋值
    score["bob"] += 5;                   // 同样是先插入 0 再 +5，静默产生新元素

    auto it = score.find("carol");       // find：纯查找，不修改容器
    if (it == score.end()) std::cout << "carol not found\n";

    score.try_emplace("alice", 100);     // 已存在：什么也不做
    score.try_emplace("carol", 77);      // 不存在：插入
    score.insert_or_assign("bob", 60);   // 存在则更新，不存在则插入

    for (const auto& [name, s] : score)
        std::cout << name << '=' << s << '\n';
}
```

**选择规则**：只想查 → `find` / `contains`（C++20）/ `at`；要「没有就建默认值」→ `operator[]`（要求 `mapped_type` 可默认构造）；要「不存在才插入且不想构造 value」→ `try_emplace`；要「有则覆盖、无则插入」→ `insert_or_assign`。

### 示例 3：哈希容器的预留、负载因子与 `rehash`

```cpp
#include <iostream>
#include <string>
#include <unordered_map>
#include <vector>

int main() {
    std::vector<std::string> words{"pear", "apple", "pear", "banana"};

    std::unordered_map<std::string, int> freq;
    freq.reserve(words.size() * 2);      // 预留桶，避免边插入边 rehash
    for (const auto& w : words) ++freq[w];

    std::cout << "size=" << freq.size()
              << " buckets=" << freq.bucket_count()
              << " load_factor=" << freq.load_factor()
              << " max_load=" << freq.max_load_factor() << '\n';

    // 遍历顺序不保证：不同实现、不同运行都可能不同，绝不能依赖
    for (const auto& [w, c] : freq) std::cout << w << ':' << c << ' ';
    std::cout << '\n';

    freq.rehash(1024);                   // 强制重建桶数组，全部迭代器失效
    std::cout << "after rehash buckets=" << freq.bucket_count() << '\n';
}
```

**选型**：需要有序遍历、范围查询（`lower_bound` / `upper_bound`）、迭代器稳定 → `map` / `set`；只做点查点改、规模大、键的哈希便宜 → `unordered_*`。哈希容器的最坏 O(n) 来自大量哈希冲突，键类型差、攻击者可控输入时要警惕。

### 示例 4：`list` 拼接、`deque` 双端操作与 C++20 删除

```cpp
#include <algorithm>
#include <deque>
#include <iostream>
#include <iterator>
#include <list>
#include <vector>

int main() {
    std::list<int> a{1, 2, 3}, b{4, 5};
    auto pos = a.begin();
    std::advance(pos, 1);                // 双向迭代器只能逐步前进
    a.splice(pos, b);                    // O(1) 整体拼接，不拷贝元素
    for (int x : a) std::cout << x << ' ';   // 1 4 5 2 3
    std::cout << '\n';

    std::deque<int> dq{2, 3};
    dq.push_front(1);                    // 头部插入摊还 O(1)
    dq.pop_back();
    for (int x : dq) std::cout << x << ' ';  // 1 2
    std::cout << '\n';

    std::vector<int> v{1, 2, 3, 4, 5, 6};
#if __cplusplus >= 202002L
    // C++20：一步删除满足条件的元素，自动处理移位与 size
    std::erase_if(v, [](int x) { return x % 2 == 0; });
#else
    // C++17 等价写法：remove_if 只重排，必须再 erase
    v.erase(std::remove_if(v.begin(), v.end(),
                           [](int x) { return x % 2 == 0; }), v.end());
#endif
    for (int x : v) std::cout << x << ' ';   // 1 3 5
    std::cout << '\n';
}
```

**提醒**：`std::sort` 要求随机访问迭代器，`list` 不能用，必须用成员 `list::sort()`；这也说明「需要排序时通常该用 `vector`」。`std::erase_if` 在 C++20 的 `<vector>` / `<map>` 等头文件中提供，对关联容器同样适用，比手写 `remove_if + erase` 更安全。

## 五、常见陷阱与最佳实践

| 陷阱 | 原因 | 正确做法 |
| --- | --- | --- |
| 把 `map::operator[]` 当查找用 | 键不存在时会插入值初始化元素，容器被悄悄修改 | 查找用 `find` / `contains`（C++20）/ `at` |
| 依赖 `unordered_*` 的遍历顺序 | 标准不规定顺序，且受 `rehash` 影响 | 需要顺序用 `map` / `set`，或遍历后自行排序 |
| 大量插入前不 `reserve` | 反复扩容与 rehash，重分配并搬运元素 | `vector::reserve(n)`、哈希容器 `reserve(n)` |
| 扩容后继续用旧迭代器 / 指针 / 引用 | 缓冲区已重新分配，旧地址被释放 | 提前 `reserve`，或插入后重新获取迭代器 |
| 用 `vector` 在中间频繁插入删除 | 每次 O(n) 移动元素，并使后续迭代器失效 | 改 `list` / `deque`，或用「标记删除 + 批量压缩」 |
| 认为链表插入快就处处用 `list` | 每节点独立分配、两个指针，缓存局部性差 | 默认 `vector`，实测证明瓶颈在中间插入再换 |
| 自定义类型作键却没提供比较器 | 默认要求 `operator<`，否则编译失败 | 提供 `operator<` 或传入比较仿函数 / lambda |
| 用 `vector<bool>` 存布尔数组 | 它是特化版本，返回代理引用，`bool&` 不成立 | 用 `vector<char>`、`bitset` 或 `vector<uint8_t>` |
| 循环中 `m.erase(it); ++it;` | 被删迭代器已失效，自增是未定义行为 | 用 `it = m.erase(it)` 接收返回值（C++11 起） |

## 六、与其他主题的关系

- **前置**：[第 1 章 基础语法与程序设计](../../1.%20基础语法与程序设计/README.md)——引用、`const`、类类型初始化，是理解容器接口的基础。
- **前置**：[第 2 章 面向对象编程](../../2.%20面向对象编程/README.md)——元素需可拷贝 / 可移动，键需可比较，涉及拷贝构造与 `operator<`。
- **前置**：[第 3 章 内存管理与资源管理](../../3.%20内存管理与资源管理/README.md)——容器是 RAII 的典范，扩容、分配、元素析构都建立在这套机制上。
- **延伸**：[迭代器与容器适配器](../迭代器与容器适配器/README.md)——本篇只提「会失效」，那篇给出完整失效规则与适配器用法。
- **延伸**：[算法：排序、查找、遍历、变换](../算法：排序、查找、遍历、变换/README.md)——容器提供数据，算法完成加工，两者靠迭代器衔接。
- **延伸**：[第 5 章 模板与泛型编程](../../5.%20模板与泛型编程/README.md)——所有容器都是类模板，`vector<T, Allocator>` 是模板教学范本。

## 七、自测与面试追问

1. `vector`、`deque`、`list` 的内存布局分别是什么？这如何决定它们的插入、遍历与缓存性能？
2. `vector::push_back` 的复杂度是 O(1) 还是 O(n)？「摊还 O(1)」如何推导？扩容因子为什么不能取得太小？
3. `size` 与 `capacity` 有何区别？`reserve` 与 `resize` 有何区别？`shrink_to_fit` 为什么只是「请求」？
4. `map` 的 `operator[]`、`at`、`find`、`try_emplace` 在键不存在时各自是什么行为？
5. `unordered_map` 的 `load_factor`、`max_load_factor`、`rehash`、`reserve` 是什么关系？一次 `rehash` 后哪些东西会失效？
6. 为什么 `map` 的 `value_type` 是 `pair<const Key, T>`？如果把键改成非 `const` 会发生什么？
7. `list` 插入是 O(1)，为什么大量场景仍选 `vector`？请从缓存、分配次数、内存占用三个角度分析。
