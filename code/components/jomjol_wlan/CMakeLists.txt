FILE(GLOB_RECURSE app_sources ${CMAKE_CURRENT_LIST_DIR}/*.*)

idf_component_register(SRCS ${app_sources}
                    INCLUDE_DIRS "."
                    REQUIRES esp_wifi esp_timer nvs_flash jomjol_helper jomjol_mqtt wpa_supplicant)


