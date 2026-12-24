/**
 * @file parser.h
 * @brief Yapılandırma dosyası ayrıştırıcısı (Configuration Parser) arayüzü.
 *
 * Sakarya Üniversitesi - Bilgisayar Mühendisliği Bölümü
 * 2026-2027 Güz İşletim Sistemleri Dersi Projesi (Grup 55)
 *
 * Desteklenen yapılandırma biçimi:
 *   A[22]       -> Paylaşılan A tamponunun kapasitesi
 *   B[12]       -> Paylaşılan B tamponunun kapasitesi
 *   t:20        -> Toplam çalışma süresi (saniye)
 *   P1>A        -> P1 üreticisi A tamponuna veri üretir
 *   A>C1        -> C1 tüketicisi A tamponundan veri tüketir
 *   B>C3>A      -> C3 tüketicisi B tamponundan tüketir, işler ve A tamponuna üretir
 *   P1:2        -> P1 iş parçacığının çalışma aralığı (2 ms)
 *   C1:2        -> C1 iş parçacığının çalışma aralığı (2 ms)
 *   // yorum    -> Satır içi ve tam satır açıklamalar yoksayılır
 */

#ifndef PARSER_H
#define PARSER_H

#include "common/utils.h"

#include <stdbool.h>
#include <stddef.h>

/**
 * @brief Yapılandırma dosyasından okunan tekil bir iş parçacığının tanımı.
 */
typedef struct {
    char id[MAX_ID_LEN];     /* İş parçacığı kimliği (örn. "P1", "C3") */
    ThreadRole role;         /* Üretici, Tüketici veya Zincirleme Tüketici-Üretici */
    int input_buffer_idx;    /* Girdi tamponu indeksi (örn. 'A'->0, yoksa -1) */
    int output_buffer_idx;   /* Çıktı tamponu indeksi (örn. 'B'->1, yoksa -1) */
    int interval_ms;         /* Üretim veya tüketim aralığı (milisaniye) */
    bool has_topology;       /* Bağlantı yönü (>) tanımlandı mı? */
    bool has_interval;       /* Zamanlama aralığı (:) tanımlandı mı? */
} ThreadSpec;

/**
 * @brief Ayrıştırılmış tüm simülasyon yapılandırmasını tutan ana yapı.
 */
typedef struct {
    int buffer_capacities[MAX_BUFFER_SLOTS]; /* Tampon boyutları (0 ise ilgili tampon tanımsız) */
    int active_buffer_count;                 /* Tanımlanan aktif tampon sayısı */
    int duration_sec;                    /* Uygulama çalışma süresi (t, saniye cinsinden) */
    ThreadSpec threads[MAX_THREADS];     /* İş parçacığı tanımları listesi */
    int thread_count;                    /* Toplam iş parçacığı sayısı (en az 3 olmalı) */
    bool deadlock_mode;                  /* Yapay kilitlenme (zıt sırada kilit alma) modu */
} SimulationConfig;

/**
 * @brief Yapılandırma nesnesini varsayılan boş değerlerle ilklendirir.
 */
void parser_init_config(SimulationConfig *cfg);

/**
 * @brief Verilen yapılandırma dosyasını okur, ayrıştırır ve tutarlılık kontrollerini yapar.
 *
 * @param filepath      Okunacak yapılandırma dosyasının yolu
 * @param cfg           Doldurulacak yapılandırma yapısı
 * @param err_buf       Hata durumunda Türkçe hata açıklamasının yazılacağı tampon
 * @param err_buf_size  Hata tamponunun boyutu
 * @return Başarılıysa 0, hata oluşursa -1 döner.
 */
int parser_load_file(const char *filepath,
                     SimulationConfig *cfg,
                     char *err_buf,
                     size_t err_buf_size);

/**
 * @brief Yüklenen yapılandırmanın özetini okunaklı Türkçe biçimde ekrana yazdırır.
 */
void parser_print_summary(const SimulationConfig *cfg, const char *filepath);

#endif /* PARSER_H */
