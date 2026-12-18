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
#include	<wg_plotchart.h>
#include	<wax_device.h>
#include	<wg_base.h>

#include	<cstring>
#include	<cmath>

namespace wg
{

	const TypeInfo PlotChart::TYPEINFO = { "PlotChart", &Chart::TYPEINFO };


	//____ constructor ____________________________________________________________

	PlotChart::PlotChart() : entries(this)
	{
	}

	//____ destructor _____________________________________________________________

	PlotChart::~PlotChart()
	{
	}

	//____ typeInfo() _________________________________________________________

	const TypeInfo& PlotChart::typeInfo(void) const
	{
		return TYPEINFO;
	}

	//____ _startedOrEndedTransition() __________________________________________

	void PlotChart::_startedOrEndedTransition()
	{
		bool bTransitioning = false;

		for(auto& graph : entries)
		{
			if (graph.m_pSampleTransition || graph.m_pColorTransition || graph.m_pTintTransition)
			{
				bTransitioning = true;
				break;
			}
		}

		if( bTransitioning != m_bTransitioning)
		{
			if (bTransitioning)
				_startReceiveUpdates();
			else
				_stopReceiveUpdates();

			m_bTransitioning = bTransitioning;
		}
	}

	//____ _didAddEntries() ___________________________________________________

	void PlotChart::_didAddEntries(PlotChartEntry* pEntry, int nb)
	{
		for (int i = 0; i < nb; i++)
			pEntry->m_pDisplay = this;

		_requestRenderChartArea();
	}

	//____ _didMoveEntries() __________________________________________________

	void PlotChart::_didMoveEntries(PlotChartEntry* pFrom, PlotChartEntry* pTo, int nb)
	{
		_requestRenderChartArea();
	}

	//____ _willEraseEntries() ________________________________________________

	void PlotChart::_willEraseEntries(PlotChartEntry* pEntry, int nb)
	{
		_requestRenderChartArea();
	}

	//____ _fullRefreshOfChart() ______________________________________________

	void PlotChart::_fullRefreshOfChart()
	{
		_requestRenderChartArea();
	}

	//____ _renderCharts() ____________________________________________________

	void PlotChart::_renderCharts(GfxDevice* pDevice, const RectSPX& canvas)
	{
		auto popData = Util::limitClipList(pDevice, canvas);

		// Sprites have the color space of the canvas we are rendered onto.

		ColorSpace colorSpace = pDevice->canvas().colorSpace;

		for (auto& entry : entries)
		{
			if (entry.m_bVisible)
			{
				// A sprite in the wrong color space, or that lost its content with the
				// device of a GPU backend, gets drawn again.

				if (entry.m_sprite && (entry.m_sprite->colorSpace() != colorSpace || entry.m_sprite->isContentLost()))
					entry.m_sprite = nullptr;

				if (!entry.m_sprite)
				{
					spx size = (entry.m_radius + entry.m_outlineThickness) * 2 * m_scale;
					spx canvasSize = Util::alignUp(size);
					spx offset = (canvasSize - size) / 2;

					auto pSurface = pDevice->surfaceFactory()->createSurface(WGBP(Surface, _.format = PixelFormat::ARGB_8, _.colorSpace = colorSpace, _.size = { canvasSize / 64, canvasSize / 64 }, _.canvas = true));

					pDevice->beginCanvasUpdate(pSurface);
					pDevice->setBlendMode(BlendMode::Replace);
					pDevice->fill(Color::Transparent);
					pDevice->setBlendMode(BlendMode::Blend);
					RingSlice slice;
					slice.size = 1.f;
					slice.color = entry.m_fillColor;

					RingSpec dot;
					dot.rect = { offset, offset, size, size };
					dot.outline = spx(entry.m_outlineThickness * m_scale);
					dot.outlineColor = entry.m_outlineColor;
					dot.nSlices = 1;
					dot.pSlices = &slice;

					pDevice->drawRing(dot);
					pDevice->endCanvasUpdate();

					entry.m_sprite = pSurface;
				}

				SizeSPX center = entry.m_sprite->pixelSize() * 32;

				const ValueMapper mapper = _valueMapper(canvas.h);

				pDevice->setBlitSource(entry.m_sprite);

				if (entry.m_pTint)
					pDevice->setTint(canvas, entry.m_pTint);

				for (auto coord : entry.m_samples)
				{
					// Skip what has no position, is infinitely far away or just outside the canvas.

					if( !std::isfinite(coord.x) || !std::isfinite(coord.y) )
						continue;

					const float x = coord.x * canvas.w;
					const float y = mapper.position(coord.y);

					if( x < -center.w - 64 || x > canvas.w + center.w + 64 || y < -center.h - 64 || y > canvas.h + center.h + 64 )
						continue;

					CoordSPX spxCoord = Util::align(CoordSPX( spx(x) - center.w, spx(y) - center.h ));
					pDevice->blit(spxCoord);
				}

				if (entry.m_pTint)
					pDevice->clearTint();
			}
		}

		Util::popClipList(pDevice, popData);
	}

	//____ _update() ____________________________________________________________

	void PlotChart::_update(int microPassed, int64_t microsecTimestamp)
	{
		Chart::_update(microPassed, microsecTimestamp);

		if (!m_bTransitioning)
			return;

		bool	transitionsActive = false;

		// Update all transitions

		for (auto& graph : entries)
		{
			if (graph.m_pSampleTransition)
			{
				int timestamp = graph.m_sampleTransitionProgress + microPassed;

				if( timestamp >= graph.m_pSampleTransition->duration() )
				{
					graph.m_sampleTransitionProgress = 0;
					graph.m_pSampleTransition = nullptr;
					graph.m_samples.swap( graph.m_endSamples );
				}
				else
				{
					graph.m_sampleTransitionProgress = timestamp;

					graph.m_pSampleTransition->snapshot(timestamp, (int) graph.m_samples.size(),
														graph.m_startSamples.data(),
														graph.m_endSamples.data(), 
														graph.m_samples.data());	

					// There is nothing halfway to infinity, so a point that comes from there or goes
					// there does so from or to where it is right outside the chart.

					const ValueMapper mapper = _valueMapper(m_chartCanvas.h, spx((graph.m_radius + graph.m_outlineThickness) * m_scale) + 64);

					for( size_t i = 0 ; i < graph.m_samples.size() ; i++ )
					{
						CoordF start = graph.m_startSamples[i];
						CoordF end = graph.m_endSamples[i];

						if( std::isinf(start.y) || std::isinf(end.y) )
						{
							if( std::isinf(start.y) )
								start.y = mapper.finite(start.y);

							if( std::isinf(end.y) )
								end.y = mapper.finite(end.y);

							graph.m_samples[i] = graph.m_pSampleTransition->snapshot(timestamp, start, end);
						}
					}

					transitionsActive = true;
				}
			}

			if (graph.m_pColorTransition)
			{
				int timestamp = graph.m_colorTransitionProgress + microPassed;

				if (timestamp >= graph.m_pColorTransition->duration())
				{
					graph.m_colorTransitionProgress = 0;
					graph.m_pColorTransition = nullptr;

					graph.m_fillColor = graph.m_endFillColor;
					graph.m_outlineColor = graph.m_endOutlineColor;
				}
				else
				{
					graph.m_colorTransitionProgress = timestamp;

					graph.m_fillColor = graph.m_pColorTransition->snapshot(timestamp, graph.m_startFillColor, graph.m_endFillColor);
					graph.m_outlineColor = graph.m_pColorTransition->snapshot(timestamp, graph.m_startOutlineColor, graph.m_endOutlineColor);

					transitionsActive = true;
				}
			}

			if (graph.m_pTintTransition)
			{
				int timestamp = graph.m_tintTransitionProgress + microPassed;

				if (timestamp >= graph.m_pTintTransition->duration())
				{
					graph.m_tintTransitionProgress = 0;
					graph.m_pTintTransition = nullptr;

					graph.m_pTint = graph.m_pEndTint;
					graph.m_pEndTint = nullptr;
					graph.m_pStartTint = nullptr;
					_requestRender();
					_stopReceiveUpdates();
				}
				else
				{
					graph.m_tintTransitionProgress = timestamp;

					graph.m_pTint = Tint::mix(graph.m_pStartTint, graph.m_pEndTint, graph.m_pTintTransition->snapshot(timestamp, 0.f, 1.f));
					_requestRender();

					transitionsActive = true;
				}
			}
		}

		if (transitionsActive)
			_requestRenderChartArea();
		else
		{
			m_bTransitioning = false;
			_stopReceiveUpdates();
		}
	}

	//____ PlotChartEntry::PlotChartEntry() _______________________________________________________

	PlotChartEntry::PlotChartEntry(const Blueprint& bp)
	{
		m_fillColor = bp.color;
		m_pTint = bp.tint;
		m_outlineColor = bp.outlineColor;
		m_outlineThickness = bp.outlineThickness;
		m_radius = bp.radius;
		m_bVisible = bp.visible;
	}

	//____ setColors() ________________________________________________________

	bool PlotChartEntry::setColors(Color fill, Color outline, ColorTransition* pTransition)
	{
		if( !fill.isValid() || !outline.isValid() )
			return false;

		if( fill == m_fillColor && outline == m_outlineColor )
			return true;

		if (pTransition)
		{
			m_pColorTransition = pTransition;
			m_colorTransitionProgress = 0;

			m_endFillColor = fill;
			m_endOutlineColor = outline;

			m_startFillColor = m_fillColor;
			m_startOutlineColor = m_outlineColor;

			m_pDisplay->_startedOrEndedTransition();
		}
		else
		{
			m_fillColor = fill;
			m_outlineColor = outline;

			_endColorTransition();
			m_pDisplay->_requestRenderChartArea();
		}

		return true;
	}

	//____ setSize() __________________________________________________________

	bool PlotChartEntry::setSize(pts radius, pts outlineThickness, ValueTransition* pTransition)
	{
		if (radius < 0 || outlineThickness < 0)
			return false;

		if (radius == m_radius && outlineThickness == m_outlineThickness)
			return true;

		if (pTransition)
		{
			m_pSizeTransition = pTransition;
			m_sizeTransitionProgress = 0;

			m_endRadius = radius;
			m_endOutlineThickness = outlineThickness;

			m_startRadius = m_radius;
			m_startOutlineThickness = m_outlineThickness;

			m_pDisplay->_startedOrEndedTransition();
		}
		else
		{
			m_radius = radius;
			m_outlineThickness = outlineThickness;

			_endSizeTransition();
			m_pDisplay->_requestRenderChartArea();
		}

		return true;
	}



	//____ setTint() _____________________________________________________

	bool PlotChartEntry::setTint(Tint * pTint, ValueTransition* pTransition)
	{
		if( !pTint )
			return false;

		if (pTint == m_pTint)
			return true;

		if (pTransition)
		{
			m_pTintTransition = pTransition;
			m_tintTransitionProgress = 0;

			m_pEndTint = pTint;
			m_pStartTint = m_pTint;

			m_pDisplay->_startedOrEndedTransition();
		}
		else
		{
			m_pTint = pTint;

			_endTintTransition();
			m_pDisplay->_requestRenderChartArea();
		}

		return true;
	}


	//____ setSamples() _______________________________________________________

	void PlotChartEntry::setSamples(int nSamples, CoordF* pSamples)
	{
		if (nSamples == 0)
		{
			m_samples.clear();
		}
		else
		{
			m_samples.resize(nSamples);
			memcpy(m_samples.data(), pSamples, nSamples * sizeof(CoordF));
		}

		_endSampleTransition();

		m_pDisplay->_requestRenderChartArea();
	}

	//____ transitionSamples() ________________________________________________

	bool PlotChartEntry::transitionSamples(CoordTransition* pTransition, int nSamples, CoordF* pNewSamples)
	{
		if( nSamples != m_samples.size() )
			return false;

		m_pSampleTransition = pTransition;
		m_sampleTransitionProgress = 0;

		m_startSamples.resize(nSamples);
		memcpy(m_startSamples.data(), m_samples.data(), nSamples * sizeof(CoordF));

		m_endSamples.resize(nSamples);
		memcpy(m_endSamples.data(), pNewSamples, nSamples * sizeof(CoordF));

		m_pDisplay->_startedOrEndedTransition();

		return true;
	}

	//____ setVisible() _______________________________________________________

	void PlotChartEntry::setVisible(bool bVisible)
	{
		if( bVisible != m_bVisible )
		{
			m_bVisible = bVisible;
			m_pDisplay->_requestRenderChartArea();
		}
	}

	//____ samples() _______________________________________________________

	std::tuple<int, const CoordF*>  PlotChartEntry::samples() const 
	{ 
		return std::make_tuple((int)m_samples.size(), m_samples.data()); 
	}

	//____ _endSampleTransition() _____________________________________________

	void PlotChartEntry::_endSampleTransition()
	{
		if (m_pSampleTransition)
		{
			m_sampleTransitionProgress = 0;
			m_pSampleTransition = nullptr;

			m_startSamples.resize(0);
			m_endSamples.resize(0);

			m_pDisplay->_startedOrEndedTransition();
		}
	}

	//____ _endColorTransition() ______________________________________________

	void PlotChartEntry::_endColorTransition()
	{
		if (m_pColorTransition)
		{
			m_colorTransitionProgress = 0;
			m_pColorTransition = nullptr;

			m_startFillColor = m_fillColor;
			m_endFillColor = m_fillColor;

			m_startOutlineColor = m_outlineColor;
			m_endOutlineColor = m_outlineColor;

			m_pDisplay->_startedOrEndedTransition();
		}
	}

	//____ _endSizeTransition() _______________________________________________

	void PlotChartEntry::_endSizeTransition()
	{
		if (m_pSizeTransition)
		{
			m_sizeTransitionProgress = 0;
			m_pSizeTransition = nullptr;
			m_startRadius = m_radius;
			m_startOutlineThickness = m_outlineThickness;

			m_pDisplay->_startedOrEndedTransition();
		}
	}

	//____ _endTintTransition() _______________________________________________

	void PlotChartEntry::_endTintTransition()
	{
		if (m_pTintTransition)
		{
			m_tintTransitionProgress = 0;
			m_pTintTransition = nullptr;
			m_pStartTint = nullptr;
			m_pEndTint = nullptr;

			m_pDisplay->_startedOrEndedTransition();
		}
	}



}
