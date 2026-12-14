# Kalem Kamera 1.1

Android APK: Kalem-Kamera.apk. Onceki surumun uzerine guncelleme olarak kurulur.

1. Kalem-Kamera Wi-Fi agina baglanin (sifre: kalem2026).
2. Video sekmesi canli yayini acar/kapatir (1280x1024).
3. Fotograf sekmesi kartin son fiziksel buton cekimini gosterir.
4. Kartta D1 (GPIO2) ile GND arasindaki butona basip birakin: 1600x1200 JPEG cekilir.
5. Fotograf uygulamaya gelir. Fotografı kaydet ile dosya konumu secin.

Kart son fotografi RAM'de tutar; yeni cekim eskisinin yerini alir, guc kesilince silinir.
Buton her modda cekim yapar. Video sirasinda cekim olursa yayin kisa sure duraklayabilir.
Uygulamada Fotograf sekmesine gecerek son cekimi alabilirsiniz.
Telefona kaydetmediginiz cekimler kalici arsiv degildir. SD kart kaydi yoktur.

Video: http://192.168.4.1:81/stream
API: /mode?value=photo, /mode?value=video, /status, /photo
Android 6+; harici uygulama kutuphanesi yoktur.

Kaynak: app/ ; ESP32 PlatformIO kaynak: firmware/
Derleme: powershell -ExecutionPolicy Bypass -File .\build.ps1
Ilk kurulum derleme araclarini .tools/ altina indirir.
