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
#ifndef WG_PLUGINEDGEMAPFACTORY_DOT_H
#define WG_PLUGINEDGEMAPFACTORY_DOT_H
#pragma once

#include <wax_edgemapfactory.h>
#include <wg_types.h>

typedef void* wax_obj;

namespace wg
{
	class PluginEdgemapFactory;
	typedef	StrongPtr<PluginEdgemapFactory>	PluginEdgemapFactory_p;
	typedef	WeakPtr<PluginEdgemapFactory>		PluginEdgemapFactory_wp;

	//____ PluginEdgemapFactory _____________________________________________

	class PluginEdgemapFactory : public EdgemapFactory
	{
	public:

		//.____ Creation __________________________________________

		static PluginEdgemapFactory_p	create(wax_obj cFactory) { return PluginEdgemapFactory_p(new PluginEdgemapFactory(cFactory)); }

		//.____ Identification __________________________________________

		const TypeInfo&		typeInfo(void) const override;
		const static TypeInfo	TYPEINFO;

		//.____ Misc _______________________________________________________

		Edgemap_p createEdgemap( const Edgemap::Blueprint& blueprint ) override;

	protected:
		PluginEdgemapFactory( wax_obj cFactory ) : m_cFactory(cFactory) {}
		virtual ~PluginEdgemapFactory() {}

		wax_obj	m_cFactory;			// Not retained, see PluginSurfaceFactory.
	};

} // namespace wg
#endif //WG_PLUGINEDGEMAPFACTORY_DOT_H
