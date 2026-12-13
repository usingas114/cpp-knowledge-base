#include "Ui.h"

#include "DocumentStore.h"
#include "SearchEngine.h"
#include "TextUtil.h"

#include <commctrl.h>
#include <richedit.h>
#include <shellapi.h>
#include <windows.h>
#include <windowsx.h>

#include <algorithm>
#include <chrono>
#include <cstdint>
#include <filesystem>
#include <string>
#include <vector>

#pragma comment(lib, "comctl32.lib")
#pragma comment(lib, "shell32.lib")
#pragma comment(linker, "\"/manifestdependency:type='win32' name='Microsoft.Windows.Common-Controls' version='6.0.0.0' processorArchitecture='*' publicKeyToken='6595b64144ccf1df' language='*'\"")

namespace kb {
namespace {

constexpr wchar_t kMainClass[] = L"CppKbSearchMainWindow";
constexpr wchar_t kPreviewClass[] = L"CppKbSearchPreviewWindow";
constexpr wchar_t kWindowTitle[] = L"知识库检索系统";
constexpr int kSearchDelayMs = 250;
constexpr UINT_PTR kSearchTimerId = 1;
constexpr size_t kMaxHighlights = 400;
constexpr size_t kPreviewTextLimit = 8 * 1024 * 1024;

enum ControlId : int {
    IDC_SEARCH_LABEL = 1000,
    IDC_SEARCH_EDIT,
    IDC_TITLE_ONLY_CHECK,
    IDC_FIND_BUTTON,
    IDC_TREE,
    IDC_LIST,
    IDC_STATUS,
};

enum MenuId : int {
    IDM_FILE_REINDEX = 40001,
    IDM_FILE_OPEN_SOURCE,
    IDM_FILE_EXIT,
    IDM_EDIT_FIND,
    IDM_EDIT_CLEAR,
    IDM_EDIT_COPY_PATH,
    IDM_VIEW_TITLE_ONLY,
    IDM_VIEW_RAW_MARKDOWN,
    IDM_VIEW_STATUS,
    IDM_HELP_ABOUT,
};

enum class NodeKind : int {
    Root = 0,
    Chapter = 1,
    Document = 2,
};

enum class Scope : int {
    Root,
    Chapter,
    Document,
};

struct AppState {
    HWND hwnd = nullptr;
    HWND hSearchLabel = nullptr;
    HWND hSearchEdit = nullptr;
    HWND hTitleOnlyCheck = nullptr;
    HWND hFindButton = nullptr;
    HWND hTree = nullptr;
    HWND hList = nullptr;
    HWND hStatus = nullptr;
    HMENU hMenu = nullptr;
    HACCEL hAccel = nullptr;
    HFONT hFont = nullptr;
    HIMAGELIST hTreeIcons = nullptr;

    // 预览窗口（独立顶层窗口，类似 regedit 双击值后弹出的编辑窗口）
    HWND hPreviewWnd = nullptr;
    HWND hPreviewLabel = nullptr;
    HWND hPreviewBody = nullptr;

    std::vector<Document> docs;
    std::vector<std::wstring> chapters;
    std::filesystem::path root;
    std::wstring rootOverride;
    std::wstring initialQuery;

    Scope scope = Scope::Root;
    std::wstring scopeChapter;
    size_t scopeDoc = static_cast<size_t>(-1);
    size_t previewDoc = static_cast<size_t>(-1);

    UINT dpi = 96;
    double indexMs = 0.0;
    double lastSearchMs = 0.0;
    double lastOpenMs = 0.0;
    bool filling = false;
    bool titleOnly = false;
    bool rawMarkdown = false;
    bool showStatusBar = true;
    bool draggingSplitter = false;

    RECT rcDivider{};
    int treeWidth = 0;
};

AppState g;

int Scale(int value) {
    return MulDiv(value, static_cast<int>(g.dpi), 96);
}

std::filesystem::path GetExeDir() {
    wchar_t buffer[4096] = {};
    const DWORD length = ::GetModuleFileNameW(nullptr, buffer, ARRAYSIZE(buffer));
    const size_t used = (length > 0 && length < ARRAYSIZE(buffer)) ? length : 0;
    return std::filesystem::path(std::wstring(buffer, used)).parent_path();
}

std::wstring GetText(HWND control) {
    const int length = ::GetWindowTextLengthW(control);
    if (length <= 0) {
        return L"";
    }
    std::wstring text(static_cast<size_t>(length) + 1, L'\0');
    ::GetWindowTextW(control, text.data(), length + 1);
    text.resize(static_cast<size_t>(length));
    return text;
}

HFONT CreateUiFont(int points) {
    LOGFONTW lf{};
    lf.lfHeight = -MulDiv(points, static_cast<int>(g.dpi), 72);
    lf.lfWeight = FW_NORMAL;
    lf.lfCharSet = DEFAULT_CHARSET;
    lf.lfQuality = CLEARTYPE_QUALITY;
    lf.lfPitchAndFamily = DEFAULT_PITCH | FF_DONTCARE;
    wcscpy_s(lf.lfFaceName, L"Microsoft YaHei UI");
    return ::CreateFontIndirectW(&lf);
}

BOOL CALLBACK SetChildFontProc(HWND child, LPARAM font) {
    ::SendMessageW(child, WM_SETFONT, static_cast<WPARAM>(font), TRUE);
    return TRUE;
}

void ApplyRichEditFont(HWND edit) {
    CHARFORMAT2W cf{};
    cf.cbSize = sizeof(cf);
    cf.dwMask = CFM_FACE | CFM_SIZE | CFM_COLOR | CFM_BACKCOLOR;
    wcscpy_s(cf.szFaceName, L"Microsoft YaHei UI");
    cf.yHeight = 10 * 20; // 10pt = 200 twips
    cf.crTextColor = ::GetSysColor(COLOR_WINDOWTEXT);
    cf.crBackColor = ::GetSysColor(COLOR_WINDOW);
    ::SendMessageW(edit, EM_SETCHARFORMAT, SCF_ALL, reinterpret_cast<LPARAM>(&cf));
    ::SendMessageW(edit, EM_SETSEL, 0, 0);
}

void ApplyCodeFont(HWND edit) {
    CHARFORMAT2W cf{};
    cf.cbSize = sizeof(cf);
    cf.dwMask = CFM_FACE | CFM_SIZE | CFM_COLOR | CFM_BACKCOLOR;
    wcscpy_s(cf.szFaceName, L"Consolas");
    cf.yHeight = 10 * 20; // 10pt = 200 twips
    cf.crTextColor = ::GetSysColor(COLOR_WINDOWTEXT);
    cf.crBackColor = ::GetSysColor(COLOR_WINDOW);
    ::SendMessageW(edit, EM_SETCHARFORMAT, SCF_ALL, reinterpret_cast<LPARAM>(&cf));
    ::SendMessageW(edit, EM_SETSEL, 0, 0);
}

std::wstring ToRichEditText(const std::wstring& lfText) {
    std::wstring out;
    out.reserve(lfText.size() + lfText.size() / 16);
    for (wchar_t c : lfText) {
        if (c == L'\n') {
            out += L"\r\n";
        } else {
            out += c;
        }
    }
    return out;
}

std::wstring PreviewWindowTitle(const Document& doc) {
    return doc.title + (doc.isSource ? L" - 示例源码" : L" - 文档预览");
}

void HighlightRichEdit(HWND edit, const std::vector<std::wstring>& terms);

// 填充预览窗口正文：Markdown 走阅读视图/源码，C++ 示例走等宽字体原样源码
void FillPreviewBody(const Document& doc) {
    if (!g.hPreviewBody) {
        return;
    }
    std::wstring previewText;
    if (doc.isSource) {
        previewText = doc.text;
    } else {
        previewText = g.rawMarkdown ? doc.text : MarkdownToPlainText(doc.text);
    }
    SetWindowTextW(g.hPreviewBody, ToRichEditText(previewText).c_str());
    if (doc.isSource) {
        ApplyCodeFont(g.hPreviewBody);
    } else {
        ApplyRichEditFont(g.hPreviewBody);
    }
    HighlightRichEdit(g.hPreviewBody, SplitTerms(ToLower(GetText(g.hSearchEdit))));
}

void HighlightRichEdit(HWND edit, const std::vector<std::wstring>& terms) {
    if (!edit || terms.empty()) {
        return;
    }
    size_t firstPosition = std::wstring::npos;
    size_t count = 0;
    for (const std::wstring& term : terms) {
        FINDTEXTEXW find{};
        find.chrg.cpMin = 0;
        find.chrg.cpMax = -1;
        find.lpstrText = const_cast<LPWSTR>(term.c_str());
        while (count < kMaxHighlights) {
            const LRESULT found = ::SendMessageW(edit, EM_FINDTEXTEXW, FR_DOWN,
                                                reinterpret_cast<LPARAM>(&find));
            if (found == -1) {
                break;
            }
            if (firstPosition == std::wstring::npos) {
                firstPosition = static_cast<size_t>(find.chrgText.cpMin);
            }
            ::SendMessageW(edit, EM_SETSEL, find.chrgText.cpMin, find.chrgText.cpMax);
            CHARFORMAT2W cf{};
            cf.cbSize = sizeof(cf);
            cf.dwMask = CFM_BACKCOLOR | CFM_COLOR;
            cf.crBackColor = RGB(255, 235, 140);
            cf.crTextColor = RGB(0, 0, 0);
            ::SendMessageW(edit, EM_SETCHARFORMAT, SCF_SELECTION,
                           reinterpret_cast<LPARAM>(&cf));
            find.chrg.cpMin = find.chrgText.cpMax;
            find.chrg.cpMax = -1;
            ++count;
        }
    }
    if (firstPosition != std::wstring::npos) {
        ::SendMessageW(edit, EM_SETSEL, static_cast<WPARAM>(firstPosition),
                       static_cast<LPARAM>(firstPosition));
        ::SendMessageW(edit, EM_SCROLLCARET, 0, 0);
    } else {
        ::SendMessageW(edit, EM_SETSEL, 0, 0);
        ::SendMessageW(edit, EM_SCROLLCARET, 0, 0);
    }
}

LPARAM MakeNodeParam(NodeKind kind, size_t index) {
    return (static_cast<LPARAM>(kind) << 24) | static_cast<LPARAM>(index & 0x00FFFFFF);
}

NodeKind NodeKindOf(LPARAM param) {
    return static_cast<NodeKind>((param >> 24) & 0xFF);
}

size_t NodeIndexOf(LPARAM param) {
    return static_cast<size_t>(param & 0x00FFFFFF);
}

size_t SelectedDocIndex() {
    if (!g.hList) {
        return static_cast<size_t>(-1);
    }
    const int item = ListView_GetNextItem(g.hList, -1, LVNI_SELECTED);
    if (item < 0) {
        return static_cast<size_t>(-1);
    }
    LVITEMW lvi{};
    lvi.mask = LVIF_PARAM;
    lvi.iItem = item;
    if (!ListView_GetItem(g.hList, &lvi)) {
        return static_cast<size_t>(-1);
    }
    const size_t index = static_cast<size_t>(lvi.lParam);
    return index < g.docs.size() ? index : static_cast<size_t>(-1);
}

void UpdateStatus() {
    if (!g.hStatus) {
        return;
    }
    wchar_t part0[256] = {};
    wchar_t part1[256] = {};
    swprintf_s(part0, L"文档 %zu 篇 · 章节 %zu 个", g.docs.size(), g.chapters.size());
    swprintf_s(part1, L"结果 %d 条 · 检索 %.1f ms", ListView_GetItemCount(g.hList),
               g.lastSearchMs);

    std::wstring part2;
    const size_t docIndex = SelectedDocIndex();
    if (docIndex != static_cast<size_t>(-1)) {
        part2 = g.docs[docIndex].relPath;
    } else if (g.scope == Scope::Chapter) {
        part2 = g.scopeChapter;
    } else {
        part2 = g.root.wstring();
    }

    ::SendMessageW(g.hStatus, SB_SETTEXTW, 0, reinterpret_cast<LPARAM>(part0));
    ::SendMessageW(g.hStatus, SB_SETTEXTW, 1, reinterpret_cast<LPARAM>(part1));
    ::SendMessageW(g.hStatus, SB_SETTEXTW, 2, reinterpret_cast<LPARAM>(part2.c_str()));
}

void UpdateMenuChecks() {
    if (!g.hMenu) {
        return;
    }
    CheckMenuItem(g.hMenu, IDM_VIEW_TITLE_ONLY,
                  MF_BYCOMMAND | (g.titleOnly ? MF_CHECKED : MF_UNCHECKED));
    CheckMenuItem(g.hMenu, IDM_VIEW_RAW_MARKDOWN,
                  MF_BYCOMMAND | (g.rawMarkdown ? MF_CHECKED : MF_UNCHECKED));
    CheckMenuItem(g.hMenu, IDM_VIEW_STATUS,
                  MF_BYCOMMAND | (g.showStatusBar ? MF_CHECKED : MF_UNCHECKED));
}

void FillList() {
    if (!g.hList) {
        return;
    }
    g.filling = true;
    ::SendMessageW(g.hList, WM_SETREDRAW, FALSE, 0);
    ListView_DeleteAllItems(g.hList);

    auto insertRow = [](const Document& doc, const std::wstring& snippet) {
        LVITEMW item{};
        item.mask = LVIF_TEXT | LVIF_PARAM;
        item.iItem = ListView_GetItemCount(g.hList);
        item.iSubItem = 0;
        item.pszText = const_cast<LPWSTR>(doc.title.c_str());
        item.lParam = static_cast<LPARAM>(&doc - g.docs.data());
        const int row = ListView_InsertItem(g.hList, &item);
        ListView_SetItemText(g.hList, row, 1, const_cast<LPWSTR>(doc.chapter.c_str()));
        ListView_SetItemText(g.hList, row, 2, const_cast<LPWSTR>(snippet.c_str()));
    };

    if (g.scope == Scope::Document) {
        if (g.scopeDoc < g.docs.size()) {
            insertRow(g.docs[g.scopeDoc], L"");
        }
        g.lastSearchMs = 0.0;
    } else {
        SearchOptions options;
        options.query = GetText(g.hSearchEdit);
        options.titleOnly = g.titleOnly;
        if (g.scope == Scope::Chapter) {
            options.chapter = g.scopeChapter;
        }
        const SearchResult result = Search(g.docs, options);
        g.lastSearchMs = result.elapsedMs;
        for (const SearchHit& hit : result.hits) {
            insertRow(g.docs[hit.docIndex], hit.snippet);
        }
    }

    ::SendMessageW(g.hList, WM_SETREDRAW, TRUE, 0);
    InvalidateRect(g.hList, nullptr, TRUE);
    g.filling = false;

    if (ListView_GetItemCount(g.hList) > 0) {
        ListView_SetItemState(g.hList, 0, LVIS_SELECTED | LVIS_FOCUSED,
                              LVIS_SELECTED | LVIS_FOCUSED);
        ListView_EnsureVisible(g.hList, 0, FALSE);
    }
    UpdateStatus();
}

void RefreshPreviewWindow() {
    if (!g.hPreviewWnd || !::IsWindowVisible(g.hPreviewWnd)) {
        return;
    }
    const size_t docIndex = SelectedDocIndex();
    if (docIndex == static_cast<size_t>(-1) || docIndex == g.previewDoc) {
        return;
    }
    // 预览窗口已打开时，跟随列表选择更新内容
    const Document& doc = g.docs[docIndex];
    g.previewDoc = docIndex;
    SetWindowTextW(g.hPreviewLabel, doc.relPath.c_str());
    FillPreviewBody(doc);
    SetWindowTextW(g.hPreviewWnd, PreviewWindowTitle(doc).c_str());
}

void DoSearch(bool selectFirst) {
    const auto start = std::chrono::steady_clock::now();
    FillList();
    if (selectFirst) {
        UpdateStatus();
    }
    g.lastOpenMs = std::chrono::duration<double, std::milli>(
                       std::chrono::steady_clock::now() - start).count();
    RefreshPreviewWindow();
}

void AddTreeItem(HTREEITEM parent, const std::wstring& text, LPARAM param, int image) {
    TVINSERTSTRUCTW insert{};
    insert.hParent = parent;
    insert.hInsertAfter = TVI_LAST;
    insert.item.mask = TVIF_TEXT | TVIF_PARAM | TVIF_IMAGE | TVIF_SELECTEDIMAGE;
    insert.item.pszText = const_cast<LPWSTR>(text.c_str());
    insert.item.lParam = param;
    insert.item.iImage = image;
    insert.item.iSelectedImage = image;
    TreeView_InsertItem(g.hTree, &insert);
}

void RebuildTree() {
    if (!g.hTree) {
        return;
    }
    g.filling = true;
    TreeView_DeleteAllItems(g.hTree);

    const std::wstring rootText = L"知识库 - " + g.root.wstring();
    AddTreeItem(TVI_ROOT, rootText, MakeNodeParam(NodeKind::Root, 0), 0);
    HTREEITEM rootItem = TreeView_GetRoot(g.hTree);

    for (size_t i = 0; i < g.docs.size(); ++i) {
        if (g.docs[i].chapter == L"知识库总览") {
            AddTreeItem(rootItem, g.docs[i].title, MakeNodeParam(NodeKind::Document, i), 1);
        }
    }

    for (size_t chapterIndex = 0; chapterIndex < g.chapters.size(); ++chapterIndex) {
        const std::wstring& chapter = g.chapters[chapterIndex];
        AddTreeItem(rootItem, chapter, MakeNodeParam(NodeKind::Chapter, chapterIndex), 0);
        HTREEITEM chapterItem = TreeView_GetChild(g.hTree, rootItem);
        while (chapterItem) {
            TVITEMW item{};
            item.mask = TVIF_PARAM | TVIF_HANDLE;
            item.hItem = chapterItem;
            if (TreeView_GetItem(g.hTree, &item)) {
                if (NodeKindOf(item.lParam) == NodeKind::Chapter &&
                    NodeIndexOf(item.lParam) == chapterIndex) {
                    break;
                }
            }
            chapterItem = TreeView_GetNextSibling(g.hTree, chapterItem);
        }
        if (!chapterItem) {
            continue;
        }
        // 先列本章 README 主题，再列配套示例源码
        for (size_t i = 0; i < g.docs.size(); ++i) {
            if (g.docs[i].chapter == chapter && !g.docs[i].isSource) {
                AddTreeItem(chapterItem, g.docs[i].title, MakeNodeParam(NodeKind::Document, i),
                            1);
            }
        }
        for (size_t i = 0; i < g.docs.size(); ++i) {
            if (g.docs[i].chapter == chapter && g.docs[i].isSource) {
                AddTreeItem(chapterItem, L"示例源码 example.cpp",
                            MakeNodeParam(NodeKind::Document, i), 2);
            }
        }
    }

    TreeView_Expand(g.hTree, rootItem, TVE_EXPAND);
    TreeView_SelectItem(g.hTree, rootItem);
    g.scope = Scope::Root;
    g.scopeChapter.clear();
    g.scopeDoc = static_cast<size_t>(-1);
    g.filling = false;
}

void Reindex() {
    if (g.hStatus) {
        ::SendMessageW(g.hStatus, SB_SETTEXTW, 0, reinterpret_cast<LPARAM>(L"正在建立索引…"));
    }
    const IndexResult index = BuildIndex(g.root);
    g.docs = std::move(index.docs);
    g.chapters = std::move(index.chapters);
    g.indexMs = index.scanMs;
    RebuildTree();
    DoSearch(true);
}

void OpenPreview(size_t docIndex) {
    if (docIndex >= g.docs.size()) {
        return;
    }
    const Document& doc = g.docs[docIndex];

    if (!g.hPreviewWnd) {
        RECT windowRect{0, 0, MulDiv(960, static_cast<int>(g.dpi), 96),
                        MulDiv(760, static_cast<int>(g.dpi), 96)};
        AdjustWindowRectEx(&windowRect, WS_OVERLAPPEDWINDOW, FALSE, 0);
        int width = windowRect.right - windowRect.left;
        int height = windowRect.bottom - windowRect.top;
        RECT workArea{};
        ::SystemParametersInfoW(SPI_GETWORKAREA, 0, &workArea, 0);
        const int workWidth = static_cast<int>(workArea.right - workArea.left);
        const int workHeight = static_cast<int>(workArea.bottom - workArea.top);
        width = std::min(width, std::max(Scale(600), workWidth - Scale(24)));
        height = std::min(height, std::max(Scale(400), workHeight - Scale(24)));
        const int x = workArea.left + (workWidth - width) / 2;
        const int y = workArea.top + (workHeight - height) / 2;
        g.hPreviewWnd = CreateWindowExW(
            WS_EX_APPWINDOW, kPreviewClass, PreviewWindowTitle(doc).c_str(),
            WS_OVERLAPPEDWINDOW | WS_CLIPCHILDREN, x, y, width, height, nullptr, nullptr,
            reinterpret_cast<HINSTANCE>(GetWindowLongPtrW(g.hwnd, GWLP_HINSTANCE)),
            nullptr);
        if (!g.hPreviewWnd) {
            return;
        }
    }

    g.previewDoc = docIndex;
    SetWindowTextW(g.hPreviewWnd, PreviewWindowTitle(doc).c_str());
    SetWindowTextW(g.hPreviewLabel, doc.relPath.c_str());
    FillPreviewBody(doc);

    ShowWindow(g.hPreviewWnd, SW_SHOWNORMAL);
    SetForegroundWindow(g.hPreviewWnd);
}

void OpenSelectedPreview() {
    const size_t docIndex = SelectedDocIndex();
    if (docIndex != static_cast<size_t>(-1)) {
        OpenPreview(docIndex);
    }
}

void OpenSelectedSource() {
    const size_t docIndex = SelectedDocIndex();
    if (docIndex == static_cast<size_t>(-1)) {
        return;
    }
    const Document& doc = g.docs[docIndex];
    ::ShellExecuteW(g.hwnd, L"open", doc.path.c_str(), nullptr,
                    doc.path.parent_path().c_str(), SW_SHOWNORMAL);
}

void CopySelectedPath() {
    const size_t docIndex = SelectedDocIndex();
    if (docIndex == static_cast<size_t>(-1)) {
        return;
    }
    const std::wstring path = g.docs[docIndex].path.wstring();
    if (!::OpenClipboard(g.hwnd)) {
        return;
    }
    ::EmptyClipboard();
    const size_t bytes = (path.size() + 1) * sizeof(wchar_t);
    if (HGLOBAL memory = ::GlobalAlloc(GMEM_MOVEABLE, bytes)) {
        if (void* target = ::GlobalLock(memory)) {
            memcpy(target, path.c_str(), bytes);
            ::GlobalUnlock(memory);
            ::SetClipboardData(CF_UNICODETEXT, memory);
        } else {
            ::GlobalFree(memory);
        }
    }
    ::CloseClipboard();
}

void ShowAbout() {
    const std::wstring message =
        L"知识库检索系统\n\n"
        L"· 左侧树：章节 / 主题目录，选择后右侧列表限定检索范围。\n"
        L"· 顶部查找框：输入关键词即时过滤（多个关键词空格分隔，AND 关系）。\n"
        L"· 右侧列表：检索结果或当前范围的文档列表。\n"
        L"· 双击、回车或「文件 → 打开所选文档」：内置阅读窗口（匹配词高亮）。\n"
        L"· 快捷键：Ctrl+F 查找，F5 重建索引，Esc 清除筛选。\n\n"
        L"语料目录：" + g.root.wstring();
    ::MessageBoxW(g.hwnd, message.c_str(), L"关于", MB_OK | MB_ICONINFORMATION);
}

void ClearFilter() {
    SetWindowTextW(g.hSearchEdit, L"");
    KillTimer(g.hwnd, kSearchTimerId);
    FillList();
}

void OnTreeSelectionChanged() {
    if (g.filling) {
        return;
    }
    HTREEITEM item = TreeView_GetSelection(g.hTree);
    if (!item) {
        return;
    }
    TVITEMW tvi{};
    tvi.mask = TVIF_PARAM | TVIF_HANDLE;
    tvi.hItem = item;
    if (!TreeView_GetItem(g.hTree, &tvi)) {
        return;
    }
    switch (NodeKindOf(tvi.lParam)) {
    case NodeKind::Root:
        g.scope = Scope::Root;
        g.scopeChapter.clear();
        g.scopeDoc = static_cast<size_t>(-1);
        break;
    case NodeKind::Chapter: {
        const size_t chapterIndex = NodeIndexOf(tvi.lParam);
        if (chapterIndex >= g.chapters.size()) {
            return;
        }
        g.scope = Scope::Chapter;
        g.scopeChapter = g.chapters[chapterIndex];
        g.scopeDoc = static_cast<size_t>(-1);
        break;
    }
    case NodeKind::Document:
        g.scope = Scope::Document;
        g.scopeChapter.clear();
        g.scopeDoc = NodeIndexOf(tvi.lParam);
        break;
    }
    DoSearch(false);
}

LRESULT CALLBACK PreviewWndProc(HWND hwnd, UINT message, WPARAM wParam, LPARAM lParam) {
    switch (message) {
    case WM_CREATE: {
        HINSTANCE instance = reinterpret_cast<HINSTANCE>(GetWindowLongPtrW(hwnd, GWLP_HINSTANCE));
        g.hPreviewLabel = CreateWindowExW(0, L"STATIC", L"", WS_CHILD | WS_VISIBLE | SS_LEFT,
                                          0, 0, 0, 0, hwnd, nullptr, instance, nullptr);
        g.hPreviewBody = CreateWindowExW(
            WS_EX_CLIENTEDGE, MSFTEDIT_CLASS, L"",
            WS_CHILD | WS_VISIBLE | ES_MULTILINE | ES_READONLY | WS_VSCROLL | ES_AUTOVSCROLL,
            0, 0, 0, 0, hwnd, nullptr, instance, nullptr);
        ::SendMessageW(g.hPreviewBody, EM_EXLIMITTEXT, 0,
                       static_cast<LPARAM>(kPreviewTextLimit));
        EnumChildWindows(hwnd, SetChildFontProc, reinterpret_cast<LPARAM>(g.hFont));
        ::SendMessageW(g.hPreviewBody, WM_SETFONT, reinterpret_cast<WPARAM>(g.hFont), TRUE);
        return 0;
    }
    case WM_SIZE: {
        if (!g.hPreviewLabel || !g.hPreviewBody) {
            return 0;
        }
        const int width = LOWORD(lParam);
        const int height = HIWORD(lParam);
        const int pad = Scale(8);
        MoveWindow(g.hPreviewLabel, pad, pad, width - pad * 2, Scale(22), TRUE);
        MoveWindow(g.hPreviewBody, pad, pad + Scale(24), width - pad * 2,
                   height - pad * 2 - Scale(24), TRUE);
        return 0;
    }
    case WM_KEYDOWN:
        if (wParam == VK_ESCAPE) {
            DestroyWindow(hwnd);
            return 0;
        }
        break;
    case WM_DESTROY:
        g.hPreviewWnd = nullptr;
        g.hPreviewLabel = nullptr;
        g.hPreviewBody = nullptr;
        g.previewDoc = static_cast<size_t>(-1);
        return 0;
    default:
        break;
    }
    return DefWindowProcW(hwnd, message, wParam, lParam);
}

void Layout() {
    if (!g.hwnd) {
        return;
    }
    RECT client{};
    GetClientRect(g.hwnd, &client);
    const int width = client.right;
    const int height = client.bottom;
    const int pad = Scale(10);
    const int gap = Scale(8);
    const int rowHeight = Scale(26);
    const int statusHeight = Scale(24);

    int y = pad;
    // 查找栏
    int x = pad;
    MoveWindow(g.hSearchLabel, x, y + Scale(4), Scale(56), rowHeight, TRUE);
    x += Scale(58);
    const int buttonWidth = Scale(70);
    const int checkWidth = Scale(112);
    const int editWidth = width - pad - x - buttonWidth - checkWidth - gap * 2;
    MoveWindow(g.hSearchEdit, x, y, std::max(Scale(160), editWidth), rowHeight, TRUE);
    x += std::max(Scale(160), editWidth) + gap;
    MoveWindow(g.hTitleOnlyCheck, x, y + Scale(3), checkWidth, rowHeight, TRUE);
    x += checkWidth + gap;
    MoveWindow(g.hFindButton, x, y, buttonWidth, rowHeight, TRUE);

    y += rowHeight + Scale(8);
    const int contentTop = y;
    const int contentHeight =
        height - contentTop - (g.showStatusBar ? statusHeight : 0) - pad;
    const int dividerWidth = Scale(6);
    const int treeWidth = g.treeWidth;
    const int listX = pad + treeWidth + dividerWidth;

    MoveWindow(g.hTree, pad, contentTop, treeWidth, contentHeight, TRUE);
    MoveWindow(g.hList, listX, contentTop, width - pad - listX, contentHeight, TRUE);

    g.rcDivider = RECT{pad + treeWidth, contentTop, pad + treeWidth + dividerWidth,
                       contentTop + contentHeight};
    InvalidateRect(g.hwnd, &g.rcDivider, TRUE);

    ::SendMessageW(g.hStatus, WM_SIZE, 0, 0);
    if (g.showStatusBar) {
        int parts[3] = {width / 4, width * 3 / 5, -1};
        ::SendMessageW(g.hStatus, SB_SETPARTS, 3, reinterpret_cast<LPARAM>(parts));
    }
    // 列表第三列自适应
    const int fixedWidth = Scale(260) + Scale(200);
    int lastWidth = (width - pad - listX) - fixedWidth - Scale(24);
    if (lastWidth < Scale(160)) {
        lastWidth = Scale(160);
    }
    ListView_SetColumnWidth(g.hList, 2, lastWidth);
    UpdateStatus();
}

HMENU CreateAppMenu() {
    HMENU menu = CreateMenu();

    HMENU fileMenu = CreatePopupMenu();
    AppendMenuW(fileMenu, MF_STRING, IDM_FILE_REINDEX, L"重新建立索引(&R)\tF5");
    AppendMenuW(fileMenu, MF_STRING, IDM_FILE_OPEN_SOURCE, L"打开所选原始文档(&O)\tEnter");
    AppendMenuW(fileMenu, MF_SEPARATOR, 0, nullptr);
    AppendMenuW(fileMenu, MF_STRING, IDM_FILE_EXIT, L"退出(&X)\tAlt+F4");
    AppendMenuW(menu, MF_POPUP, reinterpret_cast<UINT_PTR>(fileMenu), L"文件(&F)");

    HMENU editMenu = CreatePopupMenu();
    AppendMenuW(editMenu, MF_STRING, IDM_EDIT_FIND, L"查找(&F)\tCtrl+F");
    AppendMenuW(editMenu, MF_STRING, IDM_EDIT_CLEAR, L"清除筛选(&C)\tEsc");
    AppendMenuW(editMenu, MF_SEPARATOR, 0, nullptr);
    AppendMenuW(editMenu, MF_STRING, IDM_EDIT_COPY_PATH, L"复制所选文档路径(&P)\tCtrl+C");
    AppendMenuW(menu, MF_POPUP, reinterpret_cast<UINT_PTR>(editMenu), L"编辑(&E)");

    HMENU viewMenu = CreatePopupMenu();
    AppendMenuW(viewMenu, MF_STRING, IDM_VIEW_TITLE_ONLY, L"仅检索标题(&T)");
    AppendMenuW(viewMenu, MF_STRING, IDM_VIEW_RAW_MARKDOWN, L"显示 Markdown 源码(&R)");
    AppendMenuW(viewMenu, MF_STRING, IDM_VIEW_STATUS, L"状态栏(&S)");
    AppendMenuW(menu, MF_POPUP, reinterpret_cast<UINT_PTR>(viewMenu), L"查看(&V)");

    HMENU helpMenu = CreatePopupMenu();
    AppendMenuW(helpMenu, MF_STRING, IDM_HELP_ABOUT, L"关于检索系统(&A)");
    AppendMenuW(menu, MF_POPUP, reinterpret_cast<UINT_PTR>(helpMenu), L"帮助(&H)");
    return menu;
}

void CreateControls(HWND hwnd) {
    HINSTANCE instance = reinterpret_cast<HINSTANCE>(GetWindowLongPtrW(hwnd, GWLP_HINSTANCE));
    g.hFont = CreateUiFont(10);

    g.hSearchLabel = CreateWindowExW(0, L"STATIC", L"查找：", WS_CHILD | WS_VISIBLE | SS_LEFT,
                                     0, 0, 0, 0, hwnd,
                                     reinterpret_cast<HMENU>(IDC_SEARCH_LABEL), instance, nullptr);
    g.hSearchEdit = CreateWindowExW(WS_EX_CLIENTEDGE, L"EDIT", L"",
                                    WS_CHILD | WS_VISIBLE | WS_TABSTOP | ES_AUTOHSCROLL, 0, 0,
                                    0, 0, hwnd, reinterpret_cast<HMENU>(IDC_SEARCH_EDIT),
                                    instance, nullptr);
    g.hTitleOnlyCheck = CreateWindowExW(
        0, L"BUTTON", L"仅检索标题", WS_CHILD | WS_VISIBLE | WS_TABSTOP | BS_AUTOCHECKBOX, 0, 0,
        0, 0, hwnd, reinterpret_cast<HMENU>(IDC_TITLE_ONLY_CHECK), instance, nullptr);
    g.hFindButton = CreateWindowExW(
        0, L"BUTTON", L"检索", WS_CHILD | WS_VISIBLE | WS_TABSTOP | BS_PUSHBUTTON, 0, 0, 0, 0,
        hwnd, reinterpret_cast<HMENU>(IDC_FIND_BUTTON), instance, nullptr);

    g.hTree = CreateWindowExW(
        WS_EX_CLIENTEDGE, WC_TREEVIEWW, L"",
        WS_CHILD | WS_VISIBLE | WS_TABSTOP | TVS_HASBUTTONS | TVS_HASLINES | TVS_LINESATROOT |
            TVS_SHOWSELALWAYS | WS_VSCROLL,
        0, 0, 0, 0, hwnd, reinterpret_cast<HMENU>(IDC_TREE), instance, nullptr);
    TreeView_SetItemHeight(g.hTree, Scale(22));

    g.hList = CreateWindowExW(
        WS_EX_CLIENTEDGE, WC_LISTVIEWW, L"",
        WS_CHILD | WS_VISIBLE | WS_TABSTOP | LVS_REPORT | LVS_SINGLESEL | LVS_SHOWSELALWAYS,
        0, 0, 0, 0, hwnd, reinterpret_cast<HMENU>(IDC_LIST), instance, nullptr);
    ListView_SetExtendedListViewStyle(g.hList,
                                      LVS_EX_FULLROWSELECT | LVS_EX_DOUBLEBUFFER | LVS_EX_GRIDLINES);

    const struct ColumnDef {
        const wchar_t* text;
        int width;
        int format;
    } columns[] = {
        {L"名称", 260, LVCFMT_LEFT},
        {L"类型（章节）", 200, LVCFMT_LEFT},
        {L"数据（匹配片段）", 420, LVCFMT_LEFT},
    };
    for (int i = 0; i < static_cast<int>(ARRAYSIZE(columns)); ++i) {
        LVCOLUMNW column{};
        column.mask = LVCF_TEXT | LVCF_WIDTH | LVCF_FMT;
        column.pszText = const_cast<LPWSTR>(columns[i].text);
        column.cx = Scale(columns[i].width);
        column.fmt = columns[i].format;
        ListView_InsertColumn(g.hList, i, &column);
    }

    g.hStatus = CreateWindowExW(0, STATUSCLASSNAMEW, L"", WS_CHILD | WS_VISIBLE | SBARS_SIZEGRIP,
                                0, 0, 0, 0, hwnd, reinterpret_cast<HMENU>(IDC_STATUS), instance,
                                nullptr);

    EnumChildWindows(hwnd, SetChildFontProc, reinterpret_cast<LPARAM>(g.hFont));

    // 树控件图标：文件夹（章节）、文档（README）、源码（example.cpp）
    g.hTreeIcons = ImageList_Create(::GetSystemMetrics(SM_CXSMICON),
                                    ::GetSystemMetrics(SM_CYSMICON), ILC_COLOR32 | ILC_MASK, 3, 3);
    if (g.hTreeIcons) {
        SHFILEINFOW info{};
        if (::SHGetFileInfoW(L"folder", FILE_ATTRIBUTE_DIRECTORY, &info, sizeof(info),
                             SHGFI_ICON | SHGFI_SMALLICON | SHGFI_USEFILEATTRIBUTES) &&
            info.hIcon) {
            ImageList_AddIcon(g.hTreeIcons, info.hIcon);
            DestroyIcon(info.hIcon);
        }
        info = {};
        if (::SHGetFileInfoW(L"document.md", FILE_ATTRIBUTE_NORMAL, &info, sizeof(info),
                             SHGFI_ICON | SHGFI_SMALLICON | SHGFI_USEFILEATTRIBUTES) &&
            info.hIcon) {
            ImageList_AddIcon(g.hTreeIcons, info.hIcon);
            DestroyIcon(info.hIcon);
        }
        info = {};
        if (::SHGetFileInfoW(L"source.cpp", FILE_ATTRIBUTE_NORMAL, &info, sizeof(info),
                             SHGFI_ICON | SHGFI_SMALLICON | SHGFI_USEFILEATTRIBUTES) &&
            info.hIcon) {
            ImageList_AddIcon(g.hTreeIcons, info.hIcon);
            DestroyIcon(info.hIcon);
        }
        TreeView_SetImageList(g.hTree, g.hTreeIcons, TVSIL_NORMAL);
    }

    SetWindowSubclass(
        g.hSearchEdit,
        [](HWND hwnd, UINT msg, WPARAM wParam, LPARAM lParam, UINT_PTR, DWORD_PTR) -> LRESULT {
            if (msg == WM_KEYDOWN) {
                if (wParam == VK_RETURN) {
                    KillTimer(g.hwnd, kSearchTimerId);
                    FillList();
                    return 0;
                }
                if (wParam == VK_ESCAPE) {
                    ClearFilter();
                    return 0;
                }
            }
            return DefSubclassProc(hwnd, msg, wParam, lParam);
        },
        1, 0);

    SetWindowSubclass(
        g.hList,
        [](HWND hwnd, UINT msg, WPARAM wParam, LPARAM lParam, UINT_PTR, DWORD_PTR) -> LRESULT {
            if (msg == WM_KEYDOWN) {
                if (wParam == VK_RETURN) {
                    OpenSelectedPreview();
                    return 0;
                }
                if (wParam == VK_ESCAPE) {
                    SetFocus(g.hSearchEdit);
                    return 0;
                }
                if (wParam == 'C' && (::GetKeyState(VK_CONTROL) & 0x8000)) {
                    CopySelectedPath();
                    return 0;
                }
            }
            return DefSubclassProc(hwnd, msg, wParam, lParam);
        },
        2, 0);

    SetWindowSubclass(
        g.hTree,
        [](HWND hwnd, UINT msg, WPARAM wParam, LPARAM lParam, UINT_PTR, DWORD_PTR) -> LRESULT {
            if (msg == WM_KEYDOWN && wParam == VK_RETURN) {
                HTREEITEM item = TreeView_GetSelection(hwnd);
                if (item) {
                    TVITEMW tvi{};
                    tvi.mask = TVIF_PARAM | TVIF_HANDLE;
                    tvi.hItem = item;
                    if (TreeView_GetItem(hwnd, &tvi)) {
                        if (NodeKindOf(tvi.lParam) == NodeKind::Document) {
                            OpenPreview(NodeIndexOf(tvi.lParam));
                        } else {
                            TreeView_Expand(hwnd, item, TVE_TOGGLE);
                        }
                    }
                }
                return 0;
            }
            return DefSubclassProc(hwnd, msg, wParam, lParam);
        },
        3, 0);
}

void HandleCommand(HWND hwnd, int id, int notification) {
    switch (id) {
    case IDC_SEARCH_EDIT:
        if (notification == EN_CHANGE && !g.filling) {
            KillTimer(hwnd, kSearchTimerId);
            SetTimer(hwnd, kSearchTimerId, kSearchDelayMs, nullptr);
        }
        return;
    case IDC_TITLE_ONLY_CHECK:
        if (notification == BN_CLICKED) {
            g.titleOnly =
                (::SendMessageW(g.hTitleOnlyCheck, BM_GETCHECK, 0, 0) == BST_CHECKED);
            UpdateMenuChecks();
            FillList();
        }
        return;
    case IDC_FIND_BUTTON:
        KillTimer(hwnd, kSearchTimerId);
        FillList();
        return;
    case IDM_FILE_REINDEX:
        Reindex();
        return;
    case IDM_FILE_OPEN_SOURCE:
        OpenSelectedSource();
        return;
    case IDM_FILE_EXIT:
        SendMessageW(hwnd, WM_CLOSE, 0, 0);
        return;
    case IDM_EDIT_FIND:
        SetFocus(g.hSearchEdit);
        ::SendMessageW(g.hSearchEdit, EM_SETSEL, 0, -1);
        return;
    case IDM_EDIT_CLEAR:
        ClearFilter();
        return;
    case IDM_EDIT_COPY_PATH:
        CopySelectedPath();
        return;
    case IDM_VIEW_TITLE_ONLY:
        g.titleOnly = !g.titleOnly;
        ::SendMessageW(g.hTitleOnlyCheck, BM_SETCHECK,
                       g.titleOnly ? BST_CHECKED : BST_UNCHECKED, 0);
        UpdateMenuChecks();
        FillList();
        return;
    case IDM_VIEW_RAW_MARKDOWN:
        g.rawMarkdown = !g.rawMarkdown;
        UpdateMenuChecks();
        if (g.hPreviewWnd && ::IsWindowVisible(g.hPreviewWnd) &&
            g.previewDoc < g.docs.size()) {
            const size_t docIndex = g.previewDoc;
            g.previewDoc = static_cast<size_t>(-1);
            OpenPreview(docIndex);
        }
        return;
    case IDM_VIEW_STATUS:
        g.showStatusBar = !g.showStatusBar;
        ShowWindow(g.hStatus, g.showStatusBar ? SW_SHOW : SW_HIDE);
        UpdateMenuChecks();
        Layout();
        return;
    case IDM_HELP_ABOUT:
        ShowAbout();
        return;
    default:
        return;
    }
}

LRESULT CALLBACK MainWndProc(HWND hwnd, UINT message, WPARAM wParam, LPARAM lParam) {
    switch (message) {
    case WM_CREATE: {
        g.hwnd = hwnd;
        g.dpi = ::GetDpiForWindow(hwnd);
        if (g.dpi == 0) {
            g.dpi = 96;
        }
        g.root = FindCorpusRoot(GetExeDir(), g.rootOverride);
        g.treeWidth = Scale(300);
        g.hMenu = CreateAppMenu();
        SetMenu(hwnd, g.hMenu);
        CreateControls(hwnd);
        UpdateMenuChecks();

        ACCEL accelerators[] = {
            {FVIRTKEY | FCONTROL, 'F', IDM_EDIT_FIND},
            {FVIRTKEY, VK_F5, IDM_FILE_REINDEX},
        };
        g.hAccel = CreateAcceleratorTableW(accelerators, ARRAYSIZE(accelerators));

        Layout();
        Reindex();
        if (!g.initialQuery.empty()) {
            SetWindowTextW(g.hSearchEdit, g.initialQuery.c_str());
            FillList();
        }
        SetFocus(g.hSearchEdit);
        return 0;
    }
    case WM_SIZE:
        Layout();
        return 0;

    case WM_GETMINMAXINFO: {
        auto* info = reinterpret_cast<MINMAXINFO*>(lParam);
        RECT workArea{};
        ::SystemParametersInfoW(SPI_GETWORKAREA, 0, &workArea, 0);
        const int workWidth = static_cast<int>(workArea.right - workArea.left);
        const int workHeight = static_cast<int>(workArea.bottom - workArea.top);
        info->ptMinTrackSize.x = std::min(Scale(820), std::max(Scale(640), workWidth - Scale(16)));
        info->ptMinTrackSize.y = std::min(Scale(560), std::max(Scale(480), workHeight - Scale(16)));
        return 0;
    }

    case WM_COMMAND:
        HandleCommand(hwnd, LOWORD(wParam), HIWORD(wParam));
        return 0;

    case WM_TIMER:
        if (wParam == kSearchTimerId) {
            KillTimer(hwnd, kSearchTimerId);
            FillList();
        }
        return 0;

    case WM_NOTIFY: {
        auto* header = reinterpret_cast<LPNMHDR>(lParam);
        if (header && header->idFrom == IDC_TREE) {
            if (header->code == TVN_SELCHANGED) {
                OnTreeSelectionChanged();
            }
        } else if (header && header->idFrom == IDC_LIST) {
            if (header->code == LVN_ITEMCHANGED) {
                auto* changed = reinterpret_cast<LPNMLISTVIEW>(lParam);
                if ((changed->uNewState & LVIS_SELECTED) &&
                    !(changed->uOldState & LVIS_SELECTED)) {
                    UpdateStatus();
                    RefreshPreviewWindow();
                }
            } else if (header->code == NM_DBLCLK) {
                OpenSelectedPreview();
            }
        }
        return 0;
    }

    case WM_KEYDOWN:
        if ((::GetKeyState(VK_CONTROL) & 0x8000) && wParam == 'F') {
            SetFocus(g.hSearchEdit);
            ::SendMessageW(g.hSearchEdit, EM_SETSEL, 0, -1);
            return 0;
        }
        if (wParam == VK_ESCAPE) {
            ClearFilter();
            return 0;
        }
        if (wParam == VK_F5) {
            Reindex();
            return 0;
        }
        return 0;

    case WM_SETCURSOR: {
        if (LOWORD(lParam) == HTCLIENT) {
            POINT point{};
            ::GetCursorPos(&point);
            ::ScreenToClient(hwnd, &point);
            if (PtInRect(&g.rcDivider, point)) {
                ::SetCursor(::LoadCursorW(nullptr, IDC_SIZEWE));
                return TRUE;
            }
        }
        break;
    }

    case WM_LBUTTONDOWN: {
        POINT point{GET_X_LPARAM(lParam), GET_Y_LPARAM(lParam)};
        if (PtInRect(&g.rcDivider, point)) {
            g.draggingSplitter = true;
            ::SetCapture(hwnd);
            return 0;
        }
        break;
    }

    case WM_MOUSEMOVE:
        if (g.draggingSplitter) {
            const int x = GET_X_LPARAM(lParam);
            g.treeWidth = std::max(Scale(200), std::min(x - Scale(10), Scale(900)));
            Layout();
            return 0;
        }
        break;

    case WM_LBUTTONUP:
        if (g.draggingSplitter) {
            g.draggingSplitter = false;
            ::ReleaseCapture();
            return 0;
        }
        break;

    case WM_PAINT: {
        PAINTSTRUCT ps{};
        HDC dc = ::BeginPaint(hwnd, &ps);
        RECT divider = g.rcDivider;
        ::FillRect(dc, &divider, ::GetSysColorBrush(COLOR_BTNFACE));
        ::DrawEdge(dc, &divider, EDGE_ETCHED, BF_RECT);
        ::EndPaint(hwnd, &ps);
        return 0;
    }

    case WM_CTLCOLORSTATIC: {
        HDC dc = reinterpret_cast<HDC>(wParam);
        SetBkMode(dc, TRANSPARENT);
        return reinterpret_cast<LRESULT>(::GetStockObject(WHITE_BRUSH));
    }

    case WM_CLOSE:
        DestroyWindow(hwnd);
        return 0;

    case WM_DESTROY:
        if (g.hPreviewWnd) {
            DestroyWindow(g.hPreviewWnd);
            g.hPreviewWnd = nullptr;
        }
        if (g.hTreeIcons) {
            ImageList_Destroy(g.hTreeIcons);
            g.hTreeIcons = nullptr;
        }
        if (g.hAccel) {
            DestroyAcceleratorTable(g.hAccel);
            g.hAccel = nullptr;
        }
        if (g.hMenu) {
            DestroyMenu(g.hMenu);
            g.hMenu = nullptr;
        }
        if (g.hFont) {
            DeleteObject(g.hFont);
            g.hFont = nullptr;
        }
        PostQuitMessage(0);
        return 0;

    default:
        break;
    }
    return DefWindowProcW(hwnd, message, wParam, lParam);
}

} // namespace

int RunGui(HINSTANCE hInstance, const std::wstring& corpusRootOverride,
           const std::wstring& initialQuery) {
    g.rootOverride = corpusRootOverride;
    g.initialQuery = initialQuery;
    g.dpi = ::GetDpiForSystem();
    if (g.dpi == 0) {
        g.dpi = 96;
    }

    WNDCLASSEXW wc{};
    wc.cbSize = sizeof(wc);
    wc.style = CS_HREDRAW | CS_VREDRAW;
    wc.lpfnWndProc = MainWndProc;
    wc.hInstance = hInstance;
    wc.hCursor = ::LoadCursorW(nullptr, IDC_ARROW);
    wc.hbrBackground = static_cast<HBRUSH>(::GetStockObject(WHITE_BRUSH));
    wc.lpszClassName = kMainClass;
    RegisterClassExW(&wc);

    WNDCLASSEXW previewClass = wc;
    previewClass.lpfnWndProc = PreviewWndProc;
    previewClass.lpszClassName = kPreviewClass;
    previewClass.style = CS_HREDRAW | CS_VREDRAW;
    RegisterClassExW(&previewClass);

    RECT windowRect{0, 0, MulDiv(1240, static_cast<int>(g.dpi), 96),
                    MulDiv(820, static_cast<int>(g.dpi), 96)};
    AdjustWindowRectEx(&windowRect, WS_OVERLAPPEDWINDOW, TRUE, 0);
    int windowWidth = windowRect.right - windowRect.left;
    int windowHeight = windowRect.bottom - windowRect.top;

    // 按工作区（去掉任务栏）限制初始窗口大小并居中，避免小屏/高 DPI 下窗口超出屏幕
    RECT workArea{};
    ::SystemParametersInfoW(SPI_GETWORKAREA, 0, &workArea, 0);
    const int workWidth = workArea.right - workArea.left;
    const int workHeight = workArea.bottom - workArea.top;
    windowWidth = std::min(windowWidth, std::max(Scale(720), workWidth - Scale(24)));
    windowHeight = std::min(windowHeight, std::max(Scale(480), workHeight - Scale(24)));
    const int x = workArea.left + (workWidth - windowWidth) / 2;
    const int y = workArea.top + (workHeight - windowHeight) / 2;

    HWND hwnd = CreateWindowExW(0, kMainClass, kWindowTitle, WS_OVERLAPPEDWINDOW,
                                x, y, windowWidth, windowHeight,
                                nullptr, nullptr, hInstance, nullptr);
    if (!hwnd) {
        return 1;
    }

    ShowWindow(hwnd, SW_SHOW);
    UpdateWindow(hwnd);

    MSG msg{};
    while (GetMessageW(&msg, nullptr, 0, 0) > 0) {
        if (g.hAccel && TranslateAcceleratorW(hwnd, g.hAccel, &msg)) {
            continue;
        }
        if (!IsDialogMessageW(hwnd, &msg)) {
            TranslateMessage(&msg);
            DispatchMessageW(&msg);
        }
    }
    return static_cast<int>(msg.wParam);
}

} // namespace kb
