/**
 * @file consumer.h
 * @brief Tüketici ve Zincirleme Tüketici-Üretici iş parçacığı yaşam döngüsü arayüzü.
 *
 * Sakarya Üniversitesi - Bilgisayar Mühendisliği Bölümü
 * 2026-2027 Güz İşletim Sistemleri Dersi Projesi (Grup 55)
 */

#ifndef CONSUMER_H
#define CONSUMER_H

#include "buffer.h"
#include "parser.h"

#include <stdbool.h>

/**
 * @brief Tüketici iş parçacığına başlangıçta aktarılan çalışma bağlamı.
 */
typedef struct {
    const ThreadSpec *spec;         /* Yapılandırmadan okunan tüketici parametreleri */
    ThreadTracker *tracker;         /* İş parçacığı durum ve performans izleyicisi */
    BoundedBuffer *input_buffer;    /* Verinin çekileceği ve silineceği kaynak tampon */
    BoundedBuffer *output_buffer;   /* Zincirleme modda (örn. B>C3>A) hedef tampon; yoksa NULL */
    bool deadlock_mode;             /* Deney 3 için zıt sırada kilit edinme modu */
    const volatile bool *running;   /* Uygulamanın aktif çalışma durumu bayrağı */
} ConsumerArgs;

/**
 * @brief POSIX pthread_create() ile başlatılan tüketici iş parçacığı giriş fonksiyonu.
 *
 * Kaynak tampondan veri alır (ve siler), hesaplamayı simüle etmek için belirlenen süre
 * boyunca bekler (sleep_ms). Eğer zincirleme yapılandırılmışsa (örn. B>C3>A), işlediği
 * veriyi hedef tampona aktarır.
 */
void *consumer_thread_fn(void *arg);

#endif /* CONSUMER_H */
