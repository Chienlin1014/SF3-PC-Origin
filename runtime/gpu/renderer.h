// SF3-PC-Origin - our own renderer: the Saturn's video chips on the GPU, through Direct3D 11's compute shaders (any
// NVIDIA, AMD or Intel GPU of feature level 11).
#pragma once
#include <d3d11.h>
#include <wrl/client.h>
#include <cstdint>
#include <memory>
#include <vector>
#include "video.h"
#include "vdp1.h"
#include "letters.h"

struct VideoState {                             // all the picture of one field is made from
    std::vector<uint8_t> vram, cram;            // VDP2's
    std::vector<uint32_t> regs;                 // 72 words a line
    int width = 0, height = 0;                  // of the picture in dots
    std::vector<uint16_t> sprite;               // VDP1's framebuffer as shown: 1024 x 512 or 512 x 256
    int sprite_w = 0, sprite_h = 0;
    Vdp1Stream vdp1;                            // drawn since the last field; not to be left out
    int shown = 0;                              // the framebuffer on show
    bool own_sprites = false;                   // our own drawing can stand for `sprite`
};
const int kLineWords = 72;
const int kSide = 64;                           // the most dots a picture can be wider at each side

class Renderer {
public:
    bool water = true;                          // ships' bottoms under the sea
    std::string font;                           // of the translation's letters, in UTF-8; empty: the pixel characters in VDP1's memory
    int texture = 0;                            // of 3D models: 0 dot by dot, 1 smooth, 2 redrawn finer
    bool bold = false;                          // all of them heavy, not only those the game wants so
    bool open(ID3D11Device* d, ID3D11DeviceContext* c);
    bool draw(VideoState& s, int scale, int left, int right, int hide = 0);   // left, right: dots more at the sides
    ID3D11ShaderResourceView* picture() const { return out_srv_.Get(); }
    int w() const { return w_; }
    int h() const { return h_; }
    bool read(Frame& f);                        // the picture back, for a file
private:
    bool passes(Vdp1Stream& s, int scale, int side);
    template <class T> using Ptr = Microsoft::WRL::ComPtr<T>;
    bool buffer(Ptr<ID3D11Buffer>& b, Ptr<ID3D11ShaderResourceView>& v, uint32_t bytes, uint32_t stride);
    ID3D11Device* dev_ = nullptr;
    ID3D11DeviceContext* ctx_ = nullptr;
    Ptr<ID3D11ComputeShader> vdp2_, vdp1_, vdp1_smooth_;
    Ptr<ID3D11Buffer> cb1_, tex_, shapes_, tiles_;
    Ptr<ID3D11ShaderResourceView> tex_v_, shapes_v_, tiles_v_, fb_v_[2], fine_v_[2];
    Ptr<ID3D11Texture2D> fb_[2], fine_[2];      // fine: beside each dot, a letter's soft edge
    Ptr<ID3D11UnorderedAccessView> fb_u_[2], fine_u_[2];
    Letters letters_;
    uint32_t shapes_n_ = 0, tiles_n_ = 0;
    int fb_scale_ = 0;
    std::vector<std::vector<uint32_t>> bins_;
    Ptr<ID3D11Buffer> cb_, vram_, cram_, regs_;
    Ptr<ID3D11ShaderResourceView> vram_v_, cram_v_, regs_v_, sprite_v_, out_srv_;
    Ptr<ID3D11Texture2D> sprite_, out_;
    Ptr<ID3D11UnorderedAccessView> out_uav_;
    int w_ = 0, h_ = 0, sw_ = 0, sh_ = 0;
};

void video_state_take(VideoState& s);           // from the machine, at VBlank-IN
