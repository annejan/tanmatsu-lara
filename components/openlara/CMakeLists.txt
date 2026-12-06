# OpenLara is header-only: the engine is compiled in the translation unit that
# includes game.h (main/openlara_tanmatsu.cpp). This component only builds the
# bundled libraries and exports the include path and platform define.
# minimp3 (LGPL) is left out: _OS_TANMATSU decodes MP3 with dr_mp3 (public
# domain or MIT-0) instead.
idf_component_register(
	SRCS
		"src/libs/tinf/tinflate.c"
		"src/libs/stb_vorbis/stb_vorbis.c"
		"src/libs/dr_mp3/dr_mp3.c"
	INCLUDE_DIRS
		"src"
)

target_compile_definitions(${COMPONENT_LIB} PUBLIC __TANMATSU__=1)
target_compile_options(${COMPONENT_LIB} PRIVATE -O3 -w)
