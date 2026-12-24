/* deadlock.h - Kilitlenme tespit ve izleme modülü
 *
 * Kullanım sırası:
 *   1) dl_init
 *   2) main içinde, iş parçacıkları başlamadan: dl_is_parcacigi_ekle,
 *      dl_kaynak_ekle, dl_uyandiran_ekle
 *   3) dl_baslat (izleyici iş parçacığı çalışır)
 *   4) her iş parçacığı ilk satırında dl_baglan(id) çağırır, sonra
 *      pthread_mutex_lock yerine dl_kilitle, pthread_mutex_unlock yerine
 *      dl_birak, pthread_cond_wait yerine dl_kosul_bekle kullanır;
 *      biterken dl_ayril çağırır
 *   5) süre dolunca dl_durdur, join'lerden sonra dl_ozet
 */
#ifndef DEADLOCK_H
#define DEADLOCK_H

#include <pthread.h>

#define DL_MAX 64            /* en fazla iş parçacığı ve kaynak sayısı */

/* dl_kilitle ve dl_kosul_bekle dönüş değerleri */
#define DL_TAMAM   0         /* kilit alındı / koşul sağlandı */
#define DL_DUR    -1         /* program kapanıyor, döngüden çık */
#define DL_KURBAN -2         /* kilitlenmeyi çözmek için vazgeç: elindeki
                                kilitleri bırak ve baştan dene */

/* kontrol_ms: izleyicinin kontrol aralığı
 * kurtar    : 1 ise kilitlenme bulununca bir kurban seçilip çözülür,
 *             0 ise yalnızca raporlanır */
void dl_init(int kontrol_ms, int kurtar);

int  dl_is_parcacigi_ekle(const char *ad);   /* id döner, yer yoksa -1 */
int  dl_kaynak_ekle(const char *ad);         /* kilit veya koşul; id döner */

/* "Bu koşulu bekleyeni şu iş parçacığı uyandırabilir" bilgisini ekler.
 * Örnek: "A dolu" koşulunu bekleyeni A'dan tüketenler uyandırır. */
void dl_uyandiran_ekle(int kosul_id, int is_parcacigi_id);

int  dl_baslat(void);
void dl_durdur(void);        /* bekleyen herkes DL_DUR ile uyanır */
int  dl_duruyor_mu(void);

void dl_baglan(int is_parcacigi_id);
void dl_ayril(void);

int  dl_kilitle(pthread_mutex_t *m, int kaynak_id);
void dl_birak(pthread_mutex_t *m, int kaynak_id);

/* engel(arg) doğru olduğu sürece bekler. Kilit çağrıdan önce alınmış
 * olmalıdır; fonksiyon her durumda kilit elde tutularak döner. */
int  dl_kosul_bekle(pthread_cond_t *c, pthread_mutex_t *m, int kilit_id,
                    int kosul_id, int (*engel)(void *), void *arg);

int  dl_kilitlenme_sayisi(void);
void dl_ozet(void);          /* bloke süreleri, çekişme, kilitlenme sıklığı */

#endif
