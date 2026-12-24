/**
 * @file parser.c
 * @brief Yapılandırma dosyası ayrıştırıcısı (Configuration Parser) gerçeklemesi.
 *
 * Sakarya Üniversitesi - Bilgisayar Mühendisliği Bölümü
 * 2026-2027 Güz İşletim Sistemleri Dersi Projesi (Grup 55)
 */

#ifndef _POSIX_C_SOURCE
#define _POSIX_C_SOURCE 200809L
#endif

#include "parser.h"

#include <ctype.h>
#include <errno.h>
#include <stdio.h>
#include <stdlib.h>
#include <string.h>

void parser_init_config(SimulationConfig *cfg)
{
    if (cfg == NULL) {
        return;
    }
    memset(cfg, 0, sizeof(*cfg));
    for (int i = 0; i < MAX_THREADS; i++) {
        cfg->threads[i].input_buffer_idx = -1;
        cfg->threads[i].output_buffer_idx = -1;
        cfg->threads[i].interval_ms = DEFAULT_INTERVAL_MS;
    }
}

/**
 * @brief Pozitif tamsayı ayrıştırma yardımcısı. Boş veya sayısal olmayan girdileri reddeder.
 */
static bool parse_positive_int(const char *str, int *out_val)
{
    if (str == NULL || *str == '\0') {
        return false;
    }
    errno = 0;
    char *endptr = NULL;
    long val = strtol(str, &endptr, 10);
    if (errno != 0 || endptr == str) {
        return false;
    }
    endptr = str_trim(endptr);
    if (endptr != NULL && *endptr != '\0') {
        return false;
    }
    if (val <= 0 || val > 1000000L) {
        return false;
    }
    *out_val = (int)val;
    return true;
}

/**
 * @brief Tek karakterlik büyük harf tampon belirteci mi ('A'..'Z') kontrol eder.
 */
static bool is_buffer_token(const char *tok, int *out_buf_idx)
{
    if (tok == NULL || strlen(tok) != 1) {
        return false;
    }
    int idx = buffer_char_to_index(tok[0]);
    if (idx < 0) {
        return false;
    }
    if (out_buf_idx != NULL) {
        *out_buf_idx = idx;
    }
    return true;
}

/**
 * @brief İş parçacığı kimliğinin geçerli alfanümerik karakterlerden oluştuğunu doğrular.
 */
static bool is_valid_thread_id(const char *tok)
{
    if (tok == NULL || tok[0] == '\0' || strlen(tok) >= MAX_ID_LEN) {
        return false;
    }
    /* Tek harfli büyük karakterler tampon adı ('A'..'Z') olarak ayrılmıştır */
    if (strlen(tok) == 1 && tok[0] >= 'A' && tok[0] <= 'Z') {
        return false;
    }
    for (const char *p = tok; *p != '\0'; p++) {
        if (!isalnum((unsigned char)*p) && *p != '_' && *p != '-') {
            return false;
        }
    }
    return true;
}

/**
 * @brief İş parçacığı kimliğine göre mevcut kaydı bulur, yoksa yeni bir kayıt oluşturur.
 */
static ThreadSpec *find_or_create_thread(SimulationConfig *cfg, const char *id)
{
    for (int i = 0; i < cfg->thread_count; i++) {
        if (strcmp(cfg->threads[i].id, id) == 0) {
            return &cfg->threads[i];
        }
    }
    if (cfg->thread_count >= MAX_THREADS) {
        return NULL;
    }

    ThreadSpec *spec = &cfg->threads[cfg->thread_count++];
    memset(spec, 0, sizeof(*spec));
    strncpy(spec->id, id, sizeof(spec->id) - 1);
    spec->id[sizeof(spec->id) - 1] = '\0';
    spec->role = ROLE_NONE;
    spec->input_buffer_idx = -1;
    spec->output_buffer_idx = -1;
    spec->interval_ms = DEFAULT_INTERVAL_MS;
    return spec;
}

/**
 * @brief Satırdaki '//' veya '#' ile başlayan açıklama kısımlarını kırpar.
 */
static void strip_comments(char *line)
{
    char *slash_comment = strstr(line, "//");
    if (slash_comment != NULL) {
        *slash_comment = '\0';
    }
    char *hash_comment = strchr(line, '#');
    if (hash_comment != NULL) {
        *hash_comment = '\0';
    }
}

/**
 * @brief Tampon tanımı satırını ayrıştırır (örn. "A[22]" veya "B[12]").
 */
static int parse_buffer_line(SimulationConfig *cfg,
                             char *line,
                             int line_no,
                             char *err_buf,
                             size_t err_buf_size)
{
    char *lbracket = strchr(line, '[');
    char *rbracket = strchr(line, ']');
    if (lbracket == NULL || rbracket == NULL || rbracket < lbracket) {
        snprintf(err_buf, err_buf_size,
                 "Satır %d: Geçersiz tampon tanımı sözdizimi ('%s'). Örnek: A[22]",
                 line_no, line);
        return -1;
    }

    /* Köşeli parantez sonrasında fazladan karakter olmamalı */
    char *trailing = str_trim(rbracket + 1);
    if (*trailing != '\0') {
        snprintf(err_buf, err_buf_size,
                 "Satır %d: Tampon tanımı sonunda beklenmeyen ifade ('%s').",
                 line_no, trailing);
        return -1;
    }

    *lbracket = '\0';
    *rbracket = '\0';

    char *buf_name = str_trim(line);
    char *size_str = str_trim(lbracket + 1);

    int buf_idx = -1;
    if (!is_buffer_token(buf_name, &buf_idx)) {
        snprintf(err_buf, err_buf_size,
                 "Satır %d: Geçersiz tampon adı '%s' (A-Z arası tek büyük harf olmalı).",
                 line_no, buf_name);
        return -1;
    }

    int capacity = 0;
    if (!parse_positive_int(size_str, &capacity)) {
        snprintf(err_buf, err_buf_size,
                 "Satır %d: '%s' tamponu için geçersiz kapasite değeri '%s' (pozitif tamsayı olmalı).",
                 line_no, buf_name, size_str);
        return -1;
    }

    if (cfg->buffer_capacities[buf_idx] > 0) {
        snprintf(err_buf, err_buf_size,
                 "Satır %d: '%s' tamponu birden fazla kez tanımlandı.",
                 line_no, buf_name);
        return -1;
    }

    cfg->buffer_capacities[buf_idx] = capacity;
    cfg->active_buffer_count++;
    return 0;
}

/**
 * @brief Bağlantı / veri akış satırlarını ayrıştırır (örn. "P1>A", "A>C1", "B>C3>A").
 */
static int parse_connection_line(SimulationConfig *cfg,
                                 char *line,
                                 int line_no,
                                 char *err_buf,
                                 size_t err_buf_size)
{
    char *tokens[4] = {NULL};
    int tok_count = 0;

    char *cursor = line;
    while (cursor != NULL && tok_count < 4) {
        char *next = strchr(cursor, '>');
        if (next != NULL) {
            *next = '\0';
            tokens[tok_count++] = str_trim(cursor);
            cursor = next + 1;
        } else {
            tokens[tok_count++] = str_trim(cursor);
            cursor = NULL;
        }
    }

    if (cursor != NULL || (tok_count != 2 && tok_count != 3)) {
        snprintf(err_buf, err_buf_size,
                 "Satır %d: Geçersiz bağlantı tanımı. Beklenen biçim: P1>A, A>C1 veya B>C3>A.",
                 line_no);
        return -1;
    }

    if (tok_count == 2) {
        int left_buf = -1;
        int right_buf = -1;
        bool left_is_buf = is_buffer_token(tokens[0], &left_buf);
        bool right_is_buf = is_buffer_token(tokens[1], &right_buf);

        if (!left_is_buf && right_is_buf) {
            /* Üretici tanımı: P1 > A */
            if (!is_valid_thread_id(tokens[0])) {
                snprintf(err_buf, err_buf_size,
                         "Satır %d: Geçersiz üretici iş parçacığı kimliği '%s'.",
                         line_no, tokens[0]);
                return -1;
            }
            ThreadSpec *spec = find_or_create_thread(cfg, tokens[0]);
            if (spec == NULL) {
                snprintf(err_buf, err_buf_size,
                         "Satır %d: Maksimum iş parçacığı sınırı (%d) aşıldı.",
                         line_no, MAX_THREADS);
                return -1;
            }
            if (spec->has_topology) {
                snprintf(err_buf, err_buf_size,
                         "Satır %d: '%s' iş parçacığının bağlantısı birden fazla kez tanımlandı.",
                         line_no, tokens[0]);
                return -1;
            }
            spec->role = ROLE_PRODUCER;
            spec->input_buffer_idx = -1;
            spec->output_buffer_idx = right_buf;
            spec->has_topology = true;
            return 0;
        }

        if (left_is_buf && !right_is_buf) {
            /* Salt tüketici tanımı: A > C1 */
            if (!is_valid_thread_id(tokens[1])) {
                snprintf(err_buf, err_buf_size,
                         "Satır %d: Geçersiz tüketici iş parçacığı kimliği '%s'.",
                         line_no, tokens[1]);
                return -1;
            }
            ThreadSpec *spec = find_or_create_thread(cfg, tokens[1]);
            if (spec == NULL) {
                snprintf(err_buf, err_buf_size,
                         "Satır %d: Maksimum iş parçacığı sınırı (%d) aşıldı.",
                         line_no, MAX_THREADS);
                return -1;
            }
            if (spec->has_topology) {
                snprintf(err_buf, err_buf_size,
                         "Satır %d: '%s' iş parçacığının bağlantısı birden fazla kez tanımlandı.",
                         line_no, tokens[1]);
                return -1;
            }
            spec->role = ROLE_CONSUMER;
            spec->input_buffer_idx = left_buf;
            spec->output_buffer_idx = -1;
            spec->has_topology = true;
            return 0;
        }

        snprintf(err_buf, err_buf_size,
                 "Satır %d: Bağlantının bir ucu iş parçacığı, diğer ucu tampon (A-Z) olmalıdır ('%s>%s').",
                 line_no, tokens[0], tokens[1]);
        return -1;
    }

    /* 3 bileşenli zincirleme tüketici-üretici tanımı: B > C3 > A */
    int in_buf = -1;
    int out_buf = -1;
    if (!is_buffer_token(tokens[0], &in_buf) ||
        !is_valid_thread_id(tokens[1]) ||
        !is_buffer_token(tokens[2], &out_buf)) {
        snprintf(err_buf, err_buf_size,
                 "Satır %d: Geçersiz zincirleme bağlantı ('%s>%s>%s'). Beklenen biçim: B>C3>A.",
                 line_no, tokens[0], tokens[1], tokens[2]);
        return -1;
    }

    ThreadSpec *spec = find_or_create_thread(cfg, tokens[1]);
    if (spec == NULL) {
        snprintf(err_buf, err_buf_size,
                 "Satır %d: Maksimum iş parçacığı sınırı (%d) aşıldı.",
                 line_no, MAX_THREADS);
        return -1;
    }
    if (spec->has_topology) {
        snprintf(err_buf, err_buf_size,
                 "Satır %d: '%s' iş parçacığının bağlantısı birden fazla kez tanımlandı.",
                 line_no, tokens[1]);
        return -1;
    }

    spec->role = ROLE_PIPELINE;
    spec->input_buffer_idx = in_buf;
    spec->output_buffer_idx = out_buf;
    spec->has_topology = true;
    return 0;
}

/**
 * @brief Süre ve aralık satırlarını ayrıştırır (örn. "t:20", "P1:2", "C1:10", "deadlock:1").
 */
static int parse_colon_line(SimulationConfig *cfg,
                            char *line,
                            int line_no,
                            char *err_buf,
                            size_t err_buf_size)
{
    char *colon = strchr(line, ':');
    if (colon == NULL || strchr(colon + 1, ':') != NULL) {
        snprintf(err_buf, err_buf_size,
                 "Satır %d: Geçersiz zamanlama tanımı ('%s'). Örnek: t:20 veya P1:10",
                 line_no, line);
        return -1;
    }

    *colon = '\0';
    char *key = str_trim(line);
    char *val_str = str_trim(colon + 1);

    /* Toplam çalışma süresi: t:20 veya T:60 */
    if (strcmp(key, "t") == 0 || strcmp(key, "T") == 0) {
        int duration = 0;
        if (!parse_positive_int(val_str, &duration)) {
            snprintf(err_buf, err_buf_size,
                     "Satır %d: Geçersiz çalışma süresi 't:%s' (pozitif saniye olmalı).",
                     line_no, val_str);
            return -1;
        }
        cfg->duration_sec = duration;
        return 0;
    }

    /* İsteğe bağlı yapay kilitlenme bayrağı: deadlock:1 veya deadlock:0 */
    if (strcmp(key, "deadlock") == 0 || strcmp(key, "DEADLOCK") == 0) {
        if (strcmp(val_str, "1") == 0 || strcmp(val_str, "true") == 0) {
            cfg->deadlock_mode = true;
            return 0;
        }
        if (strcmp(val_str, "0") == 0 || strcmp(val_str, "false") == 0) {
            cfg->deadlock_mode = false;
            return 0;
        }
        snprintf(err_buf, err_buf_size,
                 "Satır %d: Geçersiz deadlock parametresi '%s' (0 veya 1 olmalı).",
                 line_no, val_str);
        return -1;
    }

    /* İş parçacığı zamanlama aralığı: P1:10, C1:10 */
    if (!is_valid_thread_id(key)) {
        snprintf(err_buf, err_buf_size,
                 "Satır %d: Geçersiz iş parçacığı kimliği '%s'.",
                 line_no, key);
        return -1;
    }

    int interval = 0;
    if (!parse_positive_int(val_str, &interval)) {
        snprintf(err_buf, err_buf_size,
                 "Satır %d: '%s' iş parçacığı için geçersiz süre '%s' (pozitif ms olmalı).",
                 line_no, key, val_str);
        return -1;
    }

    ThreadSpec *spec = find_or_create_thread(cfg, key);
    if (spec == NULL) {
        snprintf(err_buf, err_buf_size,
                 "Satır %d: Maksimum iş parçacığı sınırı (%d) aşıldı.",
                 line_no, MAX_THREADS);
        return -1;
    }
    spec->interval_ms = interval;
    spec->has_interval = true;
    return 0;
}

int parser_load_file(const char *filepath,
                     SimulationConfig *cfg,
                     char *err_buf,
                     size_t err_buf_size)
{
    if (filepath == NULL || cfg == NULL) {
        if (err_buf != NULL && err_buf_size > 0) {
            snprintf(err_buf, err_buf_size, "Geçersiz dosya yolu veya yapılandırma işaretçisi.");
        }
        return -1;
    }

    parser_init_config(cfg);

    FILE *fp = fopen(filepath, "r");
    if (fp == NULL) {
        if (err_buf != NULL && err_buf_size > 0) {
            snprintf(err_buf, err_buf_size,
                     "Yapılandırma dosyası açılamadı ('%s'): %s",
                     filepath, strerror(errno));
        }
        return -1;
    }

    char raw_line[MAX_LINE_LEN];
    int line_no = 0;

    while (fgets(raw_line, sizeof(raw_line), fp) != NULL) {
        line_no++;
        char *line = raw_line;

        /* İlk satırda UTF-8 BOM (0xEF 0xBB 0xBF) varsa atla */
        if (line_no == 1 &&
            (unsigned char)line[0] == 0xEF &&
            (unsigned char)line[1] == 0xBB &&
            (unsigned char)line[2] == 0xBF) {
            line += 3;
        }

        strip_comments(line);
        line = str_trim(line);
        if (*line == '\0') {
            continue;
        }

        int rc = 0;
        if (strchr(line, '[') != NULL || strchr(line, ']') != NULL) {
            rc = parse_buffer_line(cfg, line, line_no, err_buf, err_buf_size);
        } else if (strchr(line, '>') != NULL) {
            rc = parse_connection_line(cfg, line, line_no, err_buf, err_buf_size);
        } else if (strchr(line, ':') != NULL) {
            rc = parse_colon_line(cfg, line, line_no, err_buf, err_buf_size);
        } else {
            if (err_buf != NULL && err_buf_size > 0) {
                snprintf(err_buf, err_buf_size,
                         "Satır %d: Tanınmayan yapılandırma ifadesi ('%s').",
                         line_no, line);
            }
            rc = -1;
        }

        if (rc != 0) {
            fclose(fp);
            return -1;
        }
    }

    fclose(fp);

    /* --- Yapılandırma Bütünlük ve Tutarlılık Doğrulamaları --- */

    if (cfg->active_buffer_count <= 0) {
        if (err_buf != NULL && err_buf_size > 0) {
            snprintf(err_buf, err_buf_size,
                     "Yapılandırma dosyasında hiçbir tampon tanımlanmamış (örn. A[6]).");
        }
        return -1;
    }

    if (cfg->duration_sec <= 0) {
        if (err_buf != NULL && err_buf_size > 0) {
            snprintf(err_buf, err_buf_size,
                     "Yapılandırma dosyasında çalışma süresi (örn. t:20 veya t:60) belirtilmemiş.");
        }
        return -1;
    }

    if (cfg->thread_count < 3) {
        if (err_buf != NULL && err_buf_size > 0) {
            snprintf(err_buf, err_buf_size,
                     "Yapılandırmada en az 3 iş parçacığı bulunmalıdır (bulunan: %d).",
                     cfg->thread_count);
        }
        return -1;
    }

    for (int i = 0; i < cfg->thread_count; i++) {
        ThreadSpec *t = &cfg->threads[i];
        if (!t->has_topology || t->role == ROLE_NONE) {
            if (err_buf != NULL && err_buf_size > 0) {
                snprintf(err_buf, err_buf_size,
                         "'%s' iş parçacığı için süre tanımlanmış ancak bağlantı yönü (>) belirtilmemiş.",
                         t->id);
            }
            return -1;
        }

        if (t->input_buffer_idx >= 0 && cfg->buffer_capacities[t->input_buffer_idx] <= 0) {
            if (err_buf != NULL && err_buf_size > 0) {
                snprintf(err_buf, err_buf_size,
                         "'%s' iş parçacığı boyutu tanımlanmamış '%c' girdi tamponunu kullanıyor.",
                         t->id, buffer_index_to_char(t->input_buffer_idx));
            }
            return -1;
        }

        if (t->output_buffer_idx >= 0 && cfg->buffer_capacities[t->output_buffer_idx] <= 0) {
            if (err_buf != NULL && err_buf_size > 0) {
                snprintf(err_buf, err_buf_size,
                         "'%s' iş parçacığı boyutu tanımlanmamış '%c' çıktı tamponunu kullanıyor.",
                         t->id, buffer_index_to_char(t->output_buffer_idx));
            }
            return -1;
        }

        if (!t->has_interval) {
            t->interval_ms = DEFAULT_INTERVAL_MS;
            log_event(LOG_INFO, "PARSER",
                      "Uyarı: '%s' iş parçacığı için süre belirtilmedi, varsayılan %d ms atandı.",
                      t->id, t->interval_ms);
        }
    }

    return 0;
}

void parser_print_summary(const SimulationConfig *cfg, const char *filepath)
{
    if (cfg == NULL) {
        return;
    }

    int prod_count = 0;
    int cons_count = 0;
    int pipe_count = 0;

    for (int i = 0; i < cfg->thread_count; i++) {
        if (cfg->threads[i].role == ROLE_PRODUCER) {
            prod_count++;
        } else if (cfg->threads[i].role == ROLE_CONSUMER) {
            cons_count++;
        } else if (cfg->threads[i].role == ROLE_PIPELINE) {
            pipe_count++;
        }
    }

    printf("======================================================================\n");
    printf("  GRUP 55 - ÇOKLU İŞ PARÇACIKLI ÜRETİCİ-TÜKETİCİ SİSTEMİ\n");
    printf("======================================================================\n");
    printf("  Yapılandırma Dosyası : %s\n", filepath != NULL ? filepath : "-");
    printf("  Çalışma Süresi (t)   : %d saniye\n", cfg->duration_sec);
    printf("  Çalışma Modu         : %s\n",
           cfg->deadlock_mode
               ? "YAPAY KİLİTLENME MODU (Zıt Sırada Kilit Edinme Aktif)"
               : "GÜVENLİ SENKRONİZASYON MODU (Mutex + Semafor)");
    printf("  Aktif Tamponlar      : ");
    for (int i = 0; i < MAX_BUFFER_SLOTS; i++) {
        if (cfg->buffer_capacities[i] > 0) {
            printf("%c[%d] ", buffer_index_to_char(i), cfg->buffer_capacities[i]);
        }
    }
    printf("\n");
    printf("  Toplam İş Parçacığı  : %d (%d Üretici, %d Salt Tüketici, %d Zincirleme)\n",
           cfg->thread_count, prod_count, cons_count, pipe_count);
    printf("----------------------------------------------------------------------\n");
    for (int i = 0; i < cfg->thread_count; i++) {
        const ThreadSpec *t = &cfg->threads[i];
        if (t->role == ROLE_PRODUCER) {
            printf("  - %-4s : Üretici                     | %-4s -> %c         | %d ms\n",
                   t->id, t->id, buffer_index_to_char(t->output_buffer_idx),
                   t->interval_ms);
        } else if (t->role == ROLE_CONSUMER) {
            printf("  - %-4s : Tüketici                    | %c -> %-4s         | %d ms\n",
                   t->id, buffer_index_to_char(t->input_buffer_idx), t->id,
                   t->interval_ms);
        } else if (t->role == ROLE_PIPELINE) {
            printf("  - %-4s : Zincirleme Tüketici-Üretici | %c -> %-4s -> %c    | %d ms\n",
                   t->id, buffer_index_to_char(t->input_buffer_idx), t->id,
                   buffer_index_to_char(t->output_buffer_idx),
                   t->interval_ms);
        }
    }
    printf("======================================================================\n");
    fflush(stdout);
}
