/**
 * @file producer.h
 * @brief Üretici (Producer) iş parçacığı yaşam döngüsü arayüzü.
 *
 * Sakarya Üniversitesi - Bilgisayar Mühendisliği Bölümü
 * 2026-2027 Güz İşletim Sistemleri Dersi Projesi (Grup 55)
 */

#ifndef PRODUCER_H
#define PRODUCER_H

#include "buffer.h"
#include "parser.h"

#include <stdbool.h>

/**
 * @brief Üretici iş parçacığına başlangıçta aktarılan çalışma bağlamı.
 */
typedef struct {
    const ThreadSpec *spec;         /* Yapılandırmadan okunan üretici parametreleri */
    ThreadTracker *tracker;         /* İş parçacığı durum ve performans izleyicisi */
    BoundedBuffer *output_buffer;   /* Üretilen tamsayıların ekleneceği paylaşılan tampon */
    const volatile bool *running;   /* Uygulamanın aktif çalışma durumu bayrağı */
} ProducerArgs;

/**
 * @brief POSIX pthread_create() ile başlatılan üretici iş parçacığı giriş fonksiyonu.
 *
 * Belirlenen aralıklarla (sleep_ms) tamsayı üretir ve hedef sınırlı tampona ekler.
 * Tampon doluysa boş yer açılana veya süre dolana kadar bloke olur.
 */
void *producer_thread_fn(void *arg);

#endif /* PRODUCER_H */
