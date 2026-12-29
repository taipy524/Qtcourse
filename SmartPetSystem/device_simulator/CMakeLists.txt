add_library(smartpet_simulator_core STATIC
    src/auto_policy.h src/auto_policy.cpp
    src/simulator_engine.h src/simulator_engine.cpp
    src/simulator_connection.h src/simulator_connection.cpp
)
target_include_directories(smartpet_simulator_core PUBLIC ${CMAKE_CURRENT_SOURCE_DIR}/src)
target_link_libraries(smartpet_simulator_core PUBLIC smartpet_common Qt5::Core Qt5::Network)

add_executable(smartpet_simulator
    src/main.cpp
    src/simulator_window.h src/simulator_window.cpp
)
target_link_libraries(smartpet_simulator PRIVATE smartpet_simulator_core Qt5::Widgets)
set_target_properties(smartpet_simulator PROPERTIES OUTPUT_NAME "smartpet_simulator")

add_executable(smartpet_feeding_simulator
    src/feeding_simulator_main.cpp
    src/feeding_simulator_window.h src/feeding_simulator_window.cpp
)
target_link_libraries(smartpet_feeding_simulator PRIVATE smartpet_simulator_core Qt5::Widgets)
set_target_properties(smartpet_feeding_simulator PROPERTIES OUTPUT_NAME "smartpet_feeding_simulator")

if(WIN32)
    set_target_properties(smartpet_simulator PROPERTIES WIN32_EXECUTABLE TRUE)
    set_target_properties(smartpet_feeding_simulator PROPERTIES WIN32_EXECUTABLE TRUE)
    if(TARGET Qt5::WinMain)
        target_link_libraries(smartpet_simulator PRIVATE Qt5::WinMain)
        target_link_libraries(smartpet_feeding_simulator PRIVATE Qt5::WinMain)
    endif()
endif()
