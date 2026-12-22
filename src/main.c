#include <pspkernel.h>
#include <pspctrl.h>
#include <string.h>

#include "player.h"
#include "render.h"
#include "world.h"

PSP_MODULE_INFO("GTA V PORT PSP", 0, 1, 0);
PSP_MAIN_THREAD_ATTR(THREAD_ATTR_USER | THREAD_ATTR_VFPU);

static int exit_callback(int arg1, int arg2, void *common)
{
    (void)arg1; (void)arg2; (void)common;
    sceKernelExitGame();
    return 0;
}

static int callback_thread(SceSize args, void *argp)
{
    int callback_id;
    (void)args; (void)argp;
    callback_id = sceKernelCreateCallback("Exit Callback", exit_callback, 0);
    if (callback_id >= 0) sceKernelRegisterExitCallback(callback_id);
    sceKernelSleepThreadCB();
    return 0;
}

static void setup_callbacks(void)
{
    SceUID thread_id = sceKernelCreateThread(
        "Callback Thread", callback_thread, 0x11, 0xFA0, 0, 0);
    if (thread_id >= 0) sceKernelStartThread(thread_id, 0, 0);
}

int main(void)
{
    Player player;
    GameCamera camera;
    SceCtrlData pad;
    unsigned long long previous_time;
    float accumulator = 0.0f;
    float fps_elapsed = 0.0f;
    float displayed_fps = 0.0f;
    unsigned int fps_frames = 0;
    const float fixed_step = 1.0f / 60.0f;

    setup_callbacks();
    sceCtrlSetSamplingCycle(0);
    sceCtrlSetSamplingMode(PSP_CTRL_MODE_ANALOG);

    player_init(&player);
    camera_init(&camera);
    world_init();
    render_init();

    memset(&pad, 0, sizeof(pad));
    pad.Lx = 128;
    pad.Ly = 128;
    player_update(&player, &camera, &pad, fixed_step);

    previous_time = sceKernelGetSystemTimeWide();

    for (;;) {
        unsigned long long current_time;
        float frame_time;
        float simulation_time;

        sceCtrlPeekBufferPositive(&pad, 1);
        if (pad.Buttons & PSP_CTRL_START) break;

        current_time = sceKernelGetSystemTimeWide();
        frame_time = (float)(current_time - previous_time) / 1000000.0f;
        previous_time = current_time;

        if (frame_time < 0.0f) frame_time = 0.0f;
        fps_elapsed += frame_time;
        ++fps_frames;

        if (fps_elapsed >= 0.5f) {
            displayed_fps = (float)fps_frames / fps_elapsed;
            fps_frames = 0;
            fps_elapsed = 0.0f;
        }

        simulation_time = frame_time;
        if (simulation_time > 0.05f) simulation_time = 0.05f;
        accumulator += simulation_time;

        while (accumulator >= fixed_step) {
            player_update(&player, &camera, &pad, fixed_step);
            accumulator -= fixed_step;
        }

        render_frame(&player, &camera, displayed_fps);
    }

    render_shutdown();
    sceKernelExitGame();
    return 0;
}
