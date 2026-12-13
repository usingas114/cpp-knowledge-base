> 所属章节：[4. 标准库与 STL](../README.md)｜[返回知识库总目录](../../README.md)

# filesystem 文件系统库

## 一、定位与解决的问题

C++17 之前，跨平台地「遍历目录、判断路径是否存在、复制文件、取文件大小」只能分别调用 Win32 API、POSIX 接口或引入 `boost::filesystem`。`std::filesystem`（C++17 起进入标准）把这套操作统一为 `<filesystem>` 里的类型与自由函数：用 `path` 表示路径，用 `directory_iterator` 遍历目录，用 `exists` / `file_size` / `last_write_time` 查询元数据，用 `create_directories` / `copy` / `rename` / `remove_all` 修改文件系统。

要分清边界：`filesystem` 处理的是**路径、目录树与元数据**，不负责读写文件内容——读内容仍然用 `fstream`（见[流与文件操作](../流与文件操作/README.md)）。典型工程用法是：用 `filesystem` 遍历/筛选文件，再用 `fstream` 或系统调用打开处理。

这个库有两个容易踩的横切问题。其一是**错误处理有两套 API**：不传 `error_code` 的版本失败时抛 `filesystem_error`，传 `error_code&` 的版本返回错误码、不抛异常。其二是**平台差异**：`path` 在 Windows 上内部用 `wchar_t`，窄字符串与 UTF-8/本地代码页的转换、盘符与反斜杠、大小写不敏感、`rename` 覆盖语义等都与类 Unix 不同。GCC 8 及更早的 `libstdc++` 还需要额外链接 `-lstdc++fs`（Clang + libc++ 为 `-lc++fs`），MSVC 则内置。

## 二、核心概念

| 概念 | 说明 | 关键要点 |
| --- | --- | --- |
| `path` | 路径对象，不要求路径真实存在 | Windows 上原生字符是 `wchar_t`；可与字符串互转 |
| 路径分解 | `root_name` / `root_directory` / `parent_path` / `filename` / `stem` / `extension` | 只做字符串解析，不访问文件系统 |
| 路径拼接 | `operator/` 会补分隔符，`operator+=` 是纯字符串拼接 | 拼路径用 `/`，不要用 `+=` |
| `exists` / `status` | 查询文件是否存在、是什么类型 | 对无权限等错误也可能返回 false，需区分 `ec` |
| `directory_iterator` | 单层遍历，跳过 `.` 与 `..` | 遍历中增删条目行为未定义 |
| `recursive_directory_iterator` | 递归遍历，可用 `skip_permission_denied` 容忍权限错误 | `depth()` 返回当前深度；`follow_directory_symlink` 慎用 |
| `create_directory` / `create_directories` | 单层创建 / 递归创建 | 已存在返回 `false`，不算错误 |
| `copy` / `copy_options` | 复制文件或目录树 | `recursive`、`overwrite_existing`、`skip_existing` 等需显式指定 |
| `rename` | 重命名/移动 | 通常仅同一文件系统内可靠，跨卷会失败 |
| `remove` / `remove_all` | 删除文件或空目录 / 递归删除 | `remove` 不删非空目录；`remove_all` 返回删除条目数 |
| `file_size` | 文件字节数，返回 `uintmax_t` | 对目录会失败：`ec` 版置错误码，异常版抛异常 |
| `last_write_time` | 最后修改时间，返回 `file_time_type` | 属于 `file_clock`，不能直接与 `system_clock` 比较 |
| `canonical` / `weakly_canonical` | 解析绝对路径、消解 `.`/`..`、解析符号链接 | `canonical` 要求路径存在；后者允许尾部不存在 |
| 异常版 vs `error_code` 版 | 每个操作都有两个重载 | 库代码、批处理、遍历优先用 `ec` 版本，避免中途抛异常 |

## 三、语法速查

```cpp
#include <cstdint>
#include <filesystem>
namespace fs = std::filesystem;

// 1. path 构造与分解（只做字符串解析，不访问文件系统）
fs::path p = "D:/data/out/report.tar.gz";
p.root_name();        // "D:"（Windows）/ ""（POSIX）
p.parent_path();      // "D:/data/out"
p.filename();         // "report.tar.gz"
p.stem();             // "report.tar"
p.extension();        // ".gz"

// 2. 拼接与规整
p / "logs";                       // 自动补分隔符
p += "_old";                      // 纯字符串拼接，不补分隔符
fs::path("a") / "b" / "c";        // "a/b/c"
fs::path("a/./b/../c").lexically_normal();   // "a/c"（不访问文件系统）

// 3. 查询
fs::exists(p);  fs::is_directory(p);  fs::is_regular_file(p);
fs::current_path();               // 进程当前目录（全局可变状态）

// 4. 遍历
for (const auto& e : fs::directory_iterator("."))          // 单层
    std::cout << e.path() << '\n';
for (const auto& e : fs::recursive_directory_iterator(
         ".", fs::directory_options::skip_permission_denied))
    if (e.is_regular_file()) std::cout << e.path() << ' ' << e.file_size() << '\n';

// 5. 创建 / 复制 / 改名 / 删除
fs::create_directory("a");          // 单层；已存在返回 false，不报错
fs::create_directories("a/b/c");    // 递归创建
fs::copy("src", "dst",
         fs::copy_options::recursive | fs::copy_options::overwrite_existing);
fs::rename("old.txt", "new.txt");
fs::remove("a.txt");                // 文件或空目录；不存在返回 false
fs::remove_all("build");            // 递归删除，返回删除条目数

// 6. 大小、时间与规范化
std::uintmax_t n = fs::file_size("a.txt");   // 目录会失败
auto t = fs::last_write_time("a.txt");       // file_time_type（属于 file_clock）
fs::canonical("a/../b");                     // 要求存在，解析符号链接
fs::weakly_canonical("a/b");                 // 允许尾部不存在

// 7. 异常版 vs error_code 版
try {
    fs::create_directories("a/b/c");
} catch (const fs::filesystem_error& e) {
    std::cerr << e.what() << " path1=" << e.path1() << " code=" << e.code().message() << '\n';
}
std::error_code ec;
fs::create_directories("a/b/c", ec);
if (ec) std::cerr << "失败: " << ec.message() << '\n';
```

## 四、代码示例

### 示例 1：`path` 的分解与跨平台字符串转换

```cpp
#include <filesystem>
#include <iostream>

namespace fs = std::filesystem;

int main() {
    const fs::path p = "D:/data/out/report.tar.gz";
    std::cout << p.root_name().string() << '\n';       // Windows: D:
    std::cout << p.parent_path().string() << '\n';     // D:/data/out
    std::cout << p.filename().string() << '\n';        // report.tar.gz
    std::cout << p.stem().string() << '\n';            // report.tar
    std::cout << p.extension().string() << '\n';       // .gz
    // 中文路径：.string() 的窄编码是实现定义，可能乱码；用 u8string()/u8path 保证 UTF-8
    std::cout << fs::u8path("D:/C++资料/4. 标准库与 STL").is_absolute() << '\n';
}
```

**说明**：`fs::u8path` 是 C++17 接口；C++20 起 `path` 可直接接受 `std::u8string`/`char8_t` 字符串，`u8path` 被弃用。Windows 上路径内部是宽字符，跨平台代码不要反复把路径转成 `std::string` 再传回。

### 示例 2：递归遍历并统计文件数与总大小

```cpp
#include <cstdint>
#include <filesystem>
#include <iostream>
namespace fs = std::filesystem;

int main() {
    std::uintmax_t totalSize = 0;
    std::size_t files = 0, dirs = 0;
    std::error_code ec;
    fs::recursive_directory_iterator it(
        "D:/C++资料/4. 标准库与 STL",
        fs::directory_options::skip_permission_denied, ec), end;

    for (; it != end; it.increment(ec)) {
        if (ec) { ec.clear(); continue; }        // 单条目失败不终止遍历
        const auto& e = *it;
        if (e.is_directory(ec)) { ++dirs; }
        else if (e.is_regular_file(ec)) { ++files; totalSize += e.file_size(ec); }
        ec.clear();
    }
    std::cout << "files=" << files << " dirs=" << dirs << " bytes=" << totalSize << '\n';
}
```

**要点**：遍历时用 `error_code` 版本 + `skip_permission_denied`，单条目权限不足不会让整个任务抛异常；若要在遍历过程中删除文件，先把路径收集到 `vector`，遍历结束后再操作。

### 示例 3：创建、复制、改名、删除

```cpp
#include <filesystem>
#include <fstream>
#include <iostream>

namespace fs = std::filesystem;

int main() {
    std::error_code ec;
    if (!fs::create_directories("sandbox/a/b", ec) && ec) {   // 已存在不算错误
        std::cerr << "创建失败: " << ec.message() << '\n';
        return 1;
    }
    std::ofstream("sandbox/a/b/data.txt") << "hello\n";       // 内容读写仍用 fstream
    fs::copy("sandbox/a", "sandbox/copy_a",
             fs::copy_options::recursive | fs::copy_options::overwrite_existing, ec);
    fs::rename("sandbox/a/b/data.txt", "sandbox/a/b/renamed.txt", ec);
    const auto removed = fs::remove_all("sandbox/copy_a", ec);
    std::cout << "removed=" << removed << " ec=" << ec.message() << '\n';

    // 不传 ec 的版本失败时抛 filesystem_error，可从 e.path1() 取路径
    // try { (void)fs::file_size("sandbox"); } catch (const fs::filesystem_error& e) { ... }
}
```

**要点**：`create_directory` 只创建最后一级，要建多层用 `create_directories`；`remove_all` 会递归删除且**不确认**，路径来自配置或用户输入时必须先校验。

### 示例 4：`file_size` 与 `last_write_time`

```cpp
#include <filesystem>
#include <fstream>
#include <iostream>

namespace fs = std::filesystem;

int main() {
    const fs::path file = "meta_demo.txt";
    std::ofstream(file) << "hello\n";

    std::error_code ec;
    std::cout << "size=" << fs::file_size(file, ec) << '\n';   // 6
    const auto ftime = fs::last_write_time(file, ec);

    // file_time_type 属于 file_clock，纪元由实现决定，不能直接与 system_clock 比较；
    // C++20 用 std::chrono::clock_cast 转换，C++17 只能借「当前时刻差值」估算偏移
    std::cout << "mtime 计数=" << ftime.time_since_epoch().count() << '\n';
    fs::remove(file);
}
```

**要点**：`file_time_type` 不能直接与 `system_clock` 的时间点比较；C++20 用 `std::chrono::clock_cast` 转换，C++17 的差值估算会受系统时钟跳变影响。

### 示例 5：规范化与相对路径

```cpp
#include <filesystem>
#include <iostream>

namespace fs = std::filesystem;

int main() {
    std::cout << fs::path("a/./b/../c").lexically_normal().string() << '\n';  // a/c

    std::error_code ec;
    fs::create_directories("tmp/dir");
    std::cout << fs::canonical("tmp/../tmp/dir", ec).string() << '\n';    // 要求存在
    std::cout << fs::weakly_canonical("tmp/new/f.txt", ec).string() << '\n';
    fs::remove_all("tmp");
}
```

## 五、常见陷阱与最佳实践

| 陷阱 | 原因 | 正确做法 |
| --- | --- | --- |
| `path` 与 `std::string` 互转丢中文 | Windows 上 `.string()` 的窄编码是实现定义，可能乱码或抛异常 | 用 `.u8string()` 存 UTF-8，或 `.wstring()` + 宽字符 API |
| 用 `operator+=` 拼路径 | `+=` 是纯字符串拼接，不会补分隔符 | 用 `operator/` 或 `path::append` |
| 对不存在的路径调 `canonical` | `canonical` 要求路径存在且可解析 | 用 `weakly_canonical` 或 `lexically_normal` |
| 遍历过程中增删文件 | 目录迭代器有内部状态，增删会导致未定义行为或漏项 | 先收集路径，遍历结束后再操作 |
| 以为 `create_directory` 会建多层 | 只创建最后一级，父目录不存在则失败 | 用 `create_directories` |
| 用 `remove` 删非空目录 | `remove` 只能删文件或空目录 | 用 `remove_all`，并先校验路径来源 |
| `rename` 覆盖已有目标或跨卷 | Windows 上目标存在会失败；跨文件系统会失败 | 先检查/删除目标；跨卷时退回 copy + remove |
| 权限不足直接抛异常 | 默认版本失败即抛 `filesystem_error`，遍历容易中断 | 用 `error_code` 重载，遍历加 `skip_permission_denied` |
| 在库代码里用 `current_path()` | 进程级全局状态，多线程或被其他库修改时不可预期 | 用绝对路径或显式传入根路径 |
| GCC 8 及更早链接失败 | `filesystem` 实现在独立的 `libstdc++fs` | 加 `-lstdc++fs`（Clang + libc++ 用 `-lc++fs`） |

## 六、与其他主题的关系

- **前置**：[流与文件操作](../流与文件操作/README.md)——`filesystem` 管路径与元数据，`fstream` 管内容读写；典型流程是「遍历筛选 → 打开处理」。
- **前置**：[string、string_view](../string、string_view/README.md)——`path` 与字符串的互转、编码与生命周期问题都在字符串主题中。
- **前置**：[时间、正则、随机数](../时间、正则、随机数/README.md)——`last_write_time` 返回 `file_time_type`，需要与 `chrono` 的时钟、格式化配合。
- **前置**：[第 7 章 异常处理与错误管理](../../7.%20异常处理与错误管理/README.md)——异常版与 `error_code` 版的取舍，是错误分类设计的具体案例。
- **延伸**：[第 8 章 并发与多线程](../../8.%20并发与多线程/README.md)——`current_path()` 是进程级全局状态，多线程下需额外同步或避免使用。
- **延伸**：[第 9 章 编译、调试与工程实践](../../9.%20编译、调试与工程实践/README.md)——链接 `-lstdc++fs`、构建产物清理、路径相关的构建配置。
- **延伸**：[第 11 章 应用方向进阶](../../11.%20应用方向进阶/README.md)——日志、配置、资源加载等真实工程中的目录布局与文件组织。

## 七、自测与面试追问

1. `path` 有哪些分解接口？`operator/`、`operator+=`、`append`、`concat` 的区别是什么？
2. `absolute`、`canonical`、`weakly_canonical`、`lexically_normal` 各做什么？分别在什么场景使用？
3. `directory_iterator` 与 `recursive_directory_iterator` 的行为差异？`directory_options` 有哪些取值？
4. 遍历目录时遇到权限不足会怎样？如何让程序既不崩溃又不漏掉其余条目？
5. 异常版与 `error_code` 版 API 如何选择？`filesystem_error` 能取到哪些信息？
6. `create_directory` 与 `create_directories`、`remove` 与 `remove_all` 分别有什么区别与风险？
7. Windows 与类 Unix 在路径分隔符、盘符、大小写、`rename` 覆盖、符号链接权限上有哪些差异？`current_path()` 在多线程里有什么风险？
