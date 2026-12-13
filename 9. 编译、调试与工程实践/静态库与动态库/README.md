> 所属章节：[9. 编译、调试与工程实践](../README.md)｜[返回知识库总目录](../../README.md)

# 静态库与动态库

## 一、定位与解决的问题

一组通用代码（日志、网络、数学、业务核心）被多个程序复用时，最直接的做法是把它们编译成库，而不是把 `.cpp` 塞进每个工程。库有两种形态：**静态库**在链接期把用到的机器码**复制**进最终产物，可执行文件自包含，部署最简单；**动态库**在链接期只记录依赖关系，运行期由动态链接器加载，多个进程共享同一份代码，可以单独升级。选哪种形态，直接决定了你的发布方式、升级方式和排障方式。

两种形态的差异不只是「要不要打包 `.dll`/`.so`」，而是贯穿全链路的：链接器对待静态库是「按需抽取成员」，因此对库顺序敏感；对待动态库则要求「链接期有链接名、运行期能找到带 soname 的真实文件」。静态库升级要重新链接，动态库升级只要替换文件，但后者引入了运行期加载失败、符号冲突、ABI 不兼容等新问题。所谓「动态库在运行期找不到」是 C++ 工程里最高频的部署事故之一，根因就是搜索路径与 soname 没有设计好。

本篇先建立两种库的形态模型与使用差异，再落到 Linux 的 `.a`/`.so` 与 Windows 的 `.lib`/`.dll` 具体工具，最后讲符号可见性、rpath、soname、插件模式这四件工程上绕不开的事。ABI 细节（名字修饰、类布局、STL 跨库传递）留给 [ABI、符号、链接错误排查](../ABI、符号、链接错误排查/README.md) 展开。

## 二、核心概念

| 概念 | 说明 | 关键要点 |
| --- | --- | --- |
| 静态库 | Unix `.a`（`ar` 归档的 `.o` 集合）、Windows `.lib` | 链接时只抽取被引用符号所在的成员，复制进可执行文件 |
| 动态库 | Linux `.so`、macOS `.dylib`、Windows `.dll` | 链接期只记录依赖，运行期加载；多个进程共享页面 |
| 链接名 vs 真实文件名 | 链接时找 `libmath.so`，运行期找 `DT_NEEDED` 里记的 `libmath.so.1` | 两者不同，靠符号链接与 soname 衔接 |
| -fPIC | Position Independent Code，位置无关代码 | 动态库必须；否则链接报 `relocation R_X86_64_32 ... recompile with -fPIC` |
| soname | 共享库的「逻辑名」，写入 ELF 的 `DT_SONAME` | 主版本升级且 ABI 不兼容时必须换 soname |
| 符号可见性 | 默认导出全部全局符号；可改为显式导出 | `-fvisibility=hidden` 缩小导出表、避免符号冲突、利于优化 |
| 导出/导入 | Linux 默认全导出；Windows 需 `__declspec(dllexport/dllimport)` 或 `.def` | 用统一的 API 宏隔离平台差异 |
| 导入库 | Windows 的 `.lib`（`/LD` 编译时同时生成），不是静态库 | 链接 `.dll` 实际链接的是它的导入库 |
| rpath / RUNPATH | 编译期写进可执行文件的库搜索路径 | 用 `$ORIGIN` 做相对路径，随产物一起移动 |
| LD_LIBRARY_PATH | 运行期动态链接器的搜索路径环境变量 | 临时调试可用，生产环境优先 rpath |
| ldconfig | 维护 `/etc/ld.so.cache` 与 `ld.so.conf` | 系统级安装动态库后需刷新缓存 |
| 全局符号介入 | 动态库导出的符号可能被可执行文件或其他库的同名符号覆盖 | 用可见性或 `-Bsymbolic`/`RTLD_DEEPBIND` 控制 |
| 插件模式 | `dlopen`/`dlsym`/`dlclose`、`LoadLibrary`/`GetProcAddress` | 运行期决定加载哪个实现；接口必须稳定（常用 C ABI） |
| 跨库内存所有权 | 库内 `new`、库外 `delete`（尤其 Windows 不同 CRT） | 成对接口用同一侧释放；`shared_ptr` 带自定义删除器或工厂模式 |

## 三、语法速查

```bash
# ---------- 静态库 ----------
g++ -c -O2 -std=c++17 add.cpp mul.cpp           # 先得到目标文件
ar rcs libmath.a add.o mul.o                    # r 插入、c 创建、s 生成索引（等价 ranlib）
ar t libmath.a                                  # 列出成员
nm -C libmath.a                                 # 查看每个成员定义的符号
g++ main.o -L. -lmath -o app_static             # 链接：-lmath 即 libmath.a
ldd app_static                                  # 不出现 libmath，说明已静态复制进可执行文件

# ---------- 动态库（Linux） ----------
g++ -c -fPIC -O2 -std=c++17 add.cpp -o add.o
g++ -shared -Wl,-soname,libmath.so.1 -o libmath.so.1.0.0 add.o mul.o
ln -sf libmath.so.1.0.0 libmath.so.1            # 运行期：由 soname 找到它
ln -sf libmath.so.1     libmath.so              # 链接期：-lmath 找到它
g++ main.o -L. -lmath -Wl,-rpath,'$ORIGIN/../lib' -o app_dyn
readelf -d libmath.so.1.0.0 | grep SONAME       # 确认 soname
readelf -d app_dyn | grep -E 'RPATH|RUNPATH'    # 确认 rpath 写入
ldd app_dyn                                     # 检查实际解析到哪个 .so
# -Wl,-rpath-link,<dir>：只影响链接时查找间接依赖，不写进产物

# ---------- Windows（MSVC） ----------
# cl /LD /std:c++17 /EHsc add.cpp          → 生成 add.dll + add.lib（导入库）
# dumpbin /exports add.dll                 → 查看导出符号（需 C++ 修饰名则加 /UNDNAME）
# cl main.cpp add.lib                      → 链接动态库
# dumpbin /dependents app.exe              → 查看依赖的 DLL
```

```cpp
// ---------- 跨平台导出宏：头文件里这样写 ----------
#pragma once

#if defined(_WIN32)
#  ifdef MATH_BUILD_DLL
#    define MATH_API __declspec(dllexport)     // 编译本库时导出
#  else
#    define MATH_API __declspec(dllimport)     // 使用本库时导入
#  endif
#else
#  define MATH_API __attribute__((visibility("default")))   // 配合 -fvisibility=hidden
#endif

MATH_API int add(int a, int b);
```

## 四、代码示例

### 示例 1：静态库的构建、使用与链接顺序

```bash
$ g++ -c -O2 add.cpp -o add.o && g++ -c -O2 mul.cpp -o mul.o
$ ar rcs libmath.a add.o mul.o
$ nm -C --defined-only libmath.a
add.o:
0000000000000000 T add(int, int)
mul.o:
0000000000000000 T mul(int, int)

$ g++ main.o -L. -lmath -o app && ./app
$ g++ -L. -lmath main.o -o app
/usr/bin/ld: main.o: undefined reference to `add(int, int)'
```

**原理**：链接器从左向右扫描输入。遇到 `main.o` 时记下 `add`、`mul` 两笔未定义符号；遇到 `libmath.a` 时发现 `add.o` 能还账才抽取它，`mul.o` 不被引用就丢弃。如果把 `-lmath` 放在前面，扫描库时还没有任何未定义符号，两个成员都不会被抽取，随后 `main.o` 的引用就无人能解。

### 示例 2：动态库的 soname、版本化与部署目录

```bash
# 构建
g++ -c -fPIC -O2 add.cpp -o add.o
g++ -shared -Wl,-soname,libmath.so.1 -o libmath.so.1.0.0 add.o

# 部署目录：链接名 → soname → 真实文件，三层的意义各不相同
project/
├── bin/app
└── lib/
    ├── libmath.so       -> libmath.so.1        # 只给链接器用
    ├── libmath.so.1     -> libmath.so.1.0.0    # soname，运行时找这个
    └── libmath.so.1.0.0                        # 真实文件，升级时替换
```

```bash
g++ main.o -Llib -lmath -Wl,-rpath,'$ORIGIN/../lib' -o bin/app
readelf -d bin/app | grep -E 'NEEDED|RUNPATH'
# NEEDED   libmath.so.1          ← 链接期从 libmath.so 抄来的 soname
# RUNPATH  $ORIGIN/../lib        ← 相对可执行文件自身位置，整个目录可打包搬走

ldd bin/app
# libmath.so.1 => /path/project/lib/libmath.so.1 ...   ← 能找到即部署成功
```

**升级规则**：接口兼容的补丁升级只替换 `libmath.so.1.0.0`（或升到 `libmath.so.1.1.0`、改 `libmath.so.1` 链接），旧程序无需重链；ABI 不兼容则新库用 `libmath.so.2`，新旧版本可以共存，各自满足对应程序。**不要**用同名文件硬覆盖来「升级」不兼容版本。

### 示例 3：符号可见性：只导出该导出的

```cpp
// math_api.h
#pragma once
#if defined(_WIN32)
#  ifdef MATH_BUILD_DLL
#    define MATH_API __declspec(dllexport)
#  else
#    define MATH_API __declspec(dllimport)
#  endif
#else
#  define MATH_API __attribute__((visibility("default")))
#endif
MATH_API int add(int a, int b);     // 对外唯一接口
```

```cpp
// math_api.cpp
#include "math_api.h"
#include <vector>
namespace {
int helper(int x) { return x + 1; }          // 匿名命名空间：内部链接，本就不导出
}
int add(int a, int b) { return helper(a) + b; }   // 只在头文件宏下导出
```

```bash
g++ -shared -fPIC -fvisibility=hidden -fvisibility-inlines-hidden \
    -DMATH_BUILD_DLL math_api.cpp -o libmath.so
nm -D --defined-only libmath.so        # 只剩 add，helper 与 STL 内部符号都不出现
```

**收益**：导出表小（加载更快）、不会意外顶替别的库的同名符号、便于编译器做去虚拟化与内联。

### 示例 4：插件模式（运行时选择实现）

```cpp
// plugin.h —— 二进制的契约，必须是稳定的 C ABI
#pragma once
#ifdef __cplusplus
extern "C" {
#endif
int plugin_answer(void);          // 各插件实现同名函数
#ifdef __cplusplus
}
#endif
```

```cpp
// main.cpp —— 运行期加载任意同名插件
#include <dlfcn.h>
#include <cstdio>

using PluginFn = int (*)();

int main(int argc, char** argv) {
    if (argc < 2) { std::fprintf(stderr, "用法: %s <插件路径>\n", argv[0]); return 1; }
    void* handle = dlopen(argv[1], RTLD_NOW | RTLD_LOCAL);   // RTLD_NOW：立即解析符号
    if (!handle) { std::fprintf(stderr, "加载失败: %s\n", dlerror()); return 1; }

    auto fn = reinterpret_cast<PluginFn>(dlsym(handle, "plugin_answer"));
    if (!fn) { std::fprintf(stderr, "找不到符号: %s\n", dlerror()); dlclose(handle); return 1; }

    std::printf("插件返回: %d\n", fn());
    dlclose(handle);              // 注意：插件内创建的全局对象在此之后不再可靠
    return 0;
}
```

```bash
g++ -shared -fPIC -o libplugin_a.so plugin_a.cpp     # 插件一
g++ -shared -fPIC -o libplugin_b.so plugin_b.cpp     # 插件二（实现可不同）
g++ main.cpp -ldl -o loader && ./loader ./libplugin_a.so
# Windows 对照：LoadLibraryW / GetProcAddress / FreeLibrary，链接用 .dll 的导入库或显式 LoadLibrary
```

**约束**：插件接口不要传 STL 容器、不要跨 DLL `new`/`delete`、不要依赖全局对象的构造析构顺序；`dlclose` 之后插件里的静态对象可能已被销毁，主程序不应再持有指向它们的指针。

## 五、常见陷阱与最佳实践

| 陷阱 | 原因 | 正确做法 |
| --- | --- | --- |
| 动态库漏加 `-fPIC` | 生成的是绝对地址重定位，无法放进共享库 | 编译动态库的每个 `.o` 都加 `-fPIC`（CMake 用 `POSITION_INDEPENDENT_CODE ON`） |
| 运行时报「找不到 .so」 | 动态链接器只查 rpath、`LD_LIBRARY_PATH`、`/etc/ld.so.cache` 等固定路径 | 写入 `$ORIGIN` 相对 rpath；系统级安装后 `ldconfig` |
| rpath 写成构建机绝对路径 | 换机器/换目录后路径失效 | 用 `$ORIGIN` 相对路径，随产物目录整体发布 |
| 依赖 `LD_LIBRARY_PATH` 上线 | 环境变量影响该 shell 下所有程序，易加载到错误版本 | 仅调试时用；发布靠 rpath 或系统安装 |
| 默认导出全部符号 | 符号冲突、导出表臃肿、被意外覆盖 | `-fvisibility=hidden` + 显式导出宏 |
| 不兼容升级却沿用旧 soname | 旧程序加载新库，ABI 不匹配直接崩溃 | 主版本号进 soname（`.so.1` → `.so.2`） |
| 静态库里的注册/自注册成员没被链接 | 链接器按需抽取，没被引用符号的成员整块丢弃 | 显式引用一个强制符号，或用 `--whole-archive` |
| 静态库顺序错误 / 循环依赖 | 链接器单遍左→右扫描 | 使用方在前、库在后；循环依赖用 `--start-group` |
| 跨库传递 STL 对象或 `delete` | 两侧 STL/CRT 版本或实例不同，堆与 RTTI 不一致 | 接口用 C ABI + 成对的创建/销毁函数；Windows 确保同一 CRT |
| 卸载动态库后仍访问其对象 | `dlclose` 销毁了库内静态对象，指针变悬空 | 生命期与库句柄绑定，卸载前停止使用 |

## 六、与其他主题的关系

- **前置**：[编译链接过程、头文件与源文件](../编译链接过程、头文件与源文件/README.md)——目标文件、符号表、链接顺序是理解静态库抽取规则的基础。
- **前置**：[CMake、Makefile](../CMake、Makefile/README.md)——`add_library(... SHARED)`、`POSITION_INDEPENDENT_CODE`、`install` 与 rpath 设置都通过构建系统完成。
- **延伸**：[ABI、符号、链接错误排查](../ABI、符号、链接错误排查/README.md)——名字修饰、符号冲突与 ABI 不兼容的深入排查。
- **延伸**：[调试工具：gdb、lldb](../调试工具：gdb、lldb/README.md)——动态库加载失败、符号缺失时用调试器直接看加载过程。
- **延伸**：第 3 章——[内存管理与资源管理](../../3.%20内存管理与资源管理/README.md)的智能指针、全局对象生命周期与本节「跨库所有权」直接相关。
- **延伸**：第 11 章——[应用方向进阶](../../11.%20应用方向进阶/README.md)中的插件化、模块热更新都以动态库为交付载体。

## 七、自测与面试追问

1. 静态库与动态库在链接期、运行期、部署升级上的差异分别是什么？各自的优缺点？
2. 为什么动态库编译时必须加 `-fPIC`？不加会得到什么样的链接错误？
3. 解释链接名、soname、真实文件名三者的关系，以及为什么需要两层符号链接。
4. 动态链接器在运行期按什么顺序查找一个 `.so`？rpath 与 `LD_LIBRARY_PATH` 谁优先？`RUNPATH` 与 `RPATH` 有何区别？
5. 静态库的链接顺序为什么重要？`--start-group` 和 `--whole-archive` 分别解决什么问题？
6. Windows 下 `.lib` 可能指静态库也可能指导入库，如何区分？`__declspec(dllexport/dllimport)` 分别在什么场景使用？
7. 什么是符号可见性？`-fvisibility=hidden` 带来哪些实际好处？
8. 设计一个插件系统：接口为什么建议用 C ABI？`dlopen`/`dlsym` 有哪些坑？动态库卸载时要注意什么？
