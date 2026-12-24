/**
 * @file consumer.c
 * @brief Tüketici ve Zincirleme Tüketici-Üretici iş parçacığı yaşam döngüsü gerçeklemesi.
 *
 * Sakarya Üniversitesi - Bilgisayar Mühendisliği Bölümü
 * 2026-2027 Güz İşletim Sistemleri Dersi Projesi (Grup 55)
 */

#ifndef _POSIX_C_SOURCE
#define _POSIX_C_SOURCE 200809L
#endif

#include "consumer.h"
#include "deadlock.h"

#include <stddef.h>

void *consumer_thread_fn(void *arg)
{
    ConsumerArgs *cargs = (ConsumerArgs *)arg;
    if (cargs == NULL || cargs->spec == NULL || cargs->input_buffer == NULL) {
        return NULL;
    }

    const ThreadSpec *spec = cargs->spec;
    ThreadTracker *tracker = cargs->tracker;
    BoundedBuffer *in_buf = cargs->input_buffer;
    BoundedBuffer *out_buf = cargs->output_buffer;
    const volatile bool *running = cargs->running;
    bool is_pipeline = (spec->role == ROLE_PIPELINE && out_buf != NULL);

    /* Kilitlenme tespit ve izleme modülüne bu iş parçacığını bağla */
    if (tracker != NULL && tracker->dl_thread_id >= 0) {
        dl_baglan(tracker->dl_thread_id);
    }

    if (is_pipeline) {
        log_event(LOG_INFO, spec->id,
                  "Zincirleme tüketici başlatıldı (%c -> %s -> %c, Süre: %d ms%s).",
                  in_buf->name, spec->id, out_buf->name, spec->interval_ms,
                  cargs->deadlock_mode ? ", Zıt Kilit Sırası" : "");
    } else {
        log_event(LOG_INFO, spec->id,
                  "Tüketici iş parçacığı başlatıldı (Kaynak Tampon: %c, Süre: %d ms).",
                  in_buf->name, spec->interval_ms);
    }

    while (*running && !dl_duruyor_mu()) {
        /* Deney 3: Yapay kilitlenme modunda zıt sırada iç içe kilit alarak aktarım yap */
        if (is_pipeline && cargs->deadlock_mode) {
            BufferStatus st = buffer_transfer_deadlock_prone(in_buf,
                                                             out_buf,
                                                             spec->interval_ms,
                                                             tracker,
                                                             running);
            if (st == BUF_VICTIM) {
                /* Kurtarma (recovery) aktifse kısa geri çekilme sonrası yeniden dene */
                sleep_ms(5);
                continue;
            }
            if (st != BUF_OK) {
                break;
            }
            continue;
        }

        /* 1. Adım: Kaynak tampondan veri al (boşsa bloke ol, aldığında tampondan sil) */
        int item = 0;
        BufferStatus st = buffer_get(in_buf, &item, tracker, running);
        if (st == BUF_VICTIM) {
            sleep_ms(2);
            continue;
        }
        if (st != BUF_OK) {
            break;
        }

        /* 2. Adım: Hesaplama / veri işleme süresini sleep ile simüle et */
        sleep_ms(spec->interval_ms);

        if (!(*running) || dl_duruyor_mu()) {
            break;
        }

        /* 3. Adım: Zincirleme iş parçacığıysa (örn. B>C3>A) işlenen veriyi hedef tampona üret */
        if (is_pipeline) {
            for (;;) {
                st = buffer_put(out_buf, item, tracker, running);
                if (st == BUF_VICTIM) {
                    sleep_ms(2);
                    continue;
                }
                break;
            }
            if (st != BUF_OK) {
                break;
            }
        }
    }

    if (is_pipeline) {
        log_event(LOG_INFO, spec->id,
                  "Zincirleme tüketici sonlandı (Tüketilen: %llu, Aktarılan: %llu).",
                  (unsigned long long)(tracker != NULL ? tracker->items_consumed : 0ULL),
                  (unsigned long long)(tracker != NULL ? tracker->items_produced : 0ULL));
    } else {
        log_event(LOG_INFO, spec->id,
                  "Tüketici iş parçacığı sonlandı (Toplam tüketilen öğe: %llu).",
                  (unsigned long long)(tracker != NULL ? tracker->items_consumed : 0ULL));
    }

    if (tracker != NULL && tracker->dl_thread_id >= 0) {
        dl_ayril();
    }
    return NULL;
}
