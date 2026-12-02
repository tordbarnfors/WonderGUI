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

#include <algorithm>
#include <vector>

namespace wg
{
	const TypeInfo PluginEdgemap::TYPEINFO = { "PluginEdgemap", &Edgemap::TYPEINFO };

	//____ create() _____________________________________________________________

	PluginEdgemap_p PluginEdgemap::create( wax_obj object, const Blueprint& blueprint )
	{
		if (!object || !_validateBlueprint(blueprint))
			return nullptr;

		return PluginEdgemap_p(new PluginEdgemap(object, blueprint));
	}

	//____ constructor __________________________________________________________
	// The host has the edgemap as it is when made, as we do: nothing is sent until
	// something is set.

	PluginEdgemap::PluginEdgemap( wax_obj object, const Blueprint& blueprint ) : Edgemap(blueprint)
	{
		PluginCalls::object->retain(object);
		m_cEdgemap = object;
	}

	//____ destructor ___________________________________________________________

	PluginEdgemap::~PluginEdgemap()
	{
		PluginCalls::object->release(m_cEdgemap);
	}

	//____ typeInfo() _________________________________________________________

	const TypeInfo& PluginEdgemap::typeInfo(void) const
	{
		return TYPEINFO;
	}

	//____ _colorsUpdated() ______________________________________________________
	// The colors first, which makes all of them flat, then the Tints of those that have one:
	// host copies, released once the host has its own references.

	void PluginEdgemap::_colorsUpdated(int begin, int end)
	{
		if (!m_cEdgemap || end <= begin)
			return;

		PluginCalls::edgemap->setEdgemapColors(m_cEdgemap, begin, end, reinterpret_cast<const wax_color*>(m_colors.data() + begin));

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

		PluginCalls::edgemap->setEdgemapTints(m_cEdgemap, begin, end, hostTints.data());

		for (wax_obj tint : hostTints)
		{
			if (tint)
				PluginCalls::object->release(tint);
		}
	}

	//____ _contentUpdated() _____________________________________________________
	// All of it, as it is kept. Also called while the base class is being made, before there
	// is a host object: the host has the same empty content then.

	void PluginEdgemap::_contentUpdated()
	{
		if (!m_cEdgemap)
			return;

		const Content mine = content();

		wax_edgemapContent cContent;

		cContent.pRows = mine.pRows;
		cContent.nRows = mine.nRows;
		cContent.pBands = mine.pBands;
		cContent.nBands = mine.nBands;
		cContent.pPositions = (const wax_spx*) mine.pPositions;
		cContent.nPositions = mine.nPositions;
		cContent.pEdgeColors = mine.pEdgeColors;
		cContent.nEdgeColors = mine.nEdgeColors;

		PluginCalls::edgemap->importEdgemapContent(m_cEdgemap, &cContent);
	}

	//____ _samplesUpdated() _____________________________________________________
	// The samples as we have them after the import, all edges of them: in order, which the
	// host then has nothing to do to.

	void PluginEdgemap::_samplesUpdated(int sampleBegin, int sampleEnd)
	{
		sampleBegin = std::max(sampleBegin, 0);
		sampleEnd = std::min(sampleEnd, nbSamples());

		if (!m_cEdgemap || sampleEnd <= sampleBegin)
			return;

		const int nEdges = rowEdges();

		PluginCalls::edgemap->importEdgemapSpxSamples(m_cEdgemap, (const wax_spx*) samples(sampleBegin), 0, nEdges, sampleBegin, sampleEnd, 1, nEdges);
	}

	//____ _edgeColorsUpdated() __________________________________________________

	void PluginEdgemap::_edgeColorsUpdated()
	{
		if (!m_cEdgemap)
			return;

		for (int edge = 0; edge < rowEdges(); edge++)
			PluginCalls::edgemap->setEdgemapEdgeColor(m_cEdgemap, edge, m_edgeColors[edge]);
	}

	//____ _renderEdgesUpdated() _________________________________________________

	void PluginEdgemap::_renderEdgesUpdated()
	{
		if (m_cEdgemap)
			PluginCalls::edgemap->setRenderEdges(m_cEdgemap, m_renderEdges);
	}

} // namespace wg
