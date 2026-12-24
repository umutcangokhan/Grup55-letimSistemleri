/**
 * @file utils.h
 * @brief Ortak yardımcı fonksiyonlar, zamanlama, loglama köprüsü ve iş parçacığı izleme tanımları.
 *
 * Sakarya Üniversitesi - Bilgisayar Mühendisliği Bölümü
 * 2026-2027 Güz İşletim Sistemleri Dersi Projesi (Grup 55)
 *
 * Bu modül; çekirdek tampon, üretici, tüketici ve yapılandırma ayrıştırıcısı ile
 * loglama (log.h) ve kilitlenme tespit (deadlock.h) modülleri arasındaki ortak
 * zamanlama, uyku (sleep) ve veri yapılarını sağlar.
 */

#ifndef COMMON_UTILS_H
#define COMMON_UTILS_H

#ifndef _POSIX_C_SOURCE
#define _POSIX_C_SOURCE 200809L
#endif

#include <stdbool.h>
#include <stddef.h>
#include <stdint.h>
#include <time.h>

/* Sistem genelinde kullanılan üst sınır ve varsayılan sabitler (DL_MAX=64 ile uyumlu) */
#define MAX_BUFFERS            20   /* Aktif paylaşılan tampon üst sınırı (her tampon 3 kaynak kullanır) */
#define MAX_BUFFER_SLOTS       26   /* 'A'..'Z' harf indeksleme tablosu boyutu */
#define MAX_THREADS            64   /* Desteklenen maksimum eşzamanlı iş parçacığı sayısı (DL_MAX) */
#define MAX_ID_LEN             16   /* İş parçacığı kimliği maksimum uzunluğu (örn. "P1", "C10") */
#define MAX_LINE_LEN           256  /* Yapılandırma dosyası maksimum satır uzunluğu */
#define DEFAULT_INTERVAL_MS    10   /* Süresi belirtilmeyen iş parçacıkları için varsayılan aralık (ms) */

/**
 * @brief İş parçacığının sistemdeki görev rolü.
 */
typedef enum {
    ROLE_NONE = 0,      /* Henüz atanmamış rol */
    ROLE_PRODUCER,      /* Yalnızca veri üreten iş parçacığı (örn. P1>A) */
    ROLE_CONSUMER,      /* Yalnızca veri tüketen iş parçacığı (örn. A>C1) */
    ROLE_PIPELINE       /* Bir tampondan tüketip diğerine üreten iş parçacığı (örn. B>C3>A) */
} ThreadRole;

/**
 * @brief Log mesajı kategorileri (log.h modülüne yönlendirilir).
 */
typedef enum {
    LOG_INFO = 0,   /* Sistem yaşam döngüsü ve bilgilendirme mesajları */
    LOG_PRODUCE,    /* Üreticilerin öğe üretmesi olayları */
    LOG_CONSUME,    /* Tüketicilerin öğe tüketmesi olayları */
    LOG_SYNC,       /* Mutex kilit alma/bırakma ve tampon bekleme olayları */
    LOG_DEADLOCK,   /* Kilitlenme (deadlock) ve kaynak çekişmesi uyarıları */
    LOG_ERROR       /* Hata mesajları */
} LogCategory;

/**
 * @brief Her bir iş parçacığının çalışma zamanı kimlik ve üretim/tüketim sayaç yapısı.
 */
typedef struct {
    int thread_index;             /* Sistem dizisindeki sıra numarası (0..thread_count-1) */
    int dl_thread_id;             /* deadlock.h (dl_is_parcacigi_ekle) tarafından atanan kimlik */
    char id[MAX_ID_LEN];          /* Yapılandırmadaki iş parçacığı kimliği (örn. "P1", "C3") */
    ThreadRole role;              /* İş parçacığı rolü (Üretici / Tüketici / Zincirleme) */

    /* Performans analizi ve özet raporlama sayaçları */
    uint64_t items_produced;      /* Bu iş parçacığının tamponlara eklediği toplam öğe sayısı */
    uint64_t items_consumed;      /* Bu iş parçacığının tamponlardan tükettiği toplam öğe sayısı */
    uint64_t wait_events;         /* Toplam senkronizasyon bekleme olayı sayısı */
    double total_wait_ms;         /* Senkronizasyon araçlarında geçirilen toplam bekleme süresi (ms) */
    double total_blocked_ms;      /* Tampon dolu/boş veya çekişmede bloke kalınan süre (ms) */
} ThreadTracker;

/* --- Yaşam Döngüsü ve Zamanlama Fonksiyonları --- */

void utils_init(void);
void utils_destroy(void);
uint64_t get_monotonic_ms(void);
uint64_t get_elapsed_ms(void);
void sleep_ms(int ms);
void sleep_seconds(int seconds);
int next_item_id(void);

/* --- Dizgi ve Tampon İndeks Yardımcıları --- */

char *str_trim(char *str);
int buffer_char_to_index(char c);
char buffer_index_to_char(int idx);

/* --- Loglama Köprüsü Fonksiyonları --- */

void utils_set_quiet(bool quiet);
void utils_set_sync_verbose(bool verbose);
void log_event(LogCategory category, const char *thread_id, const char *fmt, ...);

/* --- İş Parçacığı Sayaç ve Metrik Fonksiyonları --- */

void tracker_init(ThreadTracker *t, int index, int dl_id, const char *id, ThreadRole role);
void tracker_record_wait(ThreadTracker *t, double elapsed_wait_ms, bool was_blocked);
void tracker_record_produced(ThreadTracker *t);
void tracker_record_consumed(ThreadTracker *t);
const char *thread_role_to_str(ThreadRole role);

#endif /* COMMON_UTILS_H */
