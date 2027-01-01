# Component of the ESP-IDF. The library itself is plain C99 and needs nothing else.
if(ESP_PLATFORM)
    idf_component_register(SRCS "src/sht4x.c"
                           INCLUDE_DIRS "include")
endif()
