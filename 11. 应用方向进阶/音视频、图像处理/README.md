> 所属章节：[11. 应用方向进阶](../README.md)｜[返回知识库总目录](../../README.md)

# 音视频、图像处理

## 一、定位与解决的问题

音视频与图像处理的对象是「带时间轴的多媒体数据」：图像是二维像素阵列，视频是连续帧加时间戳，音频是按采样率排列的 PCM 样本。C++ 在这个方向的核心工作是**在正确的像素格式/采样格式之间变换数据，并在实时预算内完成**——解码、色彩转换、缩放、滤镜、编码、渲染，每一步都是大规模数据并行，而一帧 1080p 的预算只有约 16 ms（60 fps），4K 只有 8 ms。

C++ 成为这一领域主力，是因为编解码标准的参考实现与基础设施（FFmpeg、OpenCV、GStreamer、x264/AV1 实现）都是 C/C++ 编写：既要榨干算力，又要与 GPU/NPU/专用硬件编解码器对接，还要复用庞大的 C 生态。工程上极少从零写编码器，而是**组合库 + 严格管理格式与时间戳**，正确性往往比算法更依赖细节。

前置知识包括：指针算术与内存布局（stride 是一切的起点）、多线程与有界队列（实时流水线）、缓存与内存带宽。还需要了解少量行业概念——YUV、色度抽样、GOP、PTS/DTS——否则出现花屏、偏色、音画不同步时无从定位。这个方向的门槛不在语言，而在**格式与规范的细节**。

## 二、核心概念

| 概念 | 说明 | 关键要点 |
| --- | --- | --- |
| 采样率 | 每秒对音频采样的次数（44.1 kHz / 48 kHz） | 音频时间轴的基本单位；重采样改变它 |
| 位深 | 每个采样用多少 bit 表示（16/24/32 bit） | 决定动态范围与量化噪声；`float` PCM 常为 32 bit |
| 帧率 | 每秒显示帧数（24/25/30/60 fps） | 决定每帧处理预算：1000/fps 毫秒 |
| 编码格式 | H.264/H.265/AV1/AAC/Opus 等压缩算法 | 与容器格式是两回事；软编参考实现常用 x264/libvpx |
| 容器格式 | MP4/MKV/TS 等封装，含多条轨道与索引 | 容器只负责存放与同步，不决定画质 |
| 像素格式 | 内存中分量排列：RGB888/BGR24/YUV420P/NV12 | 格式错配直接导致花屏或偏色，必须显式确认 |
| 色彩空间 | RGB、YUV、BT.601/BT.709、sRGB，范围分有限/全 | 转换矩阵与取值范围必须成对匹配 |
| 色度抽样 4:2:0 | 每 2×2 像素共享一组 U/V | 色度数据减为 1/4，总数据量为 RGB 的一半 |
| stride / 行跨距 | 一行像素占的字节数，常大于 width × 像素字节 | 越界与错位的头号来源，逐行用 linesize 定位 |
| PTS / DTS | 显示时间戳 / 解码时间戳，单位是时间基 | 有 B 帧时 DTS ≤ PTS；显示按 PTS，喂解码器按 DTS |
| 时间基（time_base） | 时间戳的计量单位（如 1/90000 秒） | 每条流可能不同，跨流比较必须先换算 |
| GOP 与关键帧 | 一组图像，首帧 I 帧可独立解码 | 随机定位只能落在关键帧，seek 精度受 GOP 长度限制 |
| AVFrame / AVPacket | FFmpeg 的解码帧 / 压缩数据包，均引用计数 | 用完 `av_frame_unref` / `av_packet_unref`，不能 `delete` |
| 实时流水线 | 解封装、解码、转换、编码分线程，用有界队列连接 | 队列满则阻塞，形成背压；队列长度决定端到端延迟与内存上限 |

## 三、语法速查

```cpp
// 1. FFmpeg 解码三件套：libavformat（解封装）+ libavcodec（编解码）+ libavutil
AVFormatContext* fmt = nullptr;
avformat_open_input(&fmt, path, nullptr, nullptr);       // 打开容器并探测流信息
AVCodecContext* dec = avcodec_alloc_context3(codec);    // codec = avcodec_find_decoder(id)
avcodec_parameters_to_context(dec, stream->codecpar);   // 用流参数初始化解码器
avcodec_send_packet(dec, pkt);                          // 送入压缩包
avcodec_receive_frame(dec, frame);                      // 取帧；EAGAIN 表示继续送

// 2. 时间戳换算：整数运算，避免浮点与溢出
int64_t ms = av_rescale_q(frame->pts, stream->time_base, AVRational{1, 1000});

// 3. 像素格式转换与缩放（libswscale）
SwsContext* sws = sws_getContext(
    w, h, AV_PIX_FMT_YUV420P,          // 源：宽、高、格式
    w, h, AV_PIX_FMT_BGR24,            // 目标：宽、高、格式
    SWS_BILINEAR, nullptr, nullptr, nullptr);
sws_scale(sws, frame->data, frame->linesize, 0, frame->height,
          out->data, out->linesize);   // 必须传 linesize（stride），不是宽度
sws_freeContext(sws);

// 4. OpenCV：cv::Mat 是引用计数的浅拷贝
cv::Mat bgr = cv::imread("in.jpg", cv::IMREAD_COLOR);   // 默认 BGR 三通道 uint8
cv::Mat gray, resized;
cv::cvtColor(bgr, gray, cv::COLOR_BGR2GRAY);
cv::resize(gray, resized, cv::Size(320, 180), 0, 0, cv::INTER_AREA);
```

```bash
#看媒体信息：编码、分辨率、帧率、像素格式、时间基
ffprobe -v error -show_streams -show_format in.mp4
ffprobe -select_streams v:0 -show_entries frame=pts_time,pkt_dts_time -of csv in.mp4

#转码、抽帧、导出裸数据（便于逐字节验证）
ffmpeg -i in.mp4 -vf scale=1280:720 -c:v libx264 -crf 23 out.mp4
ffmpeg -i in.mp4 -vf fps=1 frame_%04d.png                 # 每秒抽一帧
ffmpeg -i in.mp4 -pix_fmt yuv420p -f rawvideo out.yuv     # 裸 YUV420P，宽高需另记
ffmpeg -i in.mp4 -f null -                                # 只解码不写文件，测解码耗时
```

## 四、代码示例

### 示例 1：FFmpeg 解码首帧（链接 libavformat/libavcodec/libavutil）

```cpp
// 编译：g++ -O2 decode_first.cpp -lavformat -lavcodec -lavutil
#include <libavformat/avformat.h>
#include <libavcodec/avcodec.h>
#include <cstdio>

int main(int argc, char** argv) {
    if (argc < 2) return 1;
    AVFormatContext* fmt = nullptr;
    if (avformat_open_input(&fmt, argv[1], nullptr, nullptr) < 0) return 1;
    if (avformat_find_stream_info(fmt, nullptr) < 0) return 1;
    int vi = av_find_best_stream(fmt, AVMEDIA_TYPE_VIDEO, -1, -1, nullptr, 0);
    if (vi < 0) return 1;
    const AVCodec* codec = avcodec_find_decoder(fmt->streams[vi]->codecpar->codec_id);
    AVCodecContext* dec = avcodec_alloc_context3(codec);
    avcodec_parameters_to_context(dec, fmt->streams[vi]->codecpar);
    if (avcodec_open2(dec, codec, nullptr) < 0) return 1;

    AVPacket* pkt = av_packet_alloc();
    AVFrame* frame = av_frame_alloc();
    while (av_read_frame(fmt, pkt) >= 0) {                 // 一次读一个数据包
        if (pkt->stream_index == vi) {
            avcodec_send_packet(dec, pkt);
            if (avcodec_receive_frame(dec, frame) == 0) {  // 出帧成功
                std::printf("%dx%d fmt=%d pts=%lld\n", frame->width, frame->height,
                            frame->format, static_cast<long long>(frame->pts));
                av_packet_unref(pkt);
                break;                                     // 只取首帧
            }
        }
        av_packet_unref(pkt);
    }
    av_frame_free(&frame);
    av_packet_free(&pkt);
    avcodec_free_context(&dec);
    avformat_close_input(&fmt);
}
```

**要点**：现代 FFmpeg 用 `send_packet`/`receive_frame` 的推拉模型，一个包可能产出 0 帧（B 帧重排）或多帧，必须循环 receive 到 `EAGAIN`；流结束时要 `send_packet(dec, nullptr)` 冲刷解码器，否则末尾缓存帧会丢。`frame->pts` 的单位是 `stream->time_base`，不是秒也不是毫秒。所有带 `_alloc`/`_open` 的对象都要成对释放，工程中应立刻用 RAII 包起来。

### 示例 2：OpenCV 图像处理管线

```cpp
#include <opencv2/imgcodecs.hpp>
#include <opencv2/imgproc.hpp>
#include <iostream>

int main() {
    cv::Mat bgr = cv::imread("in.jpg", cv::IMREAD_COLOR);   // 默认 BGR，不是 RGB
    if (bgr.empty()) return 1;
    cv::Mat gray, small, yuv;
    cv::cvtColor(bgr, gray, cv::COLOR_BGR2GRAY);            // 只转一次，避免来回转换
    cv::cvtColor(bgr, yuv, cv::COLOR_BGR2YUV_I420);         // 平面 YUV，常用于编码输入
    cv::resize(gray, small, cv::Size(640, 360), 0, 0, cv::INTER_AREA);
    cv::GaussianBlur(small, small, cv::Size(5, 5), 1.5);
    cv::imwrite("out.png", small);
    std::cout << bgr.cols << "x" << bgr.rows << " step=" << bgr.step << '\n';
}
```

**要点**：OpenCV 通道顺序是 BGR，与多数 GPU 纹理和编码器的 RGB 约定相反，颜色异常先查这一点。`cv::Mat` 赋值是浅拷贝（共享像素内存、引用计数），`small = gray; small.setTo(0);` 会改到 `gray`，需要独立副本时用 `.clone()`；ROI 也是共享内存的视图。缩小图像用 `INTER_AREA`，放大用 `INTER_LINEAR/CUBIC`。逐帧处理时复用 `cv::Mat` 缓冲，避免每帧重新分配。

### 示例 3：BGR → NV12 的手写转换（注意 stride）

```cpp
// 示意，非完整可编译：输入为紧密排列的 BGR24，输出 Y 平面 + 交错 UV 平面
void bgrToNv12(const unsigned char* bgr, int w, int h,
               unsigned char* yPlane, int yStride,
               unsigned char* uvPlane, int uvStride) {
    auto clamp8 = [](int v) { return v < 0 ? 0 : (v > 255 ? 255 : v); };
    for (int r = 0; r < h; ++r) {
        for (int c = 0; c < w; ++c) {
            const unsigned char* p = bgr + (static_cast<std::size_t>(r) * w + c) * 3;
            int B = p[0], G = p[1], R = p[2];
            int Y = ((66 * R + 129 * G + 25 * B + 128) >> 8) + 16;   // BT.601 有限范围
            yPlane[r * yStride + c] = static_cast<unsigned char>(clamp8(Y));
            if ((r & 1) == 0 && (c & 1) == 0) {                      // 2×2 共用一个色度
                int U = ((-38 * R - 74 * G + 112 * B + 128) >> 8) + 128;
                int V = ((112 * R - 94 * G - 18 * B + 128) >> 8) + 128;
                int off = (r / 2) * uvStride + (c & ~1);
                uvPlane[off]     = static_cast<unsigned char>(clamp8(U));  // NV12：U 在前
                uvPlane[off + 1] = static_cast<unsigned char>(clamp8(V));
            }
        }
    }
}
```

**要点**：NV12 是「Y 平面 + 交错 UV 平面」，NV21 则是 V 在前，写错顺序就是蓝脸红脸；`uvPlane` 的高度只有 `h/2`，偏移必须用 `r/2` 且不得越界。行内地址必须按 `stride` 算而不是 `width`，解码器输出的 `linesize[0]` 常大于宽度。系数 66/129/25 对应 BT.601 有限范围（Y 落在 16~235），换 BT.709 或全范围（0~255）必须换矩阵。负数右移在 C++20 前属实现定义，跨平台严格时应改用除法或库函数。这个双层循环实践上应交给 `sws_scale` 或 libyuv（SIMD 版快一个数量级）。

### 示例 4：实时流水线与时间戳同步（示意，非完整可编译）

```cpp
// 示意：解码 → 转换 → 处理 → 编码四段线程，用有界队列（容量 N）串联
BoundedQueue<FramePtr> qDecode(4), qProcess(4), qEncode(4);  // 容量 = 延迟与内存上限
// 队列实现：push 在满时阻塞、pop 在空时等待（mutex + condition_variable），
// 关闭时要 notify_all 唤醒所有等待者，否则 join 会永久卡住
// 编码慢 → 队列满 → 上游阻塞减速，这就是背压，内存不会无限上涨

// 以音频为主时钟（毫秒），视频帧按 PTS 对齐；时间基不同先换算
int64_t videoMs = av_rescale_q(frame->pts, videoTb, AVRational{1, 1000});
constexpr int64_t kTolerance = 40;
if (videoMs < audioMs - kTolerance) dropFrame();              // 落后：丢帧追进度
else if (videoMs > audioMs + kTolerance) waitUntil(videoMs);  // 超前：等待或重复帧
```

**要点**：队列长度直接决定端到端延迟与内存上限，也提供背压——编码慢时解码线程被阻塞，内存不会暴涨。帧数据用 `std::shared_ptr`/`AVFrame` 引用计数传递，避免 4K 帧（BGR24 约 24 MB）深拷贝，否则仅拷贝就会吃满内存带宽。音视频同步一般选音频为主时钟，按 PTS 差值丢帧或等待，阈值 40 ms 左右；不要用浮点累计时间，会漂移。实时性看 P99 延迟与丢帧率，而不是平均值。

## 五、常见陷阱与最佳实践

| 陷阱 | 原因 | 正确做法 |
| --- | --- | --- |
| 把 RGB 当 BGR（或相反） | OpenCV 默认 BGR，编码器与 GPU 纹理多按 RGB | 在转换点统一约定，颜色异常先查通道顺序 |
| 按 width 而不是 stride 遍历 | 解码器为对齐在行尾填充，`linesize ≥ width×bpp` | 逐行用 `linesize[0]`/`step` 定位，不要假设紧密排列 |
| YUV 矩阵或范围不匹配 | BT.601 与 BT.709、limited(16~235) 与 full(0~255) | 声明并传递色彩空间信息，软转用 sws_scale/libyuv |
| 像素格式设错（NV12/NV21/I420） | U/V 顺序或平面排布不同，肉眼表现为偏色 | 用 `av_get_pix_fmt_name` 打印确认，转完用 ffplay 验证 |
| 忘记 `av_frame_unref` | AVFrame 引用计数、缓冲池复用，泄漏后内存暴涨 | 用 `av_frame_ref/clone` 保留副本，用完立即 unref |
| 用浮点换算时间戳 | time_base 不同，浮点误差累积，大 PTS 丢精度 | `av_rescale_q`/`av_rescale_q_rnd`，全程 `int64_t` |
| 假设 DTS == PTS | B 帧导致解码顺序与显示顺序不同 | PTS 用于显示、DTS 用于送解码器；封装时按 DTS 排序 |
| 大帧按值拷贝 | 4K BGR 一帧约 24 MB，拷贝直接吃满内存带宽 | 传引用/`shared_ptr`，复用缓冲池，尽量零拷贝 |
| 裁剪/缩放尺寸未校验 | 宽高来自不可信码流，导致越界读写 | 转换前校验 `w,h` 上限、奇偶与 stride 一致性 |

## 六、与其他主题的关系

- **前置**：[内存管理与资源管理](../../3.%20内存管理与资源管理/README.md)——AVFrame/AVPacket 与 `cv::Mat` 都是引用计数资源，RAII 决定有无泄漏。
- **前置**：[并发与多线程](../../8.%20并发与多线程/README.md)——解封装/解码/处理/编码的流水线依赖有界队列与条件变量。
- **前置**：[性能优化与底层知识](../../10.%20性能优化与底层知识/README.md)——逐像素处理是带宽密集型，缓存与访存决定帧率。
- **同章**：[高性能计算](../高性能计算/README.md)——SIMD 与 GPU 数据并行是滤镜、缩放、编解码内核的加速手段。
- **同章**：[图形与游戏开发](../图形与游戏开发/README.md)——渲染与视频共享像素格式、色彩空间与纹理概念。
- **同章**：[嵌入式与实时系统](../嵌入式与实时系统/README.md)——硬编硬解、DMA 与实时帧率约束决定方案选型。
- **延伸**：[标准库与 STL](../../4.%20标准库与%20STL/README.md)——容器与算法选择直接影响帧数据流转的开销。

## 七、自测与面试追问

1. 44.1 kHz、16 bit、立体声的 PCM 音频每秒占多少字节？一分钟约多少 MB？
2. YUV420P、NV12、NV21 的内存布局分别是什么？如何快速判断手里的一段数据属于哪种？
3. 什么是 stride？为什么解码器输出的 `linesize` 可能大于宽度乘以每像素字节数？
4. PTS 与 DTS 为什么可能不相等？播放器如何用它们实现音视频同步？
5. 一帧 1080p 的 BGR24 图像占多少内存？4K 呢？为什么实时处理不能随意拷贝帧？
6. 为什么用 `av_rescale_q` 而不是 `pts * 1000 / den`？有哪些溢出与舍入风险？
7. 要让一条 4K60 的「解码 → 滤镜 → 编码」流水线保持实时，你会从哪些层面优化？
8. 视频花屏或颜色错乱通常由哪些原因引起？如何从容器、解码、像素格式、渲染逐层定位？

## 八、入门路线与练手项目

### 学习路径

1. **先懂格式**：用 ffprobe 看流信息，用 ffmpeg 导出裸 YUV/PCM，再手写代码读入并显示或播放，建立「格式—内存布局」直觉。
2. **图像库**：用 OpenCV 走通读图、色彩转换、缩放、滤波、保存，理解 `Mat` 的浅拷贝、ROI 与 stride。
3. **编解码 API**：跟着 FFmpeg `doc/examples` 走通 `demux → decode → convert → encode → mux` 全链路。
4. **流水线**：把四段拆成线程，用有界队列串联，用 PTS 做同步，测量端到端延迟与丢帧率。
5. **硬件加速与性能分析**：用 VAAPI/NVDEC 或 QSV 替换软解，再用 perf/vtune 判断瓶颈在格式转换、缩放还是编码。

### 必读 / 必会

- FFmpeg 官方 `doc/examples`（`decode_video.c`、`demuxing_decoding.c`）——最贴近工程的入门材料。
- FFmpeg 文档中 `AVFrame`、`AVPacket`、`SwsContext`、`av_rescale_q` 章节——格式与时间戳的权威说明。
- ITU-R BT.601 / BT.709 与 H.264 规范的色彩、扫描、GOP 概念——读懂 YUV 与花屏问题的基础。
- OpenCV `imgproc`/`imgcodecs` 文档与 `Mat` 内存模型——图像处理最常用的接口。
- 数字音视频基础：采样定理、PCM、码率控制（CBR/VBR）、音视频同步策略。

### 练手项目

1. **批量缩略图工具（易）**：为目录下所有图片生成统一尺寸缩略图，并正确处理 EXIF 方向。验收标准：1000 张 1080p 图片总耗时 < 30 s；横竖照片均无变形；内存占用与单张图同量级（不一次性载入全部）；失败图片有日志且不中断整批。
2. **YUV 检查与转换工具（中）**：读取裸 yuv420p 文件，统计每帧亮度均值，并与 NV12 互转。验收标准：与 `ffmpeg -f rawvideo` 的结果逐字节一致（或说明允许的舍入差异）；stride 非对齐（如高 1088）时不越界；ASan/valgrind 无越界与泄漏报告。
3. **命令行播放器骨架（难）**：FFmpeg 解封装解码 + SDL2 渲染视频（音频可后加），以音频为主时钟做音画同步。验收标准：1080p 文件连续播放 30 分钟音画偏差 < 40 ms；seek 后时间戳与画面正确；RSS 长时间稳定不增长；丢帧/重复帧有统计输出；Ctrl-C 能立即优雅退出。
