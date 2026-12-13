#pragma once

#include <windows.h>

#include <string>

namespace kb {

// 启动图形界面。corpusRootOverride 为空时自动从 exe 所在目录向上查找知识库根目录。
// initialQuery 非空时，启动后自动填入查找框并执行检索。
int RunGui(HINSTANCE hInstance, const std::wstring& corpusRootOverride,
           const std::wstring& initialQuery);

} // namespace kb
