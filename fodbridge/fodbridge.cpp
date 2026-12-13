/*
 * SPDX-FileCopyrightText: The LineageOS Project
 * SPDX-License-Identifier: Apache-2.0
 *
 * fodbridge: puente del sensor de huella optico (JIIOV, bajo la pantalla) de malmo.
 *
 * El HAL de huella (android.hardware.biometrics.fingerprint@2.1-service-jv) declara
 * halHandlesDisplayTouches=true, asi que el framework no le envia onPointerDown: espera que el
 * driver anc_fps_mmi le avise del dedo por netlink. En stock lo hace Motorola; aqui lo hace este
 * servicio:
 *
 *  - El dedo lo indica SystemUI con sys.udfps.touch (1 = dedo sobre el sensor, 0 = fuera). Solo
 *    lo pone a 1 desde UdfpsController.onFingerDown, que solo ocurre si el overlay acepta el toque:
 *    hay huellas registradas, hay una lectura en curso y no hay cortina, QS ni PIN encima. Antes
 *    se usaban las teclas FOD de goodix_ts (BTN_TRIGGER_HAPPY1/2), que llegan siempre que se toca
 *    la zona y encendian el HBM en cualquier pantalla.
 *  - Al apoyar el dedo enciende el HBM local del panel (IDisplayPanel.setMode(4) -> HBM=2,
 *    solo la zona del sensor) y escribe "touch_down" en el sysfs netlink_event del driver.
 *  - El panel corta el contacto cada 0,1-1,3 s aunque el dedo siga quieto: "touch_up" solo se
 *    envia si el dedo no vuelve en DEBOUNCE ms.
 *  - El HBM se apaga HBM_MS despues de apoyar el dedo (la captura tarda ~0,25 s) o al levantarlo.
 *  - Ademas el overlay tiene que estar en pantalla (sys.udfps.active=1); vacia o 0 = se ignora.
 *  - Solo arranca en unidades con sensor JIIOV (vendor.hw.fps.ident=jiiov, ver fodbridge.rc): el
 *    HAL de Goodix gestiona solo el HBM y el toque (/sys/class/touchscreen/primary/fp_event).
 */

#define LOG_TAG "fodbridge"

#include <android/binder_ibinder.h>
#include <android/binder_manager.h>
#include <android/binder_parcel.h>
#include <android/binder_status.h>
#include <android/log.h>
#include <dirent.h>
#include <errno.h>
#include <fcntl.h>
#include <getopt.h>
#include <linux/input.h>
#include <poll.h>
#include <pthread.h>
#include <signal.h>
#include <stdbool.h>
#include <stdint.h>
#include <stdio.h>
#include <stdlib.h>
#include <string.h>
#include <sys/ioctl.h>
#include <sys/system_properties.h>
#include <sys/timerfd.h>
#include <unistd.h>

#define ALOGD(...) do { if (g_verbose) __android_log_print(ANDROID_LOG_DEBUG, LOG_TAG, __VA_ARGS__); } while (0)
#define ALOGI(...) __android_log_print(ANDROID_LOG_INFO, LOG_TAG, __VA_ARGS__)
#define ALOGW(...) __android_log_print(ANDROID_LOG_WARN, LOG_TAG, __VA_ARGS__)
#define ALOGE(...) __android_log_print(ANDROID_LOG_ERROR, LOG_TAG, __VA_ARGS__)

#define PANEL_SERVICE "com.motorola.hardware.display.panel.IDisplayPanel/default"
#define PANEL_DESCRIPTOR "com.motorola.hardware.display.panel.IDisplayPanel"
/* IDisplayPanel: setColor=3, setDcMode=4, setMode=5 (BpDisplayPanel::setMode -> transact 5) */
#define TX_SET_DC_MODE 4
#define TX_SET_MODE 5
#define PANEL_MODE_OFF 0

#define NETLINK_EVENT "/sys/devices/platform/soc/soc:jiiov_fp/netlink_event"
#define TOUCH_PROP "sys.udfps.touch"
#define ACTIVE_PROP "sys.udfps.active"
#define KEY_FOD_DOWN BTN_TRIGGER_HAPPY1
#define KEY_FOD_UP BTN_TRIGGER_HAPPY2
/* Con la pantalla apagada el tactil esta en modo gesto ("zero tap", ver fodbridge.rc). El dedo
 * llega como el sensor de Motorola dt-gesture (com.motorola.sensor.double_tap, data[0] 2 = dedo,
 * 3 = fuera), que consume el HAL de sensores: el dispositivo de entrada "double-tap" no sirve. Un
 * proceso de vendor no puede usar la API de sensores, asi que SystemUI escucha el sensor y
 * publica ZT_PROP (1 = dedo, 0 = fuera). Un hilo lo traduce a eventos sinteticos en una pipe. */
#define ZT_PROP "sys.udfps.zt"
#define KEY_ZT_DOWN BTN_TRIGGER_HAPPY4
#define KEY_ZT_UP BTN_TRIGGER_HAPPY5

static int g_hbm_mode = 4;      /* 4 = HBM local (HBM=2); 3 = HBM global (HBM=1) */
static int g_hbm_ms = 400;
static int g_debounce_ms = 150;
static bool g_verbose = false;

static AIBinder_Class* g_class;
static AIBinder* g_panel;
static volatile sig_atomic_t g_stop;

/* ---- IDisplayPanel (cliente binder minimo, sin la biblioteca AIDL de Motorola) ---- */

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

static bool panel_set_mode(int mode) { return panel_call_int(TX_SET_MODE, mode); }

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

/* ---- driver JIIOV (netlink) y senal de SystemUI ---- */

static void netlink_send(const char* event) {
    int fd = open(NETLINK_EVENT, O_WRONLY | O_CLOEXEC);
    if (fd < 0) {
        ALOGE("no se puede abrir %s: %s", NETLINK_EVENT, strerror(errno));
        return;
    }
    if (write(fd, event, strlen(event)) < 0) {
        ALOGE("no se puede escribir %s: %s", event, strerror(errno));
    }
    close(fd);
    ALOGD("%s", event);
}

static bool udfps_active(void) {
    char value[PROP_VALUE_MAX] = "";
    __system_property_get(ACTIVE_PROP, value);
    /* Solo "1": vacia significa que SystemUI nunca mostro el sensor (p. ej. sin huellas). */
    return strcmp(value, "1") == 0;
}

/* ---- propiedades de SystemUI -> eventos sinteticos ----
 * Un hilo por propiedad espera sus cambios y escribe eventos de tecla en una pipe que el bucle
 * principal lee con poll(), igual que si fuera un dispositivo de entrada. */

struct prop_watch {
    const char* name;
    int key_down;
    int key_up;
    int pipe[2];
};

static void prop_emit(struct prop_watch* w, int code) {
    struct input_event ev;
    memset(&ev, 0, sizeof(ev));
    ev.type = EV_KEY;
    ev.code = code;
    ev.value = 1;
    if (write(w->pipe[1], &ev, sizeof(ev)) < 0) { /* pipe llena: se pierde el evento */ }
}

static void* prop_thread(void* arg) {
    struct prop_watch* w = (struct prop_watch*)arg;
    const prop_info* pi = NULL;
    uint32_t serial = 0;
    char last = '0';
    while (!g_stop) {
        if (!pi) {
            pi = __system_property_find(w->name);
            if (!pi) {
                /* la propiedad aun no existe: esperar a que cambie cualquiera */
                uint32_t any = 0;
                __system_property_wait(NULL, __system_property_area_serial(), &any, NULL);
                continue;
            }
        }
        uint32_t new_serial = 0;
        if (!__system_property_wait(pi, serial, &new_serial, NULL)) continue;
        serial = new_serial;
        char value[PROP_VALUE_MAX] = "";
        __system_property_read(pi, NULL, value);
        if (value[0] == last) continue;
        last = value[0];
        if (value[0] == '1') prop_emit(w, w->key_down);
        else if (value[0] == '0') prop_emit(w, w->key_up);
    }
    return NULL;
}

static int prop_start(struct prop_watch* w) {
    if (pipe2(w->pipe, O_CLOEXEC | O_NONBLOCK) < 0) return -1;
    pthread_t th;
    if (pthread_create(&th, NULL, prop_thread, w) != 0) return -1;
    pthread_detach(th);
    return w->pipe[0];
}

static void timer_arm(int tfd, int ms) {
    struct itimerspec its;
    memset(&its, 0, sizeof(its));
    its.it_value.tv_sec = ms / 1000;
    its.it_value.tv_nsec = (long)(ms % 1000) * 1000000L;
    timerfd_settime(tfd, 0, &its, NULL); /* ms = 0 lo desarma */
}

static void timer_ack(int tfd) {
    uint64_t expirations;
    if (read(tfd, &expirations, sizeof(expirations)) < 0) { /* nada */ }
}

static void on_signal(int sig) { (void)sig; g_stop = 1; }

static void usage(const char* prog) {
    fprintf(stderr,
            "Uso: %s [-m modo_hbm] [-t hbm_ms] [-d debounce_ms] [-v] | -c 0|1\n"
            "  -c  solo fija la atenuacion DC del panel (1 = activada) y sale\n"
            "  -m  modo de IDisplayPanel.setMode al apoyar el dedo (4 = HBM local, 3 = global)\n"
            "  -t  ms que dura el HBM tras apoyar el dedo (por defecto 400)\n"
            "  -d  ms sin dedo antes de enviar touch_up (por defecto 150)\n"
            "  -v  log detallado\n", prog);
}

int main(int argc, char** argv) {
    int opt;
    int dc_mode = -1;
    while ((opt = getopt(argc, argv, "c:m:t:d:vh")) != -1) {
        switch (opt) {
            case 'c': dc_mode = atoi(optarg) ? 1 : 0; break;
            case 'm': g_hbm_mode = atoi(optarg); break;
            case 't': g_hbm_ms = atoi(optarg); break;
            case 'd': g_debounce_ms = atoi(optarg); break;
            case 'v': g_verbose = true; break;
            default: usage(argv[0]); return opt == 'h' ? 0 : 2;
        }
    }

    struct sigaction sa;
    memset(&sa, 0, sizeof(sa));
    sa.sa_handler = on_signal;
    sigaction(SIGTERM, &sa, NULL);
    sigaction(SIGINT, &sa, NULL);

    g_class = AIBinder_Class_define(PANEL_DESCRIPTOR, cls_create, cls_destroy, cls_transact);
    if (!g_class) {
        ALOGE("no se pudo definir la clase binder");
        return 1;
    }
    if (dc_mode >= 0) return set_dc_mode(dc_mode);

    panel_get(); /* conexion anticipada; si aun no esta, se reintenta en cada toque */

    int t_up = timerfd_create(CLOCK_MONOTONIC, TFD_CLOEXEC | TFD_NONBLOCK);
    int t_hbm = timerfd_create(CLOCK_MONOTONIC, TFD_CLOEXEC | TFD_NONBLOCK);
    if (t_up < 0 || t_hbm < 0) {
        ALOGE("timerfd_create: %s", strerror(errno));
        return 1;
    }

    ALOGI("iniciado: modo_hbm=%d hbm_ms=%d debounce_ms=%d", g_hbm_mode, g_hbm_ms, g_debounce_ms);

    enum State { ST_UP, ST_DOWN, ST_PENDING_UP } state = ST_UP;
    bool hbm_on = false;
    /* in[0] = sys.udfps.touch (pantalla encendida), in[1] = sys.udfps.zt (pantalla apagada) */
    static struct prop_watch watch[2] = {
        {TOUCH_PROP, KEY_FOD_DOWN, KEY_FOD_UP, {-1, -1}},
        {ZT_PROP, KEY_ZT_DOWN, KEY_ZT_UP, {-1, -1}},
    };
    const char* in_name[2] = {TOUCH_PROP, ZT_PROP};
    int in[2] = {-1, -1};
    for (int k = 0; k < 2; k++) {
        in[k] = prop_start(&watch[k]);
        if (in[k] < 0) ALOGE("no se pudo vigilar %s: %s", in_name[k], strerror(errno));
        else ALOGI("vigilando %s", in_name[k]);
    }
    if (in[0] < 0) return 1;

    while (!g_stop) {
        struct pollfd fds[4] = {
            {.fd = in[0], .events = POLLIN, .revents = 0},
            {.fd = in[1], .events = POLLIN, .revents = 0}, /* fd -1: poll lo ignora */
            {.fd = t_up, .events = POLLIN, .revents = 0},
            {.fd = t_hbm, .events = POLLIN, .revents = 0},
        };
        if (poll(fds, 4, -1) < 0) {
            if (errno == EINTR) continue;
            ALOGE("poll: %s", strerror(errno));
            break;
        }

        for (int k = 0; k < 2; k++) {
            if (in[k] < 0) continue;
            if (fds[k].revents & (POLLERR | POLLHUP | POLLNVAL)) {
                ALOGW("se perdio %s", in_name[k]);
                close(in[k]);
                in[k] = -1;
                continue;
            }
            if (!(fds[k].revents & POLLIN)) continue;
            const int key_down = k == 0 ? KEY_FOD_DOWN : KEY_ZT_DOWN;
            const int key_up = k == 0 ? KEY_FOD_UP : KEY_ZT_UP;
            struct input_event evs[64];
            ssize_t n;
            while ((n = read(in[k], evs, sizeof(evs))) > 0) {
                for (size_t i = 0; i < (size_t)n / sizeof(evs[0]); i++) {
                    const struct input_event* ev = &evs[i];
                    if (ev->type != EV_KEY || ev->value != 1) continue;
                    if (ev->code == key_down) {
                        if (state == ST_UP) {
                            if (!udfps_active()) {
                                ALOGD("dedo ignorado: no hay lectura en curso");
                                continue;
                            }
                            if (!hbm_on) hbm_on = panel_set_mode(g_hbm_mode);
                            netlink_send("touch_down");
                            timer_arm(t_hbm, g_hbm_ms);
                            state = ST_DOWN;
                        } else if (state == ST_PENDING_UP) {
                            timer_arm(t_up, 0); /* corte del tactil: el dedo sigue */
                            state = ST_DOWN;
                            ALOGD("corte ignorado");
                        }
                    } else if (ev->code == key_up && state == ST_DOWN) {
                        state = ST_PENDING_UP;
                        timer_arm(t_up, g_debounce_ms);
                    }
                }
            }
            if (n < 0 && errno != EAGAIN && errno != EINTR) {
                ALOGW("lectura de %s: %s", in_name[k], strerror(errno));
                close(in[k]);
                in[k] = -1;
            }
        }

        if (fds[2].revents & POLLIN) {
            timer_ack(t_up);
            if (state == ST_PENDING_UP) {
                netlink_send("touch_up");
                state = ST_UP;
                if (hbm_on) {
                    panel_set_mode(PANEL_MODE_OFF);
                    hbm_on = false;
                    timer_arm(t_hbm, 0);
                }
            }
        }

        if (fds[3].revents & POLLIN) {
            timer_ack(t_hbm);
            if (hbm_on) {
                panel_set_mode(PANEL_MODE_OFF);
                hbm_on = false;
            }
        }
    }

    if (hbm_on) panel_set_mode(PANEL_MODE_OFF);
    panel_drop();
    ALOGI("detenido");
    return 0;
}
