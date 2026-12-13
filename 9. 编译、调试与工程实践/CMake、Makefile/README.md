> 所属章节：[9. 编译、调试与工程实践](../README.md)｜[返回知识库总目录](../../README.md)

# CMake、Makefile

## 一、定位与解决的问题

当工程超过两三个文件，手敲 `g++ a.cpp b.cpp c.cpp -o app` 就不可维护了：编译参数会分叉（Debug/Release、平台、第三方库）、增量构建无从谈起、换一台机器就要重来一遍。构建系统的作用，是把「源码如何变成产物」固化成一份可重复执行、可增量、可协作的描述，让任何人 `clone` 之后一条命令就能构建。

Makefile 和 CMake 处在不同抽象层。**Make** 是命令式构建工具：你写「目标依赖哪些文件、用哪条命令生成」，它负责比较文件修改时间、决定执行哪些命令。**CMake** 是元构建系统：你只声明「有哪些 target、它们依赖什么、对外暴露什么使用要求」，CMake 再生成对应的 Makefile、Ninja 或 Visual Studio 工程。因此「CMake 与 Makefile 二选一」是个伪命题——CMake 通常就是**生成** Makefile/Ninja 的那一层。

增量构建的原理值得单独记住：make 检查目标文件与所有依赖文件的 mtime（修改时间），只有依赖比目标新（或目标不存在）时才重跑 recipe（构建命令）。这条规则解释了两类经典现象——改了头文件却没重编，是因为 Makefile 里没有记录头文件依赖；CMake 改了 `CMakeLists.txt` 会自动重跑 configure，是因为它把这个文件登记成了构建系统的依赖。

现代 CMake 的写法核心是 **target-based**：不再用全局的 `include_directories()`/`link_directories()` 去「污染」整个目录，而是把 include 路径、编译选项、链接库挂在具体 target 上，并用 `PRIVATE`/`PUBLIC`/`INTERFACE` 精确控制这些要求如何传递给下游。同一个工程既能被自己构建，也能被别的工程 `add_subdirectory` 或 `find_package` 复用，靠的就是这套传播模型。

## 二、核心概念

| 概念 | 说明 | 关键要点 |
| --- | --- | --- |
| 规则（rule） | `target: prerequisites` 加一段 recipe | 目标是最先写的那个；recipe 行必须以 **Tab** 开头 |
| 增量构建 | 依赖 mtime 比目标新才重新执行 recipe | 依赖没写全 → 该重编的没重编，是最常见的「幽灵 bug」来源 |
| 变量 | `=` 递归展开、`:=` 立即展开、`?=` 未定义才赋值、`+=` 追加 | Make 变量是字符串，没有类型，必须注意展开时机 |
| 自动变量 | `$@` 目标、`$<` 第一个依赖、`$^` 全部依赖（去重）、`$*` 模式词干 | 模式规则里几乎必用 |
| 模式规则 | `%.o: %.cpp`，用通配描述一类文件 | 一条规则覆盖所有源文件，比逐个手写可维护得多 |
| 伪目标 | `.PHONY: clean all test` | 防止目录里有同名文件时 recipe 被跳过 |
| 头文件依赖 | `g++ -MMD -MP` 生成 `.d` 文件，再 `-include` 进来 | 改了 `.h` 才会重编包含它的 `.cpp` |
| CMakeLists.txt | CMake 的输入，声明式描述 target 与依赖 | 它本身不编译，而是生成构建系统 |
| 生成器（generator） | Unix Makefiles、Ninja、Visual Studio、Xcode | `-G` 指定；Ninja 增量与并行性能最好，推荐日常使用 |
| target | 依赖图中的节点：可执行文件、库、接口库、自定义命令 | 现代 CMake 的一切都围绕 target |
| 使用要求传播 | `PRIVATE` 自己用、`PUBLIC` 自己用且传给下游、`INTERFACE` 只传下游 | 决定下游能否拿到头文件路径与链接依赖 |
| 构建类型 | Debug / Release / RelWithDebInfo / MinSizeRel | 单配置生成器用 `CMAKE_BUILD_TYPE`；VS/Xcode 是多配置生成器 |
| out-of-source 构建 | 源码目录外单独建 `build/` 目录 | 保持源码树干净、支持多配置并存、删目录即彻底清理 |
| find_package | 查找系统或第三方包，得到导入 target | 优先用 **CONFIG 模式**拿 `Foo::foo` target，而不是拿一堆变量 |
| 导入 target | `add_library(Foo::foo STATIC IMPORTED)` 这类已存在目标的引用 | 链接导入 target 时，其 include 路径与依赖会自动带上 |

## 三、语法速查

```makefile
# ---------- Makefile 最小可用骨架（recipe 行以 Tab 开头） ----------
CXX      := g++
CXXFLAGS := -std=c++17 -Wall -Wextra -O2 -MMD -MP
TARGET   := app
SRCS     := $(wildcard src/*.cpp)                  # 源文件列表
OBJS     := $(SRCS:src/%.cpp=build/%.o)            # 路径映射：src/x.cpp → build/x.o

all: $(TARGET)                                     # 默认目标写在最前
$(TARGET): $(OBJS)
	$(CXX) $^ -o $@                                # $^ 全部依赖；$@ 目标
build/%.o: src/%.cpp | build                       # 模式规则；| 后是 order-only 依赖
	$(CXX) $(CXXFLAGS) -c $< -o $@                 # $< 第一个依赖
build:
	mkdir -p build
-include $(OBJS:.o=.d)                             # 引入编译器生成的头文件依赖

.PHONY: all clean
clean:
	rm -rf build $(TARGET)
```

```cmake
# ---------- 等价的现代 CMake ----------
cmake_minimum_required(VERSION 3.16)
project(demo VERSION 1.0.0 LANGUAGES CXX)

set(CMAKE_CXX_STANDARD 17)            # 也可用 target_compile_features 精确到 target
set(CMAKE_CXX_STANDARD_REQUIRED ON)

add_library(core STATIC src/core.cpp)                 # target：静态库
target_include_directories(core PUBLIC include)       # 下游自动获得 include/ 路径
target_compile_options(core PRIVATE -Wall -Wextra)

add_executable(app src/main.cpp)
target_link_libraries(app PRIVATE core)               # app 依赖 core

enable_testing()
add_test(NAME smoke COMMAND app)                      # ctest 跑法：ctest --test-dir build
```

```bash
# ---------- 配置与构建命令 ----------
cmake -S . -B build -G Ninja -DCMAKE_BUILD_TYPE=RelWithDebInfo   # 配置（out-of-source）
cmake --build build -j 8                                          # 构建，-j 并行
ctest --test-dir build --output-on-failure                        # 跑测试
cmake -S . -B build-asan -DCMAKE_BUILD_TYPE=Debug -DSANITIZE=ON   # 另一种配置并存
make -j8                  # 若用 Makefile：并行构建
make -n                   # 只打印将执行的命令，不执行（排查用）
```

## 四、代码示例

### 示例 1：手写 Makefile 与增量构建

```makefile
# ---------- Makefile ----------
CXX      := g++
CXXFLAGS := -std=c++17 -Wall -Wextra -g -O0 -MMD -MP
LDFLAGS  :=
TARGET   := app
SRCS     := $(wildcard src/*.cpp)
OBJS     := $(SRCS:src/%.cpp=build/%.o)

all: $(TARGET)

$(TARGET): $(OBJS)
	$(CXX) $(LDFLAGS) $^ -o $@

build/%.o: src/%.cpp | build
	$(CXX) $(CXXFLAGS) -c $< -o $@

build:
	mkdir -p build

-include $(OBJS:.o=.d)

.PHONY: all clean
clean:
	rm -rf build $(TARGET)
```

```bash
$ make
g++ -std=c++17 -Wall -Wextra -g -O0 -MMD -MP -c src/core.cpp -o build/core.o
g++ -std=c++17 -Wall -Wextra -g -O0 -MMD -MP -c src/main.cpp -o build/main.o
g++ build/core.o build/main.o -o app

$ touch src/core.cpp
$ make                       # 只重编 core.o，再重链
g++ ... -c src/core.cpp -o build/core.o
g++ build/core.o build/main.o -o app
```

**要点**：`-MMD -MP` 让 g++ 顺手产出 `build/core.d`，里面写着 `build/core.o: src/core.cpp include/core.h ...`，`-include` 后 make 就知道了头文件依赖。没这行时 `touch src/core.h` 再 `make`，什么都不会发生——这是新手最常遇到的「改了没生效」。

### 示例 2：库 + 可执行 + 测试的现代 CMake 工程

```cmake
# ---------- CMakeLists.txt ----------
cmake_minimum_required(VERSION 3.16)
project(kvstore VERSION 0.1.0 LANGUAGES CXX)

option(BUILD_TESTING "构建测试" ON)

add_library(kvstore_lib STATIC
    src/store.cpp
    src/serializer.cpp
)
target_include_directories(kvstore_lib
    PUBLIC  ${CMAKE_CURRENT_SOURCE_DIR}/include    # 公共头文件：下游需要
    PRIVATE ${CMAKE_CURRENT_SOURCE_DIR}/src        # 内部头文件：不外泄
)
target_compile_features(kvstore_lib PUBLIC cxx_std_17)   # 下游也按 C++17 编译
target_compile_options(kvstore_lib PRIVATE -Wall -Wextra -Wpedantic)

add_executable(kvstore_cli src/main.cpp)
target_link_libraries(kvstore_cli PRIVATE kvstore_lib)   # 顺带继承 include 路径与 C++17 标准

if(BUILD_TESTING)
    enable_testing()
    add_executable(kvstore_tests tests/test_store.cpp)
    target_link_libraries(kvstore_tests PRIVATE kvstore_lib)
    add_test(NAME kvstore_tests COMMAND kvstore_tests)
endif()
```

**要点**：`target_compile_features(... PUBLIC cxx_std_17)` 比全局 `CMAKE_CXX_STANDARD` 更可组合——下游 target 链接它时自动获得「至少 C++17」的要求；而 `PRIVATE` 的告警选项不会污染别人。

### 示例 3：find_package、Threads 与生成器表达式

```cmake
find_package(Threads REQUIRED)                  # 标准库线程需要 -pthread 的平台
find_package(fmt CONFIG REQUIRED)               # 第三方库，CONFIG 模式：得到 fmt::fmt 导入 target

add_executable(server src/server.cpp)
target_link_libraries(server
    PRIVATE kvstore_lib
            Threads::Threads                    # 导入 target，自动带上 -pthread
            fmt::fmt                            # 自动带上 fmt 的 include 路径
)

# 生成器表达式：按构建配置追加选项，而不是手写 if()
target_compile_options(server PRIVATE
    $<$<CONFIG:Debug>:-fsanitize=address,undefined -fno-omit-frame-pointer>
    $<$<CONFIG:Release>:-O3 -DNDEBUG>
)
# 链接阶段同样要带 sanitizer 运行时：把同样的生成器表达式放进 target_link_options
# 老库常只有 pkg-config：find_package(PkgConfig) → pkg_check_modules(... IMPORTED_TARGET) → 链接 PkgConfig::<名>
```

**要点**：`find_package(fmt CONFIG)` 失败通常是没设 `CMAKE_PREFIX_PATH`；拿不到 `Foo::foo` target 而只拿到 `FOO_INCLUDE_DIRS` 变量的老包，用 `IMPORTED_TARGET` 或手写 `add_library(... IMPORTED)` 包一层再链接。

### 示例 4：多目录工程与接口库

```cmake
# ---------- 顶层 CMakeLists.txt ----------
cmake_minimum_required(VERSION 3.16)
project(bigshop LANGUAGES CXX)

add_library(project_warnings INTERFACE)          # 接口库：只有使用要求，没有源文件
target_compile_options(project_warnings INTERFACE
    $<$<CXX_COMPILER_ID:GNU,Clang>:-Wall;-Wextra;-Wpedantic>
    $<$<CXX_COMPILER_ID:MSVC>:/W4>
)

add_subdirectory(lib)                            # 子目录各自管理自己的 target
add_subdirectory(app)

add_executable(shop_tool tools/main.cpp)
target_link_libraries(shop_tool PRIVATE shop_lib project_warnings)
install(TARGETS shop_tool RUNTIME DESTINATION bin)      # 安装规则：cmake --install build
```

**要点**：接口库（`INTERFACE`）是共享编译选项的标准手法——把「本项目的统一告警级别」做成 target，全体 target 链接它，比全局 `add_compile_options()` 可控得多，也不会影响 `add_subdirectory` 引入的第三方代码。

## 五、常见陷阱与最佳实践

| 陷阱 | 原因 | 正确做法 |
| --- | --- | --- |
| Makefile recipe 用空格缩进 | 规则要求 Tab 开头，空格会报 `missing separator` | 编辑器设成 Tab 不转空格；写文件时检查缩进 |
| `clean` 没写 `.PHONY` 且目录里恰有 `clean` 文件 | 目标「已存在且比依赖新」，recipe 被跳过 | 所有不对应真实文件的目标都列进 `.PHONY` |
| 改了头文件不重编 | Makefile 没记录头文件依赖 | `-MMD -MP` + `-include *.d`；或用 CMake 自动依赖 |
| `file(GLOB ...)` 收集源文件 | 新增文件后 CMake 不会自动重跑 configure | 显式列出源文件；或接受「改文件列表要重新 configure」 |
| 用 `include_directories`/`link_directories` 全局设置 | 影响整个目录及子目录，破坏 target 隔离 | `target_include_directories`/`target_link_libraries` 挂在具体 target |
| 在源码目录里 `cmake .` | 生成物与源码混在一起，无法多配置并存 | `cmake -S . -B build`（out-of-source） |
| 只设 `CMAKE_BUILD_TYPE` 却用 VS/Xcode | 多配置生成器由 `--config` 决定，该变量被忽略 | `cmake --build build --config Release` |
| Debug 库链进 Release 可执行文件 | 库与主程序构建类型不一致，ABI/迭代器检查可能不匹配 | 同一次 configure 生成同一配置，不要跨 build 目录混链 |
| `PUBLIC` 滥用 | 内部 include 路径、内部依赖被强行传给下游 | 只把「使用方确实需要」的东西设成 PUBLIC/INTERFACE |

## 六、与其他主题的关系

- **前置**：[编译链接过程、头文件与源文件](../编译链接过程、头文件与源文件/README.md)——构建系统只是把编译、汇编、链接命令组织起来，理解四阶段才能看懂生成的命令行。
- **延伸**：[静态库与动态库](../静态库与动态库/README.md)——`add_library(... SHARED)` 背后的链接期/运行期差异、rpath 与 soname 都需要构建系统配合。
- **延伸**：[单元测试：GoogleTest、Catch2](../单元测试：GoogleTest、Catch2/README.md)——测试可执行文件就是 CMake target，`add_test`/`ctest` 是标准集成方式。
- **延伸**：[ABI、符号、链接错误排查](../ABI、符号、链接错误排查/README.md)——链接顺序、导入 target 缺失导致的未定义符号排查。
- **延伸**：[代码规范、版本控制 Git](../代码规范、版本控制%20Git/README.md)——`build/` 目录、生成的编译数据库都要纳入忽略规则。

## 七、自测与面试追问

1. 从源文件到可执行文件，make 到底依据什么决定「哪些文件要重编」？如果依赖写漏了会怎样？
2. 为什么 Makefile 的 recipe 必须以 Tab 开头？`$@`、`$<`、`$^` 在模式规则里分别指什么？
3. CMake 和 Make 是什么关系？CMake 生成的 Makefile 和手写 Makefile 有什么本质不同？
4. 解释 `PRIVATE`、`PUBLIC`、`INTERFACE` 的区别，并说明 `target_include_directories(core PUBLIC include)` 会给下游带来什么。
5. 什么是 out-of-source 构建？它解决了哪些问题？多配置生成器与单配置生成器在构建类型上的差别？
6. `find_package` 的 MODULE 模式与 CONFIG 模式有什么区别？为什么推荐链接 `Foo::foo` 这样的导入 target？
7. 生成器表达式 `$<$<CONFIG:Debug>:...>` 解决什么问题？为什么不用 `if(CMAKE_BUILD_TYPE STREQUAL "Debug")`？
8. 一个工程要同时产出可执行文件、静态库、动态库并被另一个工程复用，CMake 大致怎么组织？（target、接口库、install/export 的思路）
