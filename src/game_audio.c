#include "game_audio.h"
#include <pspaudio.h>
#include "generated_trevor.h"
#include "runtime_assets.h"

static int gun_channel = -1;
static int footstep_channel = -1;

void game_audio_init(void)
{
    gun_channel = sceAudioChReserve(PSP_AUDIO_NEXT_CHANNEL,
                                    PSP_GUN_AUDIO_SAMPLES,
                                    PSP_AUDIO_FORMAT_MONO);
    footstep_channel = sceAudioChReserve(PSP_AUDIO_NEXT_CHANNEL,
                                         PSP_FOOTSTEP_AUDIO_SAMPLES,
                                         PSP_AUDIO_FORMAT_MONO);
}

void game_audio_play_gun(void)
{
    if (gun_channel >= 0)
        sceAudioOutputPanned(gun_channel, 0x8000, 0x8000, (void *)psp_gun_audio);
}

void game_audio_play_footstep(void)
{
    if (footstep_channel >= 0)
        sceAudioOutputPanned(footstep_channel, 0x6500, 0x6500, (void *)psp_footstep_audio);
}

void game_audio_shutdown(void)
{
    if (gun_channel >= 0) {
        sceAudioChRelease(gun_channel);
        gun_channel = -1;
    }
    if (footstep_channel >= 0) {
        sceAudioChRelease(footstep_channel);
        footstep_channel = -1;
    }
}
