// SF3-PC-Origin - the translation: which text and which characters the game gets.
#pragma once
#include <cstdint>
#include <string>
extern volatile int g_sf3_lang;             // 0 the disc's own Japanese, 1 the translation in lang/
bool lang_load(const std::string& dir, const std::string& game);    // lang/GAME.zh-TW.txt and font12.bin; false: there are none
bool lang_there();
extern volatile int g_sf3_faces;            // 1: the redrawn portraits
void faces_load(const std::string& path);   // games/sc3jp.faces, when the player has made it
bool faces_there();
std::wstring lang_name(const std::string& kept);     // a name as a save has it, to read in the language that is on
std::wstring disc_message(uint32_t msg);             // one of the disc's own, those every scene has: names of things; empty: there is none
std::wstring lang_message(uint32_t msg);             // one of the messages all scenes share, in Chinese; empty: there is none
void lang_sector(uint32_t fad, uint8_t* data);      // a sector's 2048 bytes as the drive read them
bool cdrom_read_disc(uint32_t fad, uint8_t* raw);   // cdrom.cpp: without the translation
uint32_t lang_io_read(uint32_t a, int size);
const uint32_t kLangGlyphs = 0x03000000u;   // where the game reads our characters and names: no Saturn has anything there
const uint32_t kLangNames = 0x03080000u, kLangEnd = 0x03090000u;

// Which character the game has put where in VDP1's memory, for drawing it finer than its 12 dots.
struct TextGlyph { uint16_t ch; uint8_t width, look; uint32_t sum; };   // ch 0: none of ours; look: 1 bold, 2 with a shadow
extern TextGlyph g_text_at[0x80000 / 8];
uint32_t text_sum(const uint8_t* p);        // of the 128 bytes of a character
