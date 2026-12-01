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


#ifndef WAX_DX12RASTERMAPFACTORY_DOT_H
#define	WAX_DX12RASTERMAPFACTORY_DOT_H
#pragma once


#include <wax_rastermapfactory.h>

namespace wax
{


	class DX12RastermapFactory;
	typedef	StrongPtr<DX12RastermapFactory>	DX12RastermapFactory_p;
	typedef	WeakPtr<DX12RastermapFactory>	DX12RastermapFactory_wp;


	//____ DX12RastermapFactory _______________________________________________________

	class DX12RastermapFactory : public RastermapFactory
	{
	public:

		//.____ Creation __________________________________________

		static DX12RastermapFactory_p	create() { return DX12RastermapFactory_p(new DX12RastermapFactory()); }


		//.____ Identification _________________________________________________

		const TypeInfo& typeInfo(void) const override;
		const static TypeInfo	TYPEINFO;

		//.____ Misc _______________________________________________________

		Rastermap_p createRastermap(const Rastermap::Blueprint& blueprint) override;

	protected:
		DX12RastermapFactory() {}
		virtual ~DX12RastermapFactory() {}
	};


	//==============================================================================

} // namespace wax
#endif // WAX_DX12RASTERMAPFACTORY_DOT_H






