// Keeps a few numbers in the last two flash sectors. Records are appended, never overwritten. A full sector is copied
// to the other one, which counts only once its last record is there. So losing power at any time loses nothing older.
#include "badge.h"
#include "games.h"

#define COPIED 0x59504F43 // "COPY": ends a copy; its value grows by one each time, the highest is in use

static const uint32_t magics[SAVE_HOVER] = { // "BUNY", "MAZE", "CHIP", "CTOP", "MOON"
  [SAVE_BUNNY] = 0x594E5542, [SAVE_MAZE] = 0x455A414D, [SAVE_CHIPS] = 0x50494843, [SAVE_CHIPS_BEST] = 0x504F5443,
  [SAVE_MOON] = 0x4E4F4F4D,
};

static uint32_t magic(save_t what) {
  if (what >= SAVE_PATCH_TOP) return 0x00484350 + ((uint32_t)(what - SAVE_PATCH_TOP + 1) << 24); // "PCH" and a number from 1
  if (what >= SAVE_ORB) return 0x0042524F + ((uint32_t)(what - SAVE_ORB + 1) << 24); // "ORB" and a number from 1
  if (what >= SAVE_OWL) return 0x004C574F + ((uint32_t)(what - SAVE_OWL + 1) << 24); // "OWL" and a number from 1
  return what < SAVE_HOVER ? magics[what] : 0x41525648 + ((uint32_t)(what - SAVE_HOVER) << 24); // "HVRA" to "HVRU"
}

static const uint32_t *slot_at(int sector, int slot) { return badge_flash() + (sector * FLASH_SLOTS + slot) * 4; }

static int newest(int sector, uint32_t name) {
  const uint32_t *w = slot_at(sector, 0);
  int value = 0;
  for (int i = 0; i < FLASH_SLOTS; i++, w += 4) {
    uint32_t v = w[1];
    if (w[0] == name && w[2] == ~v && v <= INT32_MAX) value = v;
  }
  return value;
}

// Without any copy it is the last sector, the only one that earlier versions used.
static int in_use(void) { return newest(0, COPIED) <= newest(1, COPIED); }

int save_load(save_t what) { return newest(in_use(), magic(what)); }

static bool write(int sector, int slot, uint32_t name, int value) {
  const uint32_t record[4] = {name, value, ~(uint32_t)value, 0};
  return badge_flash_write(sector * FLASH_SLOTS + slot, record) && newest(sector, name) == value;
}

bool save_store(save_t what, int value) {
  if (value == save_load(what)) return true;
  int from = in_use(), to = !from, slot = FLASH_SLOTS;
  for (; slot; slot--) {
    const uint32_t *w = slot_at(from, slot - 1);
    if ((w[0] & w[1] & w[2] & w[3]) != UINT32_MAX) break;
  }
  for (; slot < FLASH_SLOTS; slot++) // a slot spoiled by a power cut can fail, so try the next
    if (write(from, slot, magic(what), value)) return true;
  if (!badge_flash_erase(to)) return false;
  for (int i = 0; i < SAVE_COUNT; i++) {
    int keep = i == (int)what ? value : newest(from, magic(i));
    if (keep && !write(to, i, magic(i), keep)) return false;
  }
  return write(to, SAVE_COUNT, COPIED, newest(from, COPIED) + 1);
}
