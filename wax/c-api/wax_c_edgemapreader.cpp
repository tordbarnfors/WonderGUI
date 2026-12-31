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
#include <wax_c_edgemapreader.h>
#include <wax_edgemapreader.h>

using namespace wax;

inline EdgemapReader* getPtr(wax_obj obj) {
	return static_cast<EdgemapReader*>(reinterpret_cast<Object*>(obj));
}

wax_obj wax_createEdgemapReader( const wax_edgemapReaderBP* blueprint )
{
	EdgemapReader::Blueprint bp;
	bp.factory = blueprint->factory == nullptr ? nullptr : static_cast<EdgemapFactory*>(reinterpret_cast<Object*>(blueprint->factory));

	auto pReader = EdgemapReader::create(bp);
	if( !pReader )
		return nullptr;

	pReader->retain();
	return static_cast<Object*>(pReader);
}

wax_obj wax_readEdgemapFromBlob( wax_obj edgemapReader, wax_obj blob, wax_gfxFlip * pFlip )
{
	GfxFlip flip = GfxFlip::None;
	auto pEdgemap = getPtr(edgemapReader)->readEdgemapFromBlob(static_cast<Blob*>(reinterpret_cast<Object*>(blob)), &flip);
	if( !pEdgemap )
		return nullptr;

	if( pFlip )
		*pFlip = (wax_gfxFlip) flip;

	pEdgemap->retain();
	return static_cast<Object*>(pEdgemap);
}

wax_obj wax_readEdgemapFromMemory( wax_obj edgemapReader, const char * pData, int nBytes, wax_gfxFlip * pFlip )
{
	GfxFlip flip = GfxFlip::None;
	auto pEdgemap = getPtr(edgemapReader)->readEdgemapFromMemory(pData, nBytes, &flip);
	if( !pEdgemap )
		return nullptr;

	if( pFlip )
		*pFlip = (wax_gfxFlip) flip;

	pEdgemap->retain();
	return static_cast<Object*>(pEdgemap);
}
