# OpenLara is header-only: the engine is compiled in the translation unit that
# includes game.h (main/openlara_tanmatsu.cpp). This component only builds the
# bundled libraries and exports the include path and platform define.
# minimp3 (LGPL) is left out: MP3 decoding is disabled for _OS_TANMATSU.
idf_component_register(
	SRCS
		"src/libs/tinf/tinflate.c"
		"src/libs/stb_vorbis/stb_vorbis.c"
	INCLUDE_DIRS
		"src"
)

target_compile_definitions(${COMPONENT_LIB} PUBLIC __TANMATSU__=1)
target_compile_options(${COMPONENT_LIB} PRIVATE -O3 -w)
