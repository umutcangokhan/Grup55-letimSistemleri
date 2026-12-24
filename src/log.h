/* log.h - Tüm iş parçacıklarının ortak kullandığı loglama modülü */
#ifndef LOG_H
#define LOG_H

/* Log dosyasını açar. Başarılıysa 0, hata varsa -1 döner. */
int log_init(const char *dosya_yolu);

/* Tek satır log yazar.
 * kim  : iş parçacığının adı ("P1", "C2", "IZLEYICI" ...)
 * olay : olay türü ("URETIM", "TUKETIM", "KILIT_ALDI", "DEADLOCK" ...)
 * ekran: 1 ise satır dosyanın yanında terminale de yazılır */
void log_yaz(int ekran, const char *kim, const char *olay, const char *bicim, ...);

/* Program başından beri geçen süre (milisaniye) */
double log_zaman_ms(void);

/* Tamponlanmış satırları diske yazar ve dosyayı kapatır. */
void log_kapat(void);

#endif
