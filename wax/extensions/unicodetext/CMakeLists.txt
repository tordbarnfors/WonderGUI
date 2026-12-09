#------------------------------------------------------------------------------
# The rules of Unicode for text, from SheenBidi (bidi, scripts, character
# categories) and libunibreak (grapheme clusters, words, line breaks), both
# vendored in thirdparty/. Wax core only has simple rules, see wax_unicode.h.
#
# Code that compiles this extension's sources into its own target (such as
# streamgendll and the test plugins) must have C enabled.
#------------------------------------------------------------------------------

set(TP ${PROJECT_SOURCE_DIR}/thirdparty)

set(SOURCES
	wax_unicodetext.h
	wax_unicodetext.cpp
	wax_c_unicodetext.h
	wax_c_unicodetext.cpp
	wax_sheenbidi.c				# Builds SheenBidi as one unit.
)

set(THIRDPARTY_SOURCES
	${TP}/libunibreak/unibreakbase.c
	${TP}/libunibreak/unibreakdef.c
	${TP}/libunibreak/linebreak.c
	${TP}/libunibreak/linebreakdata.c
	${TP}/libunibreak/linebreakdef.c
	${TP}/libunibreak/eastasianwidthdef.c
	${TP}/libunibreak/emojidef.c
	${TP}/libunibreak/graphemebreak.c
	${TP}/libunibreak/wordbreak.c
)

set(INCDIRS
	${CMAKE_CURRENT_LIST_DIR}
)

set(THIRDPARTY_INCDIRS
	${TP}/sheenbidi/Headers
	${TP}/sheenbidi/Source
	${TP}/libunibreak
)

source_group(TREE ${CMAKE_CURRENT_SOURCE_DIR} FILES ${SOURCES})
source_group(thirdparty FILES ${THIRDPARTY_SOURCES})

add_library( waxunicodetext STATIC ${SOURCES} ${THIRDPARTY_SOURCES} )
generate_export_header(waxunicodetext BASE_NAME wax)

target_link_libraries( waxunicodetext
	wax
)

target_include_directories(waxunicodetext PRIVATE
	${INCDIRS}
	${THIRDPARTY_INCDIRS}
	${WAX_INCDIRS}
	"${CMAKE_CURRENT_BINARY_DIR}"  # For generated header
)


list(TRANSFORM SOURCES PREPEND ${CMAKE_CURRENT_LIST_DIR}/ )
set(WAXUNICODETEXT_SOURCES ${SOURCES} ${THIRDPARTY_SOURCES} PARENT_SCOPE)
set(WAXUNICODETEXT_INCDIRS ${INCDIRS} ${THIRDPARTY_INCDIRS} PARENT_SCOPE)
