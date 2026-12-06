idf_build_get_property(idf_target IDF_TARGET)
if("${idf_target}" STREQUAL "esp32p4")
list(APPEND extra_requires esp-hosted-tanmatsu)
endif()

idf_component_register(
	SRCS
		"main.cpp"
		"openlara_tanmatsu.cpp"
		"display.c"
		"audio.c"
		"sdlog.c"
		"crash.c"
		"fastread.c"
	PRIV_REQUIRES
		esp_lcd
		esp_driver_ppa
		esp_mm
		esp_driver_i2s
		esp_timer
		esp_pm
		esp_system
		bootloader_support
		fatfs
		sdmmc
		pthread
		nvs_flash
		badge-bsp
		pax-gfx
		badge_hid
		openlara
		${extra_requires}
	INCLUDE_DIRS
		"."
)

# The engine is compiled in openlara_tanmatsu.cpp. It is old-school C++ that
# memsets classes and ignores many warnings; keep the build quiet and fast.
set_source_files_properties(openlara_tanmatsu.cpp PROPERTIES COMPILE_OPTIONS
	"-O3;-ffast-math;-fno-rtti;-w;-Wno-error")

idf_build_set_property(COMPILE_OPTIONS "-Wno-error=unused-variable" APPEND)
idf_build_set_property(COMPILE_OPTIONS "-Wno-error=unused-const-variable" APPEND)

# A crash goes back to the launcher (crash.c)
target_link_libraries(${COMPONENT_LIB} INTERFACE "-Wl,--wrap=esp_panic_handler")
# Big reads from the SD card skip stdio (fastread.c)
target_link_libraries(${COMPONENT_LIB} INTERFACE "-Wl,--wrap=fread")
