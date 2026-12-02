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
#ifndef WAX_EDGEMAPSHAPE_DOT_H
#define WAX_EDGEMAPSHAPE_DOT_H
#pragma once

#include <vector>
#include <functional>

#include <wax_object.h>
#include <wax_edgemap.h>
#include <wax_edgemapfactory.h>
#include <wax_types.h>
#include <wax_geo.h>

namespace wax
{
	class Device;

	class EdgemapShape;
	typedef	StrongPtr<EdgemapShape>	EdgemapShape_p;
	typedef	WeakPtr<EdgemapShape>	EdgemapShape_wp;

	//____ EdgemapShape _____________________________________________________
	/**
	 * @brief Base class for shapes made into an edgemap.
	 *
	 * The shape is made into an edgemap when generated, so drawing it is just drawing a
	 * edgemap.
	 *
	 * Changes to the shape reach its edgemap only when generate() is called, which draw() does
	 * first. Call generate() yourself to choose when the work is done, or before looking at
	 * edgemap(), offset() or bounds(), which are as of the last generate(). Draws are rendered
	 * when the canvas update ends and read the edgemap then, so an edgemap that is held
	 * elsewhere, such as by a draw that isn't rendered yet, is never changed. A new one is made
	 * in its place instead, so a shape can be drawn several times with different settings within
	 * the same canvas update.
	 *
	 * The edgemap covers the pixels the shape has anything in, and offset() tells where its
	 * top-left corner is. Positions are given in spx, but an edgemap is drawn at whole pixels,
	 * so offset() is whole pixels and the offset given to draw() is rounded.
	 *
	 * Subclasses describe the shape, see below.
	 */

	class EdgemapShape : public Object
	{
	public:

		//.____ Identification __________________________________________

		const TypeInfo&		typeInfo(void) const override;
		const static TypeInfo	TYPEINFO;

		//.____ Geometry ____________________________________________________

		RectSPX		bounds() const;									// As of the last generate().

		//.____ Content _____________________________________________________

		Edgemap_p	edgemap() const { return m_pEdgemap; }		// As of the last generate(), null if there is nothing to draw.
		CoordSPX	offset() const { return m_offset; }				// Of its top-left corner, whole pixels.

		virtual void	generate();									// Makes changes since the last generate() into the edgemap, see above.

		//.____ Rendering ___________________________________________________

		void		draw( Device * pDevice, CoordSPX offset = { 0,0 } );	// Calls generate() first.

	protected:
		EdgemapShape() {}
		virtual ~EdgemapShape() {}

		static EdgemapFactory_p	_factoryOrDefault( EdgemapFactory * pFactory );

		//.____ Building pieces _____________________________________________
		//
		// A subclass describes its shape as pieces, rectangles of pixels that don't overlap, and
		// for each piece the regions met along lines through it. _buildPieces() builds what it
		// lays out, which generate() then writes into the edgemap. Samples are taken along the
		// lines between the rows of a piece, and the regions between them become what is between
		// the edges of those rows.
		//
		// The regions of a piece are the same ones on all of its lines, in the same order, which
		// is what a piece is for: where they change, another piece begins. Edges are cut off at
		// the sides of their piece, so an edge may be given as going outside it.
		//
		// Since edges are straight between samples, pieces should be laid out so that curves run
		// mostly along their lines.

		struct Region
		{
			uint32_t	key;			// Identifies the region. Unique along a line, the same on all lines through a piece.
			int			color;			// Index of the region's color, -1 if nothing is drawn.
			double		end;			// Where it ends along the line, in pixels from the start of the line.
		};

		// Regions along a line through a piece: a row at y = pos from x = begin to x = end. bRow
		// is always true, as an edgemap has its edges going from row to row. Lines at the edges
		// of a piece are moved a tiny bit into it.

		using RegionFunc = std::function<void( const RectI& piece, bool bRow, double pos, double begin, double end, std::vector<Region>& regions )>;

		struct Layout
		{
			RectI		rect;			// Pixels on canvas.
			bool		bRows = true;	// Lines are rows. Always.
		};

		enum class BuildResult
		{
			Ok,
			TooManySegments				// Regions don't fit an edgemap. Nothing is changed.
		};

		static constexpr int	c_maxPieceSegments = 128;		// What a piece can have across it.

		// Builds the pieces, kept until generate() writes them into an edgemap made with pFactory.

		BuildResult	_buildPieces( const std::vector<Layout>& layout, const RegionFunc& regions, const Color * pColors, EdgemapFactory * pFactory );

		// Writes the pieces built into the edgemap, if any. Returns false if that could not be done.

		bool		_applyBuilds();

		struct Build				// A piece built, before it is written into the edgemap.
		{
			RectI					rect;
			bool					bRows = true;
			bool					bEmpty = true;			// Nothing is drawn.
			std::vector<Color>		colors;					// Of the segments, Color::Undefined where nothing is drawn.
			std::vector<spx>		samples;				// Edges of the first sample, then of the second and so on.
			std::vector<uint8_t>	indexes;				// Which color of the edgemap each segment has, 0 for none. Set when written.
		};

		bool		_buildPiece( const Layout& layout, const RegionFunc& regions, const Color * pColors, Build& out );
		bool		_applyPieces( std::vector<Build>& builds, EdgemapFactory * pFactory );

		// Called for each piece built, for a subclass to change edges that are straight between
		// samples and need another slope to look right. Edges must stay in order along a line, but
		// can go outside the piece. Samples are as in Build.

		virtual void	_adjustSamples( const Layout& layout, int nEdges, spx * pSamples ) const {}

		Edgemap_p			m_pEdgemap;
		CoordSPX			m_offset;

		std::vector<Build>	m_stored;			// What the edgemap was written from, to tell what has changed.
		std::vector<Color>	m_storedColors;		// The colors it has.

		bool				m_bBuilt = false;	// Pieces built by _buildPieces() not yet written.
		std::vector<Build>	m_builds;
		EdgemapFactory_p	m_pBuildFactory;
	};

} // namespace wax
#endif //WAX_EDGEMAPSHAPE_DOT_H
