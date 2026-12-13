#include "TextUtil.h"

#include <windows.h>

#include <algorithm>
#include <cwctype>
#include <unordered_set>

namespace kb {

std::wstring Utf8ToWide(const std::string& s) {
    if (s.empty()) {
        return L"";
    }
    const int len = ::MultiByteToWideChar(CP_UTF8, 0, s.data(), static_cast<int>(s.size()), nullptr, 0);
    if (len <= 0) {
        return L"";
    }
    std::wstring w(static_cast<size_t>(len), L'\0');
    ::MultiByteToWideChar(CP_UTF8, 0, s.data(), static_cast<int>(s.size()), w.data(), len);
    return w;
}

std::string WideToUtf8(const std::wstring& w) {
    if (w.empty()) {
        return {};
    }
    const int len = ::WideCharToMultiByte(CP_UTF8, 0, w.data(), static_cast<int>(w.size()),
                                          nullptr, 0, nullptr, nullptr);
    if (len <= 0) {
        return {};
    }
    std::string s(static_cast<size_t>(len), '\0');
    ::WideCharToMultiByte(CP_UTF8, 0, w.data(), static_cast<int>(w.size()),
                          s.data(), len, nullptr, nullptr);
    return s;
}

std::wstring ToLower(std::wstring s) {
    for (wchar_t& c : s) {
        const wchar_t lower = static_cast<wchar_t>(::towlower(static_cast<wint_t>(c)));
        if (lower != c) {
            c = lower;
        }
    }
    return s;
}

bool IsSpaceChar(wchar_t c) {
    return c == L' ' || c == L'\t' || c == L'\r' || c == L'\n' || c == 0x3000;
}

std::wstring Trim(const std::wstring& s) {
    size_t begin = 0;
    size_t end = s.size();
    while (begin < end && IsSpaceChar(s[begin])) {
        ++begin;
    }
    while (end > begin && IsSpaceChar(s[end - 1])) {
        --end;
    }
    return s.substr(begin, end - begin);
}

std::vector<std::wstring> SplitTerms(const std::wstring& query) {
    std::vector<std::wstring> raw;
    std::wstring current;
    for (wchar_t c : query) {
        if (IsSpaceChar(c)) {
            if (!current.empty()) {
                raw.push_back(std::move(current));
                current.clear();
            }
        } else {
            current += c;
        }
    }
    if (!current.empty()) {
        raw.push_back(std::move(current));
    }

    std::vector<std::wstring> terms;
    std::unordered_set<std::wstring> seen;
    for (const std::wstring& item : raw) {
        std::wstring lower = ToLower(item);
        if (seen.insert(lower).second) {
            terms.push_back(std::move(lower));
        }
    }
    return terms;
}

size_t CountOccurrences(const std::wstring& haystack, const std::wstring& needle) {
    if (needle.empty() || haystack.empty() || needle.size() > haystack.size()) {
        return 0;
    }
    size_t count = 0;
    size_t pos = 0;
    while ((pos = haystack.find(needle, pos)) != std::wstring::npos) {
        ++count;
        pos += needle.size();
    }
    return count;
}

std::wstring CollapseWhitespace(const std::wstring& s) {
    std::wstring out;
    out.reserve(s.size());
    bool previousSpace = false;
    for (wchar_t c : s) {
        if (IsSpaceChar(c)) {
            if (!out.empty() && !previousSpace) {
                out += L' ';
                previousSpace = true;
            }
        } else {
            out += c;
            previousSpace = false;
        }
    }
    while (!out.empty() && out.back() == L' ') {
        out.pop_back();
    }
    return out;
}

std::wstring FirstMeaningfulLine(const std::wstring& text, size_t maxLen) {
    size_t pos = 0;
    while (pos < text.size()) {
        size_t newline = text.find(L'\n', pos);
        const size_t end = (newline == std::wstring::npos) ? text.size() : newline;
        std::wstring line = Trim(text.substr(pos, end - pos));
        if (!line.empty() && line[0] != L'#' && line[0] != L'>') {
            if (line.size() > maxLen) {
                line = line.substr(0, maxLen) + L"…";
            }
            return line;
        }
        if (newline == std::wstring::npos) {
            break;
        }
        pos = newline + 1;
    }
    return L"";
}

namespace {

bool IsTableSeparator(const std::wstring& trimmed) {
    bool hasDash = false;
    for (wchar_t c : trimmed) {
        if (c == L'-') {
            hasDash = true;
        } else if (c != L'|' && c != L':' && !IsSpaceChar(c)) {
            return false;
        }
    }
    return hasDash;
}

std::wstring StripInlineMarkup(const std::wstring& text) {
    std::wstring out;
    out.reserve(text.size());
    for (size_t i = 0; i < text.size();) {
        if (text[i] == L'*' && i + 1 < text.size() && text[i + 1] == L'*') {
            i += 2;
            continue;
        }
        if (text[i] == L'`') {
            ++i;
            continue;
        }
        if (text[i] == L'!' && i + 1 < text.size() && text[i + 1] == L'[') {
            ++i;
            continue;
        }
        if (text[i] == L'[') {
            const size_t closeBracket = text.find(L']', i + 1);
            if (closeBracket != std::wstring::npos && closeBracket + 1 < text.size() &&
                text[closeBracket + 1] == L'(') {
                const size_t closeParen = text.find(L')', closeBracket + 2);
                if (closeParen != std::wstring::npos) {
                    out += StripInlineMarkup(
                        text.substr(i + 1, closeBracket - i - 1));
                    i = closeParen + 1;
                    continue;
                }
            }
        }
        out += text[i];
        ++i;
    }
    return out;
}

} // namespace

std::wstring MarkdownToPlainText(const std::wstring& markdown) {
    std::wstring result;
    result.reserve(markdown.size());
    bool inFence = false;
    size_t pos = 0;
    while (pos <= markdown.size()) {
        const size_t newline = markdown.find(L'\n', pos);
        const size_t end = (newline == std::wstring::npos) ? markdown.size() : newline;
        const std::wstring line = markdown.substr(pos, end - pos);
        std::wstring text = Trim(line);

        if (text.rfind(L"```", 0) == 0) {
            inFence = !inFence;
        } else if (inFence) {
            result += line;
            result += L'\n';
        } else if (text.empty()) {
            result += L'\n';
        } else {
            while (!text.empty() && text[0] == L'>') {
                text = Trim(text.substr(1));
            }
            if (!text.empty() && text[0] == L'#') {
                size_t hashes = 0;
                while (hashes < text.size() && text[hashes] == L'#') {
                    ++hashes;
                }
                if (hashes < text.size() && text[hashes] == L' ') {
                    text = Trim(text.substr(hashes + 1));
                }
            }
            if (text.find(L'|') != std::wstring::npos && IsTableSeparator(text)) {
                // 跳过 Markdown 表格的分隔行
            } else if (!text.empty() &&
                       (text.front() == L'|' || text.back() == L'|')) {
                std::wstring cells;
                for (wchar_t c : text) {
                    cells += (c == L'|') ? L' ' : c;
                }
                result += CollapseWhitespace(StripInlineMarkup(cells));
                result += L'\n';
            } else {
                result += CollapseWhitespace(StripInlineMarkup(text));
                result += L'\n';
            }
        }

        if (newline == std::wstring::npos) {
            break;
        }
        pos = newline + 1;
    }
    while (result.size() >= 2 && result[result.size() - 1] == L'\n' &&
           result[result.size() - 2] == L'\n') {
        result.pop_back();
    }
    return result;
}

std::wstring MakeSnippet(const std::wstring& lowerText,
                         const std::wstring& text,
                         const std::vector<std::wstring>& terms,
                         size_t radius,
                         size_t& firstPosOut) {
    firstPosOut = std::wstring::npos;
    if (terms.empty() || lowerText.empty() || text.empty()) {
        return L"";
    }

    size_t bestPos = std::wstring::npos;
    size_t bestLen = 0;
    for (const std::wstring& term : terms) {
        const size_t pos = lowerText.find(term);
        if (pos != std::wstring::npos && (bestPos == std::wstring::npos || pos < bestPos)) {
            bestPos = pos;
            bestLen = term.size();
        }
    }
    if (bestPos == std::wstring::npos) {
        return L"";
    }
    firstPosOut = bestPos;

    const size_t start = (bestPos > radius) ? (bestPos - radius) : 0;
    const size_t end = std::min(text.size(), bestPos + bestLen + radius);
    std::wstring fragment = CollapseWhitespace(text.substr(start, end - start));
    if (start > 0) {
        fragment = L"…" + fragment;
    }
    if (end < text.size()) {
        fragment += L"…";
    }
    return fragment;
}

} // namespace kb
