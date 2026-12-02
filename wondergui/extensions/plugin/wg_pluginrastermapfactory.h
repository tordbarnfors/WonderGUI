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
#ifndef WG_PLUGINRASTERMAPFACTORY_DOT_H
#define WG_PLUGINRASTERMAPFACTORY_DOT_H
#pragma once

#include <wax_rastermapfactory.h>
#include <wg_types.h>

typedef void* wax_obj;

namespace wg
{
	class PluginRastermapFactory;
	typedef	StrongPtr<PluginRastermapFactory>	PluginRastermapFactory_p;
	typedef	WeakPtr<PluginRastermapFactory>		PluginRastermapFactory_wp;

	//____ PluginRastermapFactory _____________________________________________

	class PluginRastermapFactory : public RastermapFactory
	{
	public:

		//.____ Creation __________________________________________

		static PluginRastermapFactory_p	create(wax_obj cFactory) { return PluginRastermapFactory_p(new PluginRastermapFactory(cFactory)); }

		//.____ Identification __________________________________________

		const TypeInfo&		typeInfo(void) const override;
		const static TypeInfo	TYPEINFO;

		//.____ Misc _______________________________________________________

		Rastermap_p createRastermap( const Rastermap::Blueprint& blueprint ) override;

	protected:
		PluginRastermapFactory( wax_obj cFactory ) : m_cFactory(cFactory) {}
		virtual ~PluginRastermapFactory() {}

		wax_obj	m_cFactory;			// Not retained, see PluginSurfaceFactory.
	};

} // namespace wg
#endif //WG_PLUGINRASTERMAPFACTORY_DOT_H
