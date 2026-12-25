#include "ui.h"
#include <windows.h>
#include <string_view>
#include <unordered_map>

volatile int g_ui;
static const struct { const wchar_t *zh, *ja; } kJapanese[] = {
#include "ui_ja.inc"
};
const wchar_t* T(const wchar_t* s) {
    if (!g_ui) return s;
    static const auto all = [] { std::unordered_map<std::wstring_view, const wchar_t*> m; for (auto& p : kJapanese) m.emplace(p.zh, p.ja); return m; }();
    const auto it = all.find(s);
    return it == all.end() ? s : it->second;
}
const wchar_t* ui_font() { return g_ui ? L"Yu Gothic UI" : L"Microsoft JhengHei UI"; }
const wchar_t* ui_locale() { return g_ui ? L"ja-jp" : L"zh-tw"; }
