// SF3-PC-Origin - what the pages inside the game are drawn with: the colours, shapes and texts, and what a key or a pad's button looks like.
#pragma once
#include "input.h"
#include <windows.h>
#include <d2d1_1.h>
#include <dwrite.h>
#include <wrl/client.h>
#include <algorithm>
#include <cmath>
#include <initializer_list>
#include <string>
#include <vector>
using Microsoft::WRL::ComPtr;

inline const uint32_t kInk = 0xE4EBF3, kDim = 0x9FB6CC, kGold = 0xF2D27A, kPanel = 0x10243A, kBox = 0x182F49, kLine = 0x2F4C6B, kSel = 0x2C5B8A;
uint32_t mix(uint32_t a, uint32_t b, float t);
extern std::string* g_pen_log;                      // tests/menu.py: every text with its place is added here

struct Pen {                                        // everything in units of a page 360 high
    ID2D1DeviceContext* d;
    IDWriteFactory* w;
    float k, ox, oy;                                // pixels to a unit, the page's corner
    float fade = 1;                                 // over everything drawn, while a page comes in
    ComPtr<ID2D1SolidColorBrush> b;
    ComPtr<ID2D1Factory> f;
    ComPtr<ID2D1StrokeStyle> round;
    Pen(ID2D1DeviceContext* d_, IDWriteFactory* w_, float k_, float ox_, float oy_) : d(d_), w(w_), k(k_), ox(ox_), oy(oy_) {
        d->CreateSolidColorBrush(D2D1::ColorF(1, 1, 1), &b);
        d->GetFactory(&f);
        f->CreateStrokeStyle(D2D1::StrokeStyleProperties(D2D1_CAP_STYLE_ROUND, D2D1_CAP_STYLE_ROUND, D2D1_CAP_STYLE_ROUND, D2D1_LINE_JOIN_ROUND), nullptr, 0, &round);
    }
    ID2D1Brush* ink(uint32_t rgb, float a = 1) { b->SetColor(D2D1::ColorF(rgb, a * fade)); return b.Get(); }
    D2D1_POINT_2F p(float x, float y) { return {ox + x * k, oy + y * k}; }
    D2D1_RECT_F r(float x, float y, float w_, float h) { return {ox + x * k, oy + y * k, ox + (x + w_) * k, oy + (y + h) * k}; }
    float line(float w_) { return std::max(1.f, w_ * k); }
    void box(float x, float y, float w_, float h, float rad, uint32_t rgb, float a = 1) { d->FillRoundedRectangle(D2D1::RoundedRect(r(x, y, w_, h), rad * k, rad * k), ink(rgb, a)); }
    void frame(float x, float y, float w_, float h, float rad, uint32_t rgb, float t = 1, float a = 1) { d->DrawRoundedRectangle(D2D1::RoundedRect(r(x, y, w_, h), rad * k, rad * k), ink(rgb, a), line(t)); }
    void disc(float x, float y, float rad, uint32_t rgb, float a = 1) { d->FillEllipse(D2D1::Ellipse(p(x, y), rad * k, rad * k), ink(rgb, a)); }
    void ring(float x, float y, float rad, uint32_t rgb, float t = 1, float a = 1) { d->DrawEllipse(D2D1::Ellipse(p(x, y), rad * k, rad * k), ink(rgb, a), line(t)); }
    void stroke(float x, float y, float x2, float y2, uint32_t rgb, float t) { d->DrawLine(p(x, y), p(x2, y2), ink(rgb), line(t), round.Get()); }
    ComPtr<ID2D1PathGeometry> path(std::initializer_list<D2D1_POINT_2F> v, bool curves) {      // first point, then corners, or three points for each curve
        ComPtr<ID2D1PathGeometry> g;
        ComPtr<ID2D1GeometrySink> s;
        if (FAILED(f->CreatePathGeometry(&g)) || FAILED(g->Open(&s))) return g;
        std::vector<D2D1_POINT_2F> q;
        for (auto& a : v) q.push_back(p(a.x, a.y));
        s->BeginFigure(q[0], D2D1_FIGURE_BEGIN_FILLED);
        if (curves) for (size_t i = 1; i + 2 < q.size(); i += 3) s->AddBezier({q[i], q[i + 1], q[i + 2]}); else s->AddLines(q.data() + 1, (UINT32)q.size() - 1);
        s->EndFigure(D2D1_FIGURE_END_CLOSED);
        s->Close();
        return g;
    }
    void shape(ID2D1Geometry* g, uint32_t rgb, uint32_t edge, float t) { d->FillGeometry(g, ink(rgb)); if (t > 0) d->DrawGeometry(g, ink(edge), line(t), round.Get()); }
    // One line laid out, or as many as a width of room needs; kept from picture to picture, for making them is what takes the time
    IDWriteTextLayout* layout(const std::wstring& s, float size, bool bold, float& width, float room = 0);
    float wide(const std::wstring& s, float size, bool bold = false) { float x; layout(s, size, bold, x); return x; }
    // centred on the line cy; made smaller where it would not fit. Returns its width.
    float text(const std::wstring& s, float x, float cy, float room, float size, uint32_t rgb, int align = 0, bool bold = false, float a = 1);
    void lines(const std::wstring& s, float x, float cy, float room, float size, uint32_t rgb);      // the same over several lines
    void cross(float cx, float cy, float arm, float half, uint32_t rgb, uint32_t edge, uint32_t lit, int on, float t) {    // a d-pad; on: a bit per direction
        const float a = arm, h = half;
        auto g = path({{cx - h, cy - a}, {cx + h, cy - a}, {cx + h, cy - h}, {cx + a, cy - h}, {cx + a, cy + h}, {cx + h, cy + h}, {cx + h, cy + a}, {cx - h, cy + a}, {cx - h, cy + h}, {cx - a, cy + h}, {cx - a, cy - h}, {cx - h, cy - h}}, false);
        shape(g.Get(), rgb, edge, t);
        const float l = a - h;
        if (on & 1) box(cx - h, cy - a, 2 * h, l, h * .25f, lit);
        if (on & 2) box(cx - h, cy + h, 2 * h, l, h * .25f, lit);
        if (on & 4) box(cx - a, cy - h, l, 2 * h, h * .25f, lit);
        if (on & 8) box(cx + h, cy - h, l, 2 * h, h * .25f, lit);
    }
};

// What an input looks like, without its key cap: returns the width it needs; draws it when cx is given.
float glyph(Pen& p, const PadConf* c, int code, float size, float cx, float cy, float room, uint32_t ink, bool draw);
// A small cap and what it does; returns where the next one goes
float hint(Pen& p, float x, float cy, const PadConf* c, int code, const wchar_t* key, const std::wstring& what);
