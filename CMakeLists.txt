cmake_minimum_required(VERSION 3.20)
project(SpeakerQuarter VERSION 1.0.0 LANGUAGES CXX)

set(CMAKE_CXX_STANDARD 17)
set(CMAKE_CXX_STANDARD_REQUIRED ON)

# Windows subsystem — pencere uygulaması (konsol açılmasın)
set(CMAKE_EXE_LINKER_FLAGS "${CMAKE_EXE_LINKER_FLAGS} /SUBSYSTEM:WINDOWS")

# Kaynak dosyalar
set(SOURCES
    src/main.cpp
    src/audio/AudioCapture.cpp
    src/audio/AudioRenderer.cpp
    src/audio/AudioEngine.cpp
    src/audio/DeviceManager.cpp
    src/audio/SessionManager.cpp
    src/audio/SharedBuffer.cpp
    src/ui/MainWindow.cpp
    src/ui/InfoWindow.cpp
    src/utils/Config.cpp
)

set(HEADERS
    src/audio/AudioCapture.h
    src/audio/AudioRenderer.h
    src/audio/AudioEngine.h
    src/audio/DeviceManager.h
    src/audio/SessionManager.h
    src/audio/SharedBuffer.h
    src/ui/MainWindow.h
    src/ui/InfoWindow.h
    src/utils/Config.h
)

# Resource dosyası (ikon, versiyon bilgisi)
set(RESOURCES resources/app.rc)

add_executable(SpeakerQuarter WIN32
    ${SOURCES}
    ${HEADERS}
    ${RESOURCES}
)

# Include dizinleri
target_include_directories(SpeakerQuarter PRIVATE src)

# Windows COM ve Audio kütüphaneleri
target_link_libraries(SpeakerQuarter PRIVATE
    ole32        # COM
    oleaut32     # COM Automation
    uuid         # COM GUIDs
    winmm        # Windows Multimedia (ek ses API'leri)
    user32       # Win32 pencere API
    shell32      # SHGetFolderPath vb.
    propsys      # IPropertyStore / PropVariant
)

# MSVC uyarı seviyesi
if(MSVC)
    target_compile_options(SpeakerQuarter PRIVATE /W4 /WX-)
    # Unicode desteği
    target_compile_definitions(SpeakerQuarter PRIVATE UNICODE _UNICODE)
endif()

# Release build optimizasyonu
set_target_properties(SpeakerQuarter PROPERTIES
    RUNTIME_OUTPUT_DIRECTORY "${CMAKE_BINARY_DIR}/bin"
)
