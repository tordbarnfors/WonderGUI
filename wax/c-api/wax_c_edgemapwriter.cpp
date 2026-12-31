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
#include <wax_c_edgemapwriter.h>
#include <wax_edgemapwriter.h>

using namespace wax;

inline EdgemapWriter* getPtr(wax_obj obj) {
	return static_cast<EdgemapWriter*>(reinterpret_cast<Object*>(obj));
}

wax_obj wax_createEdgemapWriter( const wax_edgemapWriterBP* blueprint )
{
	EdgemapWriter::Blueprint bp;
	bp.filterPositions = (blueprint->filterPositions != 0);

	auto pWriter = EdgemapWriter::create(bp);
	if( !pWriter )
		return nullptr;

	pWriter->retain();
	return static_cast<Object*>(pWriter);
}

wax_obj	wax_writeEdgemapToBlob( wax_obj edgemapWriter, wax_obj edgemap, int extraDataSize, const char * pExtraData, wax_gfxFlip flip )
{
	auto pEdgemap = static_cast<Edgemap*>(reinterpret_cast<Object*>(edgemap));
	auto pBlob = getPtr(edgemapWriter)->writeEdgemapToBlob(pEdgemap, extraDataSize, pExtraData, (GfxFlip) flip);
	if( !pBlob )
		return nullptr;

	pBlob->retain();
	return static_cast<Object*>(pBlob);
}
