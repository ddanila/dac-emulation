#include "keyboard.h"

static bool held(const iskra_keyboard *k, unsigned sw) {
  return (k->contacts[sw / 8] >> (sw % 8)) & 1;
}

bool iskra_reset_pressed(const iskra_keyboard *k) {
  return held(k, ISKRA_RESET);
}

bool iskra_contact(iskra_keyboard *k, unsigned sw, bool down) {
  if (!sw || sw > ISKRA_LAT)
    return false;
  if (held(k, sw) == down)
    return true;
  k->contacts[sw / 8] ^= 1u << (sw % 8);
  if (!down) {
    if (sw == ISKRA_SHIFT)
      k->locked = false;
  } else if (sw == ISKRA_LOCK) {
    k->locked = true;
  } else if (sw < ISKRA_RESET && k->armed) {
    k->code = (uint8_t)(sw - 1);
    if (held(k, ISKRA_SHIFT) || k->locked)
      k->code |= 0x80;
    k->ready = true;
    k->armed = false;
    k->request = k->irq_enable;
    k->irq_enable = false;
  }
  return true;
}

/* Completed bus transactions, 3.040.259 ТО table 1. No response delay. */
iskra_reply iskra_keyboard_command(iskra_keyboard *k, uint8_t cmd, uint8_t data) {
  if (cmd == 0)
    k->selected = data == 1;
  if (!k->selected)
    return (iskra_reply){.status = -1};
  switch (cmd) {
  case 0:
    return (iskra_reply){.status = k->request ? 6 : 2};
  case 1:
    k->selected = k->armed = k->ready = false;
    k->irq_enable = k->request = k->locked = false;
    k->code = 0;
    break;
  case 2:
    k->irq_enable = true;
    break;
  case 0xd:
    k->armed = true;
    k->ready = k->request = false;
    return (iskra_reply){.status = 1};
  case 4:
    if (k->armed)
      return (iskra_reply){.status = 1};
    if (k->ready) {
      k->ready = k->request = false;
      return (iskra_reply){.status = 2, .data = k->code, .valid_mask = 0xff};
    }
    break;
  case 0xf:
    return (iskra_reply){.status = 2, .data = held(k, ISKRA_LAT) ? 0x80 : 0,
                         .valid_mask = 0x80};
  default:
    return (iskra_reply){.status = 0};
  }
  return (iskra_reply){.status = 2};
}
