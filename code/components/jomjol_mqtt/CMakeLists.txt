FILE(GLOB_RECURSE app_sources ${CMAKE_CURRENT_LIST_DIR}/*.*)

idf_component_register(SRCS ${app_sources}
                    INCLUDE_DIRS "."
                    REQUIRES esp_timer esp-tflite-micro mqtt jomjol_tfliteclass jomjol_helper jomjol_wlan cjson)
