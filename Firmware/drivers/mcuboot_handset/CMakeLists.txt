# This module is supplied only to the handset-powered MCUboot child image.
target_sources(app PRIVATE ${CMAKE_CURRENT_LIST_DIR}/paced_flash.c)
target_link_options(zephyr_interface INTERFACE -Wl,--wrap=flash_area_read -Wl,--wrap=flash_area_write
                    -Wl,--wrap=flash_area_erase)
