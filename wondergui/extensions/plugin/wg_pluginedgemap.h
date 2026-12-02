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
#ifndef WG_PLUGINEDGEMAP_DOT_H
#define WG_PLUGINEDGEMAP_DOT_H
#pragma once

#include <wax_edgemap.h>
#include <wg_types.h>

typedef void* wax_obj;

namespace wg
{
	class PluginEdgemap;
	typedef	StrongPtr<PluginEdgemap>	PluginEdgemap_p;
	typedef	WeakPtr<PluginEdgemap>	PluginEdgemap_wp;

	//____ PluginEdgemap ____________________________________________________
	/**
	 * @brief Edgemap of the host, used by a plugin.
	 *
	 * The content and the colors are kept on both sides, the host's for drawing and ours for
	 * what is read back. What is set or written here is passed on to the host: colors and
	 * Tints as they are set, samples as they are imported, and the content of an edgemap with
	 * Layout::Complex as a whole each time it has been written, as it is kept.
	 */

	class PluginEdgemap : public Edgemap
	{
	public:

		//.____ Creation __________________________________________

		static PluginEdgemap_p	create( wax_obj object, const Blueprint& blueprint );		// The blueprint the object was made from.

		//.____ Identification __________________________________________

		const TypeInfo&	typeInfo(void) const override;
		const static TypeInfo	TYPEINFO;

		//.____ Misc _________________________________________________________

		inline wax_obj	cObject() { return m_cEdgemap; }

	protected:
		PluginEdgemap( wax_obj object, const Blueprint& blueprint );
		~PluginEdgemap();

		void	_colorsUpdated(int begin, int end) override;
		void	_contentUpdated() override;
		void	_samplesUpdated(int sampleBegin, int sampleEnd) override;
		void	_edgeColorsUpdated() override;
		void	_renderEdgesUpdated() override;

		wax_obj	m_cEdgemap = nullptr;
	};

} // namespace wg
#endif //WG_PLUGINEDGEMAP_DOT_H
