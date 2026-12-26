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
#ifndef WG_AREASCROLLCHART_DOT_H
#define WG_AREASCROLLCHART_DOT_H
#pragma once

#include <wg_scrollchart.h>
#include <wax_edgemapwave.h>

namespace wg
{
	class AreaScrollChart;

	class AreaScrollChartEntry
	{
		friend class AreaScrollChart;
	public:

		struct Blueprint
		{
			pts					bottomOutlineThickness = 1;
			Color				color = Color::LightGrey;
			float				defaultBottomSample = 0.f;
			float				defaultTopSample = 0.f;
			std::function<void(int64_t latestTimestamp, int64_t firstNeededTimestamp, int64_t lastNeededTimestamp, int64_t currentTimestamp)> fetcher;
			Tint_p				tint;									// Overrides color when set. Placed in the rect of the waveform.
			int					id;
			Color				outlineColor = Color::DarkGrey;
			Tint_p				outlineTint;							// Overrides outlineColor when set.
			pts					topOutlineThickness = 1;
			bool				visible = true;
		};

        AreaScrollChartEntry();
		AreaScrollChartEntry(const Blueprint& bp);

		void	setId(int id) { m_id = id; }
		int		id() const { return m_id; }

		bool	addNowSample( float topSample, float bottomSample );
		bool	addSampleWithTimestamp( int64_t timestamp, float topSample, float bottomSample );

		void    addSamples(int nbSamples, float sampleRate, const float* pTopSamples, const float * pBottomSamples, float rateTweak = 0.f );
        void    setDefaultSample(float topSample, float bottomSample);

		void	clearSamples();

		bool	setColors(Color fill, Color outline, ColorTransition* pTransition = nullptr);
		bool	setTints(Tint * pFill, Tint * pOutline, ValueTransition* pTransition = nullptr);

		bool	setOutlineThickness( pts topOutline, pts bottomOutline );
		pts		topOutlineThickness() const { return m_topOutlineThickness; }
		pts		bottomOutlineThickness() const { return m_bottomOutlineThickness; }

		int64_t latestSampleTimestamp() const;

		void	setVisible(bool bVisible);
		bool	isVisible() const { return m_bVisible; }

		bool	isTransitioningColors() const { return m_pColorTransition; }
		bool	isTransitioningTints() const { return m_pTintTransition; }

		Color	color() const { return m_fillColor; }
		Color	outlineColor() const { return m_outlineColor; }

	protected:

        struct SampleSet
        {
			SampleSet( int64_t ts, float top, float bottom )
			{
				timestamp = ts;
				samples[0] = top;
				samples[1] = bottom;
			}

			SampleSet() {};

            int64_t    timestamp;
            float       samples[2];			// top sample followed by bottom sample.
        };


		void			_endColorTransition();
		void				_endTintTransition();

		AreaScrollChart* m_pDisplay = nullptr;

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


        // PID Constants
        static constexpr float kMicrosecondsPerSecond = 1000000.0f;
        static constexpr float kIntegralDecay = 0.98f;
        static constexpr float kPidProportionalScale = 0.05f * 0.10f;
        static constexpr float kPidIntegralScale = 0.1f * 1.00f;
        static constexpr float kMaxSpeedupFactor = 2.0f;
        static constexpr float kMaxSlowdownFactor = 0.5f;

        // PID states
        float m_lastError = 0.0f;
        float m_errorIntegral = 0.0f;

		// AreaChartEntry samples

		std::vector<SampleSet>	m_samples;

		float				m_defaultTopSample = 0.f;
		float				m_defaultBottomSample = 0.f;


		// Output

		bool				m_bColorsChanged = false;

		EdgemapWave_p		m_pWave;

		std::function<void(int64_t, int64_t, int64_t, int64_t)>	m_fetcher;
	};



    class AreaScrollChart;
    typedef StrongPtr<AreaScrollChart> AreaScrollChart_p;
    typedef WeakPtr<AreaScrollChart> AreaScrollChart_wp;


    class AreaScrollChart: public ScrollChart, private DynamicVector<AreaScrollChartEntry>::Holder
    {
        friend class AreaScrollChartEntry;

    public:
		struct Blueprint
		{
			Object_p		baggage;

			Placement		bottomLabelPlacement = Placement::South;
			pts				bottomLabelSpacing = 1;

			float			displayCeiling = 1.f;
			float			displayFloor = 0.f;
			Skin_p			displaySkin;
			int				displayTime = 4000000;    // microsec of samples displayed.

			bool			dropTarget = false;
			bool			disabled = false;

			EdgemapFactory_p	edgemapFactory = nullptr;				// Default edgemap factory of Base if not set.
			Finalizer_p		finalizer = nullptr;

			GfxFlip			flip = GfxFlip::None;

			bool			padWithLastSample = false;		// Pad with last sample when we run out of samples. Otherwise default sample is used.

			Glow::Blueprint glow;

			Color			gridColor = Color::DarkGray;
			bool			gridOnTop = false;
			pts				gridThickness = 1;

			int				id = 0;
			Skin_p			labelSkin;
			int				latency = 10000;

			Placement		leftLabelPlacement = Placement::West;
			pts				leftLabelSpacing = 4;

			MarkPolicy		markPolicy = MarkPolicy::AlphaTest;
			int				maxDisplayTime = 0;
			bool			pickable = false;
			uint8_t			pickCategory = 0;
			bool			pickHandle = false;
			PixelFormat		pixelFormat = PixelFormat::ARGB_8;
			PointerStyle	pointer = PointerStyle::Undefined;

			Placement		rightLabelPlacement = Placement::East;
			pts				rightLabelSpacing = 4;

			bool			selectable = false;
			Skin_p			skin;
			bool			stickyFocus = false;
			SurfaceFactory_p	surfaceFactory = nullptr;
			bool			tabLock = false;

			TextLayout_p	textLayout;
			TextStyle_p		textStyle;

			std::string			tooltip;

			Placement		topLabelPlacement = Placement::North;
			pts				topLabelSpacing = 1;

		};

		//.____ Creation __________________________________________

		static AreaScrollChart_p create() { return AreaScrollChart_p(new AreaScrollChart()); }
		static AreaScrollChart_p create(const Blueprint& blueprint) { return AreaScrollChart_p(new AreaScrollChart(blueprint)); }

		//.____ Components _______________________________________

		DynamicVector<AreaScrollChartEntry>	entries;

		//.____ Identification __________________________________________

		const TypeInfo& typeInfo(void) const override;
		const static TypeInfo TYPEINFO;

		//.____ Behavior ____________________________________________________________

		void	setPadWithLastSample(bool bPadWithLast);
		bool	padWithLastSample() const { return m_bPadWithLastSample; }

	protected:
		AreaScrollChart();

		template<class BP>
		AreaScrollChart(const BP& bp): ScrollChart(bp), entries(this)
		{
			m_bPadWithLastSample = bp.padWithLastSample;
			m_pEdgemapFactory = bp.edgemapFactory;
		}

		virtual ~AreaScrollChart();

		void	_update(int microPassed, int64_t microsecTimestamp) override;

		void	_updateWaveformEdge(EdgemapWave* pWave, int64_t beginUS, int pixelIncUS, bool bTopEdge, AreaScrollChartEntry::SampleSet* pSamples, const ValueMapper& mapper);

		void	_initEntrySamples(AreaScrollChartEntry* pEntry);


		//

   		void	_didAddEntries(AreaScrollChartEntry* pEntry, int nb) override;
		void	_didMoveEntries(AreaScrollChartEntry* pFrom, AreaScrollChartEntry* pTo, int nb) override;
		void	_willEraseEntries(AreaScrollChartEntry* pEntry, int nb) override;

		void	_renderOnScrollSurface( GfxDevice * pDevice, SizeSPX canvasSize, spx leftEdgeOfs, int64_t leftEdgeTimestamp, spx dirtLen ) override;
		void	_removeOutdatedSamples() override;

		void	_startedOrEndedTransition();
		void	_entryVisibilityChanged(AreaScrollChartEntry* pAreaChartEntry);


	private:

		bool m_bTransitioning = false;
		bool m_bPadWithLastSample = false;

		EdgemapFactory_p m_pEdgemapFactory;
	};

} // namespace wg
#endif // WG_AREASCROLLCHART_DOT_H
