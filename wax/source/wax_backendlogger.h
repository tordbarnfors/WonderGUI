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
#ifndef	WAX_BACKENDLOGGER_DOT_H
#define WAX_BACKENDLOGGER_DOT_H
#pragma once

#include <wax_backend.h>
#include <iostream>


namespace wax
{

	class BackendLogger;
	typedef	StrongPtr<BackendLogger>	BackendLogger_p;
	typedef	WeakPtr<BackendLogger>		BackendLogger_wp;


	//____ BackendLogger __________________________________________________________

	class BackendLogger : public Backend
{
public:

	//.____ Creation __________________________________________

	static BackendLogger_p		create(std::ostream * pStream, Backend * pBackend) { return BackendLogger_p(new BackendLogger(pStream, pBackend)); }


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

	//.____ Control _____________________________________________________________

	void	setOStream( std::ostream * pStream );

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

	int64_t	submitUploads(int64_t maxBytes = -1) override;
	int64_t	pendingUploadBytes() const override;

protected:
	BackendLogger(std::ostream * pStream, Backend* pBackend) : m_pBackend(pBackend), m_pOStream(pStream) {}

	virtual ~BackendLogger() {};

	void	_printRects(std::ostream& stream, int nRects, const RectSPX* pRects);

	const Color*	m_pColorsBeg = nullptr;
	const Color*	m_pColorsEnd = nullptr;
	const Color*	m_pColorsPtr = nullptr;

	const RectSPX*	m_pRectsBeg = nullptr;
	const RectSPX*	m_pRectsEnd = nullptr;
	const RectSPX*	m_pRectsPtr = nullptr;

	Object* const *	m_pObjectsBeg = nullptr;		// Object table, commands refer to objects by index.
	Object* const *	m_pObjectsEnd = nullptr;

	Backend_p	m_pBackend;

	std::ostream*	m_pOStream = nullptr;

	};

} // namespace wax
#endif	// WAX_BACKENDLOGGER_DOT_H

