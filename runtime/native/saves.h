// SF3-PC-Origin - bringing in the saves of the three scenarios that SSF and Kronos (or any image of a Saturn's backup memory) keep.
// What the game wrote is the same everywhere; only what is around it differs, and the letters the names are written in.
#pragma once
#include <cstdint>
#include <filesystem>
#include <string>
#include <vector>

struct Save {
    std::string name;                       // SFORCE31_01
    std::string comment;                    // the hero's name, 10 bytes
    uint8_t language = 0;
    uint32_t date = 0;                      // minutes since 1980; 0 not known
    std::vector<uint8_t> data;
    std::filesystem::path from;
};
enum Letters { L_JAPANESE, L_CHINESE, L_OLD_CHINESE, L_UNKNOWN };       // the original, the Traditional Chinese patch, the older version

int save_scenario(const Save& s);           // 1-3; 0 not one of these games'
bool save_whole(const Save& s);             // the game's own sum is right
int save_level(const Save& s);              // the hero's
uint32_t save_gold(const Save& s), save_seconds(const Save& s);
Letters save_letters(const Save& s);
int save_usual_names(Save& s);              // every name in the original's letters; how many a player had chosen that could not be kept

// A file of any of the kinds, told apart by what is in it, or a folder with such files in it.
std::vector<Save> saves_read(const std::filesystem::path& p);

// Puts the saves beside our own under the next free numbers, never over one, and gives an empty text or what went wrong.
// The names they got are left in the saves.
std::wstring saves_to_own(const std::filesystem::path& bup, bool cartridge, std::vector<Save>& saves);
