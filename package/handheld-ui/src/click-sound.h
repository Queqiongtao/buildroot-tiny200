#ifndef HANDHELD_CLICK_SOUND_H
#define HANDHELD_CLICK_SOUND_H
#include <stdbool.h>
void click_sound_init(void);
void click_sound_set_enabled(bool enabled);
void click_sound_set_volume(int volume);
void click_sound_play(void);
void click_sound_shutdown(void);
#endif
