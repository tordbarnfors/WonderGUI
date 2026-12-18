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
#include <wax_edgemapwave.h>
#include <wax_device.h>
#include <wax_base.h>
#include <wax_util.h>

#include <algorithm>
#include <cmath>
#include <cstring>

namespace wax
{
	const TypeInfo EdgemapWave::TYPEINFO = { "EdgemapWave", &Object::TYPEINFO };

	namespace
	{
		// A Tint for the edgemap of what the wave has it for: x and y have changed places,
		// as the wave is turned in its edgemap.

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

		// One entry of the brush of a line, for all points: its sub-sample STEPS quarter steps
		// back from pBack and the one forward from pFwd, which is the same distance from the
		// point either way. STEPS is a constant so that what it multiplies is a few adds, and
		// the loop has no branches so that compilers vectorize it.

		template<int STEPS>
		void brushEntry( const spx * pBack, const spx * pBackSteps, const spx * pFwd, const spx * pFwdSteps,
						 spx slope, spx * pTop, spx * pBottom, int nPoints )
		{
			for( int i = 0 ; i < nPoints ; i++ )
			{
				const spx back = pBack[i] - STEPS * pBackSteps[i];
				const spx fwd = pFwd[i] + STEPS * pFwdSteps[i];

				// Comparisons rather than std::min() and std::max(), which MSVC doesn't vectorize.

				const spx upper = (back < fwd ? back : fwd) - slope;
				const spx lower = (back < fwd ? fwd : back) + slope;

				const spx top = pTop[i];
				const spx bottom = pBottom[i];

				pTop[i] = upper < top ? upper : top;
				pBottom[i] = lower > bottom ? lower : bottom;
			}
		}
	}


	//.____ create() _____________________________________________________________

	EdgemapWave_p EdgemapWave::create( const Blueprint& blueprint )
	{
		return EdgemapWave_p( new EdgemapWave(blueprint) );
	}

	//____ constructor ___________________________________________________________

	EdgemapWave::EdgemapWave( const Blueprint& bp )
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

		_regenEdgemap();

		if (bp.finalizer)
			setFinalizer(bp.finalizer);
	}

	//____ destructor ____________________________________________________________

	EdgemapWave::~EdgemapWave()
	{
		delete [] m_pBuffer;
	}

	//____ typeInfo() ____________________________________________________________

	const TypeInfo& EdgemapWave::typeInfo(void) const
	{
		return TYPEINFO;
	}

	//____ setSize() ______________________________________________________________

	bool EdgemapWave::setSize( SizeSPX _size )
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

	void EdgemapWave::_setupBuffer(int nbSamples, bool bClearSamples)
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

	bool EdgemapWave::setColor( Color col )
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

	void EdgemapWave::setTint( Tint * pTint )
	{
		m_pTint = pTint;
		m_pMapTint = turnedTint(pTint);
		m_bColorsChanged = true;
	}

	//____ setOutlineColor() _____________________________________________________

	bool EdgemapWave::setOutlineColor( Color col )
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

	void EdgemapWave::setOutlineTint( Tint * pTint )
	{
		m_pOutlineTint = pTint;
		m_pMapOutlineTint = turnedTint(pTint);
		m_bColorsChanged = true;
	}

	//____ _limitSample() ________________________________________________________
	// Samples may be anything, but edges can't be further away than this. It also leaves room
	// for what is added to and subtracted from samples on their way to become edges.

	spx EdgemapWave::_limitSample( spx sample )
	{
		const spx max = Edgemap::maxSamplePosition();

		return std::min(std::max(-max, sample), max);
	}

	spx EdgemapWave::_limitSample( float sample )
	{
		const float max = float(Edgemap::maxSamplePosition());

		return spx(std::min(std::max(-max, sample), max));				// In this order NaN is limited too.
	}

	//____ _sampleTransform() ____________________________________________________
	// Where the origo is and which way samples go from it. Taken once for all samples that are
	// converted together, so that converting them is the same few steps for every origo.

	EdgemapWave::SampleTransform EdgemapWave::_sampleTransform() const
	{
		const spx height = m_size.h * 64;

		switch( m_origo )
		{
			case SampleOrigo::MiddleUp:
				return { height / 2, -1, float(-(height / 2)) };
			case SampleOrigo::MiddleDown:
				return { height / 2, 1, float(height / 2) };
			case SampleOrigo::Bottom:
				return { height, -1, float(-height) };
			default:
				return { 0, 1, float(height) };
		}
	}

	//____ _convertSample() ______________________________________________________
	// A sample as given, from the origo of the wave, to spx from its top. Floats are a fraction
	// of the height, or of half of it from the middle.

	spx EdgemapWave::_convertSample( spx sample, const SampleTransform& transform )
	{
		return transform.offset + transform.spxFactor * _limitSample(sample);
	}

	spx EdgemapWave::_convertSample( float sample, const SampleTransform& transform )
	{
		if( std::isnan(sample) )
			sample = 0.f;

		return _limitSample(sample * transform.floatFactor + transform.offset);
	}

	//____ setSamples() __________________________________________________________

	void EdgemapWave::setSamples( int sampleBegin, int sampleEnd, const spx * pTopSamples, const spx * pBottomSamples )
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

	void EdgemapWave::setSamples( int sampleBegin, int sampleEnd, const float * pTopSamples, const float * pBottomSamples )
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
	void EdgemapWave::_setSamples( spx * pDestBegin, spx * pDestEnd, const T * pSource, spx * pSampleStart )
	{
		const SampleTransform transform = _sampleTransform();

		if( m_bOptimizeDirtRange )
		{
			while( pDestBegin < pDestEnd && _convertSample(*pSource, transform) == *pDestBegin )
			{
				pDestBegin++;
				pSource++;
			}

			while( pDestBegin < pDestEnd && _convertSample(pSource[pDestEnd - pDestBegin - 1], transform) == pDestEnd[-1] )
				pDestEnd--;
		}

		if( pDestEnd == pDestBegin )
			return;

		for( spx * p = pDestBegin ; p < pDestEnd ; p++ )
			* p = _convertSample(*pSource++, transform);

		m_dirtBegin = std::min(int(pDestBegin - pSampleStart),m_dirtBegin);
		m_dirtEnd = std::max(int(pDestEnd - pSampleStart),m_dirtEnd);
	}

	//____ setFlatTopLine() ______________________________________________________

	void EdgemapWave::setFlatTopLine( int sampleBegin, int sampleEnd, spx sample )
	{
		_setFlatLine(m_pTopSamples, sampleBegin, sampleEnd, _convertSample(sample, _sampleTransform()));
	}

	void EdgemapWave::setFlatTopLine( int sampleBegin, int sampleEnd, float sample )
	{
		_setFlatLine(m_pTopSamples, sampleBegin, sampleEnd, _convertSample(sample, _sampleTransform()));
	}

	//____ setFlatBottomLine() ___________________________________________________

	void EdgemapWave::setFlatBottomLine( int sampleBegin, int sampleEnd, spx sample )
	{
		_setFlatLine(m_pBottomSamples, sampleBegin, sampleEnd, _convertSample(sample, _sampleTransform()));
	}

	void EdgemapWave::setFlatBottomLine( int sampleBegin, int sampleEnd, float sample )
	{
		_setFlatLine(m_pBottomSamples, sampleBegin, sampleEnd, _convertSample(sample, _sampleTransform()));
	}

	//____ generate() ____________________________________________________________
	/*
		Draws are rendered when the canvas update ends and read the edgemap then, so an edgemap
		that a draw holds (or anyone else) is left as it is and a new one made in its place, with
		all samples. A new size also takes a new edgemap. Otherwise colors are set and changed
		samples imported into the one we have.

		An edgemap keeps its edges in order, and takes those that are not as an error to make
		the best of. So the edges are put in order here, at every sample: the lines change
		places where they cross, and an outline of the bottom line stays below that of the top
		line. All edges are imported together, as edges that give way to each other between
		imports would not come out as given.
	*/

	void EdgemapWave::generate()
	{
		if( m_dirtEnd - m_dirtBegin <= 0 && !m_bColorsChanged && !m_bSizeChanged )
			return;

		if( m_bSizeChanged || !m_pEdgemap || _isEdgemapHeld() )
		{
			_regenEdgemap();								// Current size and colors, no samples.
			m_dirtBegin = 0;
			m_dirtEnd = m_nbSamples;
		}
		else if( m_bColorsChanged )
			_updateEdgemapColors();

		m_bColorsChanged = false;
		m_bSizeChanged = false;

		if( m_dirtEnd - m_dirtBegin <= 0 || !m_pEdgemap )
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

			m_pEdgemap->importSamples(pBuffer, 0, 2, dirtBegin, dirtEnd);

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

			m_pEdgemap->importSamples(pBuffer, 0, 4, dirtBegin, dirtEnd);

			Base::memStackFree(allocated);
		}

		m_dirtBegin = m_nbSamples;
		m_dirtEnd = 0;
	}

	//____ edgemapFlip() _______________________________________________________
	/*
		The wave is turned in its edgemap so that x and y have changed places, which is
		GfxFlip::Rot90FlipX. This is that followed by the flip of the wave.
	*/

	GfxFlip EdgemapWave::edgemapFlip( GfxFlip flip )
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

	void EdgemapWave::draw( Device * pDevice, CoordSPX offset, GfxFlip flip )
	{
		generate();

		if( m_pEdgemap )
			pDevice->flipDrawEdgemap( offset, m_pEdgemap, edgemapFlip(flip) );
	}

	//____ _setFlatLine() _______________________________________________________

	void EdgemapWave::_setFlatLine( spx * pSamples, int sampleBegin, int sampleEnd, spx sample )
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
	/*
		The top and bottom of the outline of a line, at each of its points: what the brush covers
		as it is moved along the line, a quarter of a pixel at a time.

		The brush is influenceSlope, half of its height at a quarter of a pixel from its middle
		for each entry, in groups of four ended by a group that begins with a zero. Group g is
		applied along the line from the point g pixels back and the one g pixels forward,
		towards the samples beyond, one quarter of the step to them at a time.

		A quarter of the step from each sample to the next is taken once. As the division rounds
		towards zero, the step back from a sample is the step forward from the one before it, the
		other way. Then each entry of the brush is applied to all points before the next, as loops
		without branches, which compilers vectorize, on as many points as are given.

		pSrc needs as many samples before and after the points as the brush has groups.
	*/

	void EdgemapWave::_drawLine(spx * pSrc, spx * pDestTop, spx * pDestBottom, int nPoints, Brush& brush)
	{
		const spx * pSlope = brush.influenceSlope;

		for( int i = 0 ; i < nPoints ; i++ )
		{
			pDestTop[i] = pSrc[i] - pSlope[0];
			pDestBottom[i] = pSrc[i] + pSlope[0];
		}

		int nGroups = 0;
		while( pSlope[nGroups * 4] != 0 )
			nGroups++;

		if( nGroups == 0 || nPoints <= 0 )
			return;

		// The quarter steps from sample m to sample m + 1, for m from -nGroups up to
		// nPoints + nGroups - 1, which are those the groups reach.

		const int nSteps = nPoints + nGroups * 2 - 1;
		const int allocated = nSteps * sizeof(spx);

		spx * pSteps = ((spx*) Base::memStackAlloc(allocated)) + nGroups;

		for( int m = -nGroups ; m < nPoints + nGroups - 1 ; m++ )
			pSteps[m] = (pSrc[m + 1] - pSrc[m]) / 4;

		for( int g = 0 ; g < nGroups ; g++ )
		{
			// From the point g back towards the sample before it, and from the point g forward
			// towards the sample after it.

			const spx * pBack = pSrc - g;
			const spx * pBackSteps = pSteps - g - 1;
			const spx * pFwd = pSrc + g;
			const spx * pFwdSteps = pSteps + g;

			const spx * pEntries = pSlope + g * 4;

			brushEntry<1>(pBack, pBackSteps, pFwd, pFwdSteps, pEntries[0], pDestTop, pDestBottom, nPoints);
			brushEntry<2>(pBack, pBackSteps, pFwd, pFwdSteps, pEntries[1], pDestTop, pDestBottom, nPoints);
			brushEntry<3>(pBack, pBackSteps, pFwd, pFwdSteps, pEntries[2], pDestTop, pDestBottom, nPoints);
			brushEntry<4>(pBack, pBackSteps, pFwd, pFwdSteps, pEntries[3], pDestTop, pDestBottom, nPoints);
		}

		Base::memStackFree(allocated);
	}

	//____ _generateInfluenceSlope() ____________________________________________

	void EdgemapWave::_generateInfluenceSlope(Brush& brush)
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

	//____ _updateEdgemapColors() ______________________________________________
	// Color 0 is that of the fill, color 1 that of the outlines, if there are any.

	void EdgemapWave::_updateEdgemapColors()
	{
		if( !m_pEdgemap )
			return;

		const int nColors = m_bHasOutlines ? 2 : 1;

		const Color	colors[2] = { m_color, m_outlineColor };
		const Tint_p tints[2] = { m_pMapTint, m_pMapOutlineTint };

		m_pEdgemap->setColors( 0, nColors, colors );

		if( m_pMapTint || (m_bHasOutlines && m_pMapOutlineTint) )
			m_pEdgemap->setTints( 0, nColors, tints );
	}

	//____ _regenEdgemap() _____________________________________________________
	/*
		A new edgemap of the size the wave has, turned, with its colors and without
		samples: all edges at the right side, which is nothing to draw.
	*/

	void EdgemapWave::_regenEdgemap()
	{
		EdgemapFactory_p pFactory = m_pFactory ? m_pFactory : Base::defaultEdgemapFactory();

		m_pEdgemap = pFactory ? pFactory->createEdgemap( WAXBP(Edgemap, _.size = { m_size.h, m_size.w }, _.colors = m_bHasOutlines ? 2 : 1,
																	_.edges = m_bHasOutlines ? 4 : 2, _.layout = Edgemap::Layout::Simple ) ) : nullptr;

		if( !m_pEdgemap )
		{
			Base::throwError(ErrorLevel::Error, ErrorCode::FailedPrerequisite, "EdgemapWave has no edgemap factory to make its edgemap with: none in its blueprint and no default one in Base, or the factory failed.",
				this, &TYPEINFO, __func__, __FILE__, __LINE__);
			return;
		}

		// Right of each edge: the fill between the lines, or outline, fill and outline, and
		// nothing after the last.

		if( m_bHasOutlines )
		{
			m_pEdgemap->setEdgeColor(0, 2);
			m_pEdgemap->setEdgeColor(1, 1);
			m_pEdgemap->setEdgeColor(2, 2);
			m_pEdgemap->setEdgeColor(3, 0);
		}
		else
		{
			m_pEdgemap->setEdgeColor(0, 1);
			m_pEdgemap->setEdgeColor(1, 0);
		}

		_updateEdgemapColors();
	}

	//____ _isEdgemapHeld() __________________________________________________
	// True if anything but the wave holds its edgemap, such as a draw that isn't rendered yet.

	bool EdgemapWave::_isEdgemapHeld() const
	{
		return m_pEdgemap && m_pEdgemap->refcount() > 1;
	}
}
