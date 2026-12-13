#pragma once

#include <filesystem>
#include <string>
#include <vector>

namespace kb {

// 一篇知识库文档（README.md，或章节目录下配套的 example.cpp 源码）
struct Document {
    std::filesystem::path path;   // 绝对路径
    std::wstring relPath;         // 相对语料根目录的路径，用于展示
    std::wstring chapter;         // 所属章节名，根目录索引用「知识库总览」
    std::wstring title;           // 文档 H1 标题
    bool isSource = false;        // true 表示 C++ 示例源码（example.cpp）
    std::wstring text;            // 正文（已规范为 LF）
    std::wstring lowerText;       // 小写正文，用于检索
    std::wstring lowerTitle;      // 小写标题
    std::vector<std::wstring> headings;      // 所有 Markdown 标题
    std::vector<std::wstring> lowerHeadings; // 小写标题
};

struct IndexResult {
    std::filesystem::path root;
    std::vector<Document> docs;
    std::vector<std::wstring> chapters; // 按章节编号排序
    double scanMs = 0.0;
};

// 从指定目录向上查找知识库根目录（同时含 README.md 与 >=2 个「数字. 名称」章节目录）
std::filesystem::path FindCorpusRoot(const std::filesystem::path& startDir,
                                     const std::wstring& overrideRoot);

// 是否为「1. 基础语法与程序设计」这种章节目录名
bool IsChapterDirName(const std::wstring& name);

// 扫描知识库：根 README.md + 各章节目录下的全部 README.md + 每章配套 example.cpp
IndexResult BuildIndex(const std::filesystem::path& root);

} // namespace kb
