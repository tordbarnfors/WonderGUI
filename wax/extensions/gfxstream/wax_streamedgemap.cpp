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
#include <wax_streamedgemap.h>
#include <wax_streambackend.h>
#include <wax_tinttools.h>
#include <wax_base.h>

#include <algorithm>
#include <cstring>
#include <vector>

namespace wax
{
	const TypeInfo StreamEdgemap::TYPEINFO = { "StreamEdgemap", &Edgemap::TYPEINFO };

	//____ create() ___________________________________________________________

	StreamEdgemap_p StreamEdgemap::create( StreamEncoder * pEncoder, const Blueprint& blueprint )
	{
		if (!pEncoder || !_validateBlueprint(blueprint))
			return nullptr;

		auto p = StreamEdgemap_p(new StreamEdgemap(pEncoder, blueprint));
		pEncoder->flush();
		return p;
	}

	//____ constructor ________________________________________________________
	/*
		The receiving end makes its edgemap from the same blueprint, so it is as this one is
		when made: nothing more is sent until something is set.
	*/

	StreamEdgemap::StreamEdgemap( StreamEncoder * pEncoder, const Blueprint& bp ) : Edgemap(bp)
	{
		m_pEncoder = pEncoder;
		m_inStreamId = pEncoder->allocObjectId();

		auto& encoder = * m_pEncoder;

		encoder << GfxStream::Header{ GfxStream::ChunkId::CreateEdgemap, 0, 16 };
		encoder << m_inStreamId;
		encoder << m_size;
		encoder << (uint16_t) m_colors.size();
		encoder << (uint16_t) m_simpleEdges;
		encoder << (uint8_t) m_layout;
		encoder << (uint8_t) ((m_bTiling ? 1 : 0) | (m_axis == Axis::Y ? 2 : 0));
	}

	//____ destructor _________________________________________________________

	StreamEdgemap::~StreamEdgemap()
	{
		auto& encoder = * m_pEncoder;

		encoder << GfxStream::Header{ GfxStream::ChunkId::DeleteEdgemap, 0, 2 };
		encoder << m_inStreamId;

		m_pEncoder->freeObjectId(m_inStreamId);
		m_pEncoder->flush();
	}

	//____ typeInfo() _________________________________________________________

	const TypeInfo& StreamEdgemap::typeInfo(void) const
	{
		return TYPEINFO;
	}

	//____ _colorsUpdated() ______________________________________________________
	/*
		The colors first, which makes them flat at the receiving end, then a chunk for each
		that has a Tint. An edgemap has more colors than a chunk has room for, so they are sent
		some at a time.
	*/

	void StreamEdgemap::_colorsUpdated(int begin, int end)
	{
		if (!m_pEncoder)
			return;

		auto& encoder = * m_pEncoder;

		const int c_colorsInChunk = 128;

		for (int first = begin; first < end; first += c_colorsInChunk)
		{
			const int n = std::min(end - first, c_colorsInChunk);

			encoder << GfxStream::Header{ GfxStream::ChunkId::SetEdgemapColors, 0, uint16_t(8 + n * sizeof(Color)) };
			encoder << m_inStreamId;
			encoder << (uint16_t) first;
			encoder << (uint16_t) (first + n);
			encoder << (uint16_t) 0;

			encoder << GfxStream::WriteBytes{ int(n * sizeof(Color)), m_colors.data() + first };
		}

		for (int i = begin; i < end; i++)
		{
			if (!m_tints[i])
				continue;

			uint8_t	buffer[TintTools::c_maxSerializedTintBytes];
			int nBytes = TintTools::serializeTint(m_tints[i], buffer);

			encoder << GfxStream::Header{ GfxStream::ChunkId::SetEdgemapTint, 0, uint16_t(4 + nBytes) };
			encoder << m_inStreamId;
			encoder << (uint16_t) i;
			encoder << GfxStream::WriteBytes{ nBytes, buffer };
		}
	}

	//____ _contentUpdated() _____________________________________________________
	/*
		All of the content as it is kept, in one buffer: the row words, the bands, the
		positions and then the entries of color with bytes added to make them whole words.
		See GfxStream::EdgemapUpdateKind.

		Also called while the base class is being made, when there is no encoder yet: the
		receiving end has the same empty content then.
	*/

	void StreamEdgemap::_contentUpdated()
	{
		if (!m_pEncoder)
			return;

		auto& encoder = * m_pEncoder;

		const Content mine = content();

		encoder << GfxStream::Header{ GfxStream::ChunkId::EdgemapUpdate, 0, 20 };
		encoder << m_inStreamId;
		encoder << (uint16_t) GfxStream::EdgemapUpdateKind::Content;
		encoder << (int32_t) mine.nRows;
		encoder << (int32_t) mine.nBands;
		encoder << (int32_t) mine.nPositions;
		encoder << (int32_t) mine.nEdgeColors;

		const size_t rowBytes = size_t(mine.nRows) * 4;
		const size_t bandBytes = size_t(mine.nBands) * 8;
		const size_t positionBytes = size_t(mine.nPositions) * 4;
		const size_t colorBytes = (size_t(mine.nEdgeColors) + 3) & ~size_t(3);

		std::vector<uint8_t> buffer(rowBytes + bandBytes + positionBytes + colorBytes, 0);

		uint8_t* p = buffer.data();

		if (rowBytes > 0)
			std::memcpy(p, mine.pRows, rowBytes);
		p += rowBytes;

		if (bandBytes > 0)
			std::memcpy(p, mine.pBands, bandBytes);
		p += bandBytes;

		if (positionBytes > 0)
			std::memcpy(p, mine.pPositions, positionBytes);
		p += positionBytes;

		if (mine.nEdgeColors > 0)
			std::memcpy(p, mine.pEdgeColors, mine.nEdgeColors);

		StreamBackend::_compressSplitAndEncode(m_pEncoder, GfxStream::ChunkId::EdgemapData, m_inStreamId, nullptr, buffer.data(), buffer.data() + buffer.size());
	}

	//____ _samplesUpdated() _____________________________________________________
	/*
		The samples as they are after the import, all edges of them: in order, which the
		receiving end then has nothing to do to. They are kept sample by sample, so they are
		sent as they are.
	*/

	void StreamEdgemap::_samplesUpdated(int sampleBegin, int sampleEnd)
	{
		sampleBegin = std::max(sampleBegin, 0);
		sampleEnd = std::min(sampleEnd, nbSamples());

		if (!m_pEncoder || sampleEnd <= sampleBegin)
			return;

		auto& encoder = * m_pEncoder;

		encoder << GfxStream::Header{ GfxStream::ChunkId::EdgemapUpdate, 0, 20 };
		encoder << m_inStreamId;
		encoder << (uint16_t) GfxStream::EdgemapUpdateKind::Samples;
		encoder << (int32_t) sampleBegin;
		encoder << (int32_t) sampleEnd;
		encoder << (int32_t) 0;
		encoder << (int32_t) 0;

		const spx* pBegin = samples(sampleBegin);

		StreamBackend::_compressSplitAndEncode(m_pEncoder, GfxStream::ChunkId::EdgemapData, m_inStreamId, nullptr, pBegin, pBegin + size_t(sampleEnd - sampleBegin) * rowEdges());
	}

	//____ _edgeColorsUpdated() __________________________________________________

	void StreamEdgemap::_edgeColorsUpdated()
	{
		if (!m_pEncoder)
			return;

		auto& encoder = * m_pEncoder;

		const int nEdges = rowEdges();
		const int padding = nEdges & 1;

		encoder << GfxStream::Header{ GfxStream::ChunkId::SetEdgemapEdgeColors, 0, uint16_t(4 + nEdges + padding) };
		encoder << m_inStreamId;
		encoder << (uint16_t) nEdges;
		encoder << GfxStream::WriteBytes{ nEdges, m_edgeColors.data() };

		if (padding)
			encoder << (uint8_t) 0;
	}

	//____ _renderEdgesUpdated() _________________________________________________

	void StreamEdgemap::_renderEdgesUpdated()
	{
		if (!m_pEncoder)
			return;

		auto& encoder = * m_pEncoder;

		encoder << GfxStream::Header{ GfxStream::ChunkId::SetEdgemapRenderEdges, 0, 4 };
		encoder << m_inStreamId;
		encoder << (uint16_t) m_renderEdges;
	}

} // namespace wax
