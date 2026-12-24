/**
 * @file utils.c
 * @brief Ortak zamanlama, uyku (sleep), log.h köprüsü ve metrik izleme gerçeklemesi.
 *
 * Sakarya Üniversitesi - Bilgisayar Mühendisliği Bölümü
 * 2026-2027 Güz İşletim Sistemleri Dersi Projesi (Grup 55)
 */

#ifndef _POSIX_C_SOURCE
#define _POSIX_C_SOURCE 200809L
#endif

#include "utils.h"
#include "../log.h"

#include <ctype.h>
#include <errno.h>
#include <pthread.h>
#include <stdarg.h>
#include <stdio.h>
#include <string.h>
#include <unistd.h>

static uint64_t g_start_time_ms = 0;
static pthread_mutex_t g_state_mutex = PTHREAD_MUTEX_INITIALIZER;
static bool g_initialized = false;
static bool g_quiet_mode = false;
static bool g_sync_verbose = true;
static int g_item_sequence = 0;

void utils_init(void)
{
    if (!g_initialized) {
        pthread_mutex_init(&g_state_mutex, NULL);
        g_initialized = true;
    }
    g_item_sequence = 0;
    g_start_time_ms = get_monotonic_ms();
}

void utils_destroy(void)
{
    if (g_initialized) {
        pthread_mutex_destroy(&g_state_mutex);
        g_initialized = false;
    }
}

uint64_t get_monotonic_ms(void)
{
    struct timespec ts;
    if (clock_gettime(CLOCK_MONOTONIC, &ts) != 0) {
        return 0;
    }
    return (uint64_t)ts.tv_sec * 1000ULL + (uint64_t)(ts.tv_nsec / 1000000L);
}

uint64_t get_elapsed_ms(void)
{
    uint64_t now = get_monotonic_ms();
    if (now < g_start_time_ms) {
        return 0;
    }
    return now - g_start_time_ms;
}

void sleep_ms(int ms)
{
    if (ms <= 0) {
        return;
    }

    /* Saniye bileşeni varsa standart sleep(), kalan milisaniye için nanosleep() kullanılır */
    if (ms >= 1000) {
        unsigned int secs = (unsigned int)(ms / 1000);
        sleep(secs);
        ms = ms % 1000;
        if (ms == 0) {
            return;
        }
    }

    struct timespec req;
    struct timespec rem;
    req.tv_sec = 0;
    req.tv_nsec = (long)ms * 1000000L;

    while (nanosleep(&req, &rem) == -1 && errno == EINTR) {
        req = rem;
    }
}

void sleep_seconds(int seconds)
{
    if (seconds <= 0) {
        return;
    }
    unsigned int rem = (unsigned int)seconds;
    while (rem > 0) {
        rem = sleep(rem);
    }
}

int next_item_id(void)
{
    int id;
    pthread_mutex_lock(&g_state_mutex);
    g_item_sequence += 1;
    id = g_item_sequence;
    pthread_mutex_unlock(&g_state_mutex);
    return id;
}

char *str_trim(char *str)
{
    if (str == NULL) {
        return NULL;
    }

    while (*str != '\0' && isspace((unsigned char)*str)) {
        str++;
    }

    if (*str == '\0') {
        return str;
    }

    char *end = str + strlen(str) - 1;
    while (end > str && isspace((unsigned char)*end)) {
        *end = '\0';
        end--;
    }

    return str;
}

int buffer_char_to_index(char c)
{
    if (c >= 'A' && c <= 'Z') {
        return (int)(c - 'A');
    }
    return -1;
}

char buffer_index_to_char(int idx)
{
    if (idx >= 0 && idx < MAX_BUFFER_SLOTS) {
        return (char)('A' + idx);
    }
    return '?';
}

void utils_set_quiet(bool quiet)
{
    g_quiet_mode = quiet;
}

void utils_set_sync_verbose(bool verbose)
{
    g_sync_verbose = verbose;
}

static const char *category_to_event_tag(LogCategory category)
{
    /* log.c içindeki %-14s sütun biçimiyle tam hizalı ASCII olay etiketleri */
    switch (category) {
        case LOG_INFO:     return "BILGI";
        case LOG_PRODUCE:  return "URETIM";
        case LOG_CONSUME:  return "TUKETIM";
        case LOG_SYNC:     return "SENKRON";
        case LOG_DEADLOCK: return "DEADLOCK";
        case LOG_ERROR:    return "HATA";
        default:           return "GENEL";
    }
}

void log_event(LogCategory category, const char *thread_id, const char *fmt, ...)
{
    if (category == LOG_SYNC && !g_sync_verbose) {
        return;
    }

    char msg[512];
    va_list args;
    va_start(args, fmt);
    vsnprintf(msg, sizeof(msg), fmt, args);
    va_end(args);

    const char *tid = (thread_id != NULL && thread_id[0] != '\0') ? thread_id : "SISTEM";

    /* Sessiz modda dahi tüm olaylar log dosyasına yazılır; hata ve deadlock ekrana da basılır */
    int show_on_screen = 1;
    if (g_quiet_mode && category != LOG_ERROR && category != LOG_DEADLOCK) {
        show_on_screen = 0;
    }

    log_yaz(show_on_screen, tid, category_to_event_tag(category), "%s", msg);
}

void tracker_init(ThreadTracker *t, int index, int dl_id, const char *id, ThreadRole role)
{
    if (t == NULL) {
        return;
    }
    memset(t, 0, sizeof(*t));
    t->thread_index = index;
    t->dl_thread_id = dl_id;
    if (id != NULL) {
        strncpy(t->id, id, sizeof(t->id) - 1);
        t->id[sizeof(t->id) - 1] = '\0';
    }
    t->role = role;
}

void tracker_record_wait(ThreadTracker *t, double elapsed_wait_ms, bool was_blocked)
{
    if (t == NULL || elapsed_wait_ms < 0.0) {
        return;
    }
    pthread_mutex_lock(&g_state_mutex);
    t->total_wait_ms += elapsed_wait_ms;
    t->wait_events += 1;
    if (was_blocked) {
        t->total_blocked_ms += elapsed_wait_ms;
    }
    pthread_mutex_unlock(&g_state_mutex);
}

void tracker_record_produced(ThreadTracker *t)
{
    if (t == NULL) {
        return;
    }
    pthread_mutex_lock(&g_state_mutex);
    t->items_produced += 1;
    pthread_mutex_unlock(&g_state_mutex);
}

void tracker_record_consumed(ThreadTracker *t)
{
    if (t == NULL) {
        return;
    }
    pthread_mutex_lock(&g_state_mutex);
    t->items_consumed += 1;
    pthread_mutex_unlock(&g_state_mutex);
}

const char *thread_role_to_str(ThreadRole role)
{
    switch (role) {
        case ROLE_PRODUCER: return "Üretici";
        case ROLE_CONSUMER: return "Tüketici";
        case ROLE_PIPELINE: return "Zincirleme Tüketici-Üretici";
        default:            return "Tanımsız";
    }
}
