/**
 * @file buffer.c
 * @brief Paylaşılan sınırlı tampon, Mutex/Semafor senkronizasyonu ve deadlock.h entegrasyonu.
 *
 * Sakarya Üniversitesi - Bilgisayar Mühendisliği Bölümü
 * 2026-2027 Güz İşletim Sistemleri Dersi Projesi (Grup 55)
 */

#ifndef _POSIX_C_SOURCE
#define _POSIX_C_SOURCE 200809L
#endif

#include "buffer.h"
#include "deadlock.h"
#include "log.h"

#include <stdio.h>
#include <stdlib.h>
#include <string.h>

/* dl_kosul_bekle için engel kontrol fonksiyonları (1 dönerse beklemeye devam eder) */
static int engel_tampon_dolu(void *arg)
{
    const BoundedBuffer *buf = (const BoundedBuffer *)arg;
    return (buf->count >= buf->capacity) ? 1 : 0;
}

static int engel_tampon_bos(void *arg)
{
    const BoundedBuffer *buf = (const BoundedBuffer *)arg;
    return (buf->count <= 0) ? 1 : 0;
}

int buffer_init(BoundedBuffer *buf, int buffer_idx, int capacity)
{
    if (buf == NULL || buffer_idx < 0 || buffer_idx >= MAX_BUFFER_SLOTS || capacity <= 0) {
        return -1;
    }

    memset(buf, 0, sizeof(*buf));
    buf->data = (int *)calloc((size_t)capacity, sizeof(int));
    if (buf->data == NULL) {
        return -1;
    }

    if (pthread_mutex_init(&buf->mutex, NULL) != 0) {
        free(buf->data);
        buf->data = NULL;
        return -1;
    }

    /* POSIX sayma semaforlarını ilklendir (sem_empty = capacity, sem_full = 0) */
    if (sem_init(&buf->sem_empty, 0, (unsigned int)capacity) != 0) {
        pthread_mutex_destroy(&buf->mutex);
        free(buf->data);
        buf->data = NULL;
        return -1;
    }

    if (sem_init(&buf->sem_full, 0, 0U) != 0) {
        sem_destroy(&buf->sem_empty);
        pthread_mutex_destroy(&buf->mutex);
        free(buf->data);
        buf->data = NULL;
        return -1;
    }

    if (pthread_cond_init(&buf->cond_not_full, NULL) != 0) {
        sem_destroy(&buf->sem_full);
        sem_destroy(&buf->sem_empty);
        pthread_mutex_destroy(&buf->mutex);
        free(buf->data);
        buf->data = NULL;
        return -1;
    }

    if (pthread_cond_init(&buf->cond_not_empty, NULL) != 0) {
        pthread_cond_destroy(&buf->cond_not_full);
        sem_destroy(&buf->sem_full);
        sem_destroy(&buf->sem_empty);
        pthread_mutex_destroy(&buf->mutex);
        free(buf->data);
        buf->data = NULL;
        return -1;
    }

    buf->buffer_idx = buffer_idx;
    buf->name = buffer_index_to_char(buffer_idx);
    buf->capacity = capacity;
    buf->head = 0;
    buf->tail = 0;
    buf->count = 0;
    buf->total_pushed = 0;
    buf->total_popped = 0;

    /* Kilitlenme izleme modülüne (deadlock.h) bu tamponun kilit ve koşul kaynaklarını kaydet */
    char res_name[24];
    snprintf(res_name, sizeof(res_name), "%c_kilit", buf->name);
    buf->dl_lock_id = dl_kaynak_ekle(res_name);

    snprintf(res_name, sizeof(res_name), "%c_dolu", buf->name);
    buf->dl_full_cond_id = dl_kaynak_ekle(res_name);

    snprintf(res_name, sizeof(res_name), "%c_bos", buf->name);
    buf->dl_empty_cond_id = dl_kaynak_ekle(res_name);

    if (buf->dl_lock_id < 0 || buf->dl_full_cond_id < 0 || buf->dl_empty_cond_id < 0) {
        pthread_cond_destroy(&buf->cond_not_empty);
        pthread_cond_destroy(&buf->cond_not_full);
        sem_destroy(&buf->sem_full);
        sem_destroy(&buf->sem_empty);
        pthread_mutex_destroy(&buf->mutex);
        free(buf->data);
        buf->data = NULL;
        return -1;
    }

    buf->initialized = true;
    return 0;
}

void buffer_destroy(BoundedBuffer *buf)
{
    if (buf == NULL || !buf->initialized) {
        return;
    }

    pthread_cond_destroy(&buf->cond_not_empty);
    pthread_cond_destroy(&buf->cond_not_full);
    sem_destroy(&buf->sem_full);
    sem_destroy(&buf->sem_empty);
    pthread_mutex_destroy(&buf->mutex);

    free(buf->data);
    buf->data = NULL;
    buf->initialized = false;
}

bool buffer_is_full(BoundedBuffer *buf)
{
    if (buf == NULL || !buf->initialized) {
        return false;
    }
    int empty_slots = 0;
    if (sem_getvalue(&buf->sem_empty, &empty_slots) == 0) {
        return empty_slots <= 0;
    }
    return buf->count >= buf->capacity;
}

bool buffer_is_empty(BoundedBuffer *buf)
{
    if (buf == NULL || !buf->initialized) {
        return true;
    }
    int full_slots = 0;
    if (sem_getvalue(&buf->sem_full, &full_slots) == 0) {
        return full_slots <= 0;
    }
    return buf->count == 0;
}

int buffer_get_count(BoundedBuffer *buf)
{
    if (buf == NULL || !buf->initialized) {
        return 0;
    }
    int full_slots = 0;
    if (sem_getvalue(&buf->sem_full, &full_slots) == 0) {
        return full_slots;
    }
    return buf->count;
}

BufferStatus buffer_put(BoundedBuffer *buf,
                        int item,
                        ThreadTracker *tracker,
                        const volatile bool *running)
{
    if (buf == NULL || !buf->initialized) {
        return BUF_ERROR;
    }
    if ((running != NULL && !(*running)) || dl_duruyor_mu()) {
        return BUF_SHUTDOWN;
    }

    const char *tid = (tracker != NULL) ? tracker->id : "URETICI";
    double t0 = log_zaman_ms();

    /* 1. Adım: Kritik bölge kilidini deadlock izleme modülü üzerinden edin */
    int rc = dl_kilitle(&buf->mutex, buf->dl_lock_id);
    if (rc != DL_TAMAM) {
        tracker_record_wait(tracker, log_zaman_ms() - t0, true);
        return (rc == DL_KURBAN) ? BUF_VICTIM : BUF_SHUTDOWN;
    }

    log_event(LOG_SYNC, tid, "İş parçacığı %s, %c_kilit kilidini aldı.", tid, buf->name);

    /* 2. Adım: Tampon doluysa boş yer açılana kadar bloke ol (busy-wait yapılmaz) */
    bool had_to_wait_full = (buf->count >= buf->capacity);
    if (had_to_wait_full) {
        log_event(LOG_SYNC, tid,
                  "%c tamponu DOLU (%d/%d); iş parçacığı %s boş yer bekliyor.",
                  buf->name, buf->count, buf->capacity, tid);
        rc = dl_kosul_bekle(&buf->cond_not_full,
                            &buf->mutex,
                            buf->dl_lock_id,
                            buf->dl_full_cond_id,
                            engel_tampon_dolu,
                            buf);
        if (rc != DL_TAMAM || (running != NULL && !(*running)) || dl_duruyor_mu()) {
            /* dl_kosul_bekle her durumda mutex kilidi elde tutularak döner */
            dl_birak(&buf->mutex, buf->dl_lock_id);
            log_event(LOG_SYNC, tid, "İş parçacığı %s, %c_kilit kilidini bıraktı.", tid, buf->name);
            tracker_record_wait(tracker, log_zaman_ms() - t0, true);
            return (rc == DL_KURBAN) ? BUF_VICTIM : BUF_SHUTDOWN;
        }
    }

    double wait_elapsed = log_zaman_ms() - t0;
    tracker_record_wait(tracker, wait_elapsed, had_to_wait_full || wait_elapsed >= 0.5);

    /* 3. Adım: Kritik Bölge - POSIX semafor sayaçlarını ve dairesel kuyruğu güncelle */
    sem_trywait(&buf->sem_empty);
    buf->data[buf->tail] = item;
    buf->tail = (buf->tail + 1) % buf->capacity;
    buf->count += 1;
    buf->total_pushed += 1;
    int current_count = buf->count;
    sem_post(&buf->sem_full);

    tracker_record_produced(tracker);

    log_event(LOG_PRODUCE, tid,
              "%c tamponuna veri eklendi -> Öğe: %d (Doluluk: %d/%d)",
              buf->name, item, current_count, buf->capacity);

    /* 4. Adım: Bekleyen tüketicileri uyandır ve kritik bölge kilidini bırak */
    pthread_cond_signal(&buf->cond_not_empty);
    dl_birak(&buf->mutex, buf->dl_lock_id);
    log_event(LOG_SYNC, tid, "İş parçacığı %s, %c_kilit kilidini bıraktı.", tid, buf->name);

    return BUF_OK;
}

BufferStatus buffer_get(BoundedBuffer *buf,
                        int *out_item,
                        ThreadTracker *tracker,
                        const volatile bool *running)
{
    if (buf == NULL || !buf->initialized || out_item == NULL) {
        return BUF_ERROR;
    }
    if ((running != NULL && !(*running)) || dl_duruyor_mu()) {
        return BUF_SHUTDOWN;
    }

    const char *tid = (tracker != NULL) ? tracker->id : "TUKETICI";
    double t0 = log_zaman_ms();

    /* 1. Adım: Kritik bölge kilidini deadlock izleme modülü üzerinden edin */
    int rc = dl_kilitle(&buf->mutex, buf->dl_lock_id);
    if (rc != DL_TAMAM) {
        tracker_record_wait(tracker, log_zaman_ms() - t0, true);
        return (rc == DL_KURBAN) ? BUF_VICTIM : BUF_SHUTDOWN;
    }

    log_event(LOG_SYNC, tid, "İş parçacığı %s, %c_kilit kilidini aldı.", tid, buf->name);

    /* 2. Adım: Tampon boşsa veri üretilene kadar bloke ol (busy-wait yapılmaz) */
    bool had_to_wait_empty = (buf->count <= 0);
    if (had_to_wait_empty) {
        log_event(LOG_SYNC, tid,
                  "%c tamponu BOŞ (0/%d); iş parçacığı %s veri üretilmesini bekliyor.",
                  buf->name, buf->capacity, tid);
        rc = dl_kosul_bekle(&buf->cond_not_empty,
                            &buf->mutex,
                            buf->dl_lock_id,
                            buf->dl_empty_cond_id,
                            engel_tampon_bos,
                            buf);
        if (rc != DL_TAMAM || (running != NULL && !(*running)) || dl_duruyor_mu()) {
            dl_birak(&buf->mutex, buf->dl_lock_id);
            log_event(LOG_SYNC, tid, "İş parçacığı %s, %c_kilit kilidini bıraktı.", tid, buf->name);
            tracker_record_wait(tracker, log_zaman_ms() - t0, true);
            return (rc == DL_KURBAN) ? BUF_VICTIM : BUF_SHUTDOWN;
        }
    }

    double wait_elapsed = log_zaman_ms() - t0;
    tracker_record_wait(tracker, wait_elapsed, had_to_wait_empty || wait_elapsed >= 0.5);

    /* 3. Adım: Kritik Bölge - Veriyi oku, paylaşılan tampondan sil ve semaforları güncelle */
    sem_trywait(&buf->sem_full);
    int item = buf->data[buf->head];
    buf->data[buf->head] = 0; /* Tüketilen veri paylaşılan tampondan silinir */
    buf->head = (buf->head + 1) % buf->capacity;
    buf->count -= 1;
    buf->total_popped += 1;
    int current_count = buf->count;
    sem_post(&buf->sem_empty);

    tracker_record_consumed(tracker);
    *out_item = item;

    log_event(LOG_CONSUME, tid,
              "%c tamponundan veri alındı ve silindi <- Öğe: %d (Doluluk: %d/%d)",
              buf->name, item, current_count, buf->capacity);

    /* 4. Adım: Bekleyen üreticileri uyandır ve kritik bölge kilidini bırak */
    pthread_cond_signal(&buf->cond_not_full);
    dl_birak(&buf->mutex, buf->dl_lock_id);
    log_event(LOG_SYNC, tid, "İş parçacığı %s, %c_kilit kilidini bıraktı.", tid, buf->name);

    return BUF_OK;
}

BufferStatus buffer_transfer_deadlock_prone(BoundedBuffer *src_buf,
                                            BoundedBuffer *dst_buf,
                                            int process_delay_ms,
                                            ThreadTracker *tracker,
                                            const volatile bool *running)
{
    if (src_buf == NULL || dst_buf == NULL ||
        !src_buf->initialized || !dst_buf->initialized) {
        return BUF_ERROR;
    }

    if (src_buf->buffer_idx == dst_buf->buffer_idx) {
        int val = 0;
        BufferStatus s1 = buffer_get(src_buf, &val, tracker, running);
        if (s1 != BUF_OK) {
            return s1;
        }
        sleep_ms(process_delay_ms);
        return buffer_put(dst_buf, val, tracker, running);
    }

    if ((running != NULL && !(*running)) || dl_duruyor_mu()) {
        return BUF_SHUTDOWN;
    }

    const char *tid = (tracker != NULL) ? tracker->id : "ZINCIR";
    double t0 = log_zaman_ms();

    /* 1. Kilit: Önce kaynak tampon kilidini edin (A>C1>B için A_kilit, B>C2>A için B_kilit) */
    int rc = dl_kilitle(&src_buf->mutex, src_buf->dl_lock_id);
    if (rc != DL_TAMAM) {
        tracker_record_wait(tracker, log_zaman_ms() - t0, true);
        return (rc == DL_KURBAN) ? BUF_VICTIM : BUF_SHUTDOWN;
    }
    log_event(LOG_SYNC, tid, "İş parçacığı %s, %c_kilit kilidini aldı.", tid, src_buf->name);

    /* Kaynak tamponda veri yoksa koşul değişkeninde bekle (bu sırada kilit geçici bırakılır) */
    if (src_buf->count <= 0) {
        rc = dl_kosul_bekle(&src_buf->cond_not_empty,
                            &src_buf->mutex,
                            src_buf->dl_lock_id,
                            src_buf->dl_empty_cond_id,
                            engel_tampon_bos,
                            src_buf);
        if (rc != DL_TAMAM || (running != NULL && !(*running)) || dl_duruyor_mu()) {
            dl_birak(&src_buf->mutex, src_buf->dl_lock_id);
            log_event(LOG_SYNC, tid, "İş parçacığı %s, %c_kilit kilidini bıraktı.", tid, src_buf->name);
            tracker_record_wait(tracker, log_zaman_ms() - t0, true);
            return (rc == DL_KURBAN) ? BUF_VICTIM : BUF_SHUTDOWN;
        }
    }

    /* Birinci kilidi tutarken işlem gecikmesini simüle et (zıt yönlü iş parçacıklarıyla çakışır) */
    if (process_delay_ms > 0) {
        sleep_ms(process_delay_ms);
    }

    /* 2. Kilit: Birinci kilidi BIRAKMADAN hedef tampon kilidini iste -> Döngüsel Bekleme! */
    double t1 = log_zaman_ms();
    rc = dl_kilitle(&dst_buf->mutex, dst_buf->dl_lock_id);
    if (rc != DL_TAMAM) {
        /* Kapanış (DL_DUR) veya kurtarma kurban seçimi (DL_KURBAN): tutulan ilk kilidi bırak */
        dl_birak(&src_buf->mutex, src_buf->dl_lock_id);
        log_event(LOG_SYNC, tid, "İş parçacığı %s, %c_kilit kilidini bıraktı.", tid, src_buf->name);
        tracker_record_wait(tracker, log_zaman_ms() - t0, true);
        return (rc == DL_KURBAN) ? BUF_VICTIM : BUF_SHUTDOWN;
    }
    log_event(LOG_SYNC, tid, "İş parçacığı %s, %c_kilit kilidini aldı.", tid, dst_buf->name);

    tracker_record_wait(tracker, log_zaman_ms() - t1, (log_zaman_ms() - t1) >= 0.5);

    /* Hedef tampon doluysa kilitleri serbest bırakıp kısa süre sonra yeniden dene */
    if (dst_buf->count >= dst_buf->capacity) {
        dl_birak(&dst_buf->mutex, dst_buf->dl_lock_id);
        dl_birak(&src_buf->mutex, src_buf->dl_lock_id);
        sleep_ms(2);
        return BUF_VICTIM;
    }

    /* Her iki tampon kilidi de elde: atomik aktarım gerçekleştir */
    sem_trywait(&src_buf->sem_full);
    int item = src_buf->data[src_buf->head];
    src_buf->data[src_buf->head] = 0;
    src_buf->head = (src_buf->head + 1) % src_buf->capacity;
    src_buf->count -= 1;
    src_buf->total_popped += 1;
    int src_count = src_buf->count;
    sem_post(&src_buf->sem_empty);

    sem_trywait(&dst_buf->sem_empty);
    dst_buf->data[dst_buf->tail] = item;
    dst_buf->tail = (dst_buf->tail + 1) % dst_buf->capacity;
    dst_buf->count += 1;
    dst_buf->total_pushed += 1;
    int dst_count = dst_buf->count;
    sem_post(&dst_buf->sem_full);

    tracker_record_consumed(tracker);
    tracker_record_produced(tracker);

    log_event(LOG_CONSUME, tid,
              "%c tamponundan alındı (%d/%d) -> %c tamponuna aktarıldı (%d/%d) [Öğe: %d]",
              src_buf->name, src_count, src_buf->capacity,
              dst_buf->name, dst_count, dst_buf->capacity, item);

    pthread_cond_signal(&src_buf->cond_not_full);
    pthread_cond_signal(&dst_buf->cond_not_empty);

    dl_birak(&dst_buf->mutex, dst_buf->dl_lock_id);
    log_event(LOG_SYNC, tid, "İş parçacığı %s, %c_kilit kilidini bıraktı.", tid, dst_buf->name);

    dl_birak(&src_buf->mutex, src_buf->dl_lock_id);
    log_event(LOG_SYNC, tid, "İş parçacığı %s, %c_kilit kilidini bıraktı.", tid, src_buf->name);

    return BUF_OK;
}

void buffer_wake_all(BoundedBuffer *buf)
{
    if (buf == NULL || !buf->initialized) {
        return;
    }
    pthread_cond_broadcast(&buf->cond_not_empty);
    pthread_cond_broadcast(&buf->cond_not_full);
}
