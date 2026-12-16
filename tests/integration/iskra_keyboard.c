#include "machines/iskra1256/keyboard.h"
#include <assert.h>

static void check_key(iskra_keyboard *k, unsigned sw, unsigned value) {
  assert(iskra_keyboard_command(k, 0xd, 0).status == 1);
  assert(iskra_contact(k, sw, true));
  assert(iskra_contact(k, sw, true));
  iskra_reply reply = iskra_keyboard_command(k, 4, 0);
  assert(reply.status == 2 && reply.valid_mask == 255 && reply.data == value);
  assert(!iskra_keyboard_command(k, 4, 0).valid_mask);
  assert(iskra_contact(k, sw, false));
}

int main(void) {
  iskra_keyboard k = {0};
  assert(!iskra_contact(&k, 0, true) && !iskra_contact(&k, 112, true));
  assert(iskra_keyboard_command(&k, 0, 3).status == -1);
  assert(iskra_keyboard_command(&k, 0, 1).status == 2);
  assert(iskra_keyboard_command(&k, 5, 0).status == 0);
  assert(iskra_keyboard_command(&k, 2, 0).status == 2);
  assert(iskra_keyboard_command(&k, 0xd, 0).status == 1);
  assert(iskra_keyboard_command(&k, 4, 0).status == 1);
  iskra_contact(&k, 13, true);
  assert(k.request && iskra_keyboard_command(&k, 0, 1).status == 6);
  assert(iskra_keyboard_command(&k, 4, 0).data == 12 && !k.request);
  iskra_keyboard_command(&k, 0xd, 0);
  iskra_contact(&k, 13, true);
  assert(iskra_keyboard_command(&k, 4, 0).status == 1);
  iskra_contact(&k, 13, false);
  for (unsigned s = 1; s <= 107; s++)
    check_key(&k, s, s - 1);
  iskra_contact(&k, ISKRA_LOCK, true);
  iskra_contact(&k, ISKRA_LOCK, false);
  check_key(&k, 45, 0xac);
  iskra_contact(&k, ISKRA_SHIFT, true);
  check_key(&k, 1, 0x80);
  iskra_contact(&k, ISKRA_SHIFT, false);
  check_key(&k, 1, 0);
  iskra_contact(&k, ISKRA_LAT, true);
  assert(iskra_keyboard_command(&k, 0xf, 0).data == 0x80);
  iskra_contact(&k, ISKRA_RESET, true);
  assert(iskra_reset_pressed(&k));
  assert(iskra_keyboard_command(&k, 1, 0).status == 2);
  assert(!k.selected && iskra_reset_pressed(&k));
  return 0;
}
