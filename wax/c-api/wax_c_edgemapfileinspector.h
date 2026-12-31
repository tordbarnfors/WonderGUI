/*=========================================================================

                             >>> WonderGUI <<<

  This file is part of Tord Bärnfors' WonderGUI UI Toolkit and copyright
  Tord Bärnfors, Sweden [mail: first name AT barnfors DOT c_o_m].

                                -----------

  The WonderGUI UI Toolkit is free software; you can redistribute
  this file and/or modify it under the terms of the GNU General Public
  License as published by the Free Software Foundation; either
  version 2 of the License, or (at your option) any later version.

                                -----------

  The WonderGUI UI Toolkit is also available for use in commercial
  closed source projects under a separate license. Interested parties
  should contact Bärnfors Technology AB [www.barnfors.com] for details.

=========================================================================*/
#ifndef WAX_C_EDGEMAPFILEINSPECTOR_DOT_H
#define WAX_C_EDGEMAPFILEINSPECTOR_DOT_H
#pragma once

#include <wax_c_types.h>
#include <wax_c_edgemap.h>

#ifdef __cplusplus
extern "C" {
#endif

//____ wax_edgemapFileSection _________________________________________________

typedef enum
{
	WAX_EDGEMAPFILESECTION_POSITIONS = 0,
	WAX_EDGEMAPFILESECTION_COLORINDEX,
	WAX_EDGEMAPFILESECTION_PALETTE,
	WAX_EDGEMAPFILESECTION_ROWS,
	WAX_EDGEMAPFILESECTION_BANDS,
	WAX_EDGEMAPFILESECTION_TINTS,
	WAX_EDGEMAPFILESECTION_EXTRADATA
} wax_edgemapFileSection;

// Null if the data is not an edgemap file, see EdgemapFileInspector. The data is to outlive
// the inspector, a blob is kept by it.

WAX_EXPORT wax_obj			wax_createEdgemapFileInspector( const void * pData, int nBytes );
WAX_EXPORT wax_obj			wax_createEdgemapFileInspectorFromBlob( wax_obj blob );

WAX_EXPORT wax_edgemapBP	wax_edgemapFileBlueprint( wax_obj edgemapFileInspector );
WAX_EXPORT wax_gfxFlip		wax_edgemapFileFlip( wax_obj edgemapFileInspector );
WAX_EXPORT int				wax_edgemapFileRenderEdges( wax_obj edgemapFileInspector );
WAX_EXPORT int				wax_edgemapFileMaxEdges( wax_obj edgemapFileInspector );
WAX_EXPORT int				wax_edgemapFileBytes( wax_obj edgemapFileInspector );

WAX_EXPORT int				wax_edgemapFileSectionOffset( wax_obj edgemapFileInspector, wax_edgemapFileSection section );
WAX_EXPORT int				wax_edgemapFileSectionBytes( wax_obj edgemapFileInspector, wax_edgemapFileSection section );
WAX_EXPORT int				wax_edgemapFileSectionEntries( wax_obj edgemapFileInspector, wax_edgemapFileSection section );
WAX_EXPORT int				wax_isEdgemapFileSectionFiltered( wax_obj edgemapFileInspector, wax_edgemapFileSection section );
WAX_EXPORT int				wax_isEdgemapFileSectionCompressed( wax_obj edgemapFileInspector, wax_edgemapFileSection section );

WAX_EXPORT wax_obj			wax_edgemapFileExtraData( wax_obj edgemapFileInspector );		// A blob, decompressed, or null.

#ifdef __cplusplus
}
#endif

#endif
