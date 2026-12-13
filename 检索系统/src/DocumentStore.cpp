#include "DocumentStore.h"
#include "TextUtil.h"

#include <algorithm>
#include <chrono>
#include <cwctype>
#include <fstream>
#include <iterator>
#include <system_error>

namespace kb {
namespace {

std::wstring ReadTextFileUtf8(const std::filesystem::path& path) {
    std::ifstream file(path, std::ios::binary);
    if (!file) {
        return L"";
    }
    std::string bytes((std::istreambuf_iterator<char>(file)), std::istreambuf_iterator<char>());
    if (bytes.size() >= 3 && static_cast<unsigned char>(bytes[0]) == 0xEF &&
        static_cast<unsigned char>(bytes[1]) == 0xBB &&
        static_cast<unsigned char>(bytes[2]) == 0xBF) {
        bytes.erase(0, 3);
    }
    std::wstring text = Utf8ToWide(bytes);

    // 统一换行符为 LF
    std::wstring normalized;
    normalized.reserve(text.size());
    for (size_t i = 0; i < text.size(); ++i) {
        if (text[i] == L'\r') {
            normalized += L'\n';
            if (i + 1 < text.size() && text[i + 1] == L'\n') {
                ++i;
            }
        } else {
            normalized += text[i];
        }
    }
    return normalized;
}

std::wstring ExtractTitle(const std::wstring& text) {
    size_t pos = 0;
    while (pos < text.size()) {
        const size_t newline = text.find(L'\n', pos);
        const size_t end = (newline == std::wstring::npos) ? text.size() : newline;
        std::wstring line = Trim(text.substr(pos, end - pos));
        if (line.size() >= 2 && line[0] == L'#' && line[1] == L' ') {
            return Trim(line.substr(2));
        }
        if (newline == std::wstring::npos) {
            break;
        }
        pos = newline + 1;
    }
    return L"";
}

// 提取所有 Markdown 标题（跳过代码围栏内的 # 注释）
void ExtractHeadings(const std::wstring& text, std::vector<std::wstring>& out) {
    size_t pos = 0;
    bool inFence = false;
    while (pos < text.size()) {
        const size_t newline = text.find(L'\n', pos);
        const size_t end = (newline == std::wstring::npos) ? text.size() : newline;
        const std::wstring line = Trim(text.substr(pos, end - pos));
        if (line.rfind(L"```", 0) == 0) {
            inFence = !inFence;
        } else if (!inFence && !line.empty() && line[0] == L'#') {
            size_t hashes = 0;
            while (hashes < line.size() && line[hashes] == L'#') {
                ++hashes;
            }
            if (hashes < line.size() && line[hashes] == L' ') {
                const std::wstring heading = Trim(line.substr(hashes + 1));
                if (!heading.empty()) {
                    out.push_back(heading);
                }
            }
        }
        if (newline == std::wstring::npos) {
            break;
        }
        pos = newline + 1;
    }
}

int ChapterNumber(const std::wstring& chapter) {
    int value = 0;
    for (wchar_t c : chapter) {
        if (c >= L'0' && c <= L'9') {
            value = value * 10 + (c - L'0');
        } else {
            break;
        }
    }
    return value;
}

} // namespace

bool IsChapterDirName(const std::wstring& name) {
    if (name.size() < 4 || !::iswdigit(static_cast<wint_t>(name[0]))) {
        return false;
    }
    size_t i = 1;
    while (i < name.size() && ::iswdigit(static_cast<wint_t>(name[i]))) {
        ++i;
    }
    return i + 1 < name.size() && name[i] == L'.' && name[i + 1] == L' ';
}

std::filesystem::path FindCorpusRoot(const std::filesystem::path& startDir,
                                     const std::wstring& overrideRoot) {
    if (!overrideRoot.empty()) {
        std::error_code ec;
        if (std::filesystem::exists(overrideRoot, ec)) {
            return std::filesystem::path(overrideRoot);
        }
    }

    std::filesystem::path dir = startDir;
    for (int depth = 0; depth < 10; ++depth) {
        std::error_code ec;
        if (std::filesystem::exists(dir / L"README.md", ec)) {
            int chapterCount = 0;
            for (const auto& entry : std::filesystem::directory_iterator(dir, ec)) {
                if (entry.is_directory(ec) && IsChapterDirName(entry.path().filename().wstring())) {
                    ++chapterCount;
                }
            }
            if (chapterCount >= 2) {
                return dir;
            }
        }
        if (!dir.has_parent_path()) {
            break;
        }
        std::filesystem::path parent = dir.parent_path();
        if (parent == dir) {
            break;
        }
        dir = parent;
    }
    return startDir;
}

IndexResult BuildIndex(const std::filesystem::path& root) {
    const auto start = std::chrono::steady_clock::now();
    IndexResult result;
    result.root = root;

    auto addDocument = [&result, &root](const std::filesystem::path& file,
                                        const std::wstring& chapter, bool isSource) {
        Document doc;
        doc.path = file;
        doc.relPath = file.lexically_relative(root).generic_wstring();
        doc.chapter = chapter;
        doc.isSource = isSource;
        doc.text = ReadTextFileUtf8(file);
        if (doc.text.empty()) {
            return;
        }
        if (isSource) {
            doc.title = L"example.cpp";
        } else {
            doc.title = ExtractTitle(doc.text);
            if (doc.title.empty()) {
                doc.title = file.parent_path().filename().wstring();
            }
            ExtractHeadings(doc.text, doc.headings);
        }
        doc.lowerText = ToLower(doc.text);
        doc.lowerTitle = ToLower(doc.title);
        doc.lowerHeadings.reserve(doc.headings.size());
        for (const std::wstring& heading : doc.headings) {
            doc.lowerHeadings.push_back(ToLower(heading));
        }
        result.docs.push_back(std::move(doc));
    };

    std::error_code ec;
    if (std::filesystem::exists(root / L"README.md", ec)) {
        addDocument(root / L"README.md", L"知识库总览", false);
    }

    std::vector<std::filesystem::directory_entry> chapterDirs;
    for (const auto& entry : std::filesystem::directory_iterator(root, ec)) {
        if (entry.is_directory(ec) && IsChapterDirName(entry.path().filename().wstring())) {
            chapterDirs.push_back(entry);
        }
    }
    std::sort(chapterDirs.begin(), chapterDirs.end(),
              [](const std::filesystem::directory_entry& a, const std::filesystem::directory_entry& b) {
                  return ChapterNumber(a.path().filename().wstring()) <
                         ChapterNumber(b.path().filename().wstring());
              });

    for (const auto& chapterEntry : chapterDirs) {
        const std::wstring chapter = chapterEntry.path().filename().wstring();
        std::vector<std::filesystem::path> files;
        for (std::filesystem::recursive_directory_iterator it(chapterEntry.path(), ec), end; it != end;
             it.increment(ec)) {
            if (it->is_regular_file(ec) && it->path().filename() == L"README.md") {
                files.push_back(it->path());
            }
        }
        std::sort(files.begin(), files.end());
        for (const auto& file : files) {
            addDocument(file, chapter, false);
        }
        // 每章配套示例源码（example.cpp）也纳入索引
        const std::filesystem::path exampleFile = chapterEntry.path() / L"example.cpp";
        std::error_code exampleEc;
        if (std::filesystem::exists(exampleFile, exampleEc)) {
            addDocument(exampleFile, chapter, true);
        }
    }

    for (const Document& doc : result.docs) {
        if (doc.chapter != L"知识库总览" && doc.chapter != L"全部章节") {
            const auto it = std::find(result.chapters.begin(), result.chapters.end(), doc.chapter);
            if (it == result.chapters.end()) {
                result.chapters.push_back(doc.chapter);
            }
        }
    }
    std::sort(result.chapters.begin(), result.chapters.end(),
              [](const std::wstring& a, const std::wstring& b) {
                  const int na = ChapterNumber(a);
                  const int nb = ChapterNumber(b);
                  if (na != nb) {
                      return na < nb;
                  }
                  return a < b;
              });

    result.scanMs = std::chrono::duration<double, std::milli>(
                        std::chrono::steady_clock::now() - start).count();
    return result;
}

} // namespace kb
