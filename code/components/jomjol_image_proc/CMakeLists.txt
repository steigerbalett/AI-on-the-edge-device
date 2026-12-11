FILE(GLOB_RECURSE app_sources ${CMAKE_CURRENT_SOURCE_DIR}/*.*)

idf_component_register(SRCS ${app_sources}
                    INCLUDE_DIRS "."
                    REQUIRES jomjol_helper jomjol_logfile esp_timer esp_http_server esp_driver_gpio jomjol_fileserver_ota) 


