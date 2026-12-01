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
#include <wg_plugincalls.h>
#include <wg_pluginrastermap.h>
#include <wg_pluginrastermapfactory.h>

namespace wg
{
	const TypeInfo PluginRastermapFactory::TYPEINFO = { "PluginRastermapFactory", &RastermapFactory::TYPEINFO };

	//____ typeInfo() _________________________________________________________

	const TypeInfo& PluginRastermapFactory::typeInfo(void) const
	{
		return TYPEINFO;
	}

	//____ createRastermap() __________________________________________________
	// The host makes its rastermap from the blueprint, and ours is made from the same one.
	// The finalizer is ours alone.

	Rastermap_p PluginRastermapFactory::createRastermap( const Rastermap::Blueprint& blueprint )
	{
		wax_rastermapBP cBP;

		cBP.colors = blueprint.colors;
		cBP.edges = blueprint.edges;
		cBP.layout = (wax_rastermapLayout) blueprint.layout;
		cBP.size = { blueprint.size.w, blueprint.size.h };
		cBP.tiling = blueprint.tiling;

		auto obj = PluginCalls::rastermapFactory->createRastermap(m_cFactory, &cBP);
		if (!obj)
			return nullptr;

		auto pRastermap = PluginRastermap::create(obj, blueprint);
		PluginCalls::object->release(obj);
		return pRastermap;
	}

} // namespace wg
