/* host/switch/nx_audio.h -- the game's sound straight to the Switch's audio renderer (nx_audio.c). */
#ifndef EIDOS_SWITCH_NX_AUDIO_H
#define EIDOS_SWITCH_NX_AUDIO_H

/* 16-bit samples, `channels` of them interleaved, at `rate` a second; 1: open (paused until nx_audio_resume). */
int nx_audio_open(int rate, int channels);
void nx_audio_close(void);
void nx_audio_resume(void);
/* More sound; 1: taken. */
int nx_audio_put(const void *buf, int len);
/* Bytes not played yet that wait in the ring. */
int nx_audio_queued(void);
void nx_audio_lock(void);
void nx_audio_unlock(void);

#endif
