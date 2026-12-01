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
#include <wax_streamrastermapfactory.h>
#include <wax_streamrastermap.h>

namespace wax
{
	const TypeInfo StreamRastermapFactory::TYPEINFO = { "StreamRastermapFactory", &RastermapFactory::TYPEINFO };

	//____ typeInfo() _________________________________________________________

	const TypeInfo& StreamRastermapFactory::typeInfo(void) const
	{
		return TYPEINFO;
	}

	//____ createRastermap() __________________________________________________

	Rastermap_p StreamRastermapFactory::createRastermap( const Rastermap::Blueprint& blueprint )
	{
		return StreamRastermap::create(m_pEncoder, blueprint);
	}

} // namespace wax
