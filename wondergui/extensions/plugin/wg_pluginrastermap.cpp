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

#include <algorithm>
#include <vector>

namespace wg
{
	const TypeInfo PluginRastermap::TYPEINFO = { "PluginRastermap", &Rastermap::TYPEINFO };

	//____ create() _____________________________________________________________

	PluginRastermap_p PluginRastermap::create( wax_obj object, const Blueprint& blueprint )
	{
		if (!object || !_validateBlueprint(blueprint))
			return nullptr;

		return PluginRastermap_p(new PluginRastermap(object, blueprint));
	}

	//____ constructor __________________________________________________________
	// The host has the rastermap as it is when made, as we do: nothing is sent until
	// something is set.

	PluginRastermap::PluginRastermap( wax_obj object, const Blueprint& blueprint ) : Rastermap(blueprint)
	{
		PluginCalls::object->retain(object);
		m_cRastermap = object;
	}

	//____ destructor ___________________________________________________________

	PluginRastermap::~PluginRastermap()
	{
		PluginCalls::object->release(m_cRastermap);
	}

	//____ typeInfo() _________________________________________________________

	const TypeInfo& PluginRastermap::typeInfo(void) const
	{
		return TYPEINFO;
	}

	//____ _colorsUpdated() ______________________________________________________
	// The colors first, which makes all of them flat, then the Tints of those that have one:
	// host copies, released once the host has its own references.

	void PluginRastermap::_colorsUpdated(int begin, int end)
	{
		if (!m_cRastermap || end <= begin)
			return;

		PluginCalls::rastermap->setRastermapColors(m_cRastermap, begin, end, reinterpret_cast<const wax_color*>(m_colors.data() + begin));

		std::vector<wax_obj> hostTints(end - begin, nullptr);
		bool bAny = false;

		for (int i = begin; i < end; i++)
		{
			if (m_tints[i])
			{
				hostTints[i - begin] = PluginCalls::_hostTint(m_tints[i]);
				bAny = true;
			}
		}

		if (!bAny)
			return;

		PluginCalls::rastermap->setRastermapTints(m_cRastermap, begin, end, hostTints.data());

		for (wax_obj tint : hostTints)
		{
			if (tint)
				PluginCalls::object->release(tint);
		}
	}

	//____ _contentUpdated() _____________________________________________________
	// All of it, as it is kept. Also called while the base class is being made, before there
	// is a host object: the host has the same empty content then.

	void PluginRastermap::_contentUpdated()
	{
		if (!m_cRastermap)
			return;

		const Content mine = content();

		wax_rastermapContent cContent;

		cContent.pRows = mine.pRows;
		cContent.nRows = mine.nRows;
		cContent.pBands = mine.pBands;
		cContent.nBands = mine.nBands;
		cContent.pPositions = (const wax_spx*) mine.pPositions;
		cContent.nPositions = mine.nPositions;
		cContent.pEdgeColors = mine.pEdgeColors;
		cContent.nEdgeColors = mine.nEdgeColors;

		PluginCalls::rastermap->importRastermapContent(m_cRastermap, &cContent);
	}

	//____ _samplesUpdated() _____________________________________________________
	// The samples as we have them after the import, all edges of them: in order, which the
	// host then has nothing to do to.

	void PluginRastermap::_samplesUpdated(int sampleBegin, int sampleEnd)
	{
		sampleBegin = std::max(sampleBegin, 0);
		sampleEnd = std::min(sampleEnd, nbSamples());

		if (!m_cRastermap || sampleEnd <= sampleBegin)
			return;

		const int nEdges = rowEdges();

		PluginCalls::rastermap->importRastermapSpxSamples(m_cRastermap, (const wax_spx*) samples(sampleBegin), 0, nEdges, sampleBegin, sampleEnd, 1, nEdges);
	}

	//____ _edgeColorsUpdated() __________________________________________________

	void PluginRastermap::_edgeColorsUpdated()
	{
		if (!m_cRastermap)
			return;

		for (int edge = 0; edge < rowEdges(); edge++)
			PluginCalls::rastermap->setRastermapEdgeColor(m_cRastermap, edge, m_edgeColors[edge]);
	}

	//____ _renderEdgesUpdated() _________________________________________________

	void PluginRastermap::_renderEdgesUpdated()
	{
		if (m_cRastermap)
			PluginCalls::rastermap->setRenderEdges(m_cRastermap, m_renderEdges);
	}

} // namespace wg
