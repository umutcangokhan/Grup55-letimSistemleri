# Umut Can Gökhan (B241210098) — Teknik Rapor Verileri ve Sistem Entegrasyon Özeti

> **Not:** Bu belge, `docs/REPORT_taslak.docx` içerisindeki **`[Umut'tan Veri]`** alanlarının doldurulması ve grup üyelerinin (**Umut, Aleyna, Sinan**) geliştirdiği modüllerin çalışma biçimini özetlemek için hazırlanmıştır. Nihai SABİS teslim paketlemesinde `docs/` klasöründe yalnızca `REPORT.pdf` bırakılabilir.

---

## 1. Teknik Rapor İçin Hazır Metinler (Kaynak Kodu İçermez)

Ödev yönergesindeki *"Teknik Rapor herhangi bir kaynak kodu İÇERMEMELİDİR"* kuralına tam uyum sağlamak amacıyla aşağıdaki metinler hiçbir C kod satırı veya değişken sözdizimi kullanılmadan, doğrudan teknik rapora aktarılabilecek akademik Türkçe ile yazılmıştır.

### Bölüm 2 (`Tasarım Yaklaşımı`) — `[Umut'tan Veri]` Karşılığı

**Modüler Yazılım Mimarisi:**
Uygulama, sorumlulukların ayrılığı ilkesine dayanarak yedi uyumlu modül halinde yapılandırılmıştır:
1. **Ana Yaşam Döngüsü Yöneticisi:** Komut satırı parametrelerini işler, yapılandırma ayrıştırıcısını çağırır, paylaşılan sınırlı tamponları ve kilitlenme izleme altyapısını ilklendirir, üretici ve tüketici iş parçacıklarını başlatır, belirlenen çalışma süresi boyunca sistemi gözetler ve süre dolduğunda tüm iş parçacıklarını güvenli biçimde toplayarak özet performans raporunu üretir.
2. **Yapılandırma Ayrıştırıcısı:** Metin tabanlı senaryo dosyalarını satır satır okuyarak satır içi açıklamaları temizler; tampon kapasitelerini, toplam çalışma süresini, iş parçacıklarının veri akış yönlerini (salt üretici, salt tüketici veya zincirleme tüketici-üretici) ve milisaniye cinsinden çalışma aralıklarını doğrular. En az üç iş parçacığı bulunması ve tanımsız tampon kullanılmaması gibi bütünlük kurallarını çalışma öncesinde denetler.
3. **Paylaşılan Sınırlı Tampon Modülü:** Sabit kapasiteli dairesel kuyruk veri yapısını yönetir. Ekleme, çıkarma/silme ve doluluk kontrollerini karşılıklı dışlama kilidi, sayma semaforları ve koşul değişkenleri aracılığıyla iş parçacığı güvenli olarak sunar.
4. **Üretici İş Parçacığı Modülü:** Yapılandırılan zaman aralıklarında uyku çağrılarıyla zamanlanarak benzersiz tamsayı öğeler üretir ve hedef tampona ekler.
5. **Tüketici ve Zincirleme Aktarım Modülü:** Kaynak tampondan aldığı veriyi kuyruktan siler, belirlenen süre boyunca hesaplama gecikmesini simüle eder ve zincirleme akış tanımlanmışsa işlediği veriyi ikinci bir paylaşılan tampona üretir.
6. **Kilitlenme Tespiti ve İzleme Modülü:** İş parçacıklarının sahip olduğu ve beklediği kaynakları canlı bir bekleme grafiği üzerinde izleyerek döngüsel beklemeyi, bloke iş parçacıklarını ve kaynak çekişmesini tespit eder; istendiğinde kurban seçerek kilitlenmeyi otomatik çözer.
7. **Ortak Zamanlama ve Standart Loglama Altyapısı:** Monotonik saat ölçümleri, milisaniye duyarlıklı uyku işlemleri ve karşılıklı dışlama korumalı zaman damgalı dosya/terminal günlüklemesini sağlar.

**Rapora Eklenebilecek Veri ve Kontrol Akışı Blok Diyagramı:**

```mermaid
flowchart LR
    CFG["Yapılandırma Dosyası"] --> PARSER["Yapılandırma Ayrıştırıcısı"]
    PARSER --> MAIN["Ana Yaşam Döngüsü Yöneticisi"]
    MAIN --> PROD["Üretici İş Parçacıkları"]
    MAIN --> PIPE["Zincirleme Tüketici-Üretici İş Parçacıkları"]
    MAIN --> CONS["Salt Tüketici İş Parçacıkları"]
    PROD -->|"Veri Üretimi"| BUFA["Paylaşılan Sınırlı Tampon A"]
    BUFA -->|"Veri Çekme ve Silme"| CONS
    BUFA -->|"Veri Çekme ve Silme"| PIPE
    PIPE -->|"İşlenmiş Veri Aktarımı"| BUFB["Paylaşılan Sınırlı Tampon B"]
    BUFB -->|"Geri Besleme / Tüketim"| PIPE
    BUFA -.->|"Kilit ve Koşul Durumu"| MON["Kilitlenme İzleme ve Loglama Modülü"]
    BUFB -.->|"Kilit ve Koşul Durumu"| MON
```

---

### Bölüm 3 (`Senkronizasyon Tasarımı`) — `[SEÇİLEN YÖNTEM]` ve `[Umut'tan Veri]` Karşılığı

**Seçilen Yöntem:** **POSIX Karşılıklı Dışlama Kilitleri (Mutex), Sayma Semaforları ve Koşul Değişkenlerinin Birlikte Kullanımı**

**Senkronizasyon Çalışma Sırası ve Tasarım Gerekçesi:**
Paylaşılan her sınırlı tampon için dairesel kuyruk bütünlüğünü koruyan bir **karşılıklı dışlama kilidi (mutex)**, tampondaki boş ve dolu hücre sayılarını atomik olarak izleyen **boş yer ve dolu öğe sayma semaforları** ile iş parçacıklarının meşgul bekleme yapmadan çekirdek düzeyinde uyutulmasını ve bekleme grafiğinde izlenmesini sağlayan **koşul değişkenleri** birlikte kullanılmıştır.

Veri ekleme işleminde üretici iş parçacığı önce ilgili tamponun karşılıklı dışlama kilidini edinir. Tampon kapasitesi tamamen doluysa iş parçacığı işlemciyi döngüsel sorgulamayla harcamak yerine koşul değişkeni üzerinde bloke duruma geçer ve bu esnada karşılıklı dışlama kilidini atomik olarak serbest bırakarak tüketicilerin tamponu boşaltmasına olanak tanır. Boş hücre açılıp uyandırıldığında kilit yeniden edinilmiş olarak kritik bölgeye girilir; boş yer semaforu azaltılır, öğe dairesel kuyruğun yazma indisine eklenir, dolu öğe semaforu artırılır, bekleyen tüketicilere sinyal gönderilir ve karşılıklı dışlama kilidi serbest bırakılır. Tüketici iş parçacığı da simetrik biçimde önce karşılıklı dışlama kilidini alır, tampon boşsa veri üretilene dek koşul değişkeninde uyur, veri geldiğinde okuma indisindeki öğeyi alıp tampon hücresinden siler, semafor sayaçlarını günceller, bekleyen üreticileri uyandırır ve kilidi bırakır.

Bu hibrit yaklaşımın tercih edilmesinin temel nedeni; hem kritik bölgede yarış durumlarını ve veri kaybını kesin biçimde engellemesi hem de her kilit ve doluluk/boşluk beklemesinin kilitlenme tespit modülündeki bekleme grafiğine doğrudan yansıtılabilmesidir. Normal çalışma modunda zincirleme iş parçacıkları kaynak tampon kilidini bıraktıktan sonra hedef tampon kilidini aldığı için tut-ve-bekle koşulu oluşmaz. Deney 3 kapsamındaki yapay kilitlenme senaryosunda ise zincirleme iş parçacıkları birinci tampon kilidini bırakmadan ikinci tampon kilidini zıt sırada talep ederek döngüsel bekleme davranışını kontrollü biçimde sergiler.

---

## 2. Derleme ve 5 Deney Senaryosunun Çalıştırılması (Sinan & Aleyna İçin)

Çekirdek modüller (`buffer`, `parser`, `producer`, `consumer`, `main`, `common/utils`), Aleyna'nın eklediği `src/deadlock.c` ve `src/log.c` modülleriyle doğrudan entegre edilmiştir:

```bash
# Derleme (tüm src/*.c ve src/common/*.c dosyalarını sıfır uyarıyla derler)
make

# 60 saniyelik 5 deney koşumu (varsayılan olarak olayları proje.log dosyasına da kaydeder)
./proje configs/deney1_dusuk_yuk.txt
./proje configs/deney2_yuksek_yuk.txt
./proje configs/deney3_kilitlenme.txt
./proje configs/deney4_darbogaz.txt
./proje configs/deney5_dongusel_bagimlilik.txt
```

### Faydalı Komut Satırı Seçenekleri
- `--log logs/deney1.log` : Her deneyin günlük çıktısını ayrı dosyaya kaydeder.
- `--quiet` : Konsoldaki anlık üretim/tüketim satırlarını gizleyip yalnızca canlı `DEADLOCK`/`BLOKE` uyarılarını, Aleyna'nın `OZET` raporunu ve çalışma sonu performans tablosunu ekrana basar (tüm detaylar yine log dosyasına yazılır).
- `--recover` : Deney 3'te kilitlenme tespit edildiğinde kurban iş parçacığı seçerek kilitlenmeyi çalışma anında otomatik çözer ve kilitlenme sıklığını (`/dakika`) ölçer.
- `--no-deadlock` : Deney 3 yapılandırmasını güvenli (kilitlenmesiz) modda karşılaştırmalı test etmek için kullanılır.
- `-t <saniye>` : Hızlı doğrulama testleri için çalışma süresini geçersiz kılar (örn. `-t 5`).
