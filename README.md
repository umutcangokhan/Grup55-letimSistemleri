# Grup 55 - İşletim Sistemleri Dönem Projesi

**GitHub Repo:**
https://github.com/umutcangokhan/Grup55-letimSistemleri

Sakarya Üniversitesi Bilgisayar Mühendisliği Bölümü **2026-2027 Güz** dönemi İşletim Sistemleri dersi kapsamında geliştirilen; çoklu iş parçacığı , bounded buffer senkronizasyonu ve deadlock tespiti uygulamasıdır.

## Grup Üyeleri

| Ad Soyad | Öğrenci No | Sorumluluk Alanı |
| :--- | :--- | :--- |
| Umut Can Gökhan | B241210098 | Çekirdek Tampon, Senkronizasyon, Config Parser, Makefile |
| Aleyna Gündoğdu | B241210054 | Deadlock Tespiti, İzleme ve Loglama |
| Sinan Ulusinan | B241210076 | Deney Otomasyonu, Metrik Analizi, Teknik Rapor ve Paketleme |

## Proje Özellikleri

- **Üretici - Tüketici Mimarisi:** Yapılandırma dosyasından okunan parametrelere göre dinamik olarak başlatılan üretici, tüketici ve hem tüketip hem üreten zincirleme iş parçacıkları.
- **Sınırlı Tampon ve Senkronizasyon:** Paylaşılan tamponlar (`A`, `B`) üzerinde race conditionları önlemek için mutex ve semafor tabanlı kritik bölge koruması.
- **Deadlock Tespiti:** Döngüsel bekleme , bloke olmuş iş parçacıkları ve kaynak çekişmesini izleyen tespit modülü.
- **Loglama ve Performans Analizi:** Üretim, tüketim, kilit alma/bırakma ve deadlock olaylarının kaydı ile 5 farklı yük senaryosu altında throughput ve bekleme süresi ölçümleri.

## Dizin/Dosya Yapısı

```text
Grup55-letimSistemleri/
├── Makefile
├── README.md
├── outputs/
├── configs/
│	└── deney1_dusuk_yuk.txt - deney5_dongusel_bagimlilik.txt 	# 5 tane deneyin txt dosyalarının hepsi burda
├── docs/
│   └── REPORT.pdf					# rapor 
└── src/
    ├── producer.c
    ├── consumer.c
    ├── deadlock.c					# kilitlenme tespiti
    ├── deadlock.h
    ├── log.c						# loglama
    ├── log.h
    ├── main.c
    ├── buffer.h
    ├── buffer.c
    ├── parser.h
    ├── parser.c
    └── common/
        ├── utils.c
        └── utils.h
```

## Derleme ve Çalıştırma

Proje C dilinde geliştirilmiştir ve `make` aracı ile derlenir.

```bash
# Projeyi derlemek için
make

# Belirli bir deney dosyası ile çalıştırmak için
./proje configs/deney1_dusuk_yuk.txt

# Derleme dosyalarını temizlemek için
make clean
```

## Deney Senaryoları

Tüm deneyler 60 saniye süreyle çalıştırılır:

1. **Deney 1 (Düşük Yük):** 2 Üretici (10 ms), 2 Tüketici (10 ms), `A[6]`
2. **Deney 2 (Yüksek Yük):** 10 Üretici (10 ms), 10 Tüketici (10 ms), `A[20]`
3. **Deney 3 (Kilitlenme):** 4 Üretici (10 ms), 5 Tüketici (10 ms), `A[5]`, `B[5]`
4. **Deney 4 (Darboğaz):** 4 Üretici (50 ms), 10 Tüketici (10 ms), `A[5]`
5. **Deney 5 (Döngüsel Bağımlılık):** 2 Üretici (100 ms), 10 Tüketici (10 ms), `A[5]`, `B[5]`
