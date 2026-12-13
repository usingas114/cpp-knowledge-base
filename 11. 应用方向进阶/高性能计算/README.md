> 所属章节：[11. 应用方向进阶](../README.md)｜[返回知识库总目录](../../README.md)

# 高性能计算

## 一、定位与解决的问题

高性能计算（High Performance Computing，HPC）要回答的是「在给定硬件上把数值计算跑到接近理论上限」：同一段矩阵乘，朴素三重循环、分块、多线程、SIMD、GPU 实现之间可能差几十倍。它的核心矛盾不是「算力不够」，而是**计算单元与内存带宽的匹配**：现代 CPU 做一次双精度浮点乘加的能力远强于内存送数据的速度，因此大部分内核是带宽受限（memory-bound）而不是算力受限。

C++ 在 HPC 中的角色是**零开销抽象与生态胶水**。BLAS/LAPACK 的标准接口是 C，MPI、CUDA、HIP、OpenCL 的官方绑定都是 C 接口，而 Eigen 用模板与表达式模板在「像数学公式一样写」的同时消灭临时矩阵。数值软件的底层几乎只有 C++、C 与 Fortran 三种语言，其中 C++ 承担了绝大部分框架与库。

前置知识包括：数据布局与缓存层次（第 10 章）、多线程与原子操作（第 8 章）、编译优化选项与链接（第 9 章）、IEEE 754 浮点表示。不理解 cache line、NUMA 与伪共享，就无法解释为什么只改遍历顺序就能快数倍，也接不住面试官关于「为什么不用多线程加速」的追问。

## 二、核心概念

| 概念 | 说明 | 关键要点 |
| --- | --- | --- |
| 共享内存并行 | 多个线程共享同一地址空间，靠 OpenMP/pthread 启动 | 数据共享是默认行为，同步与伪共享是主要成本 |
| 分布式内存并行 | 每个进程有独立地址空间，靠 MPI 显式通信 | 跨节点只能传消息；rank 标识进程，`MPI_COMM_WORLD` 是全局通信域 |
| SIMD | 单指令多数据，一条指令处理一组标量 | AVX2 一次 8 个 float，AVX-512 一次 16 个 |
| 自动向量化 | 编译器自动生成 SIMD 指令 | `-O3 -march=native`；别名、分支、非连续访问会阻碍 |
| 算术强度 | 浮点运算次数 ÷ 访存字节数（FLOP/byte） | 低算术强度 = 带宽受限，堆算力无用 |
| roofline 模型 | 性能上界 = min(峰值算力, 带宽 × 算术强度) | 两线上交点称为拐点（ridge point），据此判断瓶颈类型 |
| 分块 / 平铺 | 把大矩阵切成能放进缓存的块 | 块大小由 L1/L2/L3 容量决定，复用数据减少访存 |
| BLAS / LAPACK | 基础线性代数子程序 / 线性方程求解标准接口 | GEMM 是性能之王；LAPACK 建立在 BLAS 之上 |
| Eigen | header-only 的 C++ 模板线性代数库 | 表达式模板延迟求值，默认列主序（与 BLAS 一致） |
| GPU 计算 | CUDA/HIP/OpenCL 用海量轻线程做数据并行 | 主机/设备内存分离；合并访存（coalesced）决定带宽 |
| 通信开销 | MPI 单次消息的延迟（微秒级）远高于本地访存 | 放大消息、通信与计算重叠、减少同步点 |
| 浮点非结合性 | 浮点加法/乘法不满足结合律 | 并行归约顺序不同，结果无法逐位复现 |
| 可移植性 | 指令集、核数、NUMA 拓扑因机器而异 | 用 `__AVX2__` 等宏做多版本分派，保留标量路径 |

## 三、语法速查

```cpp
// 1. OpenMP：并行化 for + 归约；编译需 -fopenmp
#include <omp.h>
#pragma omp parallel for reduction(+:sum) schedule(static)
for (int i = 0; i < n; ++i) sum += a[i] * b[i];
// 线程数：OMP_NUM_THREADS 环境变量，或子句 num_threads(N)
int t = omp_get_max_threads();

// 2. SIMD 提示：让编译器向量化此循环（语义不变）
#pragma omp simd reduction(+:sum)
for (int i = 0; i < n; ++i) sum += a[i] * b[i];

// 3. AVX2 intrinsics（需 -mavx2 -mfma）
#include <immintrin.h>
__m256 va = _mm256_loadu_ps(a + i);   // 未对齐用 loadu；32 字节对齐可用 load_ps
__m256 vb = _mm256_loadu_ps(b + i);
acc = _mm256_fmadd_ps(va, vb, acc);   // 融合乘加：acc += va * vb
alignas(32) float lane[8];
_mm256_store_ps(lane, acc);           // 存回栈上再做水平求和

// 4. BLAS：列主序，C = alpha*op(A)*op(B) + beta*C，前导维是行数
#include <cblas.h>
cblas_dgemm(CblasColMajor, CblasNoTrans, CblasNoTrans,
            m, n, k, 1.0, A, m, B, k, 0.0, C, m);

// 5. Eigen：表达式模板，不产生中间矩阵
#include <Eigen/Dense>
Eigen::MatrixXf C = A * B;            // A(m,k) * B(k,n)
C.noalias() = A * B;                  // 显式声明无别名，省运行时别名检查
```

```bash
#编译：优化、目标指令集、并行与加速器
g++ -O3 -march=native -fopenmp dot.cpp -o dot     # 自动向量化 + OpenMP
g++ -O3 -march=native -fopt-info-vec-optimized dot.cpp  # GCC：报告哪些循环被向量化
mpicxx -O2 pi.cpp -o pi && mpirun -np 4 ./pi       # MPI：启动 4 个进程
nvcc -O3 -arch=sm_80 saxpy.cu -o saxpy             # CUDA：编译到 Ampere 架构

#性能观察：先判断瓶颈类型，再找热点
lscpu | grep -E 'Model name|Socket|Core|Thread|Flags'   # 核数、NUMA、指令集
numactl --hardware                                        # NUMA 节点与内存距离
perf stat -e cycles,instructions,cache-misses ./dot       # IPC 与缓存缺失
perf record -g ./dot && perf report                       # 采样 + 调用栈找热点
```

## 四、代码示例

### 示例 1：OpenMP 并行归约

```cpp
#include <omp.h>
#include <cstdio>
#include <vector>

int main() {
    const int n = 10'000'000;
    std::vector<double> a(n, 1.0), b(n, 0.5);

    double sum = 0.0;
#pragma omp parallel for reduction(+:sum) schedule(static)
    for (int i = 0; i < n; ++i) sum += a[i] * b[i];

    std::printf("threads=%d sum=%.1f\n", omp_get_max_threads(), sum);  // 5.0e6
}
```

**要点**：`reduction` 让每个线程先在私有副本上累加，循环结束后按运行时决定的顺序合并；因此结果与串行版本可能差最后几位，并行程序不能假设浮点结果可逐位复现。`schedule(static)` 适合每轮开销均匀的循环，负载不均时改用 `dynamic`；线程数由 `OMP_NUM_THREADS` 或 `num_threads` 子句控制，超过物理核数通常无收益。

### 示例 2：AVX2 手写点积

```cpp
#include <immintrin.h>
#include <cstddef>

float dotAvx2(const float* a, const float* b, std::size_t n) {
    __m256 acc = _mm256_setzero_ps();
    std::size_t i = 0;
    for (; i + 8 <= n; i += 8) {                  // 每次吃 8 个 float
        __m256 va = _mm256_loadu_ps(a + i);
        __m256 vb = _mm256_loadu_ps(b + i);
        acc = _mm256_fmadd_ps(va, vb, acc);       // 8 路乘加，一条指令
    }
    alignas(32) float lane[8];
    _mm256_store_ps(lane, acc);
    float s = 0.0f;
    for (int k = 0; k < 8; ++k) s += lane[k];     // 水平求和
    for (; i < n; ++i) s += a[i] * b[i];          // 尾部不足 8 个，标量收尾
    return s;
}
```

**要点**：指针不保证 32 字节对齐，所以用 `loadu`；`fmadd` 需要 `-mfma`，否则拆成 `_mm256_add_ps(_mm256_mul_ps(...))`。主循环之后必须处理尾部，否则漏算。这类代码要放进 `#ifdef __AVX2__` 并保留标量回退版本，否则换机器编译即失败或触发非法指令。多数情况下先尝试 `-O3 -march=native` 让编译器自动向量化，手写 intrinsics 只在编译器证明不了无别名（加 `__restrict` 也不行）时才值得。

### 示例 3：MPI 归约（需 MPI 环境，示意）

```cpp
// 示意：编译 mpicxx -O2 mpi_sum.cpp -o mpi_sum；运行 mpirun -np 4 ./mpi_sum
#include <mpi.h>
#include <cstdio>

int main(int argc, char** argv) {
    MPI_Init(&argc, &argv);                        // 必须最先调用
    int rank = 0, size = 1;
    MPI_Comm_rank(MPI_COMM_WORLD, &rank);          // 我是第几个进程
    MPI_Comm_size(MPI_COMM_WORLD, &size);          // 一共几个进程
    double part = 0.0;
    for (int i = rank; i < 1000; i += size) part += 1.0 / (i + 1);  // 交错分片
    double total = 0.0;
    MPI_Allreduce(&part, &total, 1, MPI_DOUBLE, MPI_SUM, MPI_COMM_WORLD);
    if (rank == 0) std::printf("sum=%.15f size=%d\n", total, size);
    MPI_Finalize();                                // 必须最后调用
}
```

**要点**：MPI 是 SPMD 模型——同一份程序启动 `size` 个进程，靠 `rank` 区分角色；每个进程地址空间独立，共享数据只能靠 `Send/Recv` 或集合通信传递，这也是「MPI 程序里读不到别人变量」的原因。`Allreduce` 内部用树形/环形算法，通信开销随进程数增长；应放大每次消息的数据量、用 `Isend/Irecv` + `Waitall` 让通信与计算重叠。成对的阻塞收发顺序写反会直接死锁。

### 示例 4：CUDA 核函数骨架（示意，非完整可编译）

```cpp
// 示意，非完整可编译：需 nvcc -arch=sm_80 编译，dX/dY/dOut 已在设备上分配
__global__ void saxpy(float a, const float* x, const float* y, float* out, int n) {
    int i = blockIdx.x * blockDim.x + threadIdx.x;   // 全局线程编号
    if (i < n) out[i] = a * x[i] + y[i];             // 越界保护
}

void run(float a, const float* dX, const float* dY, float* dOut, int n) {
    const int threads = 256;
    const int blocks = (n + threads - 1) / threads;
    saxpy<<<blocks, threads>>>(a, dX, dY, dOut, n);  // 主机端启动，默认异步
    cudaDeviceSynchronize();                         // 要取结果时才同步
}
```

**要点**：主机内存与设备内存分离，跨 PCIe/NVLink 的拷贝常是主要开销，做法是固定内存（pinned memory）加异步流（stream）重叠拷贝与计算。相邻线程访问相邻元素叫合并访存（coalesced），跨步或随机访问会让一个 warp 的有效带宽降到几十分之一；warp 是 32 个线程，分支发散会串行化。HIP 的核函数语法与 CUDA 几乎一致，OpenCL 则是运行时编译的内核字符串 + `clEnqueueNDRangeKernel`。工程上稠密线性代数优先调 cuBLAS/cuDNN，而不是从零写核函数。

### 示例 5：Eigen 表达式模板

```cpp
#include <Eigen/Dense>
#include <cstdio>

int main() {
    const int m = 512, k = 256, n = 1024;
    Eigen::MatrixXf A = Eigen::MatrixXf::Random(m, k);
    Eigen::MatrixXf B = Eigen::MatrixXf::Random(k, n);

    Eigen::MatrixXf C = A * B;                // 一次遍历算完，无中间矩阵
    C.noalias() = A * B;                      // 显式声明无别名，省运行时检查
    Eigen::VectorXf v = C.colwise().sum();    // 归约直接作用在表达式上
    std::printf("%d %f\n", static_cast<int>(v.size()), v(0));
}
```

**要点**：Eigen 是 header-only 模板库，编译需 `-O3 -DNDEBUG`（`NDEBUG` 关闭 Eigen 的运行时断言，否则性能可能差一个数量级）；默认列主序，内存布局与 BLAS 一致，因此可以和 `cblas_*` 混用。`A = A * A` 这类源与目标重叠的写法必须用 `.eval()` 或拆成临时变量，否则结果错误。追求绝对峰值时改用 OpenBLAS/MKL 的 GEMM，Eigen 的价值在于易读性与零开销的组合能力。

## 五、常见陷阱与最佳实践

| 陷阱 | 原因 | 正确做法 |
| --- | --- | --- |
| 不加分析就堆线程 | 带宽受限时多线程互相争抢带宽，甚至更慢 | 先用 roofline 判断计算密集还是带宽受限，再决定优化方向 |
| 假设并行结果与串行逐位相同 | 浮点加法不满足结合律，归约顺序随线程数变化 | 用相对误差比较；需要可复现时固定归约树或使用补偿求和 |
| 全局打开 `-ffast-math` | 放弃 IEEE 语义（NaN、-0.0、重排结合顺序） | 只在验证过数值行为的模块局部启用 |
| 伪共享（false sharing） | 多线程写同一 cache line 的不同变量，缓存行反复失效 | 每线程独立累加缓冲，必要时 `alignas(64)` 填充 |
| MPI 阻塞收发顺序不匹配 | 双方都等对方先发，形成死锁 | 成对设计 `Send/Recv`，或统一用非阻塞 + `Waitall` |
| GPU 跨步/随机访存 | 未合并访存，一个 warp 的 32 次请求变成 32 个事务 | 让相邻线程处理相邻元素，用共享内存分块复用 |
| 忽略 NUMA 首次触碰 | 内存页分配在最先写入它的 NUMA 节点 | 线程按节点绑定，初始化也并行，或 `numactl --localalloc` |
| 用 `float` 做大规模累加 | 舍入误差随累加次数增长，甚至发生大数吃小数 | 归约用 `double`，或 Kahan/Neumaier 补偿求和 |

## 六、与其他主题的关系

- **前置**：[性能优化与底层知识](../../10.%20性能优化与底层知识/README.md)——缓存、分支预测、性能计数器是判断瓶颈的工具。
- **前置**：[并发与多线程](../../8.%20并发与多线程/README.md)——OpenMP 的底层就是线程，伪共享与调度策略直接复用。
- **前置**：[内存管理与资源管理](../../3.%20内存管理与资源管理/README.md)——对齐分配与对象生命周期影响大数组、SIMD 的访存效率。
- **同章**：[图形与游戏开发](../图形与游戏开发/README.md)——GPU 图形管线与通用计算共享同一套编程模型与访存规则。
- **同章**：[音视频、图像处理](../音视频、图像处理/README.md)——图像/视频处理是典型的带宽敏感、逐像素数据并行负载。
- **同章**：[分布式与后端服务](../分布式与后端服务/README.md)——集群调度、通信开销与负载均衡是 MPI 与服务端共同的问题。
- **延伸**：[模板与泛型编程](../../5.%20模板与泛型编程/README.md)——表达式模板与类型分派是高性能库的核心设计手法。

## 七、自测与面试追问

1. 共享内存并行与分布式内存并行的根本区别是什么？为什么 MPI 程序里不能直接读别的进程的变量？
2. OpenMP 的 `reduction` 子句如何实现？为什么并行求和的结果可能与串行不一致，如何保证可复现？
3. 编译器自动向量化失败常见原因有哪些？GCC 的 `-fopt-info-vec` 与 Clang 的 `-Rpass=loop-vectorize` 分别能告诉你什么？
4. roofline 模型的两个上界分别是什么？一个算术强度只有 0.5 FLOP/byte 的内核应该优化什么？
5. 为什么矩阵乘要分块？块大小与 L1/L2/L3 容量、寄存器数量是什么关系？
6. GPU 上什么叫合并访存？为什么随机访问会浪费一个 warp 的有效带宽？
7. 伪共享是什么？如何用内存布局（填充、每线程缓冲）消除它？
8. 一台双路 NUMA 服务器跑 OpenMP 程序比单路还慢，可能有哪些原因？如何排查？

## 八、入门路线与练手项目

### 学习路径

1. **建立基线**：先写标量版本，用 `perf stat` 记录时间、cycles、cache-misses 与 IPC，之后每次优化都必须有对比数据。
2. **缓存与分块**：手写三重循环矩阵乘，按缓存容量分块，画出 GFLOPS 随块大小变化的曲线，理解「为什么分块有效」。
3. **多线程与 SIMD**：用 OpenMP 改造分块 GEMM，再对最内层微内核用 intrinsics，观察性能如何逼近 roofline。
4. **用成熟库**：用 Eigen/BLAS 实现同一功能，对比自研实现的差距，理解「先会用轮子，再谈造轮子」。
5. **分布式与 GPU**：把计算拆到多个 MPI 进程，再把最热的核函数搬到 CUDA/HIP，重点分析通信与拷贝开销。

### 必读 / 必会

- 《计算机体系结构：量化研究方法》或 CSAPP 第 5、6 章——流水线、缓存与局部性是所有优化的理论基础。
- BLAS/LAPACK 接口文档与 OpenBLAS/MKL 调优说明——GEMM 是性能优化的教科书案例。
- OpenMP 5.x 规范与 `omp` 运行时环境变量——写并行程序的最小必备知识。
- MPI 标准与《Using MPI》——集群编程入门，重点读集合通信与死锁章节。
- CUDA Programming Guide 与 roofline 模型原始论文——GPU 编程模型与性能建模方法。

### 练手项目

1. **分块 GEMM（易）**：实现单线程 `double` 矩阵乘，支持任意 M/N/K。验收标准：与 `cblas_dgemm` 的相对误差 < 1e-10；1024³ 规模达到本机 OpenBLAS 性能的 30% 以上；块大小可配置并能画出性能曲线。
2. **OpenMP + SIMD 逐元素算子（中）**：实现点积与 Softmax，支持标量/OpenMP/SIMD 三种版本。验收标准：三种版本结果相对误差 < 1e-9；8 线程对点积加速比 ≥ 5，若达不到需用 `perf stat` 说明是带宽受限；关键循环经 `-fopt-info-vec` 确认已向量化。
3. **MPI 分布式矩阵乘（难）**：A 按行分块到各进程，B 广播，乘完后 `Allgather` 汇总。验收标准：4 进程结果与单进程一致；能给出 `Bcast` 数据量与通信时间占比；进程数翻倍时提供强扩展（strong scaling）曲线并解释效率下降原因。
