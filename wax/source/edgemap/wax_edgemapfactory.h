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
#ifndef	WAX_EDGEMAPFACTORY_DOT_H
#define	WAX_EDGEMAPFACTORY_DOT_H
#pragma once

#include <wax_edgemap.h>

namespace wax
{

	class EdgemapFactory;
	typedef	StrongPtr<EdgemapFactory>	EdgemapFactory_p;
	typedef	WeakPtr<EdgemapFactory>	EdgemapFactory_wp;

	//____ EdgemapFactory ___________________________________________________
	/**
	 * @brief Factory class for creating edgemaps.
	 *
	 * EdgemapFactory is the base class of the edgemap factories. A backend draws the
	 * edgemaps made by its own factory, see Backend::edgemapFactory(), as it does
	 * surfaces. What makes edgemaps as part of what it does, such as
	 * EdgemapPolyline and EdgemapFigure, is given a factory to make them with.
	 */

	class EdgemapFactory : public Object
	{
	public:

		//.____ Identification _________________________________________________

		const TypeInfo&		typeInfo(void) const override;
		const static TypeInfo	TYPEINFO;

		//.____ Misc _______________________________________________________

		virtual Edgemap_p	createEdgemap(const Edgemap::Blueprint& blueprint) = 0;

	protected:
		EdgemapFactory() {}
		virtual ~EdgemapFactory() {}
	};
}

#endif //WAX_EDGEMAPFACTORY_DOT_H
