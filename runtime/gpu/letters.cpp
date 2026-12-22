// SF3-PC-Origin - letters of the computer's fonts. The game gives a letter 12 rows, and a Chinese one 13 dots across with a
// dot between two; dots are a little higher than wide, so 13 x 12 of them are a square.
#include "letters.h"
#include <algorithm>
#include <cmath>

static std::wstring wide(const std::string& s) {
    wchar_t w[LF_FACESIZE] = {};
    MultiByteToWideChar(CP_UTF8, 0, s.c_str(), -1, w, LF_FACESIZE - 1);
    return w;
}
bool font_there(const std::string& name) {
    LOGFONTW f{};
    f.lfCharSet = DEFAULT_CHARSET;
    lstrcpynW(f.lfFaceName, wide(name).c_str(), LF_FACESIZE);
    if (!f.lfFaceName[0]) return false;
    bool found = false;
    HDC dc = GetDC(nullptr);
    EnumFontFamiliesExW(dc, &f, [](const LOGFONTW*, const TEXTMETRICW*, DWORD, LPARAM p) -> int { *(bool*)p = true; return 0; }, (LPARAM)&found, 0);
    ReleaseDC(nullptr, dc);
    return found;
}

void Letters::drop() {
    if (dc_) DeleteDC(dc_);
    if (bmp_) DeleteObject(bmp_);
    for (HFONT& f : fonts_) { if (f) DeleteObject(f); f = nullptr; }
    dc_ = nullptr; bmp_ = nullptr; px_ = nullptr;
    sheet_.Reset(); view_.Reset();
    cells_.clear();
}
Letters::~Letters() { drop(); }

static const double kEm = 12.2, kStretch = 13.0 / 12.0, kBase = 10.75;     // in dots: a letter's height, its stretch across, its base line

bool Letters::begin(ID3D11Device* d, ID3D11DeviceContext* c, const std::string& font, int scale) {
    if (font == font_ && scale == scale_) {
        if (good_ && (int)cells_.size() > across_ * down_ - 400) cells_.clear();        // a screen has room for fewer
        return good_;
    }
    drop();
    font_ = font; scale_ = scale; ctx_ = c; good_ = false;
    if (!font_there(font)) return false;
    int cell = 16 * scale;
    across_ = std::min(64, 16384 / cell); down_ = std::min(1024 / across_, 16384 / cell);
    D3D11_TEXTURE2D_DESC t{(UINT)(across_ * cell), (UINT)(down_ * cell), 1, 1, DXGI_FORMAT_R8_UNORM, {1, 0}, D3D11_USAGE_DEFAULT, D3D11_BIND_SHADER_RESOURCE, 0, 0};
    if (FAILED(d->CreateTexture2D(&t, nullptr, &sheet_)) || FAILED(d->CreateShaderResourceView(sheet_.Get(), nullptr, &view_))) return false;
    BITMAPINFO b{};
    b.bmiHeader = {sizeof(BITMAPINFOHEADER), cell, -cell, 1, 32, BI_RGB};
    dc_ = CreateCompatibleDC(nullptr);
    bmp_ = CreateDIBSection(dc_, &b, DIB_RGB_COLORS, (void**)&px_, nullptr, 0);
    if (!bmp_) return false;
    SelectObject(dc_, bmp_);
    for (int i = 0; i < 2; ++i)
        fonts_[i] = CreateFontW(-(int)std::lround(kEm * scale), 0, 0, 0, i ? FW_BOLD : FW_NORMAL, 0, 0, 0, DEFAULT_CHARSET, OUT_TT_PRECIS, CLIP_DEFAULT_PRECIS, ANTIALIASED_QUALITY, 0, wide(font).c_str());
    SetTextColor(dc_, 0xFFFFFF); SetBkMode(dc_, TRANSPARENT); SetTextAlign(dc_, TA_BASELINE | TA_LEFT);
    SetGraphicsMode(dc_, GM_ADVANCED);
    dots_.resize((size_t)cell * cell);
    return good_ = true;
}

bool Letters::place(int ch, int width, bool bold, int at[2]) {
    int cell = 16 * scale_;
    auto [it, fresh] = cells_.try_emplace((uint32_t)ch | width << 16 | (uint32_t)bold << 31, (int)cells_.size());
    if (it->second >= across_ * down_) { cells_.erase(it); return false; }
    at[0] = it->second % across_ * cell; at[1] = it->second / across_ * cell;
    if (!fresh) return true;
    std::fill(px_, px_ + (size_t)cell * cell, 0u);
    SelectObject(dc_, fonts_[bold]);
    wchar_t w = (wchar_t)ch;
    XFORM one{1, 0, 0, 1, 0, 0};
    SetWorldTransform(dc_, &one);
    SIZE size{};
    GetTextExtentPoint32W(dc_, &w, 1, &size);
    double room = (width - 1) * scale_, across = std::max(1.0, size.cx * kStretch), sx = kStretch * std::min(1.0, room / across);
    XFORM x{(FLOAT)sx, 0, 0, 1, (FLOAT)std::max(0.0, (room - size.cx * sx) / 2), 0};
    SetWorldTransform(dc_, &x);
    TextOutW(dc_, 0, (int)std::lround(kBase * scale_), &w, 1);
    GdiFlush();
    for (size_t i = 0; i < dots_.size(); ++i) dots_[i] = (uint8_t)(px_[i] >> 8);
    if (ch == 0x2026) {                         // the dots of silence: halfway up and evenly spaced, two of them a row of six; many fonts have the Latin ones
        double r = (bold ? .8 : .65) * scale_;
        for (int y = 0; y < cell; ++y) for (int x = 0; x < cell; ++x) {
            double best = 1e9;
            for (int i = 0; i < 3; ++i) best = std::min(best, std::hypot(x + .5 - (i + .5) * width / 3 * scale_, y + .5 - 6 * scale_));
            dots_[(size_t)y * cell + x] = (uint8_t)std::lround(std::clamp(r - best + .5, 0., 1.) * 255);
        }
    }
    D3D11_BOX box{(UINT)at[0], (UINT)at[1], 0, (UINT)(at[0] + cell), (UINT)(at[1] + cell), 1};
    ctx_->UpdateSubresource(sheet_.Get(), 0, &box, dots_.data(), cell, 0);
    return true;
}
