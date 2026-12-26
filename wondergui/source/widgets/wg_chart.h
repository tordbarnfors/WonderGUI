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
#ifndef	WG_CHART_DOT_H
#define WG_CHART_DOT_H
#pragma once

#include <wg_widget.h>
#include <wg_dynamicvector.h>
#include <wax_transitions.h>
#include <wax_edgemap.h>
#include <wg_dynamictext.h>
#include <wg_glow.h>

#include <algorithm>
#include <cmath>

namespace wg
{
class Chart;



	class GridLine : protected TextItem, protected SkinSlot::Holder
	{
		friend class Chart;
	public:

		struct Blueprint
		{
			Color			color = Color::Undefined;
			
			std::string		label;
			Coord			labelAdjustment;
			bool			labelAtEnd = false;
			Placement		labelPlacement = Placement::Undefined;
			Skin_p			labelSkin;

			float			pos = 0.f;

			TextLayout_p	textLayout;
			TextStyle_p		textStyle;

			pts				thickness = 0;					// 0 = Undefined.
			bool			visible = true;
		};


		GridLine(const Blueprint& bp)
			: m_labelSkin(this),
			m_pos(bp.pos),
			m_color(bp.color),
			m_thickness(bp.thickness),
			m_bVisible(bp.visible),
			m_label(bp.label),
			m_labelAdjustment(bp.labelAdjustment),
			m_bLabelAtEnd(bp.labelAtEnd),
			m_pTextLayout(bp.textLayout),
			m_labelPlacement(bp.labelPlacement),
			m_pTextStyle(bp.textStyle)
		{
			m_labelSkin.set(bp.labelSkin);
		};

		GridLine()
			: m_labelSkin(this)
		{
			// This constructor is only used to expand vector at insertion of multiple elements.
			// We don't care about setting default values, they should be overwritten immediately anyway.
			
		};

		virtual ~GridLine() = default;


		float			pos() const { return m_pos; }
		Color			color() const { return m_color; }
		pts				thickness() const { return m_thickness; }
		bool			isVisible() const { return m_bVisible; }
		const std::string& label() const { return m_label; }
		Coord			labelAdjustment() const { return m_labelAdjustment; }
		bool			labelAtEnd() const { return m_bLabelAtEnd; }
		Placement		labelPlacement() const { return m_labelPlacement; }
		Skin_p			labelSkin() const { return m_labelSkin.get(); }
		TextStyle_p		textStyle() const { return m_pTextStyle; }
		TextLayout_p	textLayout() const { return m_pTextLayout; }


	protected:

		SizeSPX			_textSize() const override;
		State			_textState() const override;
		TextStyle*		_textStyle() const override;

		const std::string& _text() const override { return m_label; }

		bool			_caretVisible() const override;
		int				_caretOffset() const override;
		std::tuple<int, int> _selectedText() const override;		// Begin/end of selection

		void			_mapperRequestRender() override;
		void			_mapperRequestRender(const RectSPX& rect) override;
		void			_mapperRequestResize() override;

		int				_scale() const override;

		float			_skinValue(const SkinSlot* pSlot) const override;
		float			_skinValue2(const SkinSlot* pSlot) const override;
		State			_skinState(const SkinSlot* pSlot) const override;

		SizeSPX			_skinSize(const SkinSlot* pSlot) const override;

		void			_skinRequestRender(const SkinSlot* pSlot, const RectSPX& rect) override;



		//

		void			_resizeLabel(int scale, int oldScale );


		Chart*			m_pDisplay = nullptr;

		RectSPX			m_labelGeo;

		float			m_pos;
		Color			m_color;
		pts				m_thickness;

		bool			m_bVisible;
		bool			m_bLabelAtEnd;

		std::string		m_label;
		Coord			m_labelAdjustment;
		TextLayout_p	m_pTextLayout;
		Placement		m_labelPlacement = Placement::Undefined;	// Defaults to West or South depending on x- or y-line.
		TextStyle_p		m_pTextStyle;
		SkinSlot		m_labelSkin;
	};


	class Chart;
	typedef	StrongPtr<Chart>	Chart_p;
	typedef	WeakPtr<Chart>		Chart_wp;

	//____ Chart ____________________________________________________________
	/**
	 * @brief Base class for charts.
	 *
	 * What is displayed is the range of values from displayFloor() to displayCeiling(). The
	 * floor is at the bottom (before any flip) and the ceiling at the top, and either of them
	 * can be the greater one. They can't be the same and have to be finite.
	 *
	 * Values outside the range are fine and end up outside the chart. That goes for infinite
	 * values too, such as the -inf dB of silence: they are placed right outside the edge of
	 * the chart on their side of the range, whatever the range is. NaN is placed right
	 * outside the floor, except for in a PlotChart where it isn't drawn.
	 */

	class Chart : public Widget, private DynamicVector<GridLine>::Holder
	{
		friend class GridLine;
	public:


		//.____ Components _______________________________________

		DynamicVector<GridLine>	xLines;
		DynamicVector<GridLine>	yLines;
		Glow					glow;

		//.____ Identification __________________________________________

		const TypeInfo&			typeInfo(void) const override;
		const static TypeInfo	TYPEINFO;

		//.____ Appearance _______________________________________________

		void	setDisplayRange(float ceiling, float floor, ValueTransition * pTransition = nullptr );


		Color		gridColor() const { return m_gridColor; }
		pts			gridThickness() const { return m_gridThickness; }
		bool		gridOnTop() const { return m_bGridLinesOnTop; }

		float		displayCeiling() const { return m_displayCeiling; }
		float		displayFloor() const { return m_displayFloor; }
		Skin_p		displaySkin() const { return m_displaySkin.get(); }

		TextStyle_p	textStyle() const { return m_pTextStyle; }
		TextLayout_p textLayout() const { return m_pTextLayout; }

		Skin_p		labelSkin() const { return m_labelSkin.get(); }

		Placement	leftLabelPlacement() const { return m_leftLabelPlacement; }
		Placement	rightLabelPlacement() const { return m_rightLabelPlacement; }
		Placement	topLabelPlacement() const { return m_topLabelPlacement; }
		Placement	bottomLabelPlacement() const { return m_bottomLabelPlacement; }

		pts			leftLabelSpacing() const { return m_leftLabelSpacing; }
		pts			rightLabelSpacing() const { return m_rightLabelSpacing; }
		pts			topLabelSpacing() const { return m_topLabelSpacing; }
		pts			bottomLabelSpacing() const { return m_bottomLabelSpacing; }


		//.____ Internal _________________________________________________

	protected:
		Chart();
		
		template<class BP> Chart( const BP& bp ) : xLines(this), yLines(this), glow(this),
			m_displaySkin(this), m_labelSkin(this), Widget(bp)
		{
			// Our default range is kept if the one given is not valid.

			if( _isValidDisplayRange(bp.displayCeiling, bp.displayFloor) )
			{
				m_displayCeiling = bp.displayCeiling;
				m_displayFloor = bp.displayFloor;
			}

			m_displaySkin.set(bp.displaySkin);

			m_gridColor		= bp.gridColor;
			m_gridThickness = bp.gridThickness;
			m_pTextStyle	= bp.textStyle;
			m_pTextLayout	= bp.textLayout;

			m_labelSkin.set(bp.labelSkin);

			m_leftLabelPlacement = bp.leftLabelPlacement;
			m_rightLabelPlacement = bp.rightLabelPlacement;
			m_topLabelPlacement = bp.topLabelPlacement;
			m_bottomLabelPlacement = bp.bottomLabelPlacement;

			m_leftLabelSpacing = bp.leftLabelSpacing;
			m_rightLabelSpacing = bp.rightLabelSpacing;
			m_topLabelSpacing = bp.topLabelSpacing;
			m_bottomLabelSpacing = bp.bottomLabelSpacing;

			m_bGridLinesOnTop = bp.gridOnTop;

			glow._initFromBlueprint(bp.glow);
		}

		virtual ~Chart();

		//____ ValueMapper ____________________________________________________
		/*
			Maps values to where they are between ceiling and floor, in spx from the ceiling.

			position() can be given anything and returns something that is safe to convert to
			spx and to do some calculations on. But values that are to be interpolated can't be
			infinite, so finite() gives the value to use in the place of one that is: right
			outside the display range, by the margin. Finite values are left as they are however
			far outside they might be, since moving them would change the slope of the lines
			that go from them to what is displayed.
		*/

		class ValueMapper
		{
		public:
			ValueMapper( float ceiling, float floor, spx length, spx margin );

			inline float	finite( float value ) const;
			inline float	position( float value ) const;

		private:
			float	m_ceiling;
			float	m_factor;			// Spx per value, 0 if there is no display range.

			float	m_aboveRange;		// Replaces inf.
			float	m_belowRange;		// Replaces -inf.
			float	m_outsideFloor;		// Replaces NaN.
		};

		virtual void	_fullRefreshOfChart() = 0;
		virtual void	_renderCharts(GfxDevice* pDevice, const RectSPX& canvas) = 0;

		ValueMapper		_valueMapper( spx length, spx margin = 0 ) const { return ValueMapper(m_displayCeiling, m_displayFloor, length, margin); }
		spx				_outlineMargin( pts topOutlineThickness, pts bottomOutlineThickness ) const;

		void			_renderGridLines(GfxDevice* pDevice, const RectSPX& canvas, float rangeMin, float rangeMax);

		void			_resize(const SizeSPX& size, int scale) override;
		void			_update(int microPassed, int64_t microsecTimestamp) override;
		void			_render(GfxDevice* pDevice, const RectSPX& canvas, const RectSPX& window) override;

		void			_requestRenderChartArea();

		//

		void		_didAddEntries(GridLine* pEntry, int nb) override;
		void		_didMoveEntries(GridLine* pFrom, GridLine* pTo, int nb) override;
		void		_willEraseEntries(GridLine* pEntry, int nb) override;

		RectSPX			m_chartCanvas;

		float			m_displayCeiling = 0.f;
		float			m_displayFloor = 1.f;

		bool			m_bOpaqueChart = false;			// Set if the chart area is fully covered by chart graphics.

	private:

		static bool	_isValidDisplayRange( float ceiling, float floor );

		bool		_recalcChartCanvas();
		void		_repositionAllLabels();
		CoordSPX	_sideLabelOffset(GridLine* pLine);
		CoordSPX	_topBottomLabelOffset(GridLine* pLine);

		void		_stopRangeTransition();

		SkinSlot		m_displaySkin;

		Color			m_gridColor = Color::DarkGray;
		pts				m_gridThickness = 1;
		TextStyle_p		m_pTextStyle;
		TextLayout_p	m_pTextLayout;

		SkinSlot		m_labelSkin;
		Placement		m_leftLabelPlacement = Placement::West;
		Placement		m_rightLabelPlacement = Placement::East;
		Placement		m_topLabelPlacement = Placement::North;
		Placement		m_bottomLabelPlacement = Placement::South;
		pts				m_topLabelSpacing = 1;
		pts				m_bottomLabelSpacing = 1;
		pts				m_leftLabelSpacing = 4;
		pts				m_rightLabelSpacing = 4;

		Surface_p		m_pChartCanvas;

		ValueTransition_p	m_pRangeTransition;
		int					m_rangeTransitionProgress = 0;

		float			m_startDisplayCeiling = 0.f;
		float			m_endDisplayCeiling = 0.f;
		float			m_startDisplayFloor = 1.f;
		float			m_endDisplayFloor = 1.f;

		bool			m_bGridLinesOnTop = false;
	};

	//____ Chart::ValueMapper::finite() __________________________________________

	float Chart::ValueMapper::finite( float value ) const
	{
		if( std::isfinite(value) )
			return value;

		return value > 0.f ? m_aboveRange : value < 0.f ? m_belowRange : m_outsideFloor;
	}

	//____ Chart::ValueMapper::position() ________________________________________

	float Chart::ValueMapper::position( float value ) const
	{
		const float max = float(Edgemap::maxSamplePosition());

		return std::min(std::max(-max, (value - m_ceiling) * m_factor), max);		// In this order NaN is limited too.
	}




} // namespace wg
#endif //CHART_DOT_H
