> 所属章节：[11. 应用方向进阶](../README.md)｜[返回知识库总目录](../../README.md)

# 图形与游戏开发

## 一、定位与解决的问题

图形与游戏开发是「实时渲染」（real-time rendering）方向：以每秒 30~240 次的频率，把三维场景的几何、材质、光照计算成一帧帧图像并显示出来。它的核心矛盾是**时间预算**——一帧只有 4~16 ms，CPU 要在这段时间内完成逻辑更新、动画、变换、剔除与命令录制，GPU 要把上百万顶点和片元算完。任何一次多余的显存分配、一次没必要的管线状态切换，都可能让某一帧超时，表现为肉眼可见的卡顿（stutter），而不是平均帧率下降。

C++ 在这一层几乎是默认语言：OpenGL、Vulkan、DirectX、Metal 对外都是 C ABI，商业引擎 Unreal Engine 的运行时、Unity 的可脚本化原生层、以及自研引擎核心全部用 C++ 编写。C++ 的价值不在于语法，而在于**可预测的性能**：对象布局可控、GPU 资源由 RAII 确定性释放、模板与 `constexpr` 能在编译期烘焙顶点布局与数学常量、多线程可以把渲染线程与逻辑线程拆开。

前置知识包括线性代数（向量、矩阵、四元数）、内存布局与缓存、编译链接与第三方库集成。先建立 GPU 工作方式的直觉（顶点着色 → 光栅化 → 片元着色 → 混合），再学图形 API，才不至于停留在「抄个三角形能跑」的层次。

## 二、核心概念

| 概念 | 说明 | 关键要点 |
| --- | --- | --- |
| 渲染管线 | 顶点 → 图元装配 → 光栅化 → 片元着色 → 输出合并 | 可编程阶段是顶点/片元（几何、细分、计算着色器可选） |
| 顶点缓冲 VBO / VAO | 把顶点数据传到显存，并描述其属性布局 | 布局必须与着色器 `layout(location=N)` 严格对应 |
| 着色器 shader | 在 GPU 上运行的小程序，GLSL / HLSL / SPIR-V | 运行时编译，失败必须读 info log，不能只看程序是否退出 |
| 光栅化 rasterization | 把图元转成像素候选（片元） | 同一像素被多次覆盖即 overdraw，是性能主要敌人 |
| 纹理与采样器 | 用 UV 坐标从图像取颜色 | 过滤模式、mipmap、sRGB 与线性空间不能混淆 |
| 帧缓冲 framebuffer | 渲染目标，默认是窗口后缓冲 | 离屏渲染、后处理、阴影贴图都靠它 |
| 深度测试与混合 | 决定片元是否写入、如何与已有颜色合成 | 半透明物体最后画，且要关闭深度写入 |
| 渲染循环 | 「输入 → 更新 → 渲染 → 交换缓冲」的主循环 | 流畅度由最慢的一帧决定，而不是平均耗时 |
| 垂直同步 VSync | 交换缓冲时等待显示器刷新，消除撕裂 | 开启会限制帧率上限并引入 1~2 帧输入延迟 |
| 帧时间 frame time | 相邻两帧的真实耗时，单位 ms | 看 1% low / 0.1% low 比看平均 FPS 更能暴露卡顿 |
| MVP 变换 | 模型 → 视图 → 投影把顶点送到裁剪空间 | 列主序下顺序是 `P * V * M * v`，写反即黑屏 |
| 四元数 quaternion | 表示旋转，避免欧拉角万向锁 | 使用前必须归一化；插值用 slerp，不是线性插值 |
| 场景图 / ECS | 组织对象、变换与组件的两种主流结构 | 引擎偏向 ECS，以提升缓存局部性与并行度 |
| 渲染后端抽象 | 一套上层代码适配多种图形 API | bgfx、SDL_GPU、SFML、Dawn 负责屏蔽后端差异 |
| GPU 抓帧调试 | RenderDoc 捕获一帧的全部命令与资源 | 画面异常先抓帧，再对比输入纹理与输出附件 |

## 三、语法速查

```cpp
// 1. 顶点缓冲与顶点数组（OpenGL 3.3 Core）
GLuint vao = 0, vbo = 0;
glGenVertexArrays(1, &vao);
glBindVertexArray(vao);                 // 之后所有属性设置都记录到该 VAO
glGenBuffers(1, &vbo);
glBindBuffer(GL_ARRAY_BUFFER, vbo);
glBufferData(GL_ARRAY_BUFFER, sizeof(vertices), vertices, GL_STATIC_DRAW);
glVertexAttribPointer(0, 3, GL_FLOAT, GL_FALSE,
                      sizeof(Vertex), (void*)offsetof(Vertex, pos));  // location = 0
glEnableVertexAttribArray(0);

// 2. 着色器：编译 → 链接 → 使用
GLuint prog = linkProgram(compile(GL_VERTEX_SHADER, vsSrc),
                          compile(GL_FRAGMENT_SHADER, fsSrc));
glUseProgram(prog);

// 3. 每帧流程：清屏 → 设状态 → 下绘制 → 交换缓冲
glViewport(0, 0, width, height);
glClearColor(0.1f, 0.1f, 0.1f, 1.0f);
glClear(GL_COLOR_BUFFER_BIT | GL_DEPTH_BUFFER_BIT);
glDrawElements(GL_TRIANGLES, indexCount, GL_UNSIGNED_INT, nullptr);
glfwSwapBuffers(window);

// 4. 矩阵：GLM 默认列主序，与 OpenGL 一致
glm::mat4 model = glm::rotate(glm::mat4(1.0f), glm::radians(45.0f),
                              glm::vec3(0, 1, 0));
glm::mat4 view  = glm::lookAt(camPos, camPos + camDir, glm::vec3(0, 1, 0));
glm::mat4 proj  = glm::perspective(glm::radians(60.0f), aspect, 0.1f, 1000.0f);
glm::mat4 mvp   = proj * view * model;   // 先模型、再视图、最后投影
```

```cmake
cmake_minimum_required(VERSION 3.20)
project(mini_renderer LANGUAGES C CXX)
set(CMAKE_CXX_STANDARD 20)
set(CMAKE_CXX_STANDARD_REQUIRED ON)
find_package(glfw3 CONFIG REQUIRED)
find_package(glm CONFIG REQUIRED)
find_package(OpenGL REQUIRED)
add_executable(app main.cpp)
target_link_libraries(app PRIVATE glfw OpenGL::GL glm::glm)
target_compile_options(app PRIVATE $<$<CONFIG:Release>:-g>)  # 供 RenderDoc 解析符号
```

## 四、代码示例

### 示例 1：最小渲染循环（GLFW + GLAD，示意，非完整可编译）

```cpp
#include <glad/glad.h>                 // 必须早于 GLFW，提供 GL 函数指针
#include <GLFW/glfw3.h>
#include <iostream>

int main() {
    if (!glfwInit()) return 1;
    glfwWindowHint(GLFW_CONTEXT_VERSION_MAJOR, 3);
    glfwWindowHint(GLFW_CONTEXT_VERSION_MINOR, 3);
    glfwWindowHint(GLFW_OPENGL_PROFILE, GLFW_OPENGL_CORE_PROFILE);
    GLFWwindow* win = glfwCreateWindow(1280, 720, "mini", nullptr, nullptr);
    if (!win) { glfwTerminate(); return 1; }
    glfwMakeContextCurrent(win);       // 先设为当前上下文
    if (!gladLoadGLLoader((GLADloadproc)glfwGetProcAddress)) return 1;
    glfwSwapInterval(1);               // 1 = 开启垂直同步

    while (!glfwWindowShouldClose(win)) {
        glClear(GL_COLOR_BUFFER_BIT);
        /* 此处下发绘制命令 */
        glfwSwapBuffers(win);
        glfwPollEvents();
    }
    glfwDestroyWindow(win);
    glfwTerminate();
}
```

**要点**：上下文创建有严格顺序——窗口先成为当前上下文，再加载 GL 函数指针，否则所有 `glXxx` 都是空指针。`glfwSwapInterval(1)` 把帧率锁到刷新率；做性能测量时应当关闭它，否则测到的是显示器的节奏而非你的渲染耗时。

### 示例 2：着色器编译与错误检查

```cpp
static GLuint compile(GLenum type, const char* src) {
    GLuint sh = glCreateShader(type);
    glShaderSource(sh, 1, &src, nullptr);
    glCompileShader(sh);
    GLint ok = 0;
    glGetShaderiv(sh, GL_COMPILE_STATUS, &ok);
    if (!ok) {
        char log[1024] = {};
        glGetShaderInfoLog(sh, sizeof log, nullptr, log);
        std::cerr << "着色器编译失败：" << log << '\n';
        glDeleteShader(sh);
        return 0;                      // 0 是无效对象，调用方必须检查
    }
    return sh;
}
```

**要点**：着色器是运行时编译的，语法错误不会编译期暴露，只能在运行期读 info log——而且日志会带行号，务必打印。链接阶段同理要查 `GL_LINK_STATUS`；很多「画面全黑」的根因就是 `glGetUniformLocation` 返回 `-1`（变量被优化掉或名字拼错）却没检查。

### 示例 3：固定时间步与帧时间统计（完整可编译）

```cpp
#include <chrono>
#include <cstdio>
#include <thread>

int main() {
    using clock = std::chrono::steady_clock;   // 单调时钟，不受系统时间调整影响
    constexpr double kFixedDt = 1.0 / 60.0;    // 逻辑固定 60 Hz
    auto prev = clock::now();
    double acc = 0.0;
    for (int frame = 0; frame < 600; ++frame) {
        auto now = clock::now();
        double dt = std::chrono::duration<double>(now - prev).count();
        prev = now;
        acc += dt;
        while (acc >= kFixedDt) {              // 逻辑按固定步长追赶，物理才稳定
            /* update(kFixedDt); */
            acc -= kFixedDt;
        }
        double alpha = acc / kFixedDt;         // 渲染插值系数，消除视觉抖动
        /* render(alpha); */
        std::printf("frame %d, dt = %.3f ms, alpha = %.3f\n", frame, dt * 1000.0, alpha);
        std::this_thread::sleep_for(std::chrono::milliseconds(16));
    }
}
```

**要点**：游戏逻辑必须用固定步长（fixed timestep），否则物理与动画会随帧率漂移；渲染则用累加器余量 `alpha` 做插值，让 144 Hz 显示器上也不抖。测帧时间要用 `steady_clock`，不要用 `system_clock`（会被 NTP 校时跳变）。

### 示例 4：用 RAII 管理 GPU 句柄

```cpp
struct GlBuffer {
    GLuint id = 0;
    explicit GlBuffer(GLenum target) : target_(target) { glGenBuffers(1, &id); }
    ~GlBuffer() { if (id) glDeleteBuffers(1, &id); }
    GlBuffer(const GlBuffer&) = delete;
    GlBuffer& operator=(const GlBuffer&) = delete;
    GlBuffer(GlBuffer&& o) noexcept : id(o.id), target_(o.target_) { o.id = 0; }
    void bind() const { glBindBuffer(target_, id); }
private:
    GLenum target_;
};
```

**要点**：GL 对象是**整数句柄 + 上下文绑定**，不是普通内存指针，最容易被忘记释放。把 `glGenXxx`/`glDeleteXxx` 包进 RAII 类型后，异常路径与提前 `return` 都不会泄漏显存；注意 GL 调用只能在拥有该上下文的线程里执行。

## 五、常见陷阱与最佳实践

| 陷阱 | 原因 | 正确做法 |
| --- | --- | --- |
| 不检查着色器编译与链接状态 | 失败时对象无效，后续全是空操作 | 必须查 `COMPILE_STATUS`/`LINK_STATUS` 并打印 info log |
| 每帧重建 VAO/VBO/纹理 | 显存分配与命令提交是同步的重操作 | 资源初始化时创建一次，运行时只绑定与更新数据 |
| 顶点布局与着色器 location 不符 | 数据被当成别的属性解析，画面错乱 | 用 `offsetof` 计算偏移，写死同一套布局常量 |
| 开着 VSync 测性能 | 帧率被锁 60，看不出真实开销 | 压测关闭 VSync，同时用 GPU 计时器分段测量 |
| 用平均 FPS 判断卡顿 | 平均值掩盖了偶发的长帧 | 记录每帧耗时，统计 1% low / 0.1% low |
| 投影矩阵宽高比不随窗口更新 | 拉伸变形或裁剪异常 | 监听 framebuffer resize，重设 `glViewport` 与投影 |
| 角度与弧度混用 | `sin(45)` 实为 45 弧度 | 统一用 `glm::radians()` 包装，接口只收弧度 |
| 在不拥有上下文的线程调 GL | 多数驱动未定义行为，直接崩溃 | 渲染命令只在一个线程，其他线程投递数据队列 |
| 每帧 `glGetError` 或同步读回数据 | 强制 CPU/GPU 同步，帧率暴跌 | 只在调试构建检查，读回走异步 PBO |

## 六、与其他主题的关系

- **前置**：[内存管理与资源管理](../../3.%20内存管理与资源管理/README.md)——GPU 句柄、显存的上传与释放，本质仍是 RAII 与所有权问题。
- **前置**：[编译、调试与工程实践](../../9.%20编译、调试与工程实践/README.md)——`find_package` 找 GLFW/GLM、链接顺序、崩溃栈定位。
- **同章**：[音视频、图像处理](../音视频、图像处理/README.md)——纹理的来源、色彩空间转换与图形管线直接衔接。
- **同章**：[高性能计算](../高性能计算/README.md)——矩阵运算、SIMD、并行分解同样服务于物理模拟与剔除。
- **延伸**：[性能优化与底层知识](../../10.%20性能优化与底层知识/README.md)——缓存、内存带宽与多线程竞争是掉帧的根因。
- **延伸**：[现代 C++ 特性](../../6.%20现代%20C++%20特性/README.md)——`constexpr`、`std::span`、`std::optional` 让资源上传代码更安全。

## 七、自测与面试追问

1. 描述 GPU 渲染管线各阶段，哪些可编程、哪些是固定功能？
2. 为什么渲染循环要用固定时间步更新逻辑？可变步长会给物理带来什么问题？
3. VSync、双缓冲、三重缓冲各自解决什么问题，代价是什么？
4. 如何测量一帧的真实耗时？CPU 提交时间与 GPU 执行时间为什么不能简单相加？
5. 欧拉角、旋转矩阵、四元数各适合什么场景？为什么插值要选 slerp？
6. 什么是 draw call？为什么减少 draw call 能提升性能？批处理（batching）有哪些方案？
7. Z-fighting 产生的原因是什么？深度缓冲精度如何分配才合理？
8. 用 RenderDoc 抓一帧，你会按什么顺序检查管线状态、输入纹理和输出结果？

## 八、入门路线与练手项目

### 学习路径

1. **补数学**：过一遍向量/矩阵乘法、透视投影与齐次坐标，能手推 MVP 的每一层作用。
2. **画一个三角形**：用 GLFW + GLAD 跑通最小 OpenGL 程序，理解 VAO/VBO/着色器三件套。
3. **加相机与光照**：实现轨道相机与 Blinn-Phong 光照，体会法线、法线矩阵与坐标空间。
4. **上资源与场景**：加载模型（glTF/OBJ）与纹理，写一个最简场景图或 ECS 管理对象。
5. **做性能分析**：用 RenderDoc 抓帧，统计 draw call、显存占用与各 pass 耗时，逐项优化。
6. **换后端对照**：用 SDL_GPU 或 bgfx 重写第 2 步，理解图形 API 抽象层的接口设计。

### 必读 / 必会

- 《Real-Time Rendering》——实时渲染的概念地图，反复查。
- 《LearnOpenGL》教程与配套代码——上手最快、覆盖管线全流程。
- Vulkan 官方规范/教程与 `Vulkan-Samples`——理解显式同步与内存管理的价值。
- GLM 文档——矩阵/四元数的正确用法与坐标约定。
- RenderDoc 官方文档——抓帧、查看管线状态、对比纹理。

### 练手项目

1. **可旋转的立方体（易）**：OpenGL 3.3 + GLFW，加载两张贴图并实现透视相机。验收标准：窗口任意缩放不变形、无 GL 错误、关闭程序后显存无增长；按 WASD 移动视角流畅，帧时间稳定在 16 ms 以内。
2. **简易场景编辑器（中）**：glTF 模型 + 方向光/点光 + 阴影贴图，可增删物体并保存场景 JSON。验收标准：PBR 或 Phong 光照结果正确、阴影无明显锯齿与 acne；场景 100 个物体时 draw call 不超过 200；RenderDoc 抓帧可见完整的 shadow pass 与 main pass。
3. **迷你渲染器（难）**：支持延迟渲染与 HDR 后处理（bloom + tonemapping），带帧时间 HUD 与 1% low 统计。验收标准：1080p 下 60 FPS 稳定、GC 式卡顿为零（全程无每帧分配）；切换 pass 时无状态泄漏；与参考截图逐像素差异在可接受范围。
