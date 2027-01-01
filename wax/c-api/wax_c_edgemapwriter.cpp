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

inline Compressor* getCompressor(wax_obj obj) {
	return static_cast<Compressor*>(reinterpret_cast<Object*>(obj));
}

inline Filter* getFilter(wax_obj obj) {
	return static_cast<Filter*>(reinterpret_cast<Object*>(obj));
}

wax_obj wax_createEdgemapWriter( const wax_edgemapWriterBP* blueprint )
{
	EdgemapWriter::Blueprint bp;
	bp.bandCompressor = getCompressor(blueprint->bandCompressor);
	bp.bandFilter = getFilter(blueprint->bandFilter);
	bp.colorIndexCompressor = getCompressor(blueprint->colorIndexCompressor);
	bp.colorIndexFilter = getFilter(blueprint->colorIndexFilter);
	bp.extrasCompressor = getCompressor(blueprint->extrasCompressor);
	bp.extrasFilter = getFilter(blueprint->extrasFilter);
	bp.paletteCompressor = getCompressor(blueprint->paletteCompressor);
	bp.paletteFilter = getFilter(blueprint->paletteFilter);
	bp.positionCompressor = getCompressor(blueprint->positionCompressor);
	bp.positionFilter = getFilter(blueprint->positionFilter);
	bp.rowCompressor = getCompressor(blueprint->rowCompressor);
	bp.rowFilter = getFilter(blueprint->rowFilter);
	bp.tintCompressor = getCompressor(blueprint->tintCompressor);
	bp.tintFilter = getFilter(blueprint->tintFilter);

	auto pWriter = EdgemapWriter::create(bp);
	if( !pWriter )
		return nullptr;

	pWriter->retain();
	return static_cast<Object*>(pWriter);
}

wax_obj	wax_writeEdgemapToBlob( wax_obj edgemapWriter, wax_obj edgemap, int extraDataSize, const char * pExtraData )
{
	auto pEdgemap = static_cast<Edgemap*>(reinterpret_cast<Object*>(edgemap));
	auto pBlob = getPtr(edgemapWriter)->writeEdgemapToBlob(pEdgemap, extraDataSize, pExtraData);
	if( !pBlob )
		return nullptr;

	pBlob->retain();
	return static_cast<Object*>(pBlob);
}
