# Speaker Quarter

Birden fazla kulaklığa aynı anda ses göndermek için Windows masaüstü uygulaması.

## Gereksinimler
- Windows 10 veya üzeri
- Visual Studio 2022 (Build Tools yeterli)
- CMake 3.20+

## Derleme

```bat
mkdir build
cd build
cmake .. -G "Visual Studio 17 2022" -A x64
cmake --build . --config Release
```

Çıktı: `build/bin/Release/SpeakerQuarter.exe`

## Proje Yapısı

```
src/
├── main.cpp              # Giriş noktası, Win32 message loop
├── audio/
│   ├── AudioCapture      # WASAPI loopback ses yakalama
│   ├── AudioRenderer     # Hedef cihaza ses gönderme
│   ├── DeviceManager     # Cihaz listeleme ve yönetimi
│   └── SessionManager    # Uygulama ses oturumları
├── ui/
│   ├── MainWindow        # Ana yönetim sayfası
│   └── InfoWindow        # Bilgilendirme ve kurulum sayfası
└── utils/
    └── Config            # Ayar okuma/yazma
```
