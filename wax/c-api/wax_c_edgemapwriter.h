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
#ifndef WAX_C_EDGEMAPWRITER_DOT_H
#define WAX_C_EDGEMAPWRITER_DOT_H
#pragma once

#include <wax_c_types.h>

#ifdef __cplusplus
extern "C" {
#endif

//____ wax_edgemapWriterBP ____________________________________________________

typedef struct wax_edgemapWriterBP_struct			// NOT BINARY EQUIVALENT!
{
	int			filterPositions;				// Non-zero to store positions with the 'EDGD' filter.
} wax_edgemapWriterBP;

WAX_EXPORT wax_obj 	wax_createEdgemapWriter( const wax_edgemapWriterBP* blueprint );
WAX_EXPORT wax_obj	wax_writeEdgemapToBlob( wax_obj edgemapWriter, wax_obj edgemap, int extraDataSize, const char * pExtraData, wax_gfxFlip flip );

#ifdef __cplusplus
}
#endif

#endif
