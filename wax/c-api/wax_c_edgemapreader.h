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
#ifndef WAX_C_EDGEMAPREADER_DOT_H
#define WAX_C_EDGEMAPREADER_DOT_H
#pragma once

#include <wax_c_types.h>

#ifdef __cplusplus
extern "C" {
#endif

//____ wax_edgemapReaderBP ____________________________________________________

typedef struct wax_edgemapReaderBP_struct			// NOT BINARY EQUIVALENT!
{
	wax_obj				factory;					// The default edgemap factory if null.
} wax_edgemapReaderBP;

WAX_EXPORT wax_obj 	wax_createEdgemapReader( const wax_edgemapReaderBP* blueprint );

// pFlip gets the flip the edgemap is to be drawn with, unless null.

WAX_EXPORT wax_obj	wax_readEdgemapFromBlob( wax_obj edgemapReader, wax_obj blob, wax_gfxFlip * pFlip );
WAX_EXPORT wax_obj	wax_readEdgemapFromMemory( wax_obj edgemapReader, const char * pData, int nBytes, wax_gfxFlip * pFlip );

#ifdef __cplusplus
}
#endif

#endif
