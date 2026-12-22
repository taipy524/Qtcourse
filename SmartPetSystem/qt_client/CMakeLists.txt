set(CLIENT_CORE_SOURCES
    src/domain/domain.h src/domain/domain.cpp
    src/database/database.h src/database/database.cpp
    src/database/pet_repository.h src/database/pet_repository.cpp
    src/database/feeding_repository.h src/database/feeding_repository.cpp
    src/database/environment_repository.h src/database/environment_repository.cpp
    src/database/device_repository.h src/database/device_repository.cpp
    src/database/alarm_repository.h src/database/alarm_repository.cpp
    src/database/settings_repository.h src/database/settings_repository.cpp
    src/network/device_server.h src/network/device_server.cpp
    src/network/command_manager.h src/network/command_manager.cpp
    src/services/alarm_service.h src/services/alarm_service.cpp
    src/services/pet_service.h src/services/pet_service.cpp
    src/services/device_service.h src/services/device_service.cpp
    src/services/environment_service.h src/services/environment_service.cpp
    src/services/control_service.h src/services/control_service.cpp
    src/services/feeding_service.h src/services/feeding_service.cpp
    src/app/app_context.h src/app/app_context.cpp
    src/models/record_table_model.h src/models/record_table_model.cpp
    src/widgets/trend_chart_widget.h src/widgets/trend_chart_widget.cpp
    src/widgets/value_card.h src/widgets/value_card.cpp
    src/ui/ui_helpers.h src/ui/ui_helpers.cpp
    src/ui/pet_page.h src/ui/pet_page.cpp
    src/ui/environment_page.h src/ui/environment_page.cpp
    src/ui/control_page.h src/ui/control_page.cpp
    src/ui/feeding_page.h src/ui/feeding_page.cpp
    src/ui/device_page.h src/ui/device_page.cpp
    src/ui/alarm_page.h src/ui/alarm_page.cpp
    src/ui/main_window.h src/ui/main_window.cpp
)

add_library(smartpet_client_core STATIC ${CLIENT_CORE_SOURCES})
target_include_directories(smartpet_client_core PUBLIC
    ${CMAKE_CURRENT_SOURCE_DIR}/src
    ${CMAKE_CURRENT_SOURCE_DIR}/src/app
    ${CMAKE_CURRENT_SOURCE_DIR}/src/domain
    ${CMAKE_CURRENT_SOURCE_DIR}/src/database
    ${CMAKE_CURRENT_SOURCE_DIR}/src/network
    ${CMAKE_CURRENT_SOURCE_DIR}/src/services
    ${CMAKE_CURRENT_SOURCE_DIR}/src/models
    ${CMAKE_CURRENT_SOURCE_DIR}/src/widgets
    ${CMAKE_CURRENT_SOURCE_DIR}/src/ui
    ${CMAKE_SOURCE_DIR}/common
)
target_link_libraries(smartpet_client_core PUBLIC
    smartpet_common Qt5::Core Qt5::Gui Qt5::Widgets Qt5::Network Qt5::Sql
)

add_executable(smartpet_client
    src/main.cpp
    resources/resources.qrc
)
target_link_libraries(smartpet_client PRIVATE smartpet_client_core)
if(WIN32)
    set_target_properties(smartpet_client PROPERTIES WIN32_EXECUTABLE TRUE)
    if(TARGET Qt5::WinMain)
        target_link_libraries(smartpet_client PRIVATE Qt5::WinMain)
    endif()
endif()
