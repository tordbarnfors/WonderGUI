#------------------------------------------------------------------------------
# FreeType
#
# Only looked for here, so nothing needs it unless this extension is built.
# Code that compiles this extension's sources into its own target (such as
# streamgendll and the test plugins) links Freetype::Freetype and
# harfbuzz::harfbuzz as well, so the targets are made visible to the whole build.
#------------------------------------------------------------------------------

find_package(Freetype QUIET)

if(Freetype_FOUND)
	set_target_properties(Freetype::Freetype PROPERTIES IMPORTED_GLOBAL TRUE)
elseif(WONDERGUI_FETCH_DEPS)
	include(FetchContent)
	FetchContent_Declare(
		freetype
		GIT_REPOSITORY https://github.com/freetype/freetype.git
		GIT_TAG        VER-2-14-3
	)
	block()
		set(CMAKE_FOLDER thirdparty)
		set(FT_DISABLE_HARFBUZZ ON CACHE BOOL "" FORCE)		# HarfBuzz is used beside FreeType, not by it.
		FetchContent_MakeAvailable(freetype)
	endblock()
	add_library(Freetype::Freetype ALIAS freetype)
endif()

if(NOT TARGET Freetype::Freetype)
	message(FATAL_ERROR "FreeType not found. Install it, or enable WONDERGUI_FETCH_DEPS to download it.")
endif()

#------------------------------------------------------------------------------
# HarfBuzz
#
# Shapes text for FreeTypeFont. Looked for and made visible like FreeType. When
# downloaded, only its single-file build (src/harfbuzz.cc) is compiled, with
# none of its optional dependencies, as position independent code so that it
# can go into the shared libraries that compile this extension in.
#------------------------------------------------------------------------------

find_package(harfbuzz CONFIG QUIET)

if(TARGET harfbuzz::harfbuzz)
	set_target_properties(harfbuzz::harfbuzz PROPERTIES IMPORTED_GLOBAL TRUE)
elseif(WONDERGUI_FETCH_DEPS)
	include(FetchContent)
	FetchContent_Declare(
		harfbuzz
		GIT_REPOSITORY https://github.com/harfbuzz/harfbuzz.git
		GIT_TAG        15.2.0
		GIT_SHALLOW    TRUE
		SOURCE_SUBDIR  no-cmake				# Only the sources are wanted, not its own build.
	)
	FetchContent_MakeAvailable(harfbuzz)

	add_library(waxharfbuzz STATIC ${harfbuzz_SOURCE_DIR}/src/harfbuzz.cc)
	target_include_directories(waxharfbuzz SYSTEM PUBLIC ${harfbuzz_SOURCE_DIR}/src)
	set_target_properties(waxharfbuzz PROPERTIES
		FOLDER						thirdparty
		POSITION_INDEPENDENT_CODE	ON
		CXX_VISIBILITY_PRESET		hidden
		VISIBILITY_INLINES_HIDDEN	ON
	)
	if(MSVC)
		target_compile_options(waxharfbuzz PRIVATE /bigobj)
	endif()
	add_library(harfbuzz::harfbuzz ALIAS waxharfbuzz)
endif()

if(NOT TARGET harfbuzz::harfbuzz)
	message(FATAL_ERROR "HarfBuzz not found. Install it, or enable WONDERGUI_FETCH_DEPS to download it.")
endif()


set(SOURCES
    wax_freetypefont.h
    wax_freetypefont.cpp
    wax_c_freetypefont.h
    wax_c_freetypefont.cpp
)


set(INCDIRS
   ${CMAKE_CURRENT_LIST_DIR}
)

source_group(TREE ${CMAKE_CURRENT_SOURCE_DIR} FILES ${SOURCES})

add_library( waxfreetypefont STATIC ${SOURCES} )
generate_export_header(waxfreetypefont BASE_NAME wax)

target_link_libraries( waxfreetypefont 
    wax
    Freetype::Freetype
    harfbuzz::harfbuzz
)

target_include_directories(waxfreetypefont PRIVATE
    ${INCDIRS}
    ${WAX_INCDIRS}
    ${FREETYPE2_INCDIR}
	"${CMAKE_CURRENT_BINARY_DIR}"  # For generated header
)


list(TRANSFORM SOURCES PREPEND ${CMAKE_CURRENT_LIST_DIR}/ )
set(WAXFREETYPEFONT_SOURCES ${SOURCES} PARENT_SCOPE)
set(WAXFREETYPEFONT_INCDIRS ${INCDIRS} PARENT_SCOPE)