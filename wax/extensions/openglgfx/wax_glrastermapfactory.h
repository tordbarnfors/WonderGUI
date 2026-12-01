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
#ifndef WAX_GLRASTERMAPFACTORY_DOT_H
#define	WAX_GLRASTERMAPFACTORY_DOT_H
#pragma once


#include <wax_rastermapfactory.h>

namespace wax
{


	class GlRastermapFactory;
	typedef	StrongPtr<GlRastermapFactory>	GlRastermapFactory_p;
	typedef	WeakPtr<GlRastermapFactory>	GlRastermapFactory_wp;


	//____ GlRastermapFactory _______________________________________________________

	class GlRastermapFactory : public RastermapFactory
	{
	public:

		//.____ Creation __________________________________________

		static GlRastermapFactory_p	create() { return GlRastermapFactory_p(new GlRastermapFactory()); }


		//.____ Identification _________________________________________________

		const TypeInfo&		typeInfo(void) const override;
		const static TypeInfo	TYPEINFO;

		//.____ Misc _______________________________________________________

		Rastermap_p createRastermap( const Rastermap::Blueprint& blueprint) override;	

	protected:
		virtual ~GlRastermapFactory() {}
	};


	//==============================================================================

} // namespace wax
#endif // WAX_GLRASTERMAPFACTORY_DOT_H






