idf_component_register(SRCS "procedural_motion.c" "servo_motion.c" "hello_world_main.c" "commands.c" "motion_requests.c"
                       PRIV_REQUIRES spi_flash esp_timer esp_driver_uart
                       INCLUDE_DIRS "")
