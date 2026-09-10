set(src_dirs
            TOUCH
            DISPLAY
            SPI
            WEATHER
            NTP
            WIFISTA
            OLED)

set(include_dirs
            TOUCH
            DISPLAY
            SPI
            WEATHER
            NTP
            WIFISTA
            OLED)

set(requires
            esp_http_client
            mbedtls
            zlib
            json
            esp_wifi
            driver)

idf_component_register(SRC_DIRS ${src_dirs} INCLUDE_DIRS ${include_dirs} REQUIRES ${requires})

component_compile_options(-ffast-math -O3 -Wno-error=format=-Wno-format)