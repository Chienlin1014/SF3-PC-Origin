// SF3-PC-Origin - what our own parts share.
#pragma once
#include <cstdint>
#include <string>
struct SaturnConfig;
extern const char* g_sf3_product;           // of the disc this program was converted from (modules.cpp)
extern const char* g_sf3_version;
extern std::string g_sf3_font;
extern const char* g_sf3_title;
extern int g_sf3_scenario;           // 1 to 3
uint32_t sf3_at(uint32_t place);           // where this disc has what scenario 3 has there (games/*.json, "memory")
extern const char* g_sf3_game;        // its name here: sc3jp
const char* sh2_loaded_name(uint32_t addr); // the converted program at an address now, or null
int  sf3_speed();                           // percent the game runs at now
void sf3_host_start(SaturnConfig& cfg);     // before anything else, with a window
void sf3_force_speed(int percent);         // --speed, for headless tests
void sf3_video_line(int line);              // the raster is at the start of a line of the picture
extern bool g_sf3_gpu_shots;                // --gpu-shots SCALE: --shot's pictures by our renderer too, gpu-N.png
extern int g_sf3_gpu_scale, g_sf3_gpu_hide;
extern volatile int g_sf3_wide;             // the picture goes on this many dots at each side, of 320 across (--wide DOTS)
const int kWide16x9 = 54;
extern bool g_sf3_soft_sprites, g_sf3_no_water, g_sf3_late_memory;
void sf3_gpu_shot(const char* path);
bool sf3_present();                         // a field is complete: true if the window draws it on the GPU itself
void host_fatal(const char* what);
int sf3_launcher();                         // runtime/native/launcher.cpp: the first window of the player's build
bool sf3_start(const std::string& args);    // this program again
std::string exe_dir();                      // with a slash at its end
