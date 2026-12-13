> [返回知识库总目录](../README.md)

# 第 4 章 标准库与 STL

## 本章定位

本章是「站在巨人肩膀上」的一章。STL 的价值不在于「提供了多少容器」，而在于它把**数据结构、算法、迭代器**通过泛型解耦：算法只依赖迭代器类别，容器只提供迭代器，二者自由组合。

学完本章的目标很实际：**遇到问题先想标准库有没有现成方案**，知道每个组件的复杂度、内存开销与常见坑，能写出「像标准库一样」的代码，而不是手写排序或链表。

## 本章主题

| # | 主题 | 一句话核心 | 文档 |
| --- | --- | --- | --- |
| 1 | 容器：vector、list、deque、map、set、unordered_map、unordered_set | 连续存储、链式、红黑树、哈希表如何选型 | [阅读](./容器：vector、list、deque、map、set、unordered_map、unordered_set/README.md) |
| 2 | 迭代器与容器适配器 | 泛型解耦的粘合剂：迭代器类别与 stack/queue | [阅读](./迭代器与容器适配器/README.md) |
| 3 | 算法：排序、查找、遍历、变换 | 用现成算法代替手写循环 | [阅读](./算法：排序、查找、遍历、变换/README.md) |
| 4 | lambda 表达式、函数对象 | 把「可调用对象」当作值传递 | [阅读](./lambda%20表达式、函数对象/README.md) |
| 5 | string、string_view | 字符串的 SSO、视图与转换 | [阅读](./string、string_view/README.md) |
| 6 | 流与文件操作 | iostream、fstream、sstream 的正确用法 | [阅读](./流与文件操作/README.md) |
| 7 | 时间、正则、随机数 | chrono / regex / random 三件套 | [阅读](./时间、正则、随机数/README.md) |
| 8 | optional、variant、any、tuple、pair | C++17 类型安全工具组 | [阅读](./optional、variant、any、tuple、pair/README.md) |
| 9 | filesystem 文件系统库 | C++17 起标准化的文件与目录操作 | [阅读](./filesystem%20文件系统库/README.md) |

## 推荐学习顺序

1. **容器**：先建立 hash/树/数组三大存储形态的直觉，再谈选型。
2. **迭代器与适配器**：理解算法为什么能脱离容器工作。
3. **算法**：把 for 循环换成 `sort` / `find_if` / `transform` / `remove_if`。
4. **lambda 与函数对象**：让算法接收「行为」参数。
5. **string / string_view**：字符串处理与生命周期陷阱。
6. **流与文件**：I/O 状态机与文件读写。
7. **时间、正则、随机数**：贯穿日常工程的工具。
8. **工具类型**：用 `optional` / `variant` 表达「缺失」与「多态值」。
9. **filesystem**：文件与目录的现代写法。

## 学习检查点

- [ ] 能根据增删查改模式与复杂度，为场景选出合适容器。
- [ ] 能解释 `vector` 扩容为什么导致迭代器失效，如何避免。
- [ ] 能用 `std::sort` + lambda + `remove-erase` 完成「过滤后排序」。
- [ ] 能说明 `string_view` 的生命周期风险与适用场景。
- [ ] 能说出 `std::optional` / `std::variant` / `std::any` 三者的区别与开销。
- [ ] 能写出跨平台的文件遍历代码（`std::filesystem`）。

## 与前后章节的衔接

- 第 3 章的**移动语义**在这里体现为容器的移动与性能优化。
- 第 3 章的**智能指针**是容器元素类型的常用选择。
- 第 5 章将深入本章背后「模板如何让 STL 泛型化」。
- 第 8 章的并发容器与工具建立在本章容器之上。

> 上一章：[第 3 章 内存管理与资源管理](../3.%20内存管理与资源管理/README.md)｜下一章：[第 5 章 模板与泛型编程](../5.%20模板与泛型编程/README.md)

## 配套示例

本章提供一个可直接编译运行的示例合集：[example.cpp](./example.cpp)。

```bat
cl /nologo /std:c++17 /EHsc /utf-8 example.cpp
example.exe --list
example.exe
```

