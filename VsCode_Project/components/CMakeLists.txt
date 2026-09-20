# 1. 显式、强行递归搜寻 lvgl 目录下的所有 .c 文件（确保一个不漏）
file(GLOB_RECURSE LVGL_SRCS "${CMAKE_CURRENT_SOURCE_DIR}/lvgl/*.c")

# 2. 显式递归搜寻组件目录下所有子目录（LV_TICK, TOUCH, DISPLAY 等）的所有 .c 文件
file(GLOB_RECURSE OTHER_SRCS 
    "${CMAKE_CURRENT_SOURCE_DIR}/LV_TICK/*.c"
    "${CMAKE_CURRENT_SOURCE_DIR}/TOUCH/*.c"
    "${CMAKE_CURRENT_SOURCE_DIR}/DISPLAY/*.c"
    "${CMAKE_CURRENT_SOURCE_DIR}/SPI/*.c"
    "${CMAKE_CURRENT_SOURCE_DIR}/WEATHER/*.c"
    "${CMAKE_CURRENT_SOURCE_DIR}/NTP/*.c"
    "${CMAKE_CURRENT_SOURCE_DIR}/WIFISTA/*.c"
    "${CMAKE_CURRENT_SOURCE_DIR}/TEMP_SENSOR/*.c"
    "${CMAKE_CURRENT_SOURCE_DIR}/TILT_SWITCH/*.c"
    "${CMAKE_CURRENT_SOURCE_DIR}/Buzzer/*.c"
)

# 3. 将 LVGL 源码与所有子模块源码强行合并为一个完整列表
set(ALL_SRCS ${LVGL_SRCS} ${OTHER_SRCS})

# 4. 包含头文件目录
set(include_dirs
    Buzzer
    TILT_SWITCH
    TEMP_SENSOR
    LV_TICK
    lvgl
    lvgl/src
    TOUCH
    DISPLAY
    SPI
    WEATHER
    NTP
    WIFISTA)

set(requires
    esp_timer
    esp_http_client
    mbedtls
    zlib
    json
    esp_wifi
    driver)

# 5. 注册组件：强行把所有合并后的 .c 文件传给 SRCS
idf_component_register(
    SRCS ${ALL_SRCS}
    INCLUDE_DIRS ${include_dirs}
    REQUIRES ${requires}
)

# 目录内容变化时自动重新配置 (等价于安全的 CONFIGURE_DEPENDS;
# 注意: 本文件会被 IDF 以 script 模式预展开, 直接使用 file(GLOB ... CONFIGURE_DEPENDS)
# 会报 "invalid for script and package modes", 故改用标准属性机制)
set_property(DIRECTORY APPEND PROPERTY CMAKE_CONFIGURE_DEPENDS
    "${CMAKE_CURRENT_SOURCE_DIR}/LV_TICK"
    "${CMAKE_CURRENT_SOURCE_DIR}/TOUCH"
    "${CMAKE_CURRENT_SOURCE_DIR}/DISPLAY"
    "${CMAKE_CURRENT_SOURCE_DIR}/SPI"
    "${CMAKE_CURRENT_SOURCE_DIR}/WEATHER"
    "${CMAKE_CURRENT_SOURCE_DIR}/NTP"
    "${CMAKE_CURRENT_SOURCE_DIR}/WIFISTA"
    "${CMAKE_CURRENT_SOURCE_DIR}/TEMP_SENSOR"
    "${CMAKE_CURRENT_SOURCE_DIR}/TILT_SWITCH"
    "${CMAKE_CURRENT_SOURCE_DIR}/Buzzer"
)
component_compile_options(-ffast-math -O3 -Wno-error=format -Wno-format)