// FM music: LOUDNESS songs on an emulated OPL chip. See music.c for its licence.
#pragma once

#define MUSIC_HZ 70                     // music_tick calls per second

void music_reset(int rate);
int music_play(const unsigned char *data, unsigned size);
void music_stop(int fade);              // 0 stops at once, else volume steps per tick
void music_volume(int volume);          // 1..255, or 0 for full volume
int music_playing(void);
int music_looped(void);                 // the song has started over
void music_tick(void);
void music_sample(short out[2]);
