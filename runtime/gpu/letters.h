// SF3-PC-Origin - letters of the computer's fonts for the renderer, drawn at the output's resolution when first needed.
#pragma once
#include <d3d11.h>
#include <wrl/client.h>
#include <cstdint>
#include <string>
#include <unordered_map>
#include <vector>
class Letters {
public:
    ~Letters();
    bool begin(ID3D11Device* d, ID3D11DeviceContext* c, const std::string& font, int scale);   // before a list of letters; false: no such font
    bool place(int ch, int width, bool bold, int at[2]);                // its corner in the sheet, in dots of the output
    ID3D11ShaderResourceView* view() const { return view_.Get(); }
private:
    void drop();
    ID3D11DeviceContext* ctx_ = nullptr;
    Microsoft::WRL::ComPtr<ID3D11Texture2D> sheet_;
    Microsoft::WRL::ComPtr<ID3D11ShaderResourceView> view_;
    std::unordered_map<uint32_t, int> cells_;
    std::vector<uint8_t> dots_;
    std::string font_;
    int scale_ = 0, across_ = 0, down_ = 0;
    HDC dc_ = nullptr;
    HBITMAP bmp_ = nullptr;
    HFONT fonts_[2] = {};
    uint32_t* px_ = nullptr;
    bool good_ = false;
};
bool font_there(const std::string& name);       // UTF-8
