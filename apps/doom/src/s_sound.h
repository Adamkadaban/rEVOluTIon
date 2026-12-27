// Evo port: the calculator has no speaker.
#ifndef __S_SOUND__
#define __S_SOUND__
#include "sounds.h"
#define S_StartSound(origin, sound)     ((void) (sound))
#define S_StopSound(origin)             ((void) 0)
#define S_StartMusic(music)             ((void) (music))
#define S_ChangeMusic(music, looping)   ((void) (music))
#define S_PauseSound()                  ((void) 0)
#define S_ResumeSound()                 ((void) 0)
#define S_Start()                       ((void) 0)
#endif
