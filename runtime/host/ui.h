// SF3-PC-Origin - the language our own windows, menus and messages speak. It is a choice apart from the game's text (g_sf3_lang).
#pragma once
extern volatile int g_ui;                       // 0 Traditional Chinese, as the program is written; 1 Japanese (ui_ja.inc)
const wchar_t* T(const wchar_t* chinese);       // the same in the language that is on; what has no translation comes back as it is
const wchar_t* ui_font();                       // the font Windows itself uses for that language
const wchar_t* ui_locale();
