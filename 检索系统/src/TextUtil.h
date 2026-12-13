#pragma once

#include <string>
#include <vector>

namespace kb {

// UTF-8 <-> UTF-16 转换（Win32 全是 UTF-16，语料是 UTF-8）
std::wstring Utf8ToWide(const std::string& s);
std::string WideToUtf8(const std::wstring& w);

// ASCII / 拉丁字符小写转换；中文不受影响
std::wstring ToLower(std::wstring s);

// 空白判断（含全角空格 U+3000）
bool IsSpaceChar(wchar_t c);

std::wstring Trim(const std::wstring& s);

// 按空白拆分关键词，全部转小写并去重
std::vector<std::wstring> SplitTerms(const std::wstring& query);

// 统计 needle 在 haystack 中出现的次数（不重叠）
size_t CountOccurrences(const std::wstring& haystack, const std::wstring& needle);

// 把换行/制表符折叠为单个空格
std::wstring CollapseWhitespace(const std::wstring& s);

// 取正文第一行有意义内容（跳过标题行和引用行）
std::wstring FirstMeaningfulLine(const std::wstring& text, size_t maxLen);

// 把 Markdown 粗略转换为适合阅读的纯文本（去掉标题符号、加粗/代码标记、
// 链接目标、表格分隔线等，保留正文与代码内容）
std::wstring MarkdownToPlainText(const std::wstring& markdown);

// 生成命中片段：围绕最早出现的命中词截取上下文
// 返回折叠空白后的片段；firstPosOut 输出首个命中在 lower 中的位置
std::wstring MakeSnippet(const std::wstring& lowerText,
                         const std::wstring& text,
                         const std::vector<std::wstring>& terms,
                         size_t radius,
                         size_t& firstPosOut);

} // namespace kb
