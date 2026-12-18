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
#ifndef	WG_AREACHART_DOT_H
#define WG_AREACHART_DOT_H
#pragma once

#include <wg_chart.h>
#include <wax_edgemapwave.h>
#include <wax_spans.h>

namespace wg
{

	class AreaChart;

	struct 		SectionBounds
	{
		spx		topBeg;					// Smallest value of top sample within section. If outlined, sample is from the top of the outline.
		spx		topEnd;					// Greatest value of top sample within section. If outlined, sample is form the bottom of the outline.
		spx		bottomBeg;
		spx		bottomEnd;
	};


	class AreaChartEntry
	{
		friend class AreaChart;
	public:

		struct Blueprint
		{
			pts					bottomOutlineThickness = 1;
			Color				color = Color::LightGrey;
			Tint_p				tint;									// Overrides color when set. Placed in the rect of the waveform.
			int					id = 0;
			Color				outlineColor = Color::DarkGrey;
			Tint_p				outlineTint;							// Overrides outlineColor when set.
			float				rangeBegin = 0.f;
			float				rangeEnd = 1.f;
			pts					topOutlineThickness = 1;
			bool				visible = true;
		};

		AreaChartEntry() {}
		AreaChartEntry(const Blueprint& bp);

		void	setId(int id) { m_id = id; }
		int		id() const { return m_id; }

		bool	setColors(Color fill, Color outline, ColorTransition* pTransition = nullptr);
		bool	setTints(Tint * pFill, Tint * pOutline, ValueTransition* pTransition = nullptr);

		bool	setOutlineThickness( pts topOutline, pts bottomOutline );
		pts		topOutlineThickness() const { return m_topOutlineThickness; }
		pts		bottomOutlineThickness() const { return m_bottomOutlineThickness; }


		void	setRange(float begin, float end);

		void	setTopSamples(int nSamples, const float* pSamples);
		void	setBottomSamples(int nSamples, const float* pSamples);

		bool	transitionSamples(ValueTransition* pTransition, int nTopSamples, const float* pNewTopSamples, int nBottomSamples, const float* pNewBottomSamples);

		void	setVisible(bool bVisible);
		bool	isVisible() const { return m_bVisible; }

		bool	isTransitioningColors() const { return m_pColorTransition; }
		bool	isTransitioningTints() const { return m_pTintTransition; }
		bool	isTransitioningSamples() const { return m_pSampleTransition; }

		Color	color() const { return m_fillColor; }
		Color	outlineColor() const { return m_outlineColor; }

		std::tuple<int, const float*>	topSamples() const;
		std::tuple<int, const float*>	bottomSamples() const;

	protected:

		void				_endSampleTransition();
		void				_endColorTransition();
		void				_endTintTransition();

		AreaChart*			m_pDisplay = nullptr;

		// Appearance

		int					m_id = 0;

		bool				m_bVisible = true;

		Color				m_fillColor = Color::LightGray;
		Color				m_outlineColor = Color::Black;
		Tint_p				m_pFillTint;
		Tint_p				m_pOutlineTint;

		pts					m_topOutlineThickness = 1;
		pts					m_bottomOutlineThickness = 1;

		// Transitions

		ColorTransition_p	m_pColorTransition;
		int					m_colorTransitionProgress = 0;

		Color				m_startFillColor;
		Color				m_endFillColor;

		Color				m_startOutlineColor;
		Color				m_endOutlineColor;

		ValueTransition_p	m_pTintTransition;
		int					m_tintTransitionProgress = 0;

		Tint_p				m_pStartFillTint;
		Tint_p				m_pEndFillTint;

		Tint_p				m_pStartOutlineTint;
		Tint_p				m_pEndOutlineTint;

		ValueTransition_p	m_pSampleTransition;
		int					m_sampleTransitionProgress = 0;	// In microseconds

		std::vector<float>	m_startTopSamples;
		std::vector<float>	m_endTopSamples;

		std::vector<float>	m_startBottomSamples;
		std::vector<float>	m_endBottomSamples;

		// AreaChartEntry samples

		float				m_begin = 0.f;			// Offset in AreaChart where this entry begins.
		float				m_end = 1.f;			// Offset in AreaChart where this entry ends.
		std::vector<float>	m_topSamples;			// Samples for top of this entry.
		std::vector<float>	m_bottomSamples;		// Samples for bottom of this entry.

		//		float				m_sampleMin = 0;
		//		float				m_sampleMax = 0;

				// Output

		bool				m_bTopSamplesChanged = false;
		bool				m_bBottomSamplesChanged = false;
		bool				m_bColorsChanged = false;

		std::vector<SectionBounds>	m_sectionBounds;

		EdgemapWave_p		m_pWave;
		CoordSPX			m_wavePos;				// In chart before flip. Only x has any impact for now, y should be fixed at 0.
		CoordSPX			m_waveOffset;			// Where wave is drawn in chart, after flip. Whole pixels.
	};




	class AreaChart;
	typedef	StrongPtr<AreaChart>	AreaChart_p;
	typedef	WeakPtr<AreaChart>		AreaChart_wp;

	class AreaChart : public Chart, private DynamicVector<AreaChartEntry>::Holder
	{
		friend class AreaChartEntry;
	public:

		struct Blueprint
		{
			Object_p		baggage;

			Placement		bottomLabelPlacement = Placement::South;
			pts				bottomLabelSpacing = 1;

			pts				dirtySectionWidth = 64;

			float			displayCeiling = 0.f;
			float			displayFloor = 1.f;

			Skin_p			displaySkin;

			bool			dropTarget = false;
			bool			disabled = false;
			EdgemapFactory_p	edgemapFactory = nullptr;				// Default edgemap factory of Base if not set.
			Finalizer_p		finalizer = nullptr;

			GfxFlip			flip = GfxFlip::None;

			Glow::Blueprint	glow;

			Color			gridColor = Color::DarkGray;
			bool			gridOnTop = false;
			pts				gridThickness = 1;

			int				id = 0;
			Skin_p			labelSkin;

			Placement		leftLabelPlacement = Placement::West;
			pts				leftLabelSpacing = 4;

			MarkPolicy		markPolicy = MarkPolicy::AlphaTest;
			bool			pickable = false;
			uint8_t			pickCategory = 0;
			bool			pickHandle = false;
			PointerStyle	pointer = PointerStyle::Undefined;

			bool			preservePeaks = false;

			std::function<bool(int,bool,int,float*,int,float*)>	resampler;		// Gets the samples as they were set, with any that are infinite or NaN.

			Placement		rightLabelPlacement = Placement::East;
			pts				rightLabelSpacing = 4;

			bool			selectable = false;
			Skin_p			skin;
			bool			stickyFocus = false;
			bool			tabLock = false;

			TextLayout_p	textLayout;
			TextStyle_p		textStyle;

			std::string			tooltip;

			Placement		topLabelPlacement = Placement::North;
			pts				topLabelSpacing = 1;
		};


		//.____ Creation __________________________________________

		static AreaChart_p	create( const Blueprint& blueprint ) { return AreaChart_p(new AreaChart(blueprint)); }


		//.____ Components _______________________________________

		DynamicVector<AreaChartEntry>	entries;

		//.____ Identification __________________________________________

		const TypeInfo&			typeInfo(void) const override;
		const static TypeInfo	TYPEINFO;

		//.____ Appearance _______________________________________________

		void	setFlip( GfxFlip flip );
		GfxFlip flip() const { return m_flip; }

	protected:
		AreaChart();

		template<class BP> AreaChart( const BP& bp ) : Chart(bp), entries(this)
		{
			m_pEdgemapFactory = bp.edgemapFactory;
			m_dirtySectionWidth = bp.dirtySectionWidth;
			m_pResampler = bp.resampler;
			m_bPreservePeaks = bp.preservePeaks;

			m_flip = bp.flip;
			m_bAxisSwapped = ( bp.flip == GfxFlip::Rot90 || bp.flip == GfxFlip::Rot90FlipX || bp.flip == GfxFlip::Rot90FlipY ||
							   bp.flip == GfxFlip::Rot270 || bp.flip == GfxFlip::Rot270FlipX || bp.flip == GfxFlip::Rot270FlipY );
		}

		virtual ~AreaChart();

		void		_fullRefreshOfChart() override;
		void		_renderCharts(GfxDevice* pDevice, const RectSPX& canvas) override;

		void		_startedOrEndedTransition();
		void		_entryVisibilityChanged(AreaChartEntry* pAreaChartEntry);
		void		_setAreaChartEntryRange(AreaChartEntry* pAreaChartEntry, float newBegin, float newEnd);

		void		_didAddEntries(AreaChartEntry* pEntry, int nb) override;
		void		_didMoveEntries(AreaChartEntry* pFrom, AreaChartEntry* pTo, int nb) override;
		void		_willEraseEntries(AreaChartEntry* pEntry, int nb) override;

		void		_updateWaveformEdge(int entry, EdgemapWave* pWave, bool bTopEdge, int nSamples, float* pSamples, bool bAxisSwapped);
		void		_transitionInfiniteSamples(const AreaChartEntry& entry, int timestamp, const std::vector<float>& start, const std::vector<float>& end, std::vector<float>& output);
		ValueMapper	_entryValueMapper(const AreaChartEntry& entry) const;

		void		_update(int microPassed, int64_t microsecTimestamp) override;

		void		_preRender() override;

		bool		_updateAreaChartEntrys();

		RectSPX		_entryRangeToRect( float begin, float end, bool bAxisSwapped) const;

		void		_requestRenderAreaChartEntry(AreaChartEntry* pAreaChartEntry, float leftmost, float rightmost);
		void		_requestRenderSectionSpan(int section, spx beginY, spx endY);

		void		_waveformNeedsRefresh(AreaChartEntry* pAreaChartEntry, bool bGeo, bool bTopSamples, bool bBottomSamples, bool bColor);

		void 		_importSegmentBounds(Edgemap * pEdgemap, SectionBounds * pDest, int nSections, int sectionWidth, int mapOffset);

		//

	private:

		GfxFlip				m_flip = GfxFlip::None;
		bool				m_bAxisSwapped = false;				// Set if flip results in X and Y being swapped.

		pts				m_dirtySectionWidth = 64;

		bool			m_bPreRenderRequested = false;
		bool			m_bTransitioning = false;
		EdgemapFactory_p	m_pEdgemapFactory;

		bool			m_bPreservePeaks = false;

//		bool		resampler( int entry, bool bTopSamples, int nOutput, float * pOutput, int nInput, float * pInput );

		std::function<bool(int,bool,int,float*,int,float*)>	m_pResampler;
	};




} // namespace wg
#endif //WG_AREACHART_DOT_H
