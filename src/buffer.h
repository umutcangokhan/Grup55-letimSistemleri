/**
 * @file buffer.h
 * @brief Paylaşılan sınırlı tampon (Bounded Buffer), Mutex/Semafor/Koşul senkronizasyonu
 *        ve kilitlenme tespit (deadlock.h) entegrasyonu.
 *
 * Sakarya Üniversitesi - Bilgisayar Mühendisliği Bölümü
 * 2026-2027 Güz İşletim Sistemleri Dersi Projesi (Grup 55)
 *
 * Senkronizasyon ve İzleme Mimarisi:
 *  - mutex          : Kritik bölge karşılıklı dışlama kilidi (dl_kilitle / dl_birak ile izlenir).
 *  - sem_empty      : Tampondaki boş hücre sayısını atomik olarak sayan POSIX semaforu.
 *  - sem_full       : Tampondaki dolu öğe sayısını atomik olarak sayan POSIX semaforu.
 *  - cond_not_full  : Tampon doluyken üreticileri meşgul bekleme yapmadan uyutan ve
 *                     Bekleme Grafiğine (dl_kosul_bekle) kaydeden koşul değişkeni.
 *  - cond_not_empty : Tampon boşken tüketicileri uyutan ve Bekleme Grafiğine kaydeden koşul değişkeni.
 */

#ifndef BUFFER_H
#define BUFFER_H

#ifndef _POSIX_C_SOURCE
#define _POSIX_C_SOURCE 200809L
#endif

#include "common/utils.h"

#include <pthread.h>
#include <semaphore.h>
#include <stdbool.h>
#include <stdint.h>

/**
 * @brief Tampon işlemlerinin dönüş durum kodları.
 */
typedef enum {
    BUF_OK = 0,         /* İşlem başarıyla tamamlandı */
    BUF_SHUTDOWN = 1,   /* Uygulama sonlandırma sinyali nedeniyle beklemeden çıkıldı */
    BUF_VICTIM = 2,     /* Kilitlenme kurtarma modunda kurban seçildi, yeniden denenecek */
    BUF_ERROR = -1      /* Geçersiz parametre veya sistem hatası */
} BufferStatus;

/**
 * @brief Paylaşılan sınırlı tampon (Bounded Buffer) veri yapısı.
 */
typedef struct {
    bool initialized;               /* Tampon kullanımda ve ilklendirilmiş mi? */
    int buffer_idx;                 /* Tampon dizisi indeksi (0='A', 1='B', ...) */
    char name;                      /* Tamponun simgesel adı ('A', 'B', ...) */
    int capacity;                   /* Maksimum öğe kapasitesi */
    int *data;                      /* Dairesel kuyruk veri dizisi */
    int head;                       /* Veri çıkarma (okuma/silme) indeksi */
    int tail;                       /* Veri ekleme (yazma) indeksi */
    int count;                      /* Tampondaki anlık öğe sayısı */

    /* POSIX Senkronizasyon Araçları */
    pthread_mutex_t mutex;          /* Kritik bölge karşılıklı dışlama (mutual exclusion) kilidi */
    sem_t sem_empty;                /* Boş slot sayacı POSIX semaforu */
    sem_t sem_full;                 /* Dolu slot sayacı POSIX semaforu */
    pthread_cond_t cond_not_full;   /* Tamponda boş yer açıldı bildirimi */
    pthread_cond_t cond_not_empty;  /* Tampona yeni veri eklendi bildirimi */

    /* Kilitlenme Tespit Modülü (deadlock.h) Kaynak Kimlikleri */
    int dl_lock_id;                 /* Tampon mutex kilidi kaynak kimliği (örn. "A_kilit") */
    int dl_full_cond_id;            /* Tampon dolu bekleme koşulu kimliği (örn. "A_dolu") */
    int dl_empty_cond_id;           /* Tampon boş bekleme koşulu kimliği (örn. "A_bos") */

    /* İstatistik Sayaçları */
    uint64_t total_pushed;          /* Tampona başlangıçtan beri eklenen toplam öğe sayısı */
    uint64_t total_popped;          /* Tampondan başlangıçtan beri çekilen/silinen toplam öğe sayısı */
} BoundedBuffer;

/**
 * @brief Sınırlı tamponu belirtilen kapasiteyle ilklendirir ve deadlock kaynaklarını kaydeder.
 */
int buffer_init(BoundedBuffer *buf, int buffer_idx, int capacity);

/**
 * @brief Tamponun kullandığı dinamik belleği, mutex, semafor ve koşul değişkenlerini temizler.
 */
void buffer_destroy(BoundedBuffer *buf);

/**
 * @brief Tamponun tamamen dolu olup olmadığını kontrol eder.
 */
bool buffer_is_full(BoundedBuffer *buf);

/**
 * @brief Tamponun tamamen boş olup olmadığını kontrol eder.
 */
bool buffer_is_empty(BoundedBuffer *buf);

/**
 * @brief Tampondaki anlık öğe sayısını döndürür.
 */
int buffer_get_count(BoundedBuffer *buf);

/**
 * @brief Paylaşılan sınırlı tampona güvenli biçimde yeni bir tamsayı öğe ekler.
 */
BufferStatus buffer_put(BoundedBuffer *buf,
                        int item,
                        ThreadTracker *tracker,
                        const volatile bool *running);

/**
 * @brief Paylaşılan sınırlı tampondan güvenli biçimde bir öğe alır ve tampondan siler.
 */
BufferStatus buffer_get(BoundedBuffer *buf,
                        int *out_item,
                        ThreadTracker *tracker,
                        const volatile bool *running);

/**
 * @brief Deney 3 (Kilitlenme) senaryosu için A ve B kilitlerini zıt sırada edinen aktarım.
 */
BufferStatus buffer_transfer_deadlock_prone(BoundedBuffer *src_buf,
                                            BoundedBuffer *dst_buf,
                                            int process_delay_ms,
                                            ThreadTracker *tracker,
                                            const volatile bool *running);

/**
 * @brief Uygulama kapanışında bekleyen tüm üretici ve tüketicileri uyandırır.
 */
void buffer_wake_all(BoundedBuffer *buf);

#endif /* BUFFER_H */
