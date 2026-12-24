/**
 * @file producer.c
 * @brief Üretici (Producer) iş parçacığı yaşam döngüsü gerçeklemesi.
 *
 * Sakarya Üniversitesi - Bilgisayar Mühendisliği Bölümü
 * 2026-2027 Güz İşletim Sistemleri Dersi Projesi (Grup 55)
 */

#ifndef _POSIX_C_SOURCE
#define _POSIX_C_SOURCE 200809L
#endif

#include "producer.h"
#include "deadlock.h"

#include <stddef.h>

void *producer_thread_fn(void *arg)
{
    ProducerArgs *pargs = (ProducerArgs *)arg;
    if (pargs == NULL || pargs->spec == NULL || pargs->output_buffer == NULL) {
        return NULL;
    }

    const ThreadSpec *spec = pargs->spec;
    ThreadTracker *tracker = pargs->tracker;
    BoundedBuffer *out_buf = pargs->output_buffer;
    const volatile bool *running = pargs->running;

    /* Kilitlenme tespit ve izleme modülüne bu iş parçacığını bağla */
    if (tracker != NULL && tracker->dl_thread_id >= 0) {
        dl_baglan(tracker->dl_thread_id);
    }

    log_event(LOG_INFO, spec->id,
              "Üretici iş parçacığı başlatıldı (Hedef Tampon: %c, Aralık: %d ms).",
              out_buf->name, spec->interval_ms);

    while (*running && !dl_duruyor_mu()) {
        /* Yapılandırılan üretim aralığı kadar sleep() tabanlı bekleme */
        sleep_ms(spec->interval_ms);

        if (!(*running) || dl_duruyor_mu()) {
            break;
        }

        int item = next_item_id();
        BufferStatus st = buffer_put(out_buf, item, tracker, running);
        if (st == BUF_VICTIM) {
            sleep_ms(2);
            continue;
        }
        if (st != BUF_OK) {
            break;
        }
    }

    log_event(LOG_INFO, spec->id,
              "Üretici iş parçacığı sonlandı (Toplam üretilen öğe: %llu).",
              (unsigned long long)(tracker != NULL ? tracker->items_produced : 0ULL));

    if (tracker != NULL && tracker->dl_thread_id >= 0) {
        dl_ayril();
    }
    return NULL;
}
