set( SOURCES

	source/wax_backendlogger.cpp
	source/wax_backendlogger.h
	source/wax_base.cpp
	source/wax_base.h
	source/wax_blob.cpp
	source/wax_blob.h
	source/wax_blurbrush.cpp
	source/wax_blurbrush.h
	source/wax_canvaslayers.cpp
	source/wax_canvaslayers.h
	source/wax_chain.cpp
	source/wax_chain.h
	source/wax_color.cpp
	source/wax_color.h
	source/wax_componentptr.h
	source/wax_dataset.cpp
	source/wax_dataset.h
	source/wax_dynamicbuffer.h
	source/wax_enumextras.cpp
	source/wax_enumextras.h
	source/wax_geo.cpp
	source/wax_geo.h
	source/wax_backend.cpp
	source/wax_backend.h
	source/wax_device.cpp
	source/wax_device.h
	source/wax_device_gen2.cpp
	source/wax_device_gen2.h
	source/wax_devicefactory.cpp
	source/wax_devicefactory.h
	source/wax_util.cpp
	source/wax_util.h
	source/wax_unicode.cpp
	source/wax_unicode.h
	source/wax_utf8.cpp
	source/wax_utf8.h
	source/wax_gpushapes.cpp
	source/wax_gpushapes.h
	source/wax_gputools.cpp
	source/wax_gputools.h
	source/wax_gpubackend.cpp
	source/wax_gpubackend.h
	source/wax_gpuedgemap.cpp
	source/wax_gpuedgemap.h
	source/wax_gpusurface.cpp
	source/wax_gpusurface.h
	source/wax_memheap.cpp
	source/wax_memheap.h
	source/wax_mempool.cpp
	source/wax_mempool.h
	source/wax_memstack.cpp
	source/wax_memstack.h
	source/wax_object.cpp
	source/wax_object.h
	source/wax_patches.cpp
	source/wax_patches.h
	source/wax_patches.impl.h
	source/wax_pixeltools.cpp
	source/wax_pixeltools.h
	source/wax_pointers.h
	source/wax_printer.cpp
	source/wax_printer.h
	source/wax_rangeallocator.cpp
	source/wax_rangeallocator.h
	source/wax_spans.h
	source/wax_strongptr.h
	source/wax_tint.cpp
	source/wax_tint.h
	source/wax_tinttools.cpp
	source/wax_tinttools.h
	source/wax_transitions.cpp
	source/wax_transitions.h
	source/wax_types.h
	source/wax_weakptr.h
	source/compression/wax_compression.cpp
	source/compression/wax_compression.h
	source/compression/wax_lzcompression.cpp
	source/compression/wax_lzcompression.h
	source/compression/wax_meshcompression.cpp
	source/compression/wax_meshcompression.h
	source/compression/wax_q565compression.cpp
	source/compression/wax_q565compression.h
	source/compression/wax_qoicompression.cpp
	source/compression/wax_qoicompression.h
	source/compression/wax_rlecompression.cpp
	source/compression/wax_rlecompression.h
	source/compression/wax_spxcompression.cpp
	source/compression/wax_spxcompression.h
	source/font/wax_bitmapcache.cpp
	source/font/wax_bitmapcache.h
	source/font/wax_bitmapfont.cpp
	source/font/wax_bitmapfont.h
	source/font/wax_dummyfont.cpp
	source/font/wax_dummyfont.h
	source/font/wax_font.cpp
	source/font/wax_font.h
	source/font/wax_gridwalker.cpp
	source/font/wax_gridwalker.h
	source/font/wax_sysfont.cpp
	source/font/wax_sysfont.h
	source/surface/wax_surface.cpp
	source/surface/wax_surface.h
	source/surface/wax_surfacefactory.cpp
	source/surface/wax_surfacefactory.h
	source/surface/wax_surfacefileheader.h
	source/surface/wax_surfacefileinspector.cpp
	source/surface/wax_surfacefileinspector.h
	source/surface/wax_surfacereader.cpp
	source/surface/wax_surfacereader.h
	source/surface/wax_surfacewriter.cpp
	source/surface/wax_surfacewriter.h
	source/edgemap/wax_edgemap.cpp
	source/edgemap/wax_edgemap.h
	source/edgemap/wax_edgemapbox.cpp
	source/edgemap/wax_edgemapbox.h
	source/edgemap/wax_edgemapfactory.cpp
	source/edgemap/wax_edgemapfactory.h
	source/edgemap/wax_edgemapfigure.cpp
	source/edgemap/wax_edgemapfigure.h
	source/edgemap/wax_edgemapoutline.cpp
	source/edgemap/wax_edgemapoutline.h
	source/edgemap/wax_edgemappolyline.cpp
	source/edgemap/wax_edgemappolyline.h
	source/edgemap/wax_edgemapring.cpp
	source/edgemap/wax_edgemapring.h
	source/edgemap/wax_edgemapshape.cpp
	source/edgemap/wax_edgemapshape.h
	source/edgemap/wax_edgemapwave.cpp
	source/edgemap/wax_edgemapwave.h
	source/warp/wax_ballwarp.cpp
	source/warp/wax_ballwarp.h
	source/warp/wax_circularwarp.cpp
	source/warp/wax_circularwarp.h
	source/warp/wax_cylinderwarp.cpp
	source/warp/wax_cylinderwarp.h
	source/warp/wax_lenswarp.cpp
	source/warp/wax_lenswarp.h
	source/warp/wax_perspectivewarp.cpp
	source/warp/wax_perspectivewarp.h
	source/warp/wax_roundedrectwarp.cpp
	source/warp/wax_roundedrectwarp.h
	source/warp/wax_warpgenerator.cpp
	source/warp/wax_warpgenerator.h
	source/warp/wax_warpmap.cpp
	source/warp/wax_warpmap.h
	source/warp/wax_warpmapfactory.cpp
	source/warp/wax_warpmapfactory.h
	c-api/wax_c.h
	c-api/wax_c_ballwarp.cpp
	c-api/wax_c_ballwarp.h
	c-api/wax_c_base.cpp
	c-api/wax_c_base.h
	c-api/wax_c_bitmapcache.cpp
	c-api/wax_c_bitmapcache.h
	c-api/wax_c_bitmapfont.cpp
	c-api/wax_c_bitmapfont.h
	c-api/wax_c_blob.cpp
	c-api/wax_c_blob.h
	c-api/wax_c_blurbrush.cpp
	c-api/wax_c_blurbrush.h
	c-api/wax_c_canvaslayers.cpp
	c-api/wax_c_canvaslayers.h
	c-api/wax_c_circularwarp.cpp
	c-api/wax_c_circularwarp.h
	c-api/wax_c_cylinderwarp.cpp
	c-api/wax_c_cylinderwarp.h
	c-api/wax_c_lenswarp.cpp
	c-api/wax_c_lenswarp.h
	c-api/wax_c_perspectivewarp.cpp
	c-api/wax_c_perspectivewarp.h
	c-api/wax_c_edgemap.cpp
	c-api/wax_c_edgemap.h
	c-api/wax_c_edgemapfactory.cpp
	c-api/wax_c_edgemapfactory.h
	c-api/wax_c_roundedrectwarp.cpp
	c-api/wax_c_roundedrectwarp.h
	c-api/wax_c_color.cpp
	c-api/wax_c_color.h
	c-api/wax_c_font.cpp
	c-api/wax_c_font.h
	c-api/wax_c_geo.cpp
	c-api/wax_c_geo.h
	c-api/wax_c_backend.cpp
	c-api/wax_c_backend.h
	c-api/wax_c_device.cpp
	c-api/wax_c_device.h
	c-api/wax_c_util.cpp
	c-api/wax_c_util.h
	c-api/wax_c_internal.cpp
	c-api/wax_c_internal.h
	c-api/wax_c_memheap.cpp
	c-api/wax_c_memheap.h
	c-api/wax_c_object.cpp
	c-api/wax_c_object.h
	c-api/wax_c_patches.cpp
	c-api/wax_c_patches.h
	c-api/wax_c_printer.cpp
	c-api/wax_c_printer.h
	c-api/wax_c_surface.cpp
	c-api/wax_c_surface.h
	c-api/wax_c_surfacefactory.cpp
	c-api/wax_c_surfacefactory.h
	c-api/wax_c_surfacereader.cpp
	c-api/wax_c_surfacereader.h
	c-api/wax_c_surfacewriter.cpp
	c-api/wax_c_surfacewriter.h
	c-api/wax_c_sysfont.cpp
	c-api/wax_c_sysfont.h
	c-api/wax_c_tint.cpp
	c-api/wax_c_tint.h
	c-api/wax_c_types.cpp
	c-api/wax_c_types.h
	c-api/wax_c_warpgenerator.cpp
	c-api/wax_c_warpgenerator.h
	c-api/wax_c_warpmap.cpp
	c-api/wax_c_warpmap.h
	c-api/wax_c_warpmapfactory.cpp
	c-api/wax_c_warpmapfactory.h

	source/wax.h
)

set(INCDIRS
	${CMAKE_CURRENT_LIST_DIR}/source
	${CMAKE_CURRENT_LIST_DIR}/source/compression
	${CMAKE_CURRENT_LIST_DIR}/source/edgemap
	${CMAKE_CURRENT_LIST_DIR}/source/font
	${CMAKE_CURRENT_LIST_DIR}/source/surface
	${CMAKE_CURRENT_LIST_DIR}/source/warp
	${CMAKE_CURRENT_LIST_DIR}/c-api
)

#------------------------------------------------------------------------------
# Unicode text: bidi by SheenBidi, grapheme clusters, words and line breaks by
# libunibreak, both vendored in thirdparty/. Without them wax_unicode.cpp works
# on codepoints, left to right, and breaks lines at spaces. It looks for the
# headers with __has_include, so no define has to reach the targets that compile
# WAX_SOURCES themselves.
#------------------------------------------------------------------------------

option(WAX_UNICODE_TEXT "Bidi, grapheme clusters and line breaks by the Unicode rules (SheenBidi and libunibreak)" ON)

set(THIRDPARTY_SOURCES)

if(WAX_UNICODE_TEXT)
	set(TP ${PROJECT_SOURCE_DIR}/thirdparty)

	set(THIRDPARTY_SOURCES
		${CMAKE_CURRENT_LIST_DIR}/source/wax_sheenbidi.c		# Builds SheenBidi as one unit.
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

	list(APPEND INCDIRS
		${TP}/sheenbidi/Headers
		${TP}/sheenbidi/Source
		${TP}/libunibreak
	)
endif()

source_group(TREE ${CMAKE_CURRENT_SOURCE_DIR} FILES ${SOURCES})
source_group(thirdparty FILES ${THIRDPARTY_SOURCES})

add_library( wax STATIC ${SOURCES} ${THIRDPARTY_SOURCES} )
generate_export_header(wax BASE_NAME wax)

target_include_directories(wax PRIVATE ${INCDIRS}
	"${CMAKE_CURRENT_BINARY_DIR}"  # For generated header
)


list(TRANSFORM SOURCES PREPEND ${CMAKE_CURRENT_LIST_DIR}/ )
set(WAX_SOURCES ${SOURCES} ${THIRDPARTY_SOURCES} PARENT_SCOPE)
set(WAX_INCDIRS ${INCDIRS} PARENT_SCOPE)
