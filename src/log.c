/* log.c - Loglama modülünün gerçekleştirimi
 * Satır biçimi: [zaman ms] [kim] OLAY açıklama */
#define _GNU_SOURCE
#include "log.h"
#include <pthread.h>
#include <stdarg.h>
#include <stdio.h>
#include <time.h>

static FILE *dosya = NULL;
static struct timespec baslangic;
/* İki iş parçacığının satırları birbirine karışmasın diye */
static pthread_mutex_t log_kilidi = PTHREAD_MUTEX_INITIALIZER;

int log_init(const char *dosya_yolu)
{
    clock_gettime(CLOCK_MONOTONIC, &baslangic);
    dosya = fopen(dosya_yolu, "w");
    if (!dosya) {
        perror("log dosyasi acilamadi");
        return -1;
    }
    return 0;
}

double log_zaman_ms(void)
{
    struct timespec simdi;
    clock_gettime(CLOCK_MONOTONIC, &simdi);
    return (simdi.tv_sec - baslangic.tv_sec) * 1000.0
         + (simdi.tv_nsec - baslangic.tv_nsec) / 1e6;
}

void log_yaz(int ekran, const char *kim, const char *olay, const char *bicim, ...)
{
    char mesaj[1024];
    va_list ap;
    va_start(ap, bicim);
    vsnprintf(mesaj, sizeof mesaj, bicim, ap);
    va_end(ap);

    pthread_mutex_lock(&log_kilidi);
    double t = log_zaman_ms();
    if (dosya)
        fprintf(dosya, "[%10.3f ms] [%-8s] %-14s %s\n", t, kim, olay, mesaj);
    if (ekran)
        printf("[%10.3f ms] [%-8s] %-14s %s\n", t, kim, olay, mesaj);
    pthread_mutex_unlock(&log_kilidi);
}

void log_kapat(void)
{
    pthread_mutex_lock(&log_kilidi);
    if (dosya) {
        fclose(dosya);
        dosya = NULL;
    }
    pthread_mutex_unlock(&log_kilidi);
}
