/**
 * @file main.c
 * @brief Çoklu iş parçacıklı Üretici-Tüketici sistemi ana giriş ve yaşam döngüsü yöneticisi.
 *
 * Sakarya Üniversitesi - Bilgisayar Mühendisliği Bölümü
 * 2026-2027 Güz İşletim Sistemleri Dersi Projesi (Grup 55)
 *
 * Bu modül; yapılandırma ayrıştırıcısı (parser.h), sınırlı tampon (buffer.h),
 * üretici/tüketici iş parçacıkları (producer.h / consumer.h), loglama (log.h) ve
 * kilitlenme tespit/izleme (deadlock.h) modüllerini uçtan uca koordine eder.
 */

#ifndef _POSIX_C_SOURCE
#define _POSIX_C_SOURCE 200809L
#endif

#include "buffer.h"
#include "common/utils.h"
#include "consumer.h"
#include "deadlock.h"
#include "log.h"
#include "parser.h"
#include "producer.h"

#include <ctype.h>
#include <pthread.h>
#include <signal.h>
#include <stdbool.h>
#include <stdio.h>
#include <stdlib.h>
#include <string.h>

static volatile sig_atomic_t g_signal_received = 0;

static void handle_termination_signal(int sig)
{
    (void)sig;
    g_signal_received = 1;
}

/**
 * @brief Dosya adında büyük/küçük harf duyarsız alt dizgi araması yapar (örn. "deney3").
 */
static bool path_contains_ci(const char *path, const char *needle)
{
    if (path == NULL || needle == NULL || *needle == '\0') {
        return false;
    }
    size_t nlen = strlen(needle);
    for (const char *p = path; *p != '\0'; p++) {
        size_t i = 0;
        while (i < nlen && p[i] != '\0' &&
               tolower((unsigned char)p[i]) == tolower((unsigned char)needle[i])) {
            i++;
        }
        if (i == nlen) {
            return true;
        }
    }
    return false;
}

static void print_usage(const char *prog_name)
{
    fprintf(stderr,
            "Kullanım: %s <yapilandirma_dosyasi> [secenekler]\n"
            "Seçenekler:\n"
            "  --deadlock         Zıt sırada kilit edinme (yapay kilitlenme) modunu açar\n"
            "  --no-deadlock      Güvenli senkronizasyon modunu zorlar\n"
            "  --recover          Kilitlenme tespit edildiğinde kurban seçerek otomatik kurtarır\n"
            "  --log DOSYA        Olayların kaydedileceği log dosyası yolu (varsayılan: proje.log)\n"
            "  --no-sync-log      Detaylı kilit al/bırak konsol loglarını gizler\n"
            "  --quiet            Konsol olay loglarını kapatır, yalnızca özet tabloları basar\n"
            "  -t, --duration SN  Çalışma süresini (saniye) komut satırından geçersiz kılar\n"
            "  -h, --help         Bu yardım mesajını gösterir\n",
            prog_name);
}

/**
 * @brief Simülasyon sonunda tüm tampon, iş parçacığı ve performans metriklerinin özetini basar.
 */
static void print_final_report(const SimulationConfig *cfg,
                               const BoundedBuffer buffers[MAX_BUFFER_SLOTS],
                               const ThreadTracker trackers[MAX_THREADS],
                               uint64_t total_elapsed_ms,
                               int deadlock_count,
                               const char *log_path)
{
    double elapsed_sec = (total_elapsed_ms > 0) ? ((double)total_elapsed_ms / 1000.0) : 0.001;

    uint64_t total_external_produced = 0;
    uint64_t total_pipeline_forwarded = 0;
    uint64_t total_consumed_ops = 0;
    uint64_t total_wait_events = 0;
    double sum_wait_ms = 0.0;
    double sum_blocked_ms = 0.0;

    printf("\n======================================================================\n");
    printf("  ÇALIŞMA SONU SİSTEM VE PERFORMANS ÖZETİ\n");
    printf("======================================================================\n");
    printf("  Gerçekleşen Çalışma Süresi    : %.3f saniye\n", elapsed_sec);
    printf("  Log Dosyası                   : %s\n", log_path);

    printf("\n  [Paylaşılan Tampon Durumları]\n");
    for (int i = 0; i < MAX_BUFFER_SLOTS; i++) {
        if (!buffers[i].initialized) {
            continue;
        }
        printf("  - Tampon %c [Kapasite: %2d] | Eklenen: %6llu | Silinen: %6llu | Kalan: %2d/%2d\n",
               buffers[i].name,
               buffers[i].capacity,
               (unsigned long long)buffers[i].total_pushed,
               (unsigned long long)buffers[i].total_popped,
               buffers[i].count,
               buffers[i].capacity);
    }

    printf("\n  [İş Parçacığı Yaşam Döngüsü Özeti]\n");
    for (int i = 0; i < cfg->thread_count; i++) {
        const ThreadTracker *tr = &trackers[i];
        double avg_wait = (tr->wait_events > 0)
                              ? (tr->total_wait_ms / (double)tr->wait_events)
                              : 0.0;

        if (tr->role == ROLE_PRODUCER) {
            total_external_produced += tr->items_produced;
        } else if (tr->role == ROLE_PIPELINE) {
            total_pipeline_forwarded += tr->items_produced;
        }
        total_consumed_ops += tr->items_consumed;
        total_wait_events += tr->wait_events;
        sum_wait_ms += tr->total_wait_ms;
        sum_blocked_ms += tr->total_blocked_ms;

        const char *padded_role = "Tanımsız                   ";
        if (tr->role == ROLE_PRODUCER) {
            padded_role = "Üretici                    ";
        } else if (tr->role == ROLE_CONSUMER) {
            padded_role = "Tüketici                   ";
        } else if (tr->role == ROLE_PIPELINE) {
            padded_role = "Zincirleme Tüketici-Üretici";
        }

        printf("  - %-4s (%s) | Üretim: %5llu | Tüketim: %5llu | "
               "Ort.Bekleme: %7.2f ms | Bloke: %8.2f ms\n",
               tr->id,
               padded_role,
               (unsigned long long)tr->items_produced,
               (unsigned long long)tr->items_consumed,
               avg_wait,
               tr->total_blocked_ms);
    }

    double overall_avg_wait = (total_wait_events > 0)
                                  ? (sum_wait_ms / (double)total_wait_events)
                                  : 0.0;
    double throughput = (double)total_consumed_ops / elapsed_sec;

    printf("----------------------------------------------------------------------\n");
    printf("  Toplam Üretilen Veri (Kaynak) : %llu öğe\n",
           (unsigned long long)total_external_produced);
    if (total_pipeline_forwarded > 0) {
        printf("  Zincirleme Aktarılan Veri     : %llu öğe\n",
               (unsigned long long)total_pipeline_forwarded);
    }
    printf("  Toplam Tüketilen İşlem Sayısı : %llu öğe\n",
           (unsigned long long)total_consumed_ops);
    printf("  Verim (Throughput)            : %.2f öğe/sn\n", throughput);
    printf("  Ortalama Bekleme Süresi       : %.3f ms\n", overall_avg_wait);
    printf("  Toplam Bloke Olma Süresi      : %.2f ms\n", sum_blocked_ms);
    printf("  Tespit Edilen Kilitlenme      : %d (%.2f/dk)\n",
           deadlock_count,
           (elapsed_sec > 0.0) ? ((double)deadlock_count * 60.0 / elapsed_sec) : 0.0);
    printf("======================================================================\n");
    fflush(stdout);
}

int main(int argc, char *argv[])
{
    const char *config_path = NULL;
    const char *log_path = "proje.log";
    bool force_deadlock = false;
    bool force_safe = false;
    bool recover_mode = false;
    bool quiet_mode = false;
    bool sync_verbose = true;
    int override_duration = 0;

    /* 1. Komut satırı argümanlarını ayrıştır */
    for (int i = 1; i < argc; i++) {
        if (strcmp(argv[i], "-h") == 0 || strcmp(argv[i], "--help") == 0) {
            print_usage(argv[0]);
            return EXIT_SUCCESS;
        } else if (strcmp(argv[i], "--deadlock") == 0) {
            force_deadlock = true;
        } else if (strcmp(argv[i], "--no-deadlock") == 0 || strcmp(argv[i], "--safe") == 0) {
            force_safe = true;
        } else if (strcmp(argv[i], "--recover") == 0) {
            recover_mode = true;
        } else if (strcmp(argv[i], "--quiet") == 0) {
            quiet_mode = true;
        } else if (strcmp(argv[i], "--no-sync-log") == 0) {
            sync_verbose = false;
        } else if (strcmp(argv[i], "--log") == 0) {
            if (i + 1 >= argc) {
                fprintf(stderr, "Hata: '--log' seçeneği için dosya yolu belirtilmedi.\n");
                return EXIT_FAILURE;
            }
            log_path = argv[++i];
        } else if (strcmp(argv[i], "-t") == 0 || strcmp(argv[i], "--duration") == 0) {
            if (i + 1 >= argc) {
                fprintf(stderr, "Hata: '%s' seçeneği için saniye değeri belirtilmedi.\n", argv[i]);
                return EXIT_FAILURE;
            }
            override_duration = atoi(argv[++i]);
            if (override_duration <= 0) {
                fprintf(stderr, "Hata: Geçersiz çalışma süresi '%s'.\n", argv[i]);
                return EXIT_FAILURE;
            }
        } else if (argv[i][0] == '-') {
            fprintf(stderr, "Hata: Bilinmeyen seçenek '%s'.\n", argv[i]);
            print_usage(argv[0]);
            return EXIT_FAILURE;
        } else if (config_path == NULL) {
            config_path = argv[i];
        } else {
            fprintf(stderr, "Hata: Birden fazla yapılandırma dosyası belirtildi ('%s').\n", argv[i]);
            print_usage(argv[0]);
            return EXIT_FAILURE;
        }
    }

    if (config_path == NULL) {
        print_usage(argv[0]);
        return EXIT_FAILURE;
    }

    signal(SIGINT, handle_termination_signal);
    signal(SIGTERM, handle_termination_signal);

    utils_init();
    utils_set_quiet(quiet_mode);
    utils_set_sync_verbose(sync_verbose);

    /* Standartlaştırılmış log modülünü (log.h) başlat */
    if (log_init(log_path) != 0) {
        utils_destroy();
        return EXIT_FAILURE;
    }

    /* 2. Yapılandırma dosyasını oku ve doğrula */
    SimulationConfig cfg;
    char err_msg[256] = {0};
    if (parser_load_file(config_path, &cfg, err_msg, sizeof(err_msg)) != 0) {
        fprintf(stderr, "[YAPILANDIRMA HATASI] %s\n", err_msg);
        log_kapat();
        utils_destroy();
        return EXIT_FAILURE;
    }

    if (cfg.active_buffer_count > MAX_BUFFERS) {
        fprintf(stderr, "[YAPILANDIRMA HATASI] En fazla %d aktif tampon desteklenmektedir.\n",
                MAX_BUFFERS);
        log_kapat();
        utils_destroy();
        return EXIT_FAILURE;
    }

    /* Deney 3 (Kilitlenme) dosyası çalıştırıldığında --no-deadlock verilmediyse zıt kilit sırasını aç */
    if (!force_safe && !force_deadlock &&
        (path_contains_ci(config_path, "deney3") || path_contains_ci(config_path, "kilitlenme"))) {
        cfg.deadlock_mode = true;
    }
    if (force_deadlock) {
        cfg.deadlock_mode = true;
    }
    if (force_safe) {
        cfg.deadlock_mode = false;
    }
    if (override_duration > 0) {
        cfg.duration_sec = override_duration;
    }

    parser_print_summary(&cfg, config_path);

    /* 3. Kilitlenme tespit modülünü (deadlock.h) ve paylaşılan sınırlı tamponları ilklendir */
    dl_init(200, recover_mode ? 1 : 0);

    BoundedBuffer buffers[MAX_BUFFER_SLOTS];
    memset(buffers, 0, sizeof(buffers));

    for (int i = 0; i < MAX_BUFFER_SLOTS; i++) {
        if (cfg.buffer_capacities[i] > 0) {
            if (buffer_init(&buffers[i], i, cfg.buffer_capacities[i]) != 0) {
                log_event(LOG_ERROR, "SISTEM",
                          "'%c' tamponu ilklendirilemedi (kapasite: %d).",
                          buffer_index_to_char(i), cfg.buffer_capacities[i]);
                for (int j = 0; j < i; j++) {
                    buffer_destroy(&buffers[j]);
                }
                log_kapat();
                utils_destroy();
                return EXIT_FAILURE;
            }
        }
    }

    /* 4. İş parçacıklarını ve koşul uyandırıcı ilişkilerini Bekleme Grafiğine kaydet */
    volatile bool running = true;
    pthread_t thread_handles[MAX_THREADS];
    bool thread_started[MAX_THREADS];
    ThreadTracker trackers[MAX_THREADS];
    ProducerArgs prod_args[MAX_THREADS];
    ConsumerArgs cons_args[MAX_THREADS];

    memset(thread_started, 0, sizeof(thread_started));
    memset(trackers, 0, sizeof(trackers));
    memset(prod_args, 0, sizeof(prod_args));
    memset(cons_args, 0, sizeof(cons_args));

    for (int i = 0; i < cfg.thread_count; i++) {
        const ThreadSpec *spec = &cfg.threads[i];
        int dl_tid = dl_is_parcacigi_ekle(spec->id);
        tracker_init(&trackers[i], i, dl_tid, spec->id, spec->role);

        /* Bu tampondan tüketen iş parçacığı, "tampon dolu" koşulunda bekleyen üreticileri uyandırabilir */
        if (spec->input_buffer_idx >= 0 && dl_tid >= 0) {
            dl_uyandiran_ekle(buffers[spec->input_buffer_idx].dl_full_cond_id, dl_tid);
        }
        /* Bu tampona üreten iş parçacığı, "tampon boş" koşulunda bekleyen tüketicileri uyandırabilir */
        if (spec->output_buffer_idx >= 0 && dl_tid >= 0) {
            dl_uyandiran_ekle(buffers[spec->output_buffer_idx].dl_empty_cond_id, dl_tid);
        }
    }

    /* 5. Kilitlenme izleyici iş parçacığını ve üretici/tüketici iş parçacıklarını başlat */
    utils_init();
    utils_set_quiet(quiet_mode);
    utils_set_sync_verbose(sync_verbose);

    log_event(LOG_INFO, "SISTEM",
              "Simülasyon başlatılıyor (%d iş parçacığı, süre: %d sn)...",
              cfg.thread_count, cfg.duration_sec);

    if (dl_baslat() != 0) {
        log_event(LOG_ERROR, "SISTEM", "Kilitlenme izleyici iş parçacığı başlatılamadı.");
        for (int i = 0; i < MAX_BUFFER_SLOTS; i++) {
            buffer_destroy(&buffers[i]);
        }
        log_kapat();
        utils_destroy();
        return EXIT_FAILURE;
    }

    for (int i = 0; i < cfg.thread_count; i++) {
        const ThreadSpec *spec = &cfg.threads[i];
        int rc = 0;

        if (spec->role == ROLE_PRODUCER) {
            prod_args[i].spec = spec;
            prod_args[i].tracker = &trackers[i];
            prod_args[i].output_buffer = &buffers[spec->output_buffer_idx];
            prod_args[i].running = &running;
            rc = pthread_create(&thread_handles[i], NULL, producer_thread_fn, &prod_args[i]);
        } else {
            cons_args[i].spec = spec;
            cons_args[i].tracker = &trackers[i];
            cons_args[i].input_buffer = &buffers[spec->input_buffer_idx];
            cons_args[i].output_buffer = (spec->role == ROLE_PIPELINE && spec->output_buffer_idx >= 0)
                                             ? &buffers[spec->output_buffer_idx]
                                             : NULL;
            cons_args[i].deadlock_mode = cfg.deadlock_mode;
            cons_args[i].running = &running;
            rc = pthread_create(&thread_handles[i], NULL, consumer_thread_fn, &cons_args[i]);
        }

        if (rc != 0) {
            log_event(LOG_ERROR, "SISTEM",
                      "'%s' iş parçacığı oluşturulamadı (hata kodu: %d).",
                      spec->id, rc);
            running = false;
            break;
        }
        thread_started[i] = true;
    }

    /* 6. Ana zamanlama döngüsü: Uygulama yapılandırılan t saniye boyunca sleep() ile çalışır */
    for (int elapsed_sec = 0;
         elapsed_sec < cfg.duration_sec && running && !g_signal_received;
         elapsed_sec++) {
        sleep_seconds(1);
    }

    /* 7. Süre doldu veya sinyal alındı: Kontrollü kapanış sürecini başlat */
    running = false;
    uint64_t total_elapsed_ms = get_elapsed_ms();

    if (g_signal_received) {
        log_event(LOG_INFO, "SISTEM",
                  "Sonlandırma sinyali alındı; iş parçacıkları güvenli biçimde durduruluyor...");
    } else {
        log_event(LOG_INFO, "SISTEM",
                  "Yapılandırılan çalışma süresi (%d sn) tamamlandı; iş parçacıkları sonlandırılıyor...",
                  cfg.duration_sec);
    }

    /* Kilitlenme izleyicisini durdur ve bekleyen herkesin DL_DUR ile uyanmasını sağla */
    dl_durdur();

    for (int i = 0; i < MAX_BUFFER_SLOTS; i++) {
        if (buffers[i].initialized) {
            buffer_wake_all(&buffers[i]);
        }
    }

    for (int i = 0; i < cfg.thread_count; i++) {
        if (thread_started[i]) {
            pthread_join(thread_handles[i], NULL);
        }
    }

    /* 8. Kilitlenme/çekişme özetini (dl_ozet) ve genel sistem raporunu yazdır */
    printf("\n--- Kilitlenme Analizi ve Kaynak Çekişmesi Raporu ---\n");
    dl_ozet();

    int deadlock_count = dl_kilitlenme_sayisi();
    print_final_report(&cfg, buffers, trackers, total_elapsed_ms, deadlock_count, log_path);

    for (int i = 0; i < MAX_BUFFER_SLOTS; i++) {
        buffer_destroy(&buffers[i]);
    }
    log_kapat();
    utils_destroy();

    return EXIT_SUCCESS;
}
