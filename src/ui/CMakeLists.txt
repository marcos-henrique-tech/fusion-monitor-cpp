find_package(Qt6 COMPONENTS Core Widgets Concurrent Network REQUIRED)

add_library(ny_ui STATIC
        # Runtime do processo (independe da janela): coleta, captura, bandeja, instância única
        app/MonitorRuntime.cpp
        app/MonitorRuntime.hpp
        app/AppShell.cpp
        app/AppShell.hpp
        app/SingleInstance.cpp
        app/SingleInstance.hpp
        app/AppIcons.cpp
        app/AppIcons.hpp
        app/ThemeAppearance.cpp
        app/ThemeAppearance.hpp

        # Services & ViewModel (backend bridge)
        services/HardwareBackendService.cpp
        services/HardwareBackendService.hpp
        services/GameDetectionService.cpp
        services/GameDetectionService.hpp
        services/FrameMetricsService.cpp
        services/FrameMetricsService.hpp
        services/FpsTargetSettings.cpp
        services/FpsTargetSettings.hpp
        services/OverlayRuntimeController.cpp
        services/OverlayRuntimeController.hpp
        viewmodels/DashboardViewModel.cpp
        viewmodels/DashboardViewModel.hpp
        viewmodels/OverlaySettingsViewModel.cpp
        viewmodels/OverlaySettingsViewModel.hpp

        # Custom widgets
        widgets/CircularGauge.cpp
        widgets/CircularGauge.hpp
        widgets/LineAreaChartWidget.cpp
        widgets/LineAreaChartWidget.hpp
        widgets/SparklineWidget.cpp
        widgets/SparklineWidget.hpp
        widgets/LineChartWidget.cpp
        widgets/LineChartWidget.hpp
        widgets/LoadBarWidget.cpp
        widgets/LoadBarWidget.hpp

        # Dashboard panels
        dashboard/GpuPanel.cpp
        dashboard/GpuPanel.hpp
        dashboard/CpuPanel.cpp
        dashboard/CpuPanel.hpp
        dashboard/ChartAreaPanel.cpp
        dashboard/ChartAreaPanel.hpp
        dashboard/DashboardPage.cpp
        dashboard/DashboardPage.hpp

        # Main window
        qt/OverlaySettingsDialog.cpp
        qt/OverlaySettingsDialog.hpp
        qt/OverlayWindow.cpp
        qt/OverlayWindow.hpp
        qt/MainWindow.cpp
        qt/MainWindow.hpp
        qt/MobilePairingDialog.cpp
        qt/MobilePairingDialog.hpp

        # Servidor LAN do app mobile (WebSocket + protocolo nyfm v1, pareamento, mDNS)
        remote/WebSocketServer.cpp
        remote/WebSocketServer.hpp
        remote/MobileServer.cpp
        remote/MobileServer.hpp
        remote/PairingManager.cpp
        remote/PairingManager.hpp
        remote/PairingQr.cpp
        remote/PairingQr.hpp
        remote/ServiceAdvertiser.cpp
        remote/ServiceAdvertiser.hpp
)

# QR Code generator (Nayuki, MIT — compatível com GPL-3), código de terceiros sem alterações.
add_library(ny_qrcodegen STATIC
        ${CMAKE_SOURCE_DIR}/third_party/qrcodegen/qrcodegen.cpp
        ${CMAKE_SOURCE_DIR}/third_party/qrcodegen/qrcodegen.hpp
)
target_include_directories(ny_qrcodegen PUBLIC ${CMAKE_SOURCE_DIR}/third_party/qrcodegen)
if (MSVC)
    target_compile_options(ny_qrcodegen PRIVATE /W0)
else ()
    target_compile_options(ny_qrcodegen PRIVATE -w)
endif ()

# Recursos Qt (tema .qss e ícones FM+ da janela/bandeja). O .cpp gerado pelo rcc entra
# no ny_ui; como é biblioteca estática, o main() chama Q_INIT_RESOURCE(resources) para o
# linker não descartar o registro dos recursos.
qt6_add_resources(NY_UI_RESOURCE_SOURCES resources.qrc)
target_sources(ny_ui PRIVATE ${NY_UI_RESOURCE_SOURCES})

set_target_properties(ny_ui PROPERTIES
        AUTOMOC ON
)

target_include_directories(ny_ui
        PUBLIC
        ${CMAKE_CURRENT_SOURCE_DIR}
        PRIVATE
        ${CMAKE_SOURCE_DIR}/src/hook   # ny_fps_shared.h
)

target_link_libraries(ny_ui
        PUBLIC
        ny_application
        ny_infrastructure
        Qt6::Core
        Qt6::Widgets
        Qt6::Concurrent
        Qt6::Network
        PRIVATE
        ny_qrcodegen
)

if (WIN32)
    # dnsapi: anúncio DNS-SD/mDNS nativo (DnsServiceRegister)
    target_link_libraries(ny_ui PUBLIC Psapi dnsapi)
endif()

# ── XCB Present: contagem real de FPS via eventos de apresentação de frames ──
if (UNIX AND NOT APPLE)
    find_library(XCB_LIB NAMES xcb HINTS /usr/lib/x86_64-linux-gnu /usr/lib)
    if (XCB_LIB)
        target_link_libraries(ny_ui PUBLIC ${XCB_LIB})
    endif ()

    # O .so de link (sem versão) pode não existir se libxcb-present-dev não está
    # instalado; tenta o .so versionado diretamente como fallback.
    find_library(XCB_PRESENT_LIB NAMES xcb-present
            HINTS /usr/lib/x86_64-linux-gnu /usr/lib)
    if (NOT XCB_PRESENT_LIB)
        foreach (SO_SUFFIX ".so.0" ".so.0.0.0")
            if (EXISTS "/usr/lib/x86_64-linux-gnu/libxcb-present${SO_SUFFIX}")
                set(XCB_PRESENT_LIB "/usr/lib/x86_64-linux-gnu/libxcb-present${SO_SUFFIX}")
                break()
            endif ()
        endforeach ()
    endif ()
    if (XCB_PRESENT_LIB)
        target_link_libraries(ny_ui PUBLIC ${XCB_PRESENT_LIB})
        target_compile_definitions(ny_ui PUBLIC NY_HAS_XCB_PRESENT)
        message(STATUS "[ny_ui] XCB Present encontrado: ${XCB_PRESENT_LIB}")
    else ()
        message(WARNING "[ny_ui] libxcb-present não encontrado – FPS via XCB Present desativado")
    endif ()
endif ()

if (APPLE)
    enable_language(OBJCXX)
    set(NY_UI_MAC_MM
            app/mac/MacAppIntegration.mm
            app/mac/MacLoginItem.mm
            services/mac/MacProcessProbe.mm
    )
    set_source_files_properties(${NY_UI_MAC_MM} PROPERTIES COMPILE_FLAGS "-fobjc-arc")
    target_sources(ny_ui PRIVATE
            app/mac/MacAppIntegration.hpp
            app/mac/MacLoginItem.hpp
            services/mac/MacProcessProbe.hpp
            ${NY_UI_MAC_MM}
    )
    target_link_libraries(ny_ui PUBLIC
            "-framework AppKit"
            "-framework ServiceManagement"
            "-framework Network"
            "-framework CoreGraphics"
    )
endif ()
