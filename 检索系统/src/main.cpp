#include "DocumentStore.h"
#include "SearchEngine.h"
#include "TextUtil.h"
#include "Ui.h"

#include <commctrl.h>
#include <richedit.h>
#include <shellapi.h>
#include <windows.h>

#include <filesystem>
#include <fstream>
#include <string>
#include <vector>

#pragma comment(lib, "comctl32.lib")
#pragma comment(lib, "shell32.lib")

namespace {

std::filesystem::path GetExeDir() {
    wchar_t buffer[4096] = {};
    const DWORD length = ::GetModuleFileNameW(nullptr, buffer, ARRAYSIZE(buffer));
    const size_t used = (length > 0 && length < ARRAYSIZE(buffer)) ? length : 0;
    return std::filesystem::path(std::wstring(buffer, used)).parent_path();
}

// 无界面自检：建立索引、执行若干检索并输出报告。返回 0 表示通过。
int RunSelfTest(const std::filesystem::path& outputFile, const std::wstring& rootOverride) {
    const std::filesystem::path root = kb::FindCorpusRoot(GetExeDir(), rootOverride);
    const kb::IndexResult index = kb::BuildIndex(root);

    std::wstring report;
    report += L"corpus root: " + root.wstring() + L"\n";
    report += L"doc count: " + std::to_wstring(index.docs.size()) + L"\n";
    report += L"chapter count: " + std::to_wstring(index.chapters.size()) + L"\n";
    int sourceDocs = 0;
    for (const kb::Document& doc : index.docs) {
        if (doc.isSource) {
            ++sourceDocs;
        }
    }
    report += L"source docs: " + std::to_wstring(sourceDocs) + L"\n";
    report += L"index time(ms): " + std::to_wstring(index.scanMs) + L"\n\n";

    struct SearchCase {
        const wchar_t* query;
        const wchar_t* chapter;
        bool titleOnly;
    };
    const SearchCase cases[] = {
        {L"", L"", false},
        {L"智能指针", L"", false},
        {L"移动语义", L"", false},
        {L"lambda 捕获", L"", false},
        {L"vector 扩容", L"", false},
        {L"epoll", L"", false},
        {L"CMake", L"9. 编译、调试与工程实践", false},
        {L"智能指针", L"", true},
        {L"example", L"", false},
    };

    int failures = 0;
    bool generalQueryMatched = false;

    for (const SearchCase& item : cases) {
        kb::SearchOptions options;
        options.query = item.query;
        options.chapter = item.chapter;
        options.titleOnly = item.titleOnly;

        const kb::SearchResult result = kb::Search(index.docs, options);
        report += L"query=[" + std::wstring(item.query) + L"] chapter=[" +
                  std::wstring(item.chapter) + L"] titleOnly=" +
                  (item.titleOnly ? L"1" : L"0") + L" hits=" +
                  std::to_wstring(result.totalMatched) + L" elapsed=" +
                  std::to_wstring(result.elapsedMs) + L"ms\n";

        int shown = 0;
        for (const kb::SearchHit& hit : result.hits) {
            if (shown++ >= 3) {
                break;
            }
            const kb::Document& doc = index.docs[hit.docIndex];
            report += L"   - [" + doc.chapter + L"] " + doc.title + L" (score=" +
                      std::to_wstring(hit.score) + L")\n";
        }

        if (options.chapter.empty() && !options.titleOnly && options.query == L"智能指针" &&
            result.totalMatched > 0) {
            generalQueryMatched = true;
        }
    }

    {
        kb::SearchOptions options;
        options.query = L"不存在的词zzz";
        const kb::SearchResult result = kb::Search(index.docs, options);
        report += L"query=[不存在的词zzz] hits=" + std::to_wstring(result.totalMatched) + L"\n";
        if (result.totalMatched != 0) {
            ++failures;
        }
    }
    {
        kb::SearchOptions options;
        options.query = L"example";
        const kb::SearchResult result = kb::Search(index.docs, options);
        report += L"query=[example] hits=" + std::to_wstring(result.totalMatched) + L"\n";
        if (result.totalMatched == 0) {
            ++failures;
        }
    }
    if (!generalQueryMatched) {
        ++failures;
    }
    if (index.docs.size() < 50) {
        ++failures;
    }
    if (sourceDocs < 10) {
        ++failures;
    }

    std::error_code ec;
    if (!outputFile.parent_path().empty()) {
        std::filesystem::create_directories(outputFile.parent_path(), ec);
    }
    std::ofstream out(outputFile, std::ios::binary);
    const std::string utf8 = kb::WideToUtf8(report);
    out.write(utf8.data(), static_cast<std::streamsize>(utf8.size()));
    out.close();

    return failures == 0 ? 0 : 2;
}

} // namespace

int APIENTRY wWinMain(HINSTANCE hInstance, HINSTANCE, LPWSTR, int) {
    INITCOMMONCONTROLSEX icc{};
    icc.dwSize = sizeof(icc);
    icc.dwICC = ICC_WIN95_CLASSES | ICC_STANDARD_CLASSES;
    ::InitCommonControlsEx(&icc);
    ::LoadLibraryW(L"Msftedit.dll");

    // 每个显示器独立 DPI 感知（Per-Monitor V2）
    using SetDpiContextFn = BOOL(WINAPI*)(HANDLE);
    if (HMODULE user32 = ::GetModuleHandleW(L"user32.dll")) {
        auto setDpiContext =
            reinterpret_cast<SetDpiContextFn>(::GetProcAddress(user32, "SetProcessDpiAwarenessContext"));
        if (setDpiContext) {
            setDpiContext(reinterpret_cast<HANDLE>(-4)); // DPI_AWARENESS_CONTEXT_PER_MONITOR_AWARE_V2
        }
    }

    std::wstring rootOverride;
    std::wstring initialQuery;
    std::filesystem::path selfTestOutput;
    bool selfTest = false;

    int argumentCount = 0;
    LPWSTR* arguments = ::CommandLineToArgvW(::GetCommandLineW(), &argumentCount);
    if (arguments) {
        for (int i = 1; i + 1 < argumentCount; ++i) {
            const std::wstring arg = arguments[i];
            if (arg == L"--root") {
                rootOverride = arguments[i + 1];
                ++i;
            } else if (arg == L"--query") {
                initialQuery = arguments[i + 1];
                ++i;
            } else if (arg == L"--selftest") {
                selfTest = true;
                selfTestOutput = arguments[i + 1];
                ++i;
            }
        }
        ::LocalFree(arguments);
    }

    if (selfTest) {
        if (selfTestOutput.empty()) {
            return 3;
        }
        return RunSelfTest(selfTestOutput, rootOverride);
    }

    return kb::RunGui(hInstance, rootOverride, initialQuery);
}
