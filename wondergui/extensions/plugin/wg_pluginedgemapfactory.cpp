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
#include <wg_pluginedgemap.h>
#include <wg_pluginedgemapfactory.h>

namespace wg
{
	const TypeInfo PluginEdgemapFactory::TYPEINFO = { "PluginEdgemapFactory", &EdgemapFactory::TYPEINFO };

	//____ typeInfo() _________________________________________________________

	const TypeInfo& PluginEdgemapFactory::typeInfo(void) const
	{
		return TYPEINFO;
	}

	//____ createEdgemap() __________________________________________________
	// The host makes its edgemap from the blueprint, and ours is made from the same one.
	// The finalizer is ours alone.

	Edgemap_p PluginEdgemapFactory::createEdgemap( const Edgemap::Blueprint& blueprint )
	{
		wax_edgemapBP cBP;

		cBP.axis = (wax_axis) blueprint.axis;
		cBP.colors = blueprint.colors;
		cBP.edges = blueprint.edges;
		cBP.layout = (wax_edgemapLayout) blueprint.layout;
		cBP.size = { blueprint.size.w, blueprint.size.h };
		cBP.tiling = blueprint.tiling;

		auto obj = PluginCalls::edgemapFactory->createEdgemap(m_cFactory, &cBP);
		if (!obj)
			return nullptr;

		auto pEdgemap = PluginEdgemap::create(obj, blueprint);
		PluginCalls::object->release(obj);
		return pEdgemap;
	}

} // namespace wg
