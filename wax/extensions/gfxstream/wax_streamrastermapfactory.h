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
#ifndef WAX_STREAMRASTERMAPFACTORY_DOT_H
#define	WAX_STREAMRASTERMAPFACTORY_DOT_H
#pragma once

#include <wax_rastermapfactory.h>
#include <wax_streamencoder.h>

namespace wax
{
	class StreamRastermapFactory;
	typedef	StrongPtr<StreamRastermapFactory>	StreamRastermapFactory_p;
	typedef	WeakPtr<StreamRastermapFactory>		StreamRastermapFactory_wp;

	//____ StreamRastermapFactory _________________________________________________

	class StreamRastermapFactory : public RastermapFactory
	{
	public:

		//.____ Creation __________________________________________

		static StreamRastermapFactory_p	create( StreamEncoder * pEncoder ) { return StreamRastermapFactory_p(new StreamRastermapFactory(pEncoder)); }

		//.____ Identification _________________________________________________

		const TypeInfo&		typeInfo(void) const override;
		const static TypeInfo	TYPEINFO;

		//.____ Misc _______________________________________________________

		Rastermap_p createRastermap( const Rastermap::Blueprint& blueprint ) override;

	protected:
		StreamRastermapFactory( StreamEncoder * pEncoder ) : m_pEncoder(pEncoder) {}
		virtual ~StreamRastermapFactory() {}

		StreamEncoder_p	m_pEncoder;
	};

} // namespace wax
#endif // WAX_STREAMRASTERMAPFACTORY_DOT_H
