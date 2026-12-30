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
bool sf3_copies_wait();                     // copies to the display chip are due at the next vertical blank
void sf3_loader_came();                     // a state was loaded: files that stood still in it are read on (loader.cpp)
bool sf3_disc_waits();                      // ... from memory that the next file would be read or unpacked to
void sh2_forget();                          // look anew for the converted programs in memory
void sh2_arrived(uint32_t fad, const uint8_t* data, uint32_t bytes);    // the game has taken that much of a sector from the drive
const char* sh2_loaded_name(uint32_t addr); // the converted program at an address now, or null
const char* sh2_name_at(uint32_t addr);     // the same, also where nothing has run since a quick save was loaded
int  sf3_cpu();                             // percent of the Saturn's pace the main CPU works at now
int  sf3_disc();                            // times the drive's usual pace that it reads data at now
void sf3_force_cpu(int percent);            // --cpu, for headless tests
int  sf3_speed();                           // percent the game runs at now, made up anew at each field
void sf3_repeat_waits(int speed);           // each field: a held button counts again after as long as on the Saturn
void sf3_force_enemy_speed(int percent);    // --enemy-speed, for headless tests
int  sf3_turn();                            // whose turn it is in a battle, the unit's number, or -1 (turn.cpp)
bool sf3_enemy_turn();                      // an enemy has its turn, and nobody is talking
void sf3_host_start(SaturnConfig& cfg);     // before anything else, with a window
void sf3_force_speed(int percent);         // --speed, for headless tests
void sf3_video_line(int line);              // the raster is at the start of a line of the picture
extern bool g_sf3_gpu_shots;                // --gpu-shots SCALE: --shot's pictures by our renderer too, gpu-N.png
extern int g_sf3_gpu_scale, g_sf3_gpu_hide, g_sf3_texture;
void wide_room();                            // each field: how much of a frame the sides may take (hooks.cpp)
extern volatile int g_sf3_wide;             // the picture goes on this many dots at each side, of 320 across (--wide DOTS)
const int kWide16x9 = 54;
extern volatile bool g_sf3_fill;            // attack scenes without their black bars (--fill 1)
int  sf3_bars();                            // how high each of the bars is in the attack scene going on, or 0 (bars.cpp)
extern bool g_sf3_soft_sprites, g_sf3_no_water, g_sf3_late_memory;
extern bool g_sf3_sixty;                    // --sixty 1: a picture of our own between two of the game's (gpu/between.cpp)
void sf3_gpu_shot(const char* path);        // null, with --sixty: a field nobody wants a picture of
bool sf3_present();                         // a field is complete: true if the window draws it on the GPU itself
void host_fatal(const char* what);
int sf3_launcher();                         // runtime/native/launcher.cpp: the first window of the player's build
bool sf3_start(const std::string& args);    // this program again
// The player's quick save: the whole machine in saves/quick/, apart from the saves the game makes itself (state.cpp).
enum { QUICK_SAVE = 1, QUICK_LOAD, QUICK_LOAD_LAST };                                  // the last one: the one before the newest
enum { QUICK_SAVED = 1, QUICK_LOADED, QUICK_NONE, QUICK_BROKEN, QUICK_OTHER, QUICK_NOT_NOW, QUICK_NOT_WRITTEN };
void sf3_quick(int what);                   // from any thread; it is done at the game's next safe moment
int  sf3_quick_said();                      // how it went, once; 0: nothing new
std::string sf3_quick_file(bool last);      // where it is
void sf3_video_loaded();                    // another moment's memories are in: the picture is to be made from them
std::string exe_dir();                      // with a slash at its end
