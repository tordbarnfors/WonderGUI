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
#include <wax_rastermapwave.h>
#include <wax_device.h>
#include <wax_base.h>
#include <wax_util.h>

#include <algorithm>
#include <cstring>

namespace wax
{
	const TypeInfo RastermapWave::TYPEINFO = { "RastermapWave", &Object::TYPEINFO };

	namespace
	{
		// A Tint for the rastermap of what the wave has it for: x and y have changed places,
		// as the wave is turned in its rastermap.

		Tint_p turnedTint( Tint * pTint )
		{
			if( !pTint )
				return nullptr;

			if( pTint->isMix() )
			{
				Tint_p	components[Tint::c_maxMixComponents];
				Tint *	pointers[Tint::c_maxMixComponents];
				float	weights[Tint::c_maxMixComponents];

				const int nComponents = pTint->nbMixComponents();

				for( int i = 0 ; i < nComponents ; i++ )
				{
					components[i] = turnedTint(pTint->mixComponent(i));
					pointers[i] = components[i];
					weights[i] = pTint->mixWeight(i);
				}

				return Tint::createMix(nComponents, pointers, weights);
			}

			Tint::Blueprint bp;

			bp.begin = { pTint->begin().y, pTint->begin().x };
			bp.end = { pTint->end().y, pTint->end().x };
			bp.center = { pTint->center().y, pTint->center().x };
			bp.radiusMode = pTint->radiusMode();
			bp.radius = bp.radiusMode == TintRadius::Fit ? SizeF( pTint->radius().h, pTint->radius().w ) : pTint->radius();
			bp.shape = pTint->shape();
			bp.spread = pTint->spread();
			bp.stops.assign(pTint->stops(), pTint->stops() + pTint->nbStops());

			return Tint::create(bp);
		}
	}


	//.____ create() _____________________________________________________________

	RastermapWave_p RastermapWave::create( const Blueprint& blueprint )
	{
		return RastermapWave_p( new RastermapWave(blueprint) );
	}

	//____ constructor ___________________________________________________________

	RastermapWave::RastermapWave( const Blueprint& bp )
	: 	m_size(Util::roundToPixels(bp.size)),
		m_origo(bp.origo),
		m_color(bp.color),
		m_outlineColor(bp.outlineColor),
		m_pTint(bp.tint),
		m_pOutlineTint(bp.outlineTint),
		m_pFactory(bp.factory),
		m_bOptimizeDirtRange(bp.optimize)
	{
		m_nbSamples = m_size.w + 1;

		m_pMapTint = turnedTint(m_pTint);
		m_pMapOutlineTint = turnedTint(m_pOutlineTint);

		m_bHasOutlines = bp.topOutlineThickness > 0 || bp.bottomOutlineThickness > 0;

		m_topBrush.thickness = std::clamp(bp.topOutlineThickness, 0, 64*64);
		m_bottomBrush.thickness = std::clamp(bp.bottomOutlineThickness, 0, 64*64);

		// Generate brush slope

		if( m_bHasOutlines )
		{
			_generateInfluenceSlope( m_topBrush );
			_generateInfluenceSlope( m_bottomBrush );
		}

		//

		m_topSamplesPadding = (m_topBrush.thickness/2 / 64) + 1;
		m_bottomSamplesPadding = (m_bottomBrush.thickness/2 / 64) + 1;

		_setupBuffer(m_nbSamples, m_bOptimizeDirtRange);

		_regenRastermap();

		if (bp.finalizer)
			setFinalizer(bp.finalizer);
	}

	//____ destructor ____________________________________________________________

	RastermapWave::~RastermapWave()
	{
		delete [] m_pBuffer;
	}

	//____ typeInfo() ____________________________________________________________

	const TypeInfo& RastermapWave::typeInfo(void) const
	{
		return TYPEINFO;
	}

	//____ setSize() ______________________________________________________________

	bool RastermapWave::setSize( SizeSPX _size )
	{
		SizeI size = Util::roundToPixels(_size);

		if( size.w <= 0 || size.h <= 0 )
		{
			return false;
		}

		if( size == m_size )
			return true;

		_setupBuffer(size.w + 1, m_bOptimizeDirtRange);
		m_size = size;
		m_bSizeChanged = true;

		return true;
	}

	//____ _setupBuffer() _______________________________________________________

	void RastermapWave::_setupBuffer(int nbSamples, bool bClearSamples)
	{
		delete [] m_pBuffer;

		int sampleBufferSize = ((nbSamples+m_topSamplesPadding*2)+(nbSamples+m_bottomSamplesPadding*2))*sizeof(spx);

		m_pBuffer = new uint8_t[sampleBufferSize];
		uint8_t * pBuffer = m_pBuffer;

		spx * pSamples = (spx*) pBuffer;

		m_pTopSamples = pSamples + m_topSamplesPadding;
		m_pBottomSamples = pSamples + (nbSamples + m_topSamplesPadding*2) + m_bottomSamplesPadding;

		m_nbSamples = nbSamples;

		m_dirtBegin	= 0;
		m_dirtEnd 	= m_nbSamples;

		if( bClearSamples )
			memset( pSamples, 0, sampleBufferSize);
	}

	//____ setColor() _____________________________________________________________

	bool RastermapWave::setColor( Color col )
	{
		if( !col.isValid() )
			return false;

		m_color = col;
		m_bColorsChanged = true;
		return true;
	}

	//____ setTint() ___________________________________________________________
	/**
	 * @brief Set a Tint for the fill, overriding the fill color.
	 *
	 * The Tint is placed in the rectangle of the wave, as it is before any flip
	 * it is drawn with.
	 */

	void RastermapWave::setTint( Tint * pTint )
	{
		m_pTint = pTint;
		m_pMapTint = turnedTint(pTint);
		m_bColorsChanged = true;
	}

	//____ setOutlineColor() _____________________________________________________

	bool RastermapWave::setOutlineColor( Color col )
	{
		if( !col.isValid() )
			return false;

		m_outlineColor = col;
		m_bColorsChanged = true;
		return true;
	}

	//____ setOutlineTint() ____________________________________________________
	/**
	 * @brief Set a Tint for the outlines, overriding the outline color.
	 *
	 * The Tint is placed in the rectangle of the wave, as it is before any flip
	 * it is drawn with.
	 */

	void RastermapWave::setOutlineTint( Tint * pTint )
	{
		m_pOutlineTint = pTint;
		m_pMapOutlineTint = turnedTint(pTint);
		m_bColorsChanged = true;
	}

	//____ _convertSample() ______________________________________________________
	// A sample as given, from the origo of the wave, to spx from its top.

	spx RastermapWave::_convertSample( spx sample ) const
	{
		const spx height = m_size.h * 64;

		switch( m_origo )
		{
			case SampleOrigo::MiddleUp:
				return height / 2 - sample;
			case SampleOrigo::MiddleDown:
				return height / 2 + sample;
			case SampleOrigo::Bottom:
				return height - sample;
			default:
				return sample;
		}
	}

	spx RastermapWave::_convertSample( float sample ) const
	{
		// A fraction of the height, or of half of it from the middle.

		const spx height = m_size.h * 64;

		switch( m_origo )
		{
			case SampleOrigo::MiddleUp:
				return spx(sample * -(height / 2) + height / 2);
			case SampleOrigo::MiddleDown:
				return spx(sample * (height / 2) + height / 2);
			case SampleOrigo::Bottom:
				return spx(sample * -height + height);
			default:
				return spx(sample * height);
		}
	}

	//____ setSamples() __________________________________________________________

	void RastermapWave::setSamples( int sampleBegin, int sampleEnd, const spx * pTopSamples, const spx * pBottomSamples )
	{
		limit(sampleBegin, 0, m_nbSamples);
		limit(sampleEnd, sampleBegin, m_nbSamples);

		if( sampleBegin == sampleEnd )
			return;

		if( pTopSamples )
			_setSamples(m_pTopSamples + sampleBegin, m_pTopSamples + sampleEnd, pTopSamples, m_pTopSamples);

		if( pBottomSamples )
			_setSamples(m_pBottomSamples + sampleBegin, m_pBottomSamples + sampleEnd, pBottomSamples, m_pBottomSamples);
	}

	void RastermapWave::setSamples( int sampleBegin, int sampleEnd, const float * pTopSamples, const float * pBottomSamples )
	{
		limit(sampleBegin, 0, m_nbSamples);
		limit(sampleEnd, sampleBegin, m_nbSamples);

		if( sampleBegin == sampleEnd )
			return;

		if( pTopSamples )
			_setSamples(m_pTopSamples + sampleBegin, m_pTopSamples + sampleEnd, pTopSamples, m_pTopSamples);

		if( pBottomSamples )
			_setSamples(m_pBottomSamples + sampleBegin, m_pBottomSamples + sampleEnd, pBottomSamples, m_pBottomSamples);
	}

	//____ _setSamples() _________________________________________________________
	// Samples of a line, as given. If set to, those at the beginning and at the end that are
	// what they were are left out of what is to be updated.

	template<class T>
	void RastermapWave::_setSamples( spx * pDestBegin, spx * pDestEnd, const T * pSource, spx * pSampleStart )
	{
		if( m_bOptimizeDirtRange )
		{
			while( pDestBegin < pDestEnd && _convertSample(*pSource) == *pDestBegin )
			{
				pDestBegin++;
				pSource++;
			}

			while( pDestBegin < pDestEnd && _convertSample(pSource[pDestEnd - pDestBegin - 1]) == pDestEnd[-1] )
				pDestEnd--;
		}

		if( pDestEnd == pDestBegin )
			return;

		for( spx * p = pDestBegin ; p < pDestEnd ; p++ )
			* p = _convertSample(*pSource++);

		m_dirtBegin = std::min(int(pDestBegin - pSampleStart),m_dirtBegin);
		m_dirtEnd = std::max(int(pDestEnd - pSampleStart),m_dirtEnd);
	}

	//____ setFlatTopLine() ______________________________________________________

	void RastermapWave::setFlatTopLine( int sampleBegin, int sampleEnd, spx sample )
	{
		_setFlatLine(m_pTopSamples, sampleBegin, sampleEnd, _convertSample(sample));
	}

	void RastermapWave::setFlatTopLine( int sampleBegin, int sampleEnd, float sample )
	{
		_setFlatLine(m_pTopSamples, sampleBegin, sampleEnd, _convertSample(sample));
	}

	//____ setFlatBottomLine() ___________________________________________________

	void RastermapWave::setFlatBottomLine( int sampleBegin, int sampleEnd, spx sample )
	{
		_setFlatLine(m_pBottomSamples, sampleBegin, sampleEnd, _convertSample(sample));
	}

	void RastermapWave::setFlatBottomLine( int sampleBegin, int sampleEnd, float sample )
	{
		_setFlatLine(m_pBottomSamples, sampleBegin, sampleEnd, _convertSample(sample));
	}

	//____ generate() ____________________________________________________________
	/*
		Draws are rendered when the canvas update ends and read the rastermap then, so a rastermap
		that a draw holds (or anyone else) is left as it is and a new one made in its place, with
		all samples. A new size also takes a new rastermap. Otherwise colors are set and changed
		samples imported into the one we have.

		A rastermap keeps its edges in order, and takes those that are not as an error to make
		the best of. So the edges are put in order here, at every sample: the lines change
		places where they cross, and an outline of the bottom line stays below that of the top
		line. All edges are imported together, as edges that give way to each other between
		imports would not come out as given.
	*/

	void RastermapWave::generate()
	{
		if( m_dirtEnd - m_dirtBegin <= 0 && !m_bColorsChanged && !m_bSizeChanged )
			return;

		if( m_bSizeChanged || !m_pRastermap || _isRastermapHeld() )
		{
			_regenRastermap();								// Current size and colors, no samples.
			m_dirtBegin = 0;
			m_dirtEnd = m_nbSamples;
		}
		else if( m_bColorsChanged )
			_updateRastermapColors();

		m_bColorsChanged = false;
		m_bSizeChanged = false;

		if( m_dirtEnd - m_dirtBegin <= 0 || !m_pRastermap )
			return;

		// Copy first/last samples to padding if changed.

		if( m_dirtBegin == 0 )
		{
			spx value = m_pTopSamples[0];
			spx * p = m_pTopSamples - m_topSamplesPadding;
			while( p != m_pTopSamples )
				* p++ = value;

			value = m_pBottomSamples[0];
			p = m_pBottomSamples - m_bottomSamplesPadding;
			while( p != m_pBottomSamples )
				* p++ = value;
		}

		if( m_dirtEnd == m_nbSamples )
		{
			spx value = m_pTopSamples[m_nbSamples-1];
			spx * p = m_pTopSamples + m_nbSamples + m_topSamplesPadding -1;
			while( p >= m_pTopSamples + m_nbSamples )
				* p-- = value;

			value = m_pBottomSamples[m_nbSamples-1];
			p = m_pBottomSamples + m_nbSamples + m_bottomSamplesPadding -1;
			while( p >= m_pBottomSamples + m_nbSamples )
				* p-- = value;
		}

		int padding = std::max(m_topSamplesPadding,m_bottomSamplesPadding);

		int dirtBegin = std::max(0,m_dirtBegin-padding);
		int dirtEnd = std::min(m_nbSamples,m_dirtEnd+padding);
		int dirtSize = dirtEnd - dirtBegin;

		if( !m_bHasOutlines )
		{
			int allocated = (dirtSize)*2*sizeof(spx);

			spx * pBuffer = (spx*) Base::memStackAlloc(allocated);

			memcpy(pBuffer, m_pTopSamples + dirtBegin, dirtSize*sizeof(spx) );
			memcpy(pBuffer+dirtSize, m_pBottomSamples + dirtBegin, dirtSize*sizeof(spx) );

			// The lines change places where they cross.

			for (int i = 0; i < dirtSize; i++)
			{
				if( pBuffer[i] > pBuffer[i+dirtSize])
					std::swap( pBuffer[i], pBuffer[i+dirtSize]);
			}

			m_pRastermap->importSamples(pBuffer, 0, 2, dirtBegin, dirtEnd);

			Base::memStackFree(allocated);
		}
		else
		{
			int allocated = (dirtSize)*4*sizeof(spx);

			spx * pBuffer = (spx*) Base::memStackAlloc(allocated);

			_drawLine(m_pTopSamples + dirtBegin, pBuffer, pBuffer + dirtSize, dirtSize, m_topBrush );
			_drawLine(m_pBottomSamples + dirtBegin, pBuffer+dirtSize*2, pBuffer + dirtSize*3, dirtSize, m_bottomBrush );

			for (int i = 0; i < dirtSize; i++)
			{
				// The lines change places where they cross.

				if( pBuffer[i] > pBuffer[i+dirtSize*2])
				{
					std::swap( pBuffer[i], pBuffer[i+dirtSize*2]);
					std::swap( pBuffer[i+dirtSize], pBuffer[i+dirtSize*3]);
				}

				// Handle outline overlapping

				if (pBuffer[i+dirtSize*2] < pBuffer[i+dirtSize] )
				{
					pBuffer[i+dirtSize*2] = pBuffer[i+dirtSize];
					if (pBuffer[i+dirtSize*3] < pBuffer[i+dirtSize*2] )
						pBuffer[i+dirtSize*3] = pBuffer[i+dirtSize*2];
				}
			}

			m_pRastermap->importSamples(pBuffer, 0, 4, dirtBegin, dirtEnd);

			Base::memStackFree(allocated);
		}

		m_dirtBegin = m_nbSamples;
		m_dirtEnd = 0;
	}

	//____ rastermapFlip() _______________________________________________________
	/*
		The wave is turned in its rastermap so that x and y have changed places, which is
		GfxFlip::Rot90FlipX. This is that followed by the flip of the wave.
	*/

	GfxFlip RastermapWave::rastermapFlip( GfxFlip flip )
	{
		static const GfxFlip s_flips[GfxFlip_size] =
		{
			GfxFlip::Rot90FlipX,		// None
			GfxFlip::Rot90,				// FlipX
			GfxFlip::Rot270,			// FlipY
			GfxFlip::FlipX,				// Rot90
			GfxFlip::None,				// Rot90FlipX
			GfxFlip::Rot180,			// Rot90FlipY
			GfxFlip::Rot90FlipY,		// Rot180
			GfxFlip::Rot270,			// Rot180FlipX
			GfxFlip::Rot90,				// Rot180FlipY
			GfxFlip::FlipY,				// Rot270
			GfxFlip::Rot180,			// Rot270FlipX
			GfxFlip::None				// Rot270FlipY
		};

		const int index = int(flip);

		return index >= 0 && index < GfxFlip_size ? s_flips[index] : GfxFlip::Rot90FlipX;
	}

	//____ draw() ________________________________________________________________

	void RastermapWave::draw( Device * pDevice, CoordSPX offset, GfxFlip flip )
	{
		generate();

		if( m_pRastermap )
			pDevice->flipDrawRastermap( offset, m_pRastermap, rastermapFlip(flip) );
	}

	//____ _setFlatLine() _______________________________________________________

	void RastermapWave::_setFlatLine( spx * pSamples, int sampleBegin, int sampleEnd, spx sample )
	{
		limit(sampleBegin, 0, m_nbSamples);
		limit(sampleEnd, sampleBegin, m_nbSamples);

		while( sampleBegin < sampleEnd && pSamples[sampleBegin] == sample )
			sampleBegin++;

		while( sampleEnd > sampleBegin && pSamples[sampleEnd-1] == sample )
			sampleEnd--;

		spx * p = pSamples + sampleBegin;
		for( int i = 0 ; i < sampleEnd - sampleBegin ; i++ )
			* p++ = sample;

		if( sampleBegin < m_dirtBegin )
			m_dirtBegin = sampleBegin;

		if( sampleEnd > m_dirtEnd )
			m_dirtEnd = sampleEnd;
	}


	//____ _drawLine() __________________________________________________________

	void RastermapWave::_drawLine(spx * pSrc, spx * pDestTop, spx * pDestBottom, int nPoints, Brush& brush)
	{

		for (int i = 0; i < nPoints; i++)
		{
			// Start with top and bottom for current point

			int top = pSrc[i] - brush.influenceSlope[0];
			int bottom = pSrc[i] + brush.influenceSlope[0];

			// Check brush's coverage from previous points

			spx * pInfluence = brush.influenceSlope;
			spx * _pSrc = pSrc + i;


			while( * pInfluence != 0 )
			{
				spx inc = (_pSrc[-1] - _pSrc[0])/4;
				spx sample = * _pSrc--;

				for( int j = 0 ; j < 4 ; j++ )
				{
					sample += inc;

					spx topCover = sample - *pInfluence;
					spx bottomCover = sample + *pInfluence;

					if (topCover < top)
						top = topCover;
					else if (bottomCover > bottom)
						bottom = bottomCover;

					pInfluence++;
				}
			}

			// Check brush's coverage from following points

			pInfluence = brush.influenceSlope;
			_pSrc = pSrc + i;

			while( * pInfluence != 0 )
			{
				spx inc = (_pSrc[1] - _pSrc[0])/4;
				spx sample = * _pSrc++;

				for( int j = 0 ; j < 4 ; j++ )
				{
					sample += inc;

					spx topCover = sample - *pInfluence;
					spx bottomCover = sample + *pInfluence;

					if (topCover < top)
						top = topCover;
					else if (bottomCover > bottom)
						bottom = bottomCover;

					pInfluence++;
				}
			}

			// Save traced values

			*pDestTop++ = top;
			*pDestBottom++ = bottom;
		}
	}

	//____ _generateInfluenceSlope() ____________________________________________

	void RastermapWave::_generateInfluenceSlope(Brush& brush)
	{
		auto pCurveTab = Base::curveTab();
		int curveTabSize = Base::curveTabSize();

		int radius = brush.thickness / 2;

		brush.influenceSlope[0] = radius;

		int nSteps = radius * 4 / 64;

		for( int i = 0 ; i < nSteps ; i++ )
			brush.influenceSlope[i] = (pCurveTab[curveTabSize -1 -(curveTabSize * i*(64/4) / radius)] * radius) >> 16;

		brush.influenceSlope[nSteps] 	= 0;
		brush.influenceSlope[nSteps+1] 	= 0;
		brush.influenceSlope[nSteps+2] 	= 0;
		brush.influenceSlope[nSteps+3] 	= 0;
	}

	//____ _updateRastermapColors() ______________________________________________
	// Color 0 is that of the fill, color 1 that of the outlines, if there are any.

	void RastermapWave::_updateRastermapColors()
	{
		if( !m_pRastermap )
			return;

		const int nColors = m_bHasOutlines ? 2 : 1;

		const Color	colors[2] = { m_color, m_outlineColor };
		const Tint_p tints[2] = { m_pMapTint, m_pMapOutlineTint };

		m_pRastermap->setColors( 0, nColors, colors );

		if( m_pMapTint || (m_bHasOutlines && m_pMapOutlineTint) )
			m_pRastermap->setTints( 0, nColors, tints );
	}

	//____ _regenRastermap() _____________________________________________________
	/*
		A new rastermap of the size the wave has, turned, with its colors and without
		samples: all edges at the right side, which is nothing to draw.
	*/

	void RastermapWave::_regenRastermap()
	{
		RastermapFactory_p pFactory = m_pFactory ? m_pFactory : Base::defaultRastermapFactory();

		m_pRastermap = pFactory ? pFactory->createRastermap( WAXBP(Rastermap, _.size = { m_size.h, m_size.w }, _.colors = m_bHasOutlines ? 2 : 1,
																	_.edges = m_bHasOutlines ? 4 : 2, _.layout = Rastermap::Layout::Simple ) ) : nullptr;

		if( !m_pRastermap )
		{
			Base::throwError(ErrorLevel::Error, ErrorCode::FailedPrerequisite, "RastermapWave has no rastermap factory to make its rastermap with: none in its blueprint and no default one in Base, or the factory failed.",
				this, &TYPEINFO, __func__, __FILE__, __LINE__);
			return;
		}

		// Right of each edge: the fill between the lines, or outline, fill and outline, and
		// nothing after the last.

		if( m_bHasOutlines )
		{
			m_pRastermap->setEdgeColor(0, 2);
			m_pRastermap->setEdgeColor(1, 1);
			m_pRastermap->setEdgeColor(2, 2);
			m_pRastermap->setEdgeColor(3, 0);
		}
		else
		{
			m_pRastermap->setEdgeColor(0, 1);
			m_pRastermap->setEdgeColor(1, 0);
		}

		_updateRastermapColors();
	}

	//____ _isRastermapHeld() __________________________________________________
	// True if anything but the wave holds its rastermap, such as a draw that isn't rendered yet.

	bool RastermapWave::_isRastermapHeld() const
	{
		return m_pRastermap && m_pRastermap->refcount() > 1;
	}
}
