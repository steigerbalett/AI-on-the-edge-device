FILE(GLOB_RECURSE app_sources ${CMAKE_CURRENT_LIST_DIR}/*.*)

idf_component_register(SRCS ${app_sources}
                    INCLUDE_DIRS "."
                    REQUIRES esp_netif esp-tflite-micro jomjol_logfile jomjol_configfile)


