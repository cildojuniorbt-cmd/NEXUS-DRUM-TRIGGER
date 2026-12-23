cmake_minimum_required(VERSION 3.22)
project(NexusDrumTrigger VERSION 0.9.12 LANGUAGES C CXX)

set(CMAKE_CXX_STANDARD 17)
set(CMAKE_CXX_STANDARD_REQUIRED ON)

# Testes do núcleo de áudio (não precisam de JUCE nem de placa de som)
enable_testing()
add_executable(test_core tests/test_core.cpp)
if(MSVC)
    target_link_options(test_core PRIVATE /STACK:16777216)   # muitos motores de teste na pilha
else()
    if(APPLE)
        target_link_options(test_core PRIVATE -Wl,-stack_size,0x1000000)
    endif()
endif()
add_test(NAME core COMMAND test_core)

# App (JUCE)
option(NEXUS_BUILD_APP "Compilar o app com interface (JUCE)" ON)
if(NEXUS_BUILD_APP)
  include(FetchContent)
  FetchContent_Declare(JUCE
    GIT_REPOSITORY https://github.com/juce-framework/JUCE.git
    GIT_TAG 8.0.4
    GIT_SHALLOW ON)
  FetchContent_MakeAvailable(JUCE)

  # número da compilação (CFBundleVersion / versionCode): o CI passa um número que sempre sobe
  set(NEXUS_BUILD_NUMBER "${PROJECT_VERSION}" CACHE STRING "Número da compilação para as lojas")

  # iPhone/iPad: o ícone da App Store não pode ter transparência
  if(IOS)
    set(NEXUS_ICON "${CMAKE_CURRENT_SOURCE_DIR}/assets/icon_ios.png")
  else()
    set(NEXUS_ICON "${CMAKE_CURRENT_SOURCE_DIR}/assets/icon.png")
  endif()

  juce_add_gui_app(NexusDrumTrigger
    PRODUCT_NAME "Nexus MDK1"
    COMPANY_NAME "Nexus Works Digital"
    BUNDLE_ID com.nexusworksdigital.drumtrigger
    BUILD_VERSION "${NEXUS_BUILD_NUMBER}"
    ICON_BIG "${NEXUS_ICON}"
    MICROPHONE_PERMISSION_ENABLED TRUE
    MICROPHONE_PERMISSION_TEXT "O Nexus MDK1 usa a entrada de audio (microfones, triggers ou interface USB) para tocar os sons de bateria. O audio nao e gravado nem enviado para lugar nenhum."
    # iOS
    TARGETED_DEVICE_FAMILY "1,2"
    IPHONE_SCREEN_ORIENTATIONS UIInterfaceOrientationLandscapeLeft UIInterfaceOrientationLandscapeRight
    IPAD_SCREEN_ORIENTATIONS UIInterfaceOrientationLandscapeLeft UIInterfaceOrientationLandscapeRight
    REQUIRES_FULL_SCREEN TRUE
    STATUS_BAR_HIDDEN TRUE
    BACKGROUND_AUDIO_ENABLED TRUE
    FILE_SHARING_ENABLED TRUE
    DOCUMENT_BROWSER_ENABLED FALSE
    PLIST_TO_MERGE "<plist><dict><key>ITSAppUsesNonExemptEncryption</key><false/><key>CFBundleDisplayName</key><string>MDK1</string></dict></plist>")

  juce_add_binary_data(NexusAssets SOURCES
    assets/ui/moldura.jpg assets/ui/ledmask.png assets/ui/bateriahx.png assets/ui/bateriamodulo.jpg
    assets/ui/rajbold.ttf assets/ui/rajsemi.ttf assets/ui/rajmed.ttf)

  target_sources(NexusDrumTrigger PRIVATE
    app/Main.cpp
    app/MainComponent.cpp)

  target_compile_definitions(NexusDrumTrigger PRIVATE
    JUCE_WEB_BROWSER=0
    JUCE_USE_CURL=0
    JUCE_USE_MP3AUDIOFORMAT=1
    JUCE_APPLICATION_NAME_STRING="Nexus MDK1"
    JUCE_APPLICATION_VERSION_STRING="${PROJECT_VERSION}"
    NDT_SOURCE_SOUNDS="${CMAKE_CURRENT_SOURCE_DIR}/sounds"
    $<$<BOOL:${IOS}>:NEXUS_STORE_BUILD=1>)

  # sons de fábrica gravados (FLAC): ao lado do .exe (Windows) ou dentro do .app (Mac)
  if(IOS)
    set(NDT_SOUNDS_DEST "$<TARGET_BUNDLE_DIR:NexusDrumTrigger>/Sounds")       # iOS: o .app é "plano"
  elseif(APPLE)
    set(NDT_SOUNDS_DEST "$<TARGET_BUNDLE_CONTENT_DIR:NexusDrumTrigger>/Resources/Sounds")
  else()
    set(NDT_SOUNDS_DEST "$<TARGET_FILE_DIR:NexusDrumTrigger>/Sounds")
  endif()
  add_custom_command(TARGET NexusDrumTrigger POST_BUILD
    COMMAND ${CMAKE_COMMAND} -E copy_directory "${CMAKE_CURRENT_SOURCE_DIR}/sounds" "${NDT_SOUNDS_DEST}")

  target_include_directories(NexusDrumTrigger PRIVATE ${CMAKE_CURRENT_SOURCE_DIR})

  # ASIO (Windows): o SDK da Steinberg é baixado na compilação (não fica no repositório).
  # cmake -DASIO_SDK_DIR=<pasta do asiosdk> liga o driver ASIO no app.
  set(ASIO_SDK_DIR "" CACHE PATH "Pasta do ASIO SDK da Steinberg (opcional, só Windows)")
  if(WIN32 AND ASIO_SDK_DIR AND EXISTS "${ASIO_SDK_DIR}/common/iasiodrv.h")
    message(STATUS "ASIO ligado: ${ASIO_SDK_DIR}")
    target_compile_definitions(NexusDrumTrigger PRIVATE JUCE_ASIO=1)
    target_include_directories(NexusDrumTrigger PRIVATE "${ASIO_SDK_DIR}/common")
  elseif(WIN32)
    message(WARNING "ASIO desligado: ASIO_SDK_DIR não aponta para o ASIO SDK")
  endif()

  target_link_libraries(NexusDrumTrigger
    PRIVATE NexusAssets
            juce::juce_audio_utils
    PUBLIC  juce::juce_recommended_config_flags
            juce::juce_recommended_warning_flags)
endif()
