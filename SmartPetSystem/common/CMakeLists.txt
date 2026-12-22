add_library(smartpet_common STATIC
    protocol.h protocol.cpp
    protocol_codec.h protocol_codec.cpp
    message_framer.h message_framer.cpp
    time_utils.h time_utils.cpp
)
target_include_directories(smartpet_common PUBLIC ${CMAKE_CURRENT_SOURCE_DIR})
target_link_libraries(smartpet_common PUBLIC Qt5::Core)
