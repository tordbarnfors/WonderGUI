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
#include <wax_softedgemap.h>
#include <wax_tinttools.h>

namespace wax
{

	const TypeInfo SoftEdgemap::TYPEINFO = { "SoftEdgemap", &Edgemap::TYPEINFO };

	//____ create() ____________________________________________________________

	SoftEdgemap_p SoftEdgemap::create(const Blueprint& blueprint)
	{
		if (!_validateBlueprint(blueprint))
			return nullptr;

		return SoftEdgemap_p(new SoftEdgemap(blueprint));
	}

	//____ constructor _________________________________________________________

	SoftEdgemap::SoftEdgemap(const Blueprint& bp) : Edgemap(bp)
	{
	}

	//____ typeInfo() _________________________________________________________

	const TypeInfo& SoftEdgemap::typeInfo(void) const
	{
		return TYPEINFO;
	}

	//____ _colorsUpdated() ___________________________________________________

	void SoftEdgemap::_colorsUpdated(int begin, int end)
	{
		if (!hasTints())
			return;

		if (m_softTints.size() < size_t(nbColors()))
			m_softTints.resize(nbColors());

		const RectSPX rect(0, 0, m_contentSize.w * 64, m_contentSize.h * 64);

		for (int i = begin; i < end; i++)
		{
			if (m_tints[i])
				m_softTints[i].set(m_axis == Axis::Y ? TintTools::transposed(m_tints[i]) : m_tints[i], rect);
		}
	}
}
