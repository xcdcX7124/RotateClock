idf_component_register(
    SRCS 
        "main.c"
        "lv_port/lv_port_disp.c"
        "lv_port/lv_port_indev.c"
        "ui/ui_theme.c"
        "ui/ui_manager.c"
        "ui/ui_screen_home.c"
        "ui/ui_screen_weather.c"
        "ui/ui_screen_env.c"
        "ui/ui_screen_calendar.c"
        "ui/ui_screen_timer.c"
        "ui/ui_screen_settings.c"
        "ui/ui_calendar_marks.c"
        "ui/ui_orientation.c"
        "ui/ui_font_cjk_14.c"
        "ui/ui_font_cjk_16.c"
    INCLUDE_DIRS 
        "." 
        "lv_port"
        "ui"
)






