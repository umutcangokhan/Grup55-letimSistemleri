#!/usr/bin/env bash
# deneyleri_calistir.sh - 5 deneyi (ve kurtarma açık Deney 3'ü) sırayla çalıştırır.
# Terminal çıktıları : sonuclar/<deney>.txt
# Rapor tablosu      : sonuclar/tablo.csv
#
# Kullanım: bash deneyleri_calistir.sh        (her deney 60 sn, toplam ~6 dakika)
#           bash deneyleri_calistir.sh 5      (hızlı deneme, her biri 5 sn)
set -e
cd "$(dirname "$0")"
sure=${1:-60}
make
mkdir -p sonuclar
tablo=sonuclar/tablo.csv
echo "Deney;Toplam islenen veri;Verim (oge/sn);Ort. bekleme (ms);Toplam bloke (ms);Kilitlenme sayisi" > "$tablo"

# Özet satırından "etiket : değer" içindeki ilk sayıyı alır
deger() { grep "$1" "$2" | tail -1 | sed 's/.*: *//' | awk '{print $1}'; }

calistir() {   # $1: ad, $2: config dosyası, $3: ek seçenek
    echo ">> $1 calisiyor ($sure sn)..."
    local c="sonuclar/$1.txt"
    ./proje "$2" --quiet -t "$sure" --log "sonuclar/$1.log" $3 > "$c"
    echo "$1;$(deger 'Toplam Tüketilen' "$c");$(deger 'Verim (Throughput)' "$c");$(deger 'Ortalama Bekleme' "$c");$(deger 'Toplam Bloke' "$c");$(deger 'Tespit Edilen' "$c")" >> "$tablo"
}

calistir deney1           configs/deney1_dusuk_yuk.txt
calistir deney2           configs/deney2_yuksek_yuk.txt
calistir deney3           configs/deney3_kilitlenme.txt
calistir deney3_kurtarma  configs/deney3_kilitlenme.txt --recover
calistir deney4           configs/deney4_darbogaz.txt
calistir deney5           configs/deney5_dongusel_bagimlilik.txt

echo
echo "Bitti. Sonuc tablosu:"
cat "$tablo"
