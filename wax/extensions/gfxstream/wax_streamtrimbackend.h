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
#ifndef	WAX_STREAMTRIMBACKEND_DOT_H
#define WAX_STREAMTRIMBACKEND_DOT_H
#pragma once

#include <wax_backend.h>
#include <vector>
#include <deque>

namespace wax
{

	class StreamTrimBackend;
	typedef	StrongPtr<StreamTrimBackend>	StreamTrimBackend_p;
	typedef	WeakPtr<StreamTrimBackend>	StreamTrimBackend_wp;


	//____ StreamTrimBackend __________________________________________________________

	class StreamTrimBackend : public Backend
	{
	public:
		
		//.____ Creation __________________________________________

		static StreamTrimBackend_p		create(Backend * pBackend) { return StreamTrimBackend_p(new StreamTrimBackend(pBackend)); }


		//.____ Identification __________________________________________

		const TypeInfo& typeInfo(void) const override;
		const static TypeInfo	TYPEINFO;

		//.____ Rendering ________________________________________________

		void	beginRender() override;
		void	endRender() override;
		
		void	beginSession( CanvasRef canvasRef, Surface * pCanvas, int nUpdateRects, const RectSPX * pUpdateRects, const SessionInfo * pInfo = nullptr ) override;
		void	endSession() override;

		void	setCanvas( Surface * pSurface ) override;
		void	setCanvas( CanvasRef ref ) override;
		void	setObjects(Object* const * pBeg, Object* const * pEnd) override;
		void	setRects(const RectSPX* pBeg, const RectSPX* pEnd) override;
		void	setColors(const Color* pBeg, const Color* pEnd) override;
		void	setTransforms(const Transform * pBeg, const Transform * pEnd) override;
		void	processCommands(const uint16_t* pBeg, const uint16_t* pEnd, int version) override;

		//.____ Behavior ______________________________________________________

		void	addNonMaskingSession();
		void	addFullyMaskingSession( CanvasRef canvas, Surface * pCanvas );
		void	addMaskingSession( CanvasRef canvas, Surface * pCanvas, int nMaskingRects, const RectSPX * pMaskingRects );
		void	clearSessionMasks();
		void	setTrimLevel(int level);

		//.____ Misc _________________________________________________________

		const CanvasInfo *	canvasInfo(CanvasRef ref) const override;

		SurfaceFactory_p	surfaceFactory() override;
		EdgemapFactory_p	edgemapFactory() override;
		RastermapFactory_p	rastermapFactory() override;
		WarpmapFactory_p	warpmapFactory() override;

		int		maxEdges() const override;

		bool	canBeBlitSource(const TypeInfo& type) const override;
		bool	canBeCanvas(const TypeInfo& type) const override;

		void	waitForCompletion() override;

	protected:
		StreamTrimBackend(Backend* pBackend) : m_pBackend(pBackend) {}

		virtual ~StreamTrimBackend();

		void		_trim( RectSPX * pToTrim, RectSPX * pMaskBeg, RectSPX * pMaskEnd );


		Backend_p	m_pBackend;

		// Update rects as presented to us before trimming.

		const RectSPX*				m_pUpdateRectsBeg = nullptr;
		const RectSPX*				m_pUpdateRectsEnd = nullptr;

		// Update rects trimmed down by the masks, but none removed even if empty.

		std::vector<RectSPX>		m_trimmedUpdateRects;

		// Rendering rects trimmed down by m_trimmedUpdateRects.

		std::vector<RectSPX>		m_renderingRects;

		struct SessionMask
		{
			CanvasRef	canvasRef;
			Surface *	pCanvas;

			std::vector<RectSPX>	rects;
		};

		std::deque <SessionMask>	m_masks;
		int							m_trimLevel = 4;

	};

} // namespace wax
#endif	// WAX_STREAMTRIMBACKEND_DOT_H

