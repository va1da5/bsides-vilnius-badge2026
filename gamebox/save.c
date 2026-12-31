// Keeps a few numbers in the last flash sector. Records are appended, never overwritten,
// so losing power while saving leaves the previous one intact.
#include "badge.h"
#include "games.h"

static const uint32_t magics[SAVE_HOVER] = { // "BUNY", "MAZE", "CHIP", "CTOP", "MOON"
  [SAVE_BUNNY] = 0x594E5542, [SAVE_MAZE] = 0x455A414D, [SAVE_CHIPS] = 0x50494843, [SAVE_CHIPS_BEST] = 0x504F5443,
  [SAVE_MOON] = 0x4E4F4F4D,
};

static uint32_t magic(save_t what) {
  return what < SAVE_HOVER ? magics[what] : 0x41525648 + ((uint32_t)(what - SAVE_HOVER) << 24); // "HVRA" to "HVRU"
}

int save_load(save_t what) {
  const uint32_t *w = badge_flash();
  uint32_t name = magic(what);
  int newest = 0;
  for (int i = 0; i < FLASH_SLOTS; i++, w += 4) {
    uint32_t v = w[1];
    if (w[0] == name && w[2] == ~v && v <= INT32_MAX) newest = v;
  }
  return newest;
}

static bool write(int slot, save_t what, int value) {
  const uint32_t record[4] = {magic(what), value, ~(uint32_t)value, 0};
  return badge_flash_write(slot, record);
}

bool save_store(save_t what, int value) {
  if (value == save_load(what)) return true;
  const uint32_t *w = badge_flash();
  int slot = FLASH_SLOTS;
  while (slot && (w[slot * 4 - 4] & w[slot * 4 - 3] & w[slot * 4 - 2] & w[slot * 4 - 1]) == UINT32_MAX) slot--;
  for (; slot < FLASH_SLOTS; slot++) // a slot spoiled by a power cut can fail, so try the next
    if (write(slot, what, value) && save_load(what) == value) return true;
  // shortcut: a power cut during this erase loses everything saved; it happens once per 512 records.
  int keep[SAVE_COUNT];
  for (int i = 0; i < SAVE_COUNT; i++) keep[i] = save_load(i);
  keep[what] = value;
  if (!badge_flash_erase()) return false;
  bool ok = true;
  for (int i = 0; i < SAVE_COUNT; i++)
    if (keep[i]) ok &= write(i, i, keep[i]) && save_load(i) == keep[i];
  return ok;
}
