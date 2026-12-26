set(CMAKE_CXX_STANDARD 20)

set( SOURCES

	main.cpp
	testframework.cpp
	testframework.h
	tests/charts.cpp
	tests/charts.h
	tests/gfxstream.cpp
	tests/gfxstream.h
	tests/softgfxdevice.cpp
	tests/softgfxdevice.h
	tests/softtint.cpp
	tests/softtint.h
	tests/slotlinks.cpp
	tests/slotlinks.h
	tests/qoi.cpp
	tests/qoi.h
	tests/rangeallocator.cpp
	tests/rangeallocator.h
	tests/surfacefile.cpp
	tests/surfacefile.h
	tests/surfacefill.cpp
	tests/surfacefill.h
	tests/softshapes.cpp
	tests/softshapes.h
	tests/shaperender.cpp
	tests/shaperender.h
	tests/shapecoverage.h
	tests/warpmap.cpp
	tests/warpmap.h
	tests/warprender.cpp
	tests/warprender.h
	tests/linerender.cpp
	tests/edgemap.cpp
	tests/edgemap.h
	tests/edgemapshape.cpp
	tests/edgemapshape.h
	tests/edgemapwave.cpp
	tests/edgemapwave.h
	tests/linerender.h
	tests/textsystem.cpp
	tests/textsystem.h
)

source_group(TREE ${CMAKE_CURRENT_SOURCE_DIR} FILES ${SOURCES})

add_executable(unittester
	${SOURCES}
)

target_working_directory(unittester ${WG_ROOT} )
generate_export_header(wax BASE_NAME wg)


target_include_directories(unittester PRIVATE 
	${WONDERGUI_INCDIRS}
	${WAXSOFTGFX_INCDIRS}
	${WAXGFXSTREAM_INCDIRS}
	${WAXFREETYPEFONT_INCDIRS}
	${WAXUNICODETEXT_INCDIRS}
	${WGPLUGIN_INCDIRS}
	"${CMAKE_CURRENT_BINARY_DIR}"  # For generated header
)

target_link_libraries(unittester PRIVATE
	waxfreetypefont
	waxunicodetext
	wondergui
	waxsoftgfx
	waxgfxstream
	wgplugin
	wgpluginhost
)

# Symbol names in backtraces, so that the allocation test can tell allocations of the device
# from those of text (see allocationTest in tests/textsystem.cpp).

if(UNIX AND NOT APPLE)
	set_target_properties(unittester PROPERTIES ENABLE_EXPORTS ON)
endif()
