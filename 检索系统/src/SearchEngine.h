#pragma once

#include "DocumentStore.h"

#include <string>
#include <vector>

namespace kb {

struct SearchOptions {
    std::wstring query;        // 空格分隔的多个关键词，空串表示列出全部
    std::wstring chapter;      // 空串表示全部章节
    bool titleOnly = false;    // 只匹配文档标题
    size_t maxResults = 500;   // 最多返回条数
};

struct SearchHit {
    size_t docIndex = 0;
    int score = 0;
    int titleHits = 0;
    int headingHits = 0;
    int bodyHits = 0;
    std::wstring snippet;
    size_t firstPos = std::wstring::npos;
};

struct SearchResult {
    std::vector<SearchHit> hits;
    int totalMatched = 0; // 截断前的命中文档数
    double elapsedMs = 0.0;
};

// 检索：多个关键词为 AND 关系；按「标题 > 标题层级 > 正文」加权排序
SearchResult Search(const std::vector<Document>& docs, const SearchOptions& options);

} // namespace kb
