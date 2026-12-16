/*
 * SPDX-FileCopyrightText: The LineageOS Project
 * SPDX-License-Identifier: Apache-2.0
 */

#define LOG_TAG "paneldc"

#include <android/log.h>
#include <fcntl.h>
#include <stdlib.h>
#include <string.h>
#include <unistd.h>

#define ALOGI(...) __android_log_print(ANDROID_LOG_INFO, LOG_TAG, __VA_ARGS__)
#define ALOGW(...) __android_log_print(ANDROID_LOG_WARN, LOG_TAG, __VA_ARGS__)
#define ALOGE(...) __android_log_print(ANDROID_LOG_ERROR, LOG_TAG, __VA_ARGS__)

#include "Panel.h"

/* Atenuacion DC (sin PWM a brillo bajo). El panel la pierde cada vez que se enciende la pantalla
 * (el HAL responde "ok" aunque el panel este apagado y luego la descarta), asi que init lanza esto
 * en cada encendido (debug.tracing.screen_state=2) y se comprueba en panelDC hasta que se aplique. */
#define PANEL_DC_NODE "/sys/devices/platform/soc/5e00000.qcom,mdss_mdp/drm/card0/card0-DSI-1/panelDC"

static int read_dc_node(void) {
    char buf[8] = "";
    int fd = open(PANEL_DC_NODE, O_RDONLY | O_CLOEXEC);
    if (fd < 0) return -1;
    ssize_t n = read(fd, buf, sizeof(buf) - 1);
    close(fd);
    return n > 0 ? atoi(buf) : -1;
}

static int set_dc_mode(int on) {
    for (int i = 0; i < 40; i++) { /* panel recien encendido o servicio aun sin registrar */
        if (panel_get() && panel_call_int(TX_SET_DC_MODE, on)) {
            usleep(100 * 1000);
            int now = read_dc_node();
            if (now == on || now < 0) { /* < 0: nodo ilegible, nos fiamos del HAL */
                ALOGI("atenuacion DC %s (intento %d)", on ? "activada" : "desactivada", i + 1);
                return 0;
            }
        }
        usleep(150 * 1000);
    }
    ALOGE("no se pudo fijar la atenuacion DC");
    return 1;
}

int main(int argc, char** argv) {
    if (argc != 3 || strcmp(argv[1], "-c") != 0) return 2;
    g_class = AIBinder_Class_define(PANEL_DESCRIPTOR, cls_create, cls_destroy, cls_transact);
    if (!g_class) return 1;
    return set_dc_mode(atoi(argv[2]) != 0);
}
