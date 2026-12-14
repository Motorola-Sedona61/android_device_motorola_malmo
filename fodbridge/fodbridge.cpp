/*
 * SPDX-FileCopyrightText: The LineageOS Project
 * SPDX-License-Identifier: Apache-2.0
 */

#define LOG_TAG "paneldc"

#include <android/binder_ibinder.h>
#include <android/binder_manager.h>
#include <android/binder_parcel.h>
#include <android/binder_status.h>
#include <android/log.h>
#include <fcntl.h>
#include <stdlib.h>
#include <string.h>
#include <unistd.h>

#define ALOGI(...) __android_log_print(ANDROID_LOG_INFO, LOG_TAG, __VA_ARGS__)
#define ALOGW(...) __android_log_print(ANDROID_LOG_WARN, LOG_TAG, __VA_ARGS__)
#define ALOGE(...) __android_log_print(ANDROID_LOG_ERROR, LOG_TAG, __VA_ARGS__)

#define PANEL_SERVICE "com.motorola.hardware.display.panel.IDisplayPanel/default"
#define PANEL_DESCRIPTOR "com.motorola.hardware.display.panel.IDisplayPanel"
/* IDisplayPanel: setColor=3, setDcMode=4, setMode=5 (BpDisplayPanel::setMode -> transact 5) */
#define TX_SET_DC_MODE 4

static AIBinder_Class* g_class;
static AIBinder* g_panel;

static void* cls_create(void* args) { return args; }
static void cls_destroy(void* data) { (void)data; }
static binder_status_t cls_transact(AIBinder* b, transaction_code_t c, const AParcel* in,
                                    AParcel* out) {
    (void)b; (void)c; (void)in; (void)out;
    return STATUS_UNKNOWN_TRANSACTION;
}

static AIBinder* panel_get(void) {
    if (g_panel) return g_panel;
    AIBinder* b = AServiceManager_checkService(PANEL_SERVICE);
    if (!b) {
        ALOGW("%s no esta disponible", PANEL_SERVICE);
        return NULL;
    }
    if (!AIBinder_associateClass(b, g_class)) {
        ALOGE("el descriptor de %s no coincide", PANEL_SERVICE);
        AIBinder_decStrong(b);
        return NULL;
    }
    g_panel = b;
    return b;
}

static void panel_drop(void) {
    if (g_panel) AIBinder_decStrong(g_panel);
    g_panel = NULL;
}

static bool panel_call_int(transaction_code_t code, int mode) {
    for (int attempt = 0; attempt < 2; attempt++) {
        AIBinder* b = panel_get();
        if (!b) return false;
        AParcel* in = NULL;
        AParcel* out = NULL;
        binder_status_t st = AIBinder_prepareTransaction(b, &in);
        if (st == STATUS_OK) st = AParcel_writeInt32(in, mode);
        if (st == STATUS_OK) {
            st = AIBinder_transact(b, code, &in, &out, 0); /* libera "in" */
        } else if (in) {
            AParcel_delete(in);
        }
        if (st == STATUS_OK) {
            AStatus* status = NULL;
            bool ok = AParcel_readStatusHeader(out, &status) == STATUS_OK && AStatus_isOk(status);
            if (!ok) ALOGW("transaccion %u(%d) rechazada por el servicio del panel", code, mode);
            if (status) AStatus_delete(status);
            AParcel_delete(out);
            return ok;
        }
        if (out) AParcel_delete(out);
        ALOGW("transaccion %u(%d) fallo (%d), reconectando", code, mode, st);
        panel_drop(); /* p.ej. DEAD_OBJECT si el servicio se reinicio */
    }
    return false;
}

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
