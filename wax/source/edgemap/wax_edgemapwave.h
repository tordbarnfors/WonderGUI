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
#ifndef WAX_EDGEMAPWAVE_DOT_H
#define WAX_EDGEMAPWAVE_DOT_H
#pragma once

#include <wax_object.h>
#include <wax_edgemap.h>
#include <wax_edgemapfactory.h>
#include <wax_tint.h>
#include <wax_types.h>
#include <wax_geo.h>

namespace wax
{
	class Device;

	class EdgemapWave;
	typedef	StrongPtr<EdgemapWave>	EdgemapWave_p;
	typedef	WeakPtr<EdgemapWave>		EdgemapWave_wp;

	//____ EdgemapWave ______________________________________________________
	/**
	 * @brief A wave, like the area of a chart, made into an edgemap.
	 *
	 * The wave is filled between a top and a bottom line, given as samples at each pixel
	 * along x, and the lines can have outlines. Where the lines cross each other they
	 * change places, so the wave is filled between them whichever is uppermost.
	 *
	 * The wave has its top-left corner at 0,0 and is placed on the canvas by the offset
	 * given to draw(). It has no flip of its own: draw() takes one, which lets what draws
	 * it have it run along y instead, or in any direction.
	 *
	 * Its edgemap has Layout::Simple and the wave turned in it: each row of the edgemap
	 * is a column of the wave, as the edges of an edgemap go from row to row. So what draws
	 * edgemap() itself is to draw it flipped by edgemapFlip().
	 *
	 * Samples are given from origo, which is the top of the wave unless set otherwise. They
	 * can be any distance outside the wave, infinite for samples that are floats. NaN is
	 * taken as 0.
	 *
	 * Samples, size, colors and tints can be set at any time, but reach the edgemap only when
	 * generate() is called, which draw() does first. It updates the edgemap where samples have
	 * changed, or makes a new one if the size has changed.
	 *
	 * Draws are rendered when the canvas update ends and read the edgemap then, so an edgemap
	 * that is held elsewhere, such as by a draw that isn't rendered yet, is never changed.
	 * generate() makes a new one in its place instead, so one EdgemapWave can be drawn several
	 * times with different settings within the same canvas update. Draw the wave rather than
	 * keeping its edgemap().
	 */

	class EdgemapWave : public Object
	{
	public:

		//.____ Blueprint _________________________________________________________

		struct Blueprint
		{
			spx					bottomOutlineThickness = 64;
			Color				color = Color::LightGrey;
			EdgemapFactory_p	factory;								// Default edgemap factory of Base if not set.
			Finalizer_p			finalizer = nullptr;
			bool				optimize = true;						// Check for re-setting of same values to minimize updated regions.
			SampleOrigo			origo = SampleOrigo::Top;
			Color				outlineColor = Color::DarkGrey;
			Tint_p				outlineTint;							// Overrides outlineColor when set.
			SizeSPX				size;									// Mandatory. Rounded to whole pixels.
			Tint_p				tint;									// Overrides color when set. Placed in the rect of the wave.
			spx					topOutlineThickness = 64;
		};

		//.____ Creation __________________________________________

		static EdgemapWave_p	create( const Blueprint& blueprint );

		//.____ Identification __________________________________________

		const TypeInfo&		typeInfo(void) const override;
		const static TypeInfo	TYPEINFO;

		//.____ Geometry ____________________________________________________

		bool		setSize( SizeSPX size );						// Destroys all samples. Will need to be set again before generate().
		SizeSPX		size() const { return m_size * 64; }

		//.____ Appearance ____________________________________________________

		bool		setColor( Color col );
		Color		color() const { return m_color; }

		void		setTint( Tint * pTint );
		void		clearTint() { setTint(nullptr); }
		Tint_p		tint() const { return m_pTint; }

		bool		setOutlineColor( Color col );
		Color		outlineColor() const { return m_outlineColor; }

		void		setOutlineTint( Tint * pTint );
		void		clearOutlineTint() { setOutlineTint(nullptr); }
		Tint_p		outlineTint() const { return m_pOutlineTint; }

		//.____ Content __________________________________________________

		int			nbSamples() const { return m_nbSamples;  }

		void		setSamples( int sampleBegin, int sampleEnd, const spx * pTopSamples, const spx * pBottomSamples );
		void		setSamples( int sampleBegin, int sampleEnd, const float * pTopSamples, const float * pBottomSamples );

		void		setFlatTopLine( int sampleBegin, int sampleEnd, spx sample );
		void		setFlatTopLine( int sampleBegin, int sampleEnd, float sample );

		void		setFlatBottomLine( int sampleBegin, int sampleEnd, spx sample );
		void		setFlatBottomLine( int sampleBegin, int sampleEnd, float sample );

		void		generate();										// Updates the edgemap with all changes since last generate(), see above.

		// The edgemap as of the last generate(), null if none could be made. Its rows are the
		// columns of the wave: sample i is at the top of row i. Its edges are, from the left,
		// the top line and the bottom line, or with outlines the top and bottom of the outline
		// of the top line and then of the bottom line.

		Edgemap_p	edgemap() const { return m_pEdgemap; }

		// The flip to draw edgemap() with for the wave to come out flipped by flip, with its
		// top-left corner, as flipped, where it is drawn.

		static GfxFlip	edgemapFlip( GfxFlip flip = GfxFlip::None );

		//.____ Rendering ___________________________________________________

		void		draw( Device * pDevice, CoordSPX offset = { 0,0 }, GfxFlip flip = GfxFlip::None );	// Calls generate() first.

	protected:

		EdgemapWave( const Blueprint& bp );
		virtual ~EdgemapWave();

		struct Brush
		{
			spx		thickness;
			spx		influenceSlope[32*4+4];			// Max 64 pixels wide brush with 4x oversampling + room for 4 zeroes.
		};

		// The origo as a transform: a sample becomes offset + factor * sample, spx from the top.

		struct SampleTransform
		{
			spx		offset;
			spx		spxFactor;			// 1 or -1.
			float	floatFactor;		// The height, or half of it from the middle, either way.
		};

		SampleTransform	_sampleTransform() const;
		static spx	_convertSample( spx sample, const SampleTransform& transform );
		static spx	_convertSample( float sample, const SampleTransform& transform );
		static spx	_limitSample( spx sample );
		static spx	_limitSample( float sample );

		void 		_setFlatLine( spx * pSamples, int sampleBegin, int sampleEnd, spx sample );
		void 		_drawLine(spx * pSrc, spx * pDestTop, spx * pDestBottom, int nPoints, Brush& brush);
		void 		_generateInfluenceSlope( Brush& brush );

		void 		_updateEdgemapColors();
		void 		_regenEdgemap();
		bool		_isEdgemapHeld() const;

		template<class T>
		void		_setSamples( spx * pDestBegin, spx * pDestEnd, const T * pSource, spx * pSampleStart );

		void		_setupBuffer(int nbSamples, bool bClearSamples);


		uint8_t *	m_pBuffer = nullptr;

		SizeI		m_size;

		SampleOrigo	m_origo;

		bool		m_bHasOutlines;
		bool		m_bColorsChanged = false;		// Colors or tints set since last generate().
		bool		m_bSizeChanged = false;			// Size set since last generate(), which needs a new edgemap.

		Color		m_color = Color::Undefined;
		Color		m_outlineColor = Color::Undefined;

		Tint_p		m_pTint;
		Tint_p		m_pOutlineTint;

		Tint_p		m_pMapTint;						// The tints as the edgemap is to have them: turned as the wave is in it.
		Tint_p		m_pMapOutlineTint;

		Brush		m_topBrush;
		Brush		m_bottomBrush;

		EdgemapFactory_p	m_pFactory;
		Edgemap_p			m_pEdgemap;

		int			m_nbSamples;
		spx *		m_pTopSamples;
		spx *		m_pBottomSamples;
		int			m_topSamplesPadding;		// Extra space before/after samples for top and bottom.
		int			m_bottomSamplesPadding;


		int			m_dirtBegin;
		int			m_dirtEnd;

		bool		m_bOptimizeDirtRange = true;
	};

}

#endif //WAX_EDGEMAPWAVE_DOT_H
