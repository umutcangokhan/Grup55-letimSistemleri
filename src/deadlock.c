/* deadlock.c - Bekleme grafiği (Wait-for Graph) ile kilitlenme tespiti
 *
 * Yöntem:
 *  1) Çalışan her iş parçacığı "ilerleyebilir" sayılır.
 *  2) Bekleyen biri, beklediği kilidin sahibi ya da beklediği koşulu
 *     uyandırabilecek EN AZ BİR iş parçacığı ilerleyebiliyorsa o da
 *     ilerleyebilir sayılır. Değişiklik kalmayana dek tekrarlanır.
 *  3) Geriye kalanlar kilitlenmiştir; aralarındaki bekleme okları takip
 *     edilerek döngü (circular wait) bulunur.
 *  4) Anlık beklemeler kilitlenme sanılmasın diye aynı döngü art arda iki
 *     kontrolde, hiç ilerleme olmadan görülmelidir.
 */
#define _GNU_SOURCE
#include "deadlock.h"
#include "log.h"
#include <errno.h>
#include <stdio.h>
#include <string.h>
#include <time.h>

#define KILIT_DILIM_MS 50    /* kilit bekleyenin dur/kurban kontrol aralığı */
/* Koşul bekleyen normalde sinyalle uyanır; bu süre yalnızca kaçan sinyale
 * karşı güvencedir. Kısa tutulursa bekleyenler sürekli sıranın sonuna geçer
 * ve öğeler iş parçacıklarına adil dağılmaz. */
#define KOSUL_DILIM_MS 1000

typedef struct {
    char ad[16];
    int bitti;
    int bekledigi;           /* beklenen kaynak id'si, yoksa -1 */
    unsigned long sira;      /* her yeni beklemede artar */
    unsigned long aday;      /* önceki kontrolde kilitli görülen sıra */
    unsigned long raporlu;   /* daha önce raporlanan sıra */
    int kurban;
    pthread_cond_t *kosul;   /* üzerinde uyuduğu koşul değişkeni, yoksa NULL */
    double bekleme_basi;
    double toplam_bekleme;   /* bloke olunan toplam süre (ms) */
    unsigned long bekleme_sayisi;
} IsParcacigi;

typedef struct {
    char ad[24];
    int sahip;               /* kilidi tutan iş parçacığı, yoksa -1 */
    int uyandiran[DL_MAX];   /* koşullar için: kimler uyandırabilir */
    int uyandiran_sayisi;
    unsigned long cekisme;   /* kilit doluyken yapılan istek sayısı */
} Kaynak;

static IsParcacigi ip[DL_MAX];
static Kaynak kay[DL_MAX];
static int ip_n, kay_n, aralik_ms, kurtarma, kilitlenme_n, durdu, izleyici_var;
static double bitis_ms;
static pthread_mutex_t g = PTHREAD_MUTEX_INITIALIZER; /* üstteki verileri korur */
static pthread_t izleyici;
static __thread int ben = -1;   /* çağıran iş parçacığının id'si */

/* ---------- Kurulum ---------- */

void dl_init(int kontrol_ms, int kurtar)
{
    memset(ip, 0, sizeof ip);
    memset(kay, 0, sizeof kay);
    ip_n = kay_n = kilitlenme_n = durdu = izleyici_var = 0;
    aralik_ms = kontrol_ms > 0 ? kontrol_ms : 200;
    kurtarma = kurtar;
}

int dl_is_parcacigi_ekle(const char *ad)
{
    if (ip_n >= DL_MAX) return -1;
    snprintf(ip[ip_n].ad, sizeof ip[ip_n].ad, "%s", ad);
    ip[ip_n].bekledigi = -1;
    return ip_n++;
}

int dl_kaynak_ekle(const char *ad)
{
    if (kay_n >= DL_MAX) return -1;
    snprintf(kay[kay_n].ad, sizeof kay[kay_n].ad, "%s", ad);
    kay[kay_n].sahip = -1;
    return kay_n++;
}

void dl_uyandiran_ekle(int k, int t)
{
    if (k >= 0 && k < kay_n && t >= 0 && t < ip_n &&
        kay[k].uyandiran_sayisi < DL_MAX)
        kay[k].uyandiran[kay[k].uyandiran_sayisi++] = t;
}

/* ---------- Tespit ---------- */

/* t'yi kurtarabilecek iş parçacıklarından biri ilerleyebiliyor mu? */
static int kurtulabilir(int t, const int *ilerler)
{
    const Kaynak *k = &kay[ip[t].bekledigi];
    if (k->uyandiran_sayisi == 0)                    /* bu bir kilit */
        return k->sahip < 0 || ilerler[k->sahip];
    for (int i = 0; i < k->uyandiran_sayisi; i++)    /* bu bir koşul */
        if (ilerler[k->uyandiran[i]]) return 1;
    return 0;
}

/* Bekleme grafiğinde t'den çıkan ok: t kimi bekliyor? */
static int sonraki(int t, const int *kilitli)
{
    const Kaynak *k = &kay[ip[t].bekledigi];
    if (k->uyandiran_sayisi == 0)
        return k->sahip >= 0 && kilitli[k->sahip] ? k->sahip : -1;
    for (int i = 0; i < k->uyandiran_sayisi; i++)
        if (kilitli[k->uyandiran[i]]) return k->uyandiran[i];
    return -1;
}

static void raporla(const int *dongu, int n, const int *kilitli)
{
    char yol[900] = "";
    size_t u = 0;
    for (int i = 0; i < n && u < sizeof yol; i++)
        u += snprintf(yol + u, sizeof yol - u, "%s -(%s)-> ",
                      ip[dongu[i]].ad, kay[ip[dongu[i]].bekledigi].ad);
    if (u < sizeof yol) snprintf(yol + u, sizeof yol - u, "%s", ip[dongu[0]].ad);
    log_yaz(1, "IZLEYICI", "DEADLOCK", "#%d dongusel bekleme: %s", kilitlenme_n, yol);

    u = 0;
    yol[0] = 0;
    for (int t = 0; t < ip_n && u < sizeof yol; t++)
        if (kilitli[t])
            u += snprintf(yol + u, sizeof yol - u, "%s(%s) ",
                          ip[t].ad, kay[ip[t].bekledigi].ad);
    log_yaz(1, "IZLEYICI", "BLOKE", "ilerleyemeyenler: %s", yol);
}

/* Tek kontrol turu. g kilidi alınmış olarak çağrılır. */
static void kontrol_et(void)
{
    int ilerler[DL_MAX], kilitli[DL_MAX], degisti = 1;

    for (int t = 0; t < ip_n; t++)
        ilerler[t] = !ip[t].bitti && ip[t].bekledigi < 0;
    while (degisti) {
        degisti = 0;
        for (int t = 0; t < ip_n; t++)
            if (!ip[t].bitti && !ilerler[t] && kurtulabilir(t, ilerler))
                ilerler[t] = degisti = 1;
    }
    for (int t = 0; t < ip_n; t++)
        kilitli[t] = !ip[t].bitti && !ilerler[t];

    for (int bas = 0; bas < ip_n; bas++) {
        if (!kilitli[bas]) continue;

        /* n adım yürüyünce, döngü varsa kesinlikle içindeyiz */
        int t = bas;
        for (int i = 0; i < ip_n && t >= 0; i++) t = sonraki(t, kilitli);
        if (t < 0) continue;

        int dongu[DL_MAX], n = 0, x = t, dogrulandi = 1, raporlanan = 0;
        do {
            dongu[n++] = x;
            if (ip[x].aday != ip[x].sira) dogrulandi = 0;
            if (ip[x].raporlu == ip[x].sira) raporlanan++;
            x = sonraki(x, kilitli);
        } while (x != t);

        /* Aynı kilitlenmeyi iki kez sayma. Kurtarma kapalıyken kilitlenme hiç
         * çözülmez, tek eski üye yeterli kanıttır. Açıkken eski bir üye yeni
         * bir döngüye girebilir; bu yüzden üyelerin hepsi eski olmalıdır. */
        int eski = kurtarma ? raporlanan == n : raporlanan > 0;
        if (!dogrulandi || eski) continue;
        kilitlenme_n++;
        raporla(dongu, n, kilitli);
        for (int i = 0; i < n; i++) ip[dongu[i]].raporlu = ip[dongu[i]].sira;
        if (kurtarma) {
            ip[dongu[0]].kurban = 1;
            if (ip[dongu[0]].kosul) pthread_cond_broadcast(ip[dongu[0]].kosul);
            log_yaz(1, "IZLEYICI", "KURTARMA", "kurban secildi: %s", ip[dongu[0]].ad);
        }
    }
    /* Bu turda kilitli görünenleri bir sonraki turda doğrulamak için sakla */
    for (int t = 0; t < ip_n; t++) ip[t].aday = kilitli[t] ? ip[t].sira : 0;
}

static void *izleyici_dongusu(void *arg)
{
    (void)arg;
    struct timespec bekle = { aralik_ms / 1000, (aralik_ms % 1000) * 1000000L };
    for (;;) {
        nanosleep(&bekle, NULL);
        pthread_mutex_lock(&g);
        if (durdu) {
            pthread_mutex_unlock(&g);
            return NULL;
        }
        kontrol_et();
        pthread_mutex_unlock(&g);
    }
}

int dl_baslat(void)
{
    int h = pthread_create(&izleyici, NULL, izleyici_dongusu, NULL);
    if (h) {
        fprintf(stderr, "izleyici baslatilamadi: %s\n", strerror(h));
        return -1;
    }
    izleyici_var = 1;
    return 0;
}

void dl_durdur(void)
{
    pthread_mutex_lock(&g);
    durdu = 1;
    bitis_ms = log_zaman_ms();
    for (int t = 0; t < ip_n; t++)      /* uyuyan herkesi uyandır */
        if (ip[t].kosul) pthread_cond_broadcast(ip[t].kosul);
    pthread_mutex_unlock(&g);
    if (izleyici_var) pthread_join(izleyici, NULL);
    izleyici_var = 0;
}

int dl_duruyor_mu(void)
{
    pthread_mutex_lock(&g);
    int d = durdu;
    pthread_mutex_unlock(&g);
    return d;
}

/* ---------- İş parçacıklarının çağırdığı fonksiyonlar ---------- */

void dl_baglan(int id) { ben = id; }

void dl_ayril(void)
{
    pthread_mutex_lock(&g);
    ip[ben].bitti = 1;
    pthread_mutex_unlock(&g);
}

static void bekleme_basla(int k)
{
    ip[ben].bekledigi = k;
    ip[ben].sira++;
    ip[ben].bekleme_basi = log_zaman_ms();
    ip[ben].bekleme_sayisi++;
}

static void bekleme_bitir(void)
{
    ip[ben].toplam_bekleme += log_zaman_ms() - ip[ben].bekleme_basi;
    ip[ben].bekledigi = -1;
    ip[ben].kurban = 0;
}

/* Beklerken durma isteği veya kurban seçimi var mı? */
static int kesinti(void)
{
    pthread_mutex_lock(&g);
    int s = durdu ? DL_DUR : ip[ben].kurban ? DL_KURBAN : DL_TAMAM;
    pthread_mutex_unlock(&g);
    return s;
}

/* Şu andan ms sonrası (timedlock / timedwait için) */
static struct timespec dilim_sonu(int ms)
{
    struct timespec z;
    clock_gettime(CLOCK_REALTIME, &z);
    z.tv_sec += ms / 1000;
    z.tv_nsec += (ms % 1000) * 1000000L;
    if (z.tv_nsec >= 1000000000L) {
        z.tv_sec++;
        z.tv_nsec -= 1000000000L;
    }
    return z;
}

int dl_kilitle(pthread_mutex_t *m, int k)
{
    int sonuc = DL_TAMAM;

    if (pthread_mutex_trylock(m) != 0) {       /* dolu: kaynak çekişmesi */
        pthread_mutex_lock(&g);
        kay[k].cekisme++;
        bekleme_basla(k);
        pthread_mutex_unlock(&g);
        log_yaz(0, ip[ben].ad, "KILIT_BEKLIYOR", "%s", kay[k].ad);

        for (;;) {
            struct timespec son = dilim_sonu(KILIT_DILIM_MS);
            if (pthread_mutex_timedlock(m, &son) == 0) break;
            if ((sonuc = kesinti()) != DL_TAMAM) break;
        }
        pthread_mutex_lock(&g);
        bekleme_bitir();
        pthread_mutex_unlock(&g);
        if (sonuc != DL_TAMAM) return sonuc;
    }
    pthread_mutex_lock(&g);
    kay[k].sahip = ben;
    pthread_mutex_unlock(&g);
    log_yaz(0, ip[ben].ad, "KILIT_ALDI", "%s", kay[k].ad);
    return DL_TAMAM;
}

void dl_birak(pthread_mutex_t *m, int k)
{
    log_yaz(0, ip[ben].ad, "KILIT_BIRAKTI", "%s", kay[k].ad);
    pthread_mutex_lock(&g);
    kay[k].sahip = -1;       /* gerçek bırakmadan ÖNCE silinmeli */
    pthread_mutex_unlock(&g);
    pthread_mutex_unlock(m);
}

int dl_kosul_bekle(pthread_cond_t *c, pthread_mutex_t *m, int kilit_id,
                   int kosul_id, int (*engel)(void *), void *arg)
{
    int sonuc = DL_TAMAM;
    if (!engel(arg)) return DL_TAMAM;

    log_yaz(0, ip[ben].ad, "KOSUL_BEKLIYOR", "%s", kay[kosul_id].ad);
    pthread_mutex_lock(&g);
    kay[kilit_id].sahip = -1;         /* cond_wait kilidi bırakır */
    bekleme_basla(kosul_id);
    ip[ben].kosul = c;
    pthread_mutex_unlock(&g);

    while (engel(arg) && (sonuc = kesinti()) == DL_TAMAM) {
        struct timespec son = dilim_sonu(KOSUL_DILIM_MS);
        pthread_cond_timedwait(c, m, &son);
    }
    pthread_mutex_lock(&g);
    bekleme_bitir();
    ip[ben].kosul = NULL;
    kay[kilit_id].sahip = ben;
    pthread_mutex_unlock(&g);
    return sonuc;
}

/* ---------- Sonuçlar ---------- */

int dl_kilitlenme_sayisi(void)
{
    pthread_mutex_lock(&g);
    int n = kilitlenme_n;
    pthread_mutex_unlock(&g);
    return n;
}

void dl_ozet(void)
{
    double sn = bitis_ms / 1000.0;
    log_yaz(1, "OZET", "KILITLENME", "toplam %d, siklik %.2f/dakika",
            kilitlenme_n, sn > 0 ? kilitlenme_n * 60.0 / sn : 0.0);
    for (int t = 0; t < ip_n; t++)
        log_yaz(1, "OZET", "BLOKE_SURE", "%-4s toplam %.1f ms, %lu bekleme, ort %.2f ms",
                ip[t].ad, ip[t].toplam_bekleme, ip[t].bekleme_sayisi,
                ip[t].bekleme_sayisi ? ip[t].toplam_bekleme / ip[t].bekleme_sayisi : 0.0);
    for (int k = 0; k < kay_n; k++)
        if (kay[k].cekisme > 0)
            log_yaz(1, "OZET", "CEKISME", "%s: %lu", kay[k].ad, kay[k].cekisme);
}
