
# STM32F407 Tabanlı Zemin Sınıflandırması ve Adaptif PWM Kontrolü

## Proje Hakkında

Bu projede, STM32F407 tabanlı model bir insansız kara aracında (İKA) gövde titreşimlerinden yararlanılarak zemin sınıflandırması gerçekleştirilmiş ve zemin koşullarına bağlı adaptif PWM kontrol algoritması geliştirilmiştir.

LIS302DL ivmeölçerden elde edilen veriler, zaman ve frekans alanı öznitelikleri kullanılarak RMS eşik yöntemi ve doğrusal Destek Vektör Makinesi (SVM) ile değerlendirilmiştir.

## Kullanılan Donanımlar

- STM32F407 Discovery
- LIS302DL üç eksenli MEMS ivmeölçer
- DRV8833 motor sürücüsü
- 2WD model araç platformu
- 65 mm çaplı tekerlekler
- microSD kart

## Sistem Mimarisi

![Sistem Mimarisi](results/hardware.png)

## Teknik Özellikler

| Parametre | Değer |
|---|---|
| Örnekleme frekansı | 400 Hz |
| Ölçüm aralığı | ±8 g |
| PWM frekansı | 20 kHz |
| Toplam kayıt sayısı | 21 |
| Toplam örnek sayısı | 67.200 |
| Öznitelik sayısı | 7 |
| Sınıflandırma yöntemleri | RMS ve SVM |

## Zemin Sınıflandırması

Düz parke, kum ve çakıl olmak üzere üç farklı zemin değerlendirilmiştir. Titreşim sinyallerinden RMS, basıklık, frekans bant güçleri, bant güç oranı ve spektral düzlük öznitelikleri çıkarılmıştır.

![Titreşim Sinyalleri](results/traces.png)

## Sınıflandırma Sonuçları

Parke ve kum kayıtlarında gerçekleştirilen kayıt bazlı çapraz doğrulama sonuçları aşağıda verilmiştir.

| Yöntem | Doğruluk |
|---|---:|
| RMS eşik | %89,67 |
| Doğrusal SVM | %99,67 |

Tek çakıl kaydı üzerinde gerçekleştirilen ayrı zamansal değerlendirmede beş pencerenin üçü doğru sınıflandırılmıştır.

## Adaptif PWM Kontrolü

![Kontrol Algoritması](results/flow.png)

Zemin sınıfına göre aşağıdaki PWM görev oranları hedeflenmiştir.

| Zemin | PWM |
|---|---:|
| Düz parke | %75 |
| Kum | %50 |
| Çakıl | %30 |

Python ortamında eğitilen SVM modeli C diline aktarılmış ve bilgisayar ortamında gerçekleştirilen doğrulamada 315 pencerenin tamamında aynı sınıflandırma kararı elde edilmiştir.

## Kullanılan Teknolojiler

- Embedded C
- STM32CubeIDE / HAL
- Python
- NumPy, Pandas, SciPy
- Scikit-learn
- FFT ve Welch PSD
- SPI, PWM ve FatFs

## Çalıştırma

Python bağımlılıklarının kurulması ve analizlerin gerçekleştirilmesi için proje dizininde aşağıdaki komutlar çalıştırılabilir.

    python -m pip install -r requirements.txt
    python run_all.py

Veri kaynağı ve doğrulama kapsamı için [veri açıklamalarına](data/PROVENANCE.md) bakınız.

## Geliştirici

**Alperen Haydar Işık**  
Elektrik-Elektronik Mühendisi  
Marmara Üniversitesi – Elektrik-Elektronik Mühendisliği Yüksek Lisans
