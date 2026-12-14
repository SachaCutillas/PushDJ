cmake_minimum_required(VERSION 3.22)
project(TornaDAW VERSION 0.1.0 LANGUAGES C CXX OBJC OBJCXX)

set(CMAKE_CXX_STANDARD 20)
set(CMAKE_CXX_STANDARD_REQUIRED ON)
set(CMAKE_OSX_DEPLOYMENT_TARGET "12.0" CACHE STRING "")

if(NOT EXISTS "${CMAKE_CURRENT_SOURCE_DIR}/external/JUCE/CMakeLists.txt")
  message(FATAL_ERROR "JUCE introuvable : git clone --depth 1 --branch 8.0.10 https://github.com/juce-framework/JUCE.git external/JUCE")
endif()
add_subdirectory(external/JUCE)

juce_add_gui_app(TornaDAW
  PRODUCT_NAME "TornaDAW"
  COMPANY_NAME "Torna"
  BUNDLE_ID "com.torna.tornadaw"
  ICON_BIG "${CMAKE_CURRENT_SOURCE_DIR}/resources/TornaDAW-icon.png"
  MICROPHONE_PERMISSION_ENABLED TRUE
  MICROPHONE_PERMISSION_TEXT "TornaDAW utilise l'entree audio pour enregistrer."
  PLIST_TO_MERGE "<plist><dict><key>NSAppleEventsUsageDescription</key><string>TornaDAW pilote Spotify (lecture, pause) pour le deck LIVE, et certains plugins.</string><key>NSAudioCaptureUsageDescription</key><string>TornaDAW capture le son d'une application (Spotify, navigateur) pour le jouer dans un deck LIVE.</string></dict></plist>")

file(GLOB_RECURSE TORNA_SOURCES CONFIGURE_DEPENDS "${CMAKE_CURRENT_SOURCE_DIR}/src/*.cpp" "${CMAKE_CURRENT_SOURCE_DIR}/src/*.mm" "${CMAKE_CURRENT_SOURCE_DIR}/src/*.h")
target_sources(TornaDAW PRIVATE ${TORNA_SOURCES})
target_include_directories(TornaDAW PRIVATE src external)

target_compile_definitions(TornaDAW PRIVATE
  JUCE_WEB_BROWSER=0
  JUCE_USE_CURL=0
  JUCE_APPLICATION_NAME_STRING="$<TARGET_PROPERTY:TornaDAW,JUCE_PRODUCT_NAME>"
  JUCE_APPLICATION_VERSION_STRING="$<TARGET_PROPERTY:TornaDAW,JUCE_VERSION>"
  JUCE_PLUGINHOST_VST3=1
  JUCE_PLUGINHOST_AU=1
  JUCE_PLUGINHOST_LV2=0
  JUCE_USE_FLAC=1
  JUCE_USE_OGGVORBIS=1
  JUCE_USE_MP3AUDIOFORMAT=0
  JUCE_STRICT_REFCOUNTEDPOINTER=1
  JUCE_DISPLAY_SPLASH_SCREEN=0)

# libusb : écran du Push 2 (lien statique, aucune dépendance à l'exécution)
find_path(LIBUSB_INCLUDE_DIR libusb.h PATHS /opt/homebrew/opt/libusb/include/libusb-1.0 /usr/local/opt/libusb/include/libusb-1.0)
find_file(LIBUSB_STATIC libusb-1.0.a PATHS /opt/homebrew/opt/libusb/lib /usr/local/opt/libusb/lib)
if(LIBUSB_INCLUDE_DIR AND LIBUSB_STATIC)
  message(STATUS "libusb trouvee : ecran Push 2 active")
  target_include_directories(TornaDAW PRIVATE ${LIBUSB_INCLUDE_DIR})
  target_link_libraries(TornaDAW PRIVATE ${LIBUSB_STATIC} "-framework IOKit" "-framework CoreFoundation" "-framework Security")
  target_compile_definitions(TornaDAW PRIVATE TORNA_HAS_LIBUSB=1)
else()
  message(WARNING "libusb absente (brew install libusb) : l'ecran du Push 2 sera desactive")
  target_compile_definitions(TornaDAW PRIVATE TORNA_HAS_LIBUSB=0)
endif()

target_link_libraries(TornaDAW PRIVATE
  sqlite3
  juce::juce_audio_utils
  juce::juce_audio_processors
  juce::juce_audio_formats
  juce::juce_audio_devices
  juce::juce_dsp
  juce::juce_gui_extra
  PUBLIC
  juce::juce_recommended_config_flags
  juce::juce_recommended_lto_flags
  juce::juce_recommended_warning_flags)
