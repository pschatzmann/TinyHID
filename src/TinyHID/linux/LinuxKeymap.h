#pragma once
/**
 * @file LinuxKeymap.h
 * @brief Conversion between HID usages and Linux input key codes.
 */
#include <linux/input-event-codes.h>
#include <stdint.h>

namespace thid {
/// Conversion between HID keyboard and consumer usages and Linux input key codes.
namespace linuxkeys {

/// HID keyboard usage (page 0x07) -> Linux key code (same table as the kernel's hid-input.c).
static const uint8_t hidToLinux[256] = {
      0,   0,   0,   0,  30,  48,  46,  32,  18,  33,  34,  35,  23,  36,  37,  38,
     50,  49,  24,  25,  16,  19,  31,  20,  22,  47,  17,  45,  21,  44,   2,   3,
      4,   5,   6,   7,   8,   9,  10,  11,  28,   1,  14,  15,  57,  12,  13,  26,
     27,  43,  43,  39,  40,  41,  51,  52,  53,  58,  59,  60,  61,  62,  63,  64,
     65,  66,  67,  68,  87,  88,  99,  70, 119, 110, 102, 104, 111, 107, 109, 106,
    105, 108, 103,  69,  98,  55,  74,  78,  96,  79,  80,  81,  75,  76,  77,  71,
     72,  73,  82,  83,  86, 127, 116, 117, 183, 184, 185, 186, 187, 188, 189, 190,
    191, 192, 193, 194, 134, 138, 130, 132, 128, 129, 131, 137, 133, 135, 136, 113,
    115, 114,   0,   0,   0, 121,   0,  89,  93, 124,  92,  94,  95,   0,   0,   0,
    122, 123,  90,  91,  85,   0,   0,   0,   0,   0,   0,   0, 111,   0,   0,   0,
      0,   0,   0,   0,   0,   0,   0,   0,   0,   0,   0,   0,   0,   0,   0,   0,
      0,   0,   0,   0,   0,   0, 179, 180,   0,   0,   0,   0,   0,   0,   0,   0,
      0,   0,   0,   0,   0,   0,   0,   0,   0,   0,   0,   0,   0,   0,   0,   0,
      0,   0,   0,   0,   0,   0,   0,   0, 111,   0,   0,   0,   0,   0,   0,   0,
     29,  42,  56, 125,  97,  54, 100, 126, 164, 166, 165, 163, 161, 115, 114, 113,
    150, 158, 159, 128, 136, 177, 178, 176, 142, 152, 173, 140,   0,   0,   0,   0
};

/// Consumer usage <-> Linux key code for common media keys.
/// Maps a consumer control usage to a Linux key code.
struct ConsumerKey {
  uint16_t usage;
  uint16_t key;
};
/// Consumer control usages that have a Linux key code.
static const ConsumerKey consumerKeys[] = {
    {0x0030, KEY_POWER},        {0x0032, KEY_SLEEP},          {0x006F, KEY_BRIGHTNESSUP},
    {0x0070, KEY_BRIGHTNESSDOWN}, {0x00B0, KEY_PLAY},         {0x00B1, KEY_PAUSE},
    {0x00B3, KEY_FASTFORWARD},  {0x00B4, KEY_REWIND},         {0x00B5, KEY_NEXTSONG},
    {0x00B6, KEY_PREVIOUSSONG}, {0x00B7, KEY_STOPCD},         {0x00B8, KEY_EJECTCD},
    {0x00CD, KEY_PLAYPAUSE},    {0x00E2, KEY_MUTE},           {0x00E9, KEY_VOLUMEUP},
    {0x00EA, KEY_VOLUMEDOWN},   {0x0183, KEY_CONFIG},         {0x018A, KEY_MAIL},
    {0x0192, KEY_CALC},         {0x0194, KEY_FILE},           {0x0196, KEY_WWW},
    {0x019E, KEY_COFFEE},       {0x0221, KEY_SEARCH},         {0x0223, KEY_HOMEPAGE},
    {0x0224, KEY_BACK},         {0x0225, KEY_FORWARD},        {0x0226, KEY_STOP},
    {0x0227, KEY_REFRESH},      {0x022A, KEY_BOOKMARKS},
};

/// Linux key code of a HID keyboard usage (0 if none).
inline uint16_t keyFromHid(uint8_t usage) { return hidToLinux[usage]; }

/// HID keyboard usage of a Linux key code (0 if none).
inline uint8_t hidFromKey(uint16_t key) {
  if (key == 0) return 0;
  for (int u = 4; u < 256; u++)
    if (hidToLinux[u] == key) return (uint8_t)u;
  return 0;
}

/// Linux key code of a consumer usage (0 if none).
inline uint16_t keyFromConsumer(uint16_t usage) {
  for (auto& c : consumerKeys)
    if (c.usage == usage) return c.key;
  return 0;
}

/// Consumer usage of a Linux key code (0 if none).
inline uint16_t consumerFromKey(uint16_t key) {
  for (auto& c : consumerKeys)
    if (c.key == key) return c.usage;
  return 0;
}

}  // namespace linuxkeys
}  // namespace thid
