#include "KioskContext.h"
#include <cstdio>
#include <cstdlib>

KioskContext g_ctx;

#ifdef ANBERNIC
void led_set(KioskContext& ctx, int state) {
    if (state == ctx.led_state) return;
    ctx.led_state = state;
    const char* cmd = nullptr;
    switch (state) {
        case 0: cmd = "/opt/muos/script/device/rgb.sh 1 0 0 0 0 0 0 0 &"; break;
        case 1: cmd = "/opt/muos/script/device/rgb.sh 6 128 20 &";          break;
        case 2: cmd = "/opt/muos/script/device/rgb.sh 2 100 255 0 0 &";     break;
        default: return;
    }
    int ret = system(cmd);
    (void)ret;
}

void set_cpu_governor(const char* governor) {
    for (int cpu = 0; cpu < 4; cpu++) {
        char path[64];
        snprintf(path, sizeof(path), "/sys/devices/system/cpu/cpu%d/cpufreq/scaling_governor", cpu);
        FILE* f = fopen(path, "w");
        if (f) {
            fputs(governor, f);
            fclose(f);
        }
    }
}
#endif
