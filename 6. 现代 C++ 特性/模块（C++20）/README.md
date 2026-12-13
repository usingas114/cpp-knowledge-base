> 所属章节：[6. 现代 C++ 特性](../README.md)｜[返回知识库总目录](../../README.md)

# 模块（C++20）

## 一、定位与解决的问题

C++ 传统的代码复用机制是「文本包含」：`#include` 把整个头文件原样粘贴进每个翻译单元，再由预处理器处理宏、再由编译器反复解析同一份声明。这套机制带来三个结构性问题：**编译速度**（大项目里每个 `.cpp` 都重复解析几百个头文件）、**宏污染**（头文件里的 `#define` 泄漏到包含者的任意作用域）、**隔离性差**（头文件里的 `using namespace`、ADL 可见的辅助函数、ODR 冲突都会跨 TU 影响）。

C++20 的**模块**（modules）把「编译单元」变成语言级概念：模块接口单元只被编译一次，产出**二进制模块接口**（BMI），导入者通过 `import` 拿到模块导出的名字，不需要再解析源码。模块的名字有真正的边界——没 `export` 的实体在模块外不可见，宏也不会随 `import` 传播。这正是模块要解决的三个核心问题：更快的编译、更好的封装、更可靠的依赖关系。

但要清楚模块**不是头文件的替代品**：预处理器仍然存在，宏仍然只能通过 `#include` 获得，第三方库在迁移前依然靠头文件；模块与头文件在很长一段时间内共存。本章的重点是理解 `module`/`import`/`export` 的语义模型、写出正确的模块工程，以及认清当前工具链的支持边界，避免在项目里过早押注。

## 二、核心概念

| 概念 | 说明 | 关键要点 |
| --- | --- | --- |
| 模块接口单元 | 以 `export module M;` 开头的翻译单元 | 导出名字给导入者；每个模块通常有且只有一个主接口单元 |
| 模块实现单元 | 以 `module M;` 开头（不带 `export`） | 可定义接口中声明的实体；其内容对导入者不可见 |
| 模块分区 | `export module M:part;` / `import :part;` | 大模块拆分；分区默认不对外可见，需 `export import :part;` 才暴露 |
| 全局模块片段 | 文件开头写 `module;` 再写预处理指令 | 唯一能合法放置传统 `#include` 的位置 |
| `export` 声明 | 让实体对导入者可见 | 未导出的只是模块私有；可 `export` 单个声明、命名空间或 `export { }` 块 |
| `import` 声明 | `import M;`、`import :part;`、`import <header>;` | 模块必须先导入才能使用；与 `#include` 是两套机制 |
| 头文件单元 | `import <vector>;` 把标准头当作模块导入 | C++20 特性，编译器支持不齐，迁移期慎用 |
| BMI | 二进制模块接口，编译接口单元的产物 | 编译器私有格式，不可跨编译器/版本复用，必须重建 |
| 可达性 | 导入者能看到的名字及其定义（含模板、inline） | 取代文本包含；接口单元里的定义对导入者可达 |
| 私有模块片段 | `module :private;` 后缀 | 允许单文件写私有定义；GCC 目前识别但报错未实现 |

## 三、语法速查

```cpp
// ===== 文件：math.cppm（模块接口单元）=====
module;                              // 全局模块片段开始（可选）
#include <cstdint>                   // 传统头文件只能放在这里
export module math;                  // 模块声明：名字用点分隔，如 company.lib.core

export int add(int a, int b);        // 导出声明：导入者可见
int sub(int a, int b) { return a - b; }   // 未导出：模块私有

export namespace math {              // 导出整个命名空间
    constexpr double pi = 3.14159;
    double area(double r);
}

export {                             // 导出块：批量导出
    void helper();
}

// ===== 文件：math_impl.cpp（模块实现单元）=====
module math;                         // 不带 export
int add(int a, int b) { return a + b; }   // 定义接口里声明的函数

// ===== 文件：main.cpp（普通源文件）=====
#include <iostream>                  // 普通头文件照旧 include
import math;                         // 导入模块
import <vector>;                     // 头文件单元（C++20，支持不齐）
int main() {
    std::cout << math::area(1.0) << add(1, 2) << '\n';
}

// ===== 模块分区 =====
// export module net:core;           接口分区，文件 net_core.cppm
// export module net:io;   import :core;  export int read();
// export module net;      export import :io;   // 对外只暴露 net
```

## 四、代码示例

### 示例 1：最小可用的三文件模块工程

```cpp
// ---------- math.cppm：模块接口单元 ----------
export module math;

export int add(int a, int b);
export int mul(int a, int b);

// ---------- math.cpp：模块实现单元 ----------
module math;                          // 同一模块的实现单元

int add(int a, int b) { return a + b; }
int mul(int a, int b) { return a * b; }
```

```cpp
// ---------- main.cpp ----------
#include <iostream>
import math;

int main() {
    std::cout << add(2, 3) << ' ' << mul(2, 3) << '\n';   // 5 6
}
```

**构建要点**：模块必须按依赖顺序编译。GCC 14+ 用 `-fmodules-ts`（`-std=c++20` 不会自动开启模块），Clang 16+ 用 `--precompile` 两步流程或让构建系统扫描，MSVC 用 `/std:c++20` + `/interface`。最省心的方式是交给 CMake 3.28+——它内置了模块依赖扫描：

```cmake
cmake_minimum_required(VERSION 3.28)
project(moddemo CXX)
set(CMAKE_CXX_STANDARD 20)
set(CMAKE_CXX_STANDARD_REQUIRED ON)

add_library(math)
target_sources(math
    PUBLIC  FILE_SET CXX_MODULES FILES math.cppm   # 接口单元
    PRIVATE math.cpp)                              # 实现单元
add_executable(app main.cpp)
target_link_libraries(app PRIVATE math)
```

### 示例 2：模块分区的组织方式

```cpp
// ---------- net/core.cppm：导出分区 ----------
export module net:core;
export namespace net {
    struct Endpoint { int port; };
    int checksum(int v);
}

// ---------- net/io.cppm：导入分区并再次导出 ----------
export module net:io;
import :core;                          // 分区之间用冒号语法导入
export namespace net {
    int read(Endpoint e);              // 可复用 :core 里的声明
}

// ---------- net/net.cppm：主接口单元汇总 ----------
export module net;
export import :io;                     // 对外只暴露 net，分区成为实现细节

// ---------- main.cpp ----------
import net;
int main() {
    net::Endpoint e{8080};
    return net::read(e);
}
```

**要点**：分区不是子模块，`import net:core;` 只能由同一模块的单元使用；主接口用 `export import` 把分区提升为对外接口。模块名里的点（`net.core`）只是命名习惯，不产生层级语义。

### 示例 3：用全局模块片段包装遗留头文件

```cpp
// ---------- legacy.cppm ----------
module;                                // 全局模块片段开始
#include <cstdio>                      // 传统头文件：进入全局模块
#include <string>
#include "third_party.h"               // 例如只能靠宏配置的旧库

export module legacy;                  // 片段结束后才能写模块声明

// 在模块里编写使用旧库的封装，只导出干净的 C++ 接口
export namespace legacy {
    std::string readAll(const char* path) {
        std::FILE* f = std::fopen(path, "rb");   // 传统头文件的名字可用
        if (!f) return {};
        std::string out;
        char buf[256];
        while (std::size_t n = std::fread(buf, 1, sizeof buf, f)) {
            out.append(buf, n);
        }
        std::fclose(f);
        return out;
    }
}
```

**要点**：`#include` 不能在模块声明之后出现。全局模块片段把旧头文件的内容收进「全局模块」，因此模块内部可以使用它们，但导入者不会因为 `import legacy;` 而看到 `std::FILE` 等声明——这正是隔离与渐进迁移的关键手段。

### 示例 4：宏隔离——模块不传递宏

```cpp
// ---------- with_macro.cppm ----------
module;
#define INTERNAL_BUFFER 1024          // 宏只存在于本单元的预处理阶段
export module with_macro;

export int bufferSize() { return INTERNAL_BUFFER; }

// ---------- main.cpp ----------
#include <iostream>
import with_macro;
// 这里写 INTERNAL_BUFFER 会编译错误：模块不导出宏
int main() {
    std::cout << bufferSize() << '\n';    // 1024
}
```

**对比**：同一个 `#define` 若写在头文件里，包含它的所有 TU 都会被污染，甚至覆盖掉别人的同名宏。模块把宏限制在单元内部，接口不再受预处理器状态影响——这是模块相对头文件最被低估的优点。

## 五、常见陷阱与最佳实践

| 陷阱 | 原因 | 正确做法 |
| --- | --- | --- |
| 在 `export module` 之后 `#include` | 模块单元里 `#include` 只能出现在全局模块片段 | 把 `#include` 移到开头 `module;` 与 `export module` 之间 |
| 以为 `import M;` 会带入宏 | 模块不导出宏，宏只在预处理阶段按 TU 生效 | 宏仍靠 `#include`；接口尽量不依赖宏 |
| 把 `main` 写进具名模块 | 标准要求 `main` 属于全局模块 | `main` 放普通 `.cpp`，在其中 `import` 模块 |
| 复用别人编译出的 BMI | BMI 是编译器私有格式与版本相关 | 每个工具链重建；构建系统按编译器管理缓存 |
| 构建系统未做模块依赖扫描 | 编译顺序错误，找不到 BMI | CMake 3.28+ 的 `CXX_MODULES`，或 MSVC/Clang/GCC 原生扫描 |
| `export` 了模板声明却把定义藏进实现单元 | 导入者需要定义才能实例化 | 模板、inline 函数的定义放接口单元（或用显式实例化） |
| 同一实体头文件与模块各定义一份 | 可达性/ODR 混淆，链接期重复定义 | 迁移期同一实体只保留一个来源，模块封装旧头 |
| 认为模块必然大幅提速 | 增量构建仍需依赖扫描，模板实例化开销不变 | 合理划分接口粒度、利用 BMI 缓存 |
| 早期就全面改用头文件单元 | `import <header>;` 支持不齐且受宏状态影响 | 用全局模块片段 + 传统 `#include` 过渡 |

## 六、与其他主题的关系

- **前置**：[1. 基础语法与程序设计](../../1.%20基础语法与程序设计/README.md)——命名空间、预处理指令、头文件与 ODR 是理解模块边界的基础。
- **前置**：[9. 编译、调试与工程实践](../../9.%20编译、调试与工程实践/README.md)——编译单元、链接流程与构建系统，模块扫描依赖这些知识。
- **同章**：[协程（C++20）](../协程（C++20）/README.md)——同属 C++20 落地的重大特性，都需要新工具链支持。
- **同章**：[概念与 ranges（C++20）](../概念与%20ranges（C++20）/README.md)——模块与概念可以平滑共存，约束在接口单元中同样生效。
- **延伸**：[4. 标准库与 STL](../../4.%20标准库与%20STL/README.md)——`import std;`（C++23）是把整个标准库模块化的目标形态。
- **延伸**：[11. 应用方向进阶](../../11.%20应用方向进阶/README.md)——大型项目引入模块时的分层与构建策略。

## 七、自测与面试追问

1. 模块接口单元、实现单元、分区各是什么？为什么大模块要拆分区？
2. 全局模块片段 `module;` 的作用是什么？为什么 `#include` 必须写在它里面？
3. 模块如何解决宏污染？为什么 `import` 不能替代 `#include` 来获得宏？
4. `export` 一个只有声明的模板函数，导入者能实例化吗？为什么？
5. 模块的 BMI 为什么不能跨编译器或跨版本复用？这对构建系统提出什么要求？
6. 当前（2025 前后）GCC、Clang、MSVC 对模块的支持各有什么限制？CMake 从哪个版本开始正式支持？
7. 从纯头文件项目迁移到模块，有哪些渐进策略？全局模块片段在迁移中扮演什么角色？
8. 模块一定能提升编译速度吗？哪些情况下收益不明显甚至变差？
