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
#include <wax_c_compression.h>
#include <wax_deltafilter.h>
#include <wax_lzcompression.h>

using namespace wax;

wax_obj wax_createDeltaFilter( const wax_deltaFilterBP* blueprint )
{
	DeltaFilter::Blueprint bp;
	bp.groupBytes = (blueprint->groupBytes != 0);
	bp.primSize = blueprint->primSize;

	auto pFilter = DeltaFilter::create(bp);
	if( !pFilter )
		return nullptr;

	pFilter->retain();
	return static_cast<Object*>(pFilter);
}

wax_obj wax_createLZCompressor( void )
{
	auto pCompressor = LZCompressor::create();
	pCompressor->retain();
	return static_cast<Object*>(pCompressor);
}
