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
#include <wax_streamplayer.h>
#include <wax_tinttools.h>
#include <wax_base.h>
#include <wax_util.h>
#include <wax_pixeltools.h>
#include <assert.h>
#include <algorithm>
#include <vector>

namespace wax
{

	const TypeInfo StreamPlayer::TYPEINFO = { "StreamPlayer", &Object::TYPEINFO };


	//____ create() ___________________________________________________________

	StreamPlayer_p StreamPlayer::create(Backend * pBackend, SurfaceFactory * pSurfaceFactory, EdgemapFactory * pEdgemapFactory )
	{
		return new StreamPlayer(pBackend, pSurfaceFactory, pEdgemapFactory);
	}

	//____ constructor _____________________________________________________________

	StreamPlayer::StreamPlayer(Backend * pBackend, SurfaceFactory * pSurfaceFactory, EdgemapFactory * pEdgemapFactory) : input(this)
	{
		m_pBackend = pBackend;
		m_pSurfaceFactory = pSurfaceFactory;
		m_pEdgemapFactory = pEdgemapFactory;

		m_pDecoder = StreamDecoder::create();
	}

	//____ Destructor _________________________________________________________

	StreamPlayer::~StreamPlayer()
	{
		reset();
	}

	//____ typeInfo() _________________________________________________________

	const TypeInfo& StreamPlayer::typeInfo(void) const
	{
		return TYPEINFO;
	}

	//____ setStoreDirtyRects() _______________________________________________

	void StreamPlayer::setStoreDirtyRects(bool bStore)
	{
		if (bStore == m_bStoreDirtyRects)
			return;

		m_bStoreDirtyRects = bStore;
		if (!bStore)
			clearDirtyRects();
	}

	//____ setMaxDirtyRects() ____________________________________________________

	void StreamPlayer::setMaxDirtyRects(int max)
	{
		m_maxDirtyRects = max;
	}

	//____ dirtyRects() __________________________________________________________

	std::tuple<int, const RectSPX*> StreamPlayer::dirtyRects(CanvasRef canvas)
	{
		const PatchesSPX& patches = m_dirtyRects[(int)canvas];

		int size = patches.size();
		const RectSPX* pRects = patches.begin();
		return std::make_tuple(size, pRects);
	}

	//____ reset() _______________________________________________________________

	void StreamPlayer::reset()
	{
		m_vObjects.clear();

		m_surfaceDataBuffers.clear();
		m_edgemapDataBuffers.clear();
		m_pendingSurfaces.clear();
		m_warpmapDataBuffers.clear();

		m_updateObject = 0;
		m_updateCanvasRef = CanvasRef::None;

		m_baseCanvasRef     = CanvasRef::None;
		m_baseCanvasSurface = nullptr;
		m_vActionObjects.clear();

		m_streamMajorVersion = 0;
		m_streamMinorVersion = 0;

		m_bSkip = true;
		m_bSkipEndInclusive = false;
		m_bSkipQuietly = false;
		m_skipEndId = GfxStream::ChunkId::ProtocolVersion;
	}

	//____ clearDirtyRects() _____________________________________________________

	void StreamPlayer::clearDirtyRects()
	{
		for (int i = 0; i < CanvasRef_size; i++)
			m_dirtyRects[i].clear();
	}

	//____ setCanvasInfoCallback() ________________________________________________

	void StreamPlayer::setCanvasInfoCallback( const std::function<void(const CanvasInfo * pBegin, const CanvasInfo * pEnd)>& callback )
	{
		m_canvasInfoCallback = callback;
	}

	//____ setFenceCallback() ____________________________________________________

	void StreamPlayer::setFenceCallback( const std::function<void(uint16_t fenceID, uint32_t fenceValue)>& callback )
	{
		m_fenceCallback = callback;
	}

	//____ _processStreamChunks() _____________________________________________

	void StreamPlayer::_processStreamChunks(const uint8_t* pBegin, const uint8_t* pEnd)
	{
		m_pDecoder->setInput(pBegin, pEnd);

		while (_playChunk() == true);
	}

	//____ _playChunk() ____________________________________________________________

	bool StreamPlayer::_playChunk()
	{
		GfxStream::Header header;

		auto& decoder = * m_pDecoder;

		decoder >> header;

		if( m_bSkip && header.type != GfxStream::ChunkId::OutOfData )
		{
			if( m_skipEndId == header.type )
			{
				m_bSkip = false;
				m_bSkipQuietly = false;

				if( m_bSkipEndInclusive )
				{
					char msg[128];
					snprintf(msg, sizeof(msg), "Skipping %s chunk, next chunk will be processed.", toString(header.type) );

					Base::throwError(ErrorLevel::Warning, ErrorCode::SystemIntegrity, msg, this, &TYPEINFO, __func__, __FILE__, __LINE__);
					m_pDecoder->skip(header.size);
					return true;
				}
			}
			else
			{
				if( !m_bSkipQuietly )
				{
					char msg[128];
					snprintf(msg, sizeof(msg), "Skipping %s chunk, continue processing %s next %s.", toString(header.type), m_bSkipEndInclusive ? "after" : "on", toString(m_skipEndId) );

					Base::throwError(ErrorLevel::Warning, ErrorCode::SystemIntegrity, msg, this, &TYPEINFO, __func__, __FILE__, __LINE__);
				}
				m_pDecoder->skip(header.size);
				return true;
			}
		}

		switch (header.type)
		{

		case GfxStream::ChunkId::OutOfData:
			return false;

		case GfxStream::ChunkId::ProtocolVersion:
		{
			uint16_t	version;
			decoder >> version;

			m_streamMajorVersion = version/256;
			m_streamMinorVersion = version & 0xFF;

			// Before 3.1 the state change Tint now uses held a Tintmap, in an encoding
			// we can't read or even reliably skip, so such streams are refused. Everything
			// up to the next ProtocolVersion is skipped, reported once rather than per chunk.

			if( version < c_minProtocolVersion )
			{
				char msg[160];
				snprintf(msg, sizeof(msg), "Stream protocol version %d.%d is not supported, %d.%d or later is needed. Skipping stream up to next ProtocolVersion.",
						 m_streamMajorVersion, m_streamMinorVersion, c_minProtocolVersion/256, c_minProtocolVersion & 0xFF );
				Base::throwError(ErrorLevel::Error, ErrorCode::InvalidParam, msg, this, &TYPEINFO, __func__, __FILE__, __LINE__);

				m_bSkip = true;
				m_bSkipEndInclusive = false;
				m_bSkipQuietly = true;
				m_skipEndId = GfxStream::ChunkId::ProtocolVersion;
			}
			break;
		}

		case GfxStream::ChunkId::CanvasList:
		{
			uint16_t nbCanvases;

			decoder >> nbCanvases;

			CanvasInfo	canvas[CanvasRef_size];

			for( int i = 0 ; i < nbCanvases ; i++ )
			{
				uint16_t 	ref;
				SizeSPX		size;
				uint16_t	scale;
				PixelFormat	format;
				ColorSpace	colorSpace;
				uint8_t		bigEndian;

				decoder >> ref;
				decoder >> size;
				decoder >> scale;
				decoder >> format;
				decoder >> colorSpace;
				decoder >> bigEndian;

				canvas[i].ref = (CanvasRef) ref;
				canvas[i].size = size;
				canvas[i].scale = scale;
				canvas[i].format = format;
				canvas[i].colorSpace = colorSpace;
				canvas[i].bigEndian = (bigEndian != 0);
			}

			if( m_canvasInfoCallback )
				m_canvasInfoCallback(canvas, canvas+nbCanvases);

			break;
		}

		case GfxStream::ChunkId::Fence:
		{
			uint16_t	fenceID;
			uint32_t	fenceValue;

			decoder >> fenceID;
			decoder >> fenceValue;

			if( m_fenceCallback )
				m_fenceCallback(fenceID, fenceValue);

			break;
		}

        case GfxStream::ChunkId::BeginRender:
            m_pBackend->beginRender();
            break;

        case GfxStream::ChunkId::EndRender:
            m_pBackend->endRender();
            break;

		case GfxStream::ChunkId::BeginSession:
		{

			// Temporary storage for variables that is stored in smaller uints than in SessionInfo

			uint16_t	canvasId;
			CanvasRef	canvasRef;
			uint8_t		dummy;
			uint16_t	nUpdateRects;

			uint16_t	nSetCanvas;
			uint16_t	nStateChanges;
			uint16_t	nLines;
			uint16_t	nFill;
			uint16_t	nBlit;
			uint16_t	nBlur;
			uint16_t	nEdgemapDraws;
			uint16_t	nTransforms;
			uint16_t	nObjects;


			decoder >> canvasId;
			decoder >> canvasRef;
			decoder >> dummy;

			decoder >> nUpdateRects;

			decoder >> nSetCanvas;
			decoder >> nStateChanges;
			decoder >> nLines;
			decoder >> nFill;
			decoder >> nBlit;
			decoder >> nBlur;
			decoder >> nEdgemapDraws;

			decoder >> m_sessionInfo.nLineCoords;
			decoder >> m_sessionInfo.nLineClipRects;
			decoder >> m_sessionInfo.nRects;
			decoder >> m_sessionInfo.nColors;
			decoder >> nTransforms;
			decoder >> nObjects;

			// Shape counts, since 3.3.

			uint16_t	nShapeDraws = 0;
			uint16_t	nShapeTints = 0;
			int32_t		nShapeSegments = 0;

			if( header.size >= 48 )
			{
				decoder >> nShapeDraws;
				decoder >> nShapeTints;
				decoder >> nShapeSegments;
			}

			// Warp count, since 3.4.

			uint16_t	nWarpDraws = 0;

			if( header.size >= 52 )
			{
				uint16_t	filler;
				decoder >> nWarpDraws;
				decoder >> filler;
			}

			if( header.size > 52 )
				decoder.skip(header.size - 52);
			else if( header.size > 48 && header.size < 52 )
				decoder.skip(header.size - 48);

			if( canvasId > 0 && ( canvasId >= m_vObjects.size() || m_vObjects[canvasId] == nullptr ))
			{
				Base::throwError(ErrorLevel::Error, ErrorCode::InvalidParam, "BeginSession with invalid canvasId, will skip this session.", this, &TYPEINFO, __func__, __FILE__, __LINE__);

				m_bSkip = true;
				m_bSkipEndInclusive = true;
				m_skipEndId = GfxStream::ChunkId::EndSession;
				break;
			}

			m_sessionInfo.nSetCanvas = nSetCanvas;
			m_sessionInfo.nStateChanges = nStateChanges;
			m_sessionInfo.nLines = nLines;
			m_sessionInfo.nFill = nFill;
			m_sessionInfo.nBlit = nBlit;
			m_sessionInfo.nBlur = nBlur;
			m_sessionInfo.nEdgemapDraws = nEdgemapDraws;
			m_sessionInfo.nTransforms = nTransforms;
			m_sessionInfo.nObjects = nObjects;
			m_sessionInfo.nShapeDraws = nShapeDraws;
			m_sessionInfo.nShapeTints = nShapeTints;
			m_sessionInfo.nShapeSegments = nShapeSegments;
			m_sessionInfo.nWarpDraws = nWarpDraws;

			m_baseCanvasRef = canvasRef;
			m_baseCanvasSurface = canvasId > 0 ? static_cast<Surface*>(m_vObjects[canvasId].rawPtr()) : nullptr;

			if (nUpdateRects == 0)
			{
				SizeSPX canvasSize = m_baseCanvasSurface ? m_baseCanvasSurface->pixelSize()*64 : m_pBackend->canvasInfo(canvasRef)->size;

				m_updateRectsDataBuffer.reset(sizeof(RectSPX));

				* ((RectSPX*)m_updateRectsDataBuffer.pBuffer) =  RectSPX(0, 0, canvasSize.w, canvasSize.h);
				m_updateRectsDataBuffer.size = sizeof(RectSPX);

				if (m_bStoreDirtyRects && canvasRef != CanvasRef::None)
					m_dirtyRects[(int)canvasRef].add(canvasSize);

				m_pBackend->beginSession(m_baseCanvasRef, m_baseCanvasSurface, 0, nullptr, &m_sessionInfo);
			}
			break;
		}

		case GfxStream::ChunkId::EndSession:
		{
			m_pBackend->endSession();

			m_baseCanvasRef = CanvasRef::None;
			m_baseCanvasSurface = nullptr;
			break;
		}

		case GfxStream::ChunkId::SetCanvas:
		{
			uint16_t	objectId;
			CanvasRef	canvasRef;
			uint8_t		dummy;

			decoder >> objectId;
			decoder >> canvasRef;
			decoder >> dummy;

			if (canvasRef != CanvasRef::None)
			{
				m_pBackend->setCanvas(canvasRef);

				if (m_bStoreDirtyRects)
				{
					RectSPX * p = (RectSPX*) m_updateRectsDataBuffer.pBuffer;
					RectSPX * pEnd = (RectSPX*) m_updateRectsDataBuffer.pBuffer + m_updateRectsDataBuffer.size / sizeof(RectSPX);

					if (m_dirtyRects[(int)canvasRef].isEmpty())
					{
						while( p < pEnd )
							m_dirtyRects[(int)canvasRef].push( * p++ );
					}
					else
					{
						while( p < pEnd )
							m_dirtyRects[(int)canvasRef].add( * p++ );
					}
				}
			}
			else
			{
				if( objectId >= m_vObjects.size() || m_vObjects[objectId] == nullptr )
				{
					Base::throwError(ErrorLevel::Error, ErrorCode::InvalidParam, "SetCanvas with invalid objectId, ignored.", this, &TYPEINFO, __func__, __FILE__, __LINE__);
					break;
				}

				m_pBackend->setCanvas( static_cast<Surface*>(m_vObjects[objectId].rawPtr()) );
			}

			break;
		}

		case GfxStream::ChunkId::Objects:
		{
			GfxStream::DataInfo dataInfo;
			decoder >> dataInfo;

			_loadIntoDataBuffer(dataInfo, m_objectsDataBuffer, header.size - dataInfo.encodedSize);

			if( m_objectsDataBuffer.size > 0 )
			{
				int nEntries = m_objectsDataBuffer.size / sizeof(uint16_t);

				m_vActionObjects.resize(nEntries);
				auto it = m_vActionObjects.begin();

				auto pSrc = (uint16_t*) m_objectsDataBuffer.pBuffer;
				auto pEnd = pSrc + nEntries;

				bool bValid = true;
				while(pSrc < pEnd)
				{
					uint16_t id = * pSrc++;

					if( id >= m_vObjects.size() || m_vObjects[id] == nullptr )
					{
						Base::throwError(ErrorLevel::Error, ErrorCode::InvalidParam, "Invalid objectId in Objects chunk, will skip session.", this, &TYPEINFO, __func__, __FILE__, __LINE__);

						m_bSkip = true;
						m_bSkipEndInclusive = false;
						m_skipEndId = GfxStream::ChunkId::EndSession;
						bValid = false;
						break;
					}

					* it++ = m_vObjects[id].rawPtr();
				}

				if( bValid )
					m_pBackend->setObjects(m_vActionObjects.data(), m_vActionObjects.data() + m_vActionObjects.size() );
				else 
					m_vActionObjects.clear();
			}

			m_pDecoder->align();
			break;
		}

		case GfxStream::ChunkId::Rects:
		{
			GfxStream::DataInfo dataInfo;
			decoder >> dataInfo;

			_loadIntoDataBuffer(dataInfo, m_rectsDataBuffer, header.size - dataInfo.encodedSize);

			if (m_rectsDataBuffer.size > 0)
				m_pBackend->setRects((RectSPX*) m_rectsDataBuffer.pBuffer, (RectSPX*) (m_rectsDataBuffer.pBuffer + m_rectsDataBuffer.size) );

			break;
		}

		case GfxStream::ChunkId::Colors:
		{
			GfxStream::DataInfo dataInfo;
			decoder >> dataInfo;

			_loadIntoDataBuffer(dataInfo, m_colorsDataBuffer, header.size - dataInfo.encodedSize);

			if (m_colorsDataBuffer.size > 0)
				m_pBackend->setColors((Color*)m_colorsDataBuffer.pBuffer, (Color*)(m_colorsDataBuffer.pBuffer + m_colorsDataBuffer.size) );

			break;
		}

		case GfxStream::ChunkId::Transforms:
		{
			GfxStream::DataInfo dataInfo;
			decoder >> dataInfo;

			_loadIntoDataBuffer(dataInfo, m_transformsDataBuffer, header.size - dataInfo.encodedSize);

			if (m_transformsDataBuffer.size > 0)
				m_pBackend->setTransforms((Transform*)m_transformsDataBuffer.pBuffer, (Transform*)(m_transformsDataBuffer.pBuffer + m_transformsDataBuffer.size) );

			break;
		}


		case GfxStream::ChunkId::Commands:
		{
			GfxStream::DataInfo dataInfo;
			decoder >> dataInfo;

			_loadIntoDataBuffer(dataInfo, m_commandsDataBuffer, header.size - dataInfo.encodedSize);

			if (m_commandsDataBuffer.size > 0)
			{
				int commandQueueVersion = m_streamMajorVersion < 3 ? 1 : 2;

				m_pBackend->processCommands( (uint16_t*) m_commandsDataBuffer.pBuffer, (uint16_t*) (m_commandsDataBuffer.pBuffer + m_commandsDataBuffer.size), commandQueueVersion );
			}

			break;
		}
		
		case GfxStream::ChunkId::UpdateRects:
		{
			GfxStream::DataInfo dataInfo;
			decoder >> dataInfo;

			_loadIntoDataBuffer(dataInfo, m_updateRectsDataBuffer, header.size - dataInfo.encodedSize);

			if( m_updateRectsDataBuffer.size > 0 )
			{
				int nRects = m_updateRectsDataBuffer.size / sizeof(RectSPX);
				if (m_bStoreDirtyRects)
				{
					RectSPX * pRects = (RectSPX*) m_updateRectsDataBuffer.pBuffer;
					RectSPX * pEnd = pRects + nRects;

					if (m_dirtyRects[(int)m_baseCanvasRef].isEmpty())
					{
						while( pRects < pEnd )
							m_dirtyRects[(int)m_baseCanvasRef].push(*pRects++);
					}
					else
					{
						while( pRects < pEnd )
							m_dirtyRects[(int)m_baseCanvasRef].add(*pRects++);
					}
				}

				m_pBackend->beginSession(m_baseCanvasRef, m_baseCanvasSurface, nRects,(RectSPX*)m_updateRectsDataBuffer.pBuffer, &m_sessionInfo);
			}


			break;
		}


		case GfxStream::ChunkId::CreateSurface:
		{
			uint16_t	objectId;
			Surface::Blueprint	bp;

			uint8_t		bigEndian;

			decoder >> objectId;
			decoder >> bp.canvas;
			decoder >> bp.dynamic;
			decoder >> bp.format;
			decoder >> bp.colorSpace;
			decoder >> bigEndian;
			decoder >> bp.identity;
			decoder >> bp.mipmap;
			decoder >> bp.sampleMethod;
			decoder >> bp.scale;
			decoder >> bp.size;
			decoder >> bp.tiling;
			decoder >> bp.paletteCapacity;
			decoder >> bp.paletteSize;

			// The fill color was added later, older streams end here.

			if( header.size >= 48 )
			{
				decoder >> bp.fillColor;

				if( header.size > 48 )
					decoder.skip(header.size - 48);
			}

			bp.bigEndian = (bigEndian != 0);
			bp.palette = nullptr;

			if (objectId >= m_vObjects.size() )
				m_vObjects.resize(objectId + 16, nullptr);
			else if( m_vObjects[objectId] != nullptr )
			{
				Base::throwError(ErrorLevel::Warning, ErrorCode::InvalidParam, "CreateSurface with objectId that already is in use. The old object will be replaced.", this, &TYPEINFO, __func__, __FILE__, __LINE__);
			}

			// A palette follows in SurfacePalette chunks. The surface is created once all of it
			// has arrived, since a surface gets its palette when created.

			if (bp.paletteSize > 0)
			{
				m_vObjects[objectId] = nullptr;

				auto it = std::find_if(m_pendingSurfaces.begin(), m_pendingSurfaces.end(), [objectId](const PendingSurface& p) { return p.objectId == objectId; });
				if (it != m_pendingSurfaces.end())
					m_pendingSurfaces.erase(it);

				m_pendingSurfaces.push_back({ objectId, bp, {} });
			}
			else
				m_vObjects[objectId] = m_pSurfaceFactory->createSurface(bp);

			break;
		}

		case GfxStream::ChunkId::SurfacePalette:
		{
			GfxStream::DataInfo dataInfo;
			decoder >> dataInfo;

			uint16_t objectId = uint16_t(dataInfo.objectId);

			auto it = std::find_if(m_pendingSurfaces.begin(), m_pendingSurfaces.end(), [objectId](const PendingSurface& p) { return p.objectId == objectId; });
			if (it == m_pendingSurfaces.end())
			{
				Base::throwError(ErrorLevel::Error, ErrorCode::InvalidParam, "SurfacePalette chunk for a surface that isn't waiting for its palette.", this, &TYPEINFO, __func__, __FILE__, __LINE__);
				m_pDecoder->skip(header.size - dataInfo.encodedSize);
				break;
			}

			_loadIntoDataBuffer(dataInfo, it->palette, header.size - dataInfo.encodedSize);

			if (it->palette.size > 0)
			{
				// All of the palette has arrived, create the surface.

				Surface::Blueprint bp = it->blueprint;

				if (it->palette.size == bp.paletteSize * int(sizeof(Color8)))
				{
					bp.palette = (const Color8*) it->palette.pBuffer;

					if (objectId >= m_vObjects.size())
						m_vObjects.resize(objectId + 16, nullptr);

					m_vObjects[objectId] = m_pSurfaceFactory->createSurface(bp);
				}
				else
					Base::throwError(ErrorLevel::Error, ErrorCode::InvalidParam, "SurfacePalette size doesn't match the palette size given in CreateSurface. Surface not created.", this, &TYPEINFO, __func__, __FILE__, __LINE__);

				m_pendingSurfaces.erase(it);
			}

			break;
		}

		case GfxStream::ChunkId::SurfaceUpdate:
		{
			uint16_t	objectId;
			RectI		rect;

			decoder >> objectId;
			decoder >> rect;

			if( objectId >= m_vObjects.size() || m_vObjects[objectId] == nullptr )
			{
				Base::throwError(ErrorLevel::Error, ErrorCode::InvalidParam, "SurfaceUpdate with invalid objectId", this, &TYPEINFO, __func__, __FILE__, __LINE__);
				break;
			}

			auto& buffer = m_surfaceDataBuffers.emplace_back(wax_static_cast<Surface_p>(m_vObjects[objectId]));

			buffer.rects.resize(1);
			buffer.rects[0] = rect;

			if (m_updateCanvasRef != CanvasRef::None)
			{
				Base::throwError(ErrorLevel::Critical, ErrorCode::IllegalCall, "Received old-style SurfaceUpdate chunk while CanvasRef-based SurfaceUpdate in progress. These can not be processed in parallel, system is now unstable!", this, &TYPEINFO, __func__, __FILE__, __LINE__);
			}

			m_updateObject = objectId;
			break;
		}

		case GfxStream::ChunkId::SurfaceUpdate2:
		{
			CanvasRef	canvasRef;
			uint8_t		dummy;
			uint16_t	surfaceId;
			uint16_t	nRects;
			PixelFormat	format;
			ColorSpace	colorSpace;
			uint8_t		bigEndian;

			decoder >> canvasRef;
			decoder >> dummy;
			decoder >> surfaceId;
			decoder >> nRects;
			decoder >> format;
			decoder >> colorSpace;
			decoder >> bigEndian;


			Surface_p pSurf;
			if( canvasRef != CanvasRef::None )
				pSurf = m_pBackend->canvasInfo(canvasRef)->pSurface;
			else if( surfaceId < m_vObjects.size() && m_vObjects[surfaceId] != nullptr )
				pSurf = wax_static_cast<Surface_p>(m_vObjects[surfaceId]);
			else
			{
				Base::throwError(ErrorLevel::Error, ErrorCode::InvalidParam, "SurfaceUpdate2 with invalid surfaceId", this, &TYPEINFO, __func__, __FILE__, __LINE__);
				m_pDecoder->skip(nRects * 16);	// Skip rects
				break;
			}
	
			auto& buffer = m_surfaceDataBuffers.emplace_back(pSurf);

			buffer.format = format;
			buffer.colorSpace = colorSpace;
			buffer.bigEndian = (bigEndian != 0);

			buffer.rects.resize(nRects);
			for( int i = 0 ; i < nRects ; i++ )
				decoder >> buffer.rects[i];

			m_updateCanvasRef = canvasRef;
			break;
		}

		case GfxStream::ChunkId::SurfacePixels:
		{
			GfxStream::DataInfo dataInfo;
			decoder >> dataInfo;

			Surface_p pSurface;

			if (dataInfo.objectId > 0)
			{
				if( dataInfo.objectId >= m_vObjects.size() || m_vObjects[dataInfo.objectId] == nullptr )
				{
					Base::throwError(ErrorLevel::Error, ErrorCode::InvalidParam, "SurfacePixel with invalid objectId", this, &TYPEINFO, __func__, __FILE__, __LINE__);
					m_pDecoder->skip(header.size - dataInfo.encodedSize);
					break;
				}

				pSurface = wax_static_cast<Surface_p>(m_vObjects[dataInfo.objectId]);
			}
			else
			{
				if( m_updateCanvasRef != CanvasRef::None )
					pSurface = m_pBackend->canvasInfo(m_updateCanvasRef)->pSurface;
				else if( m_updateObject > 0 )
					pSurface = wax_static_cast<Surface_p>(m_vObjects[m_updateObject]);
				else
				{
					Base::throwError(ErrorLevel::Error, ErrorCode::InvalidParam, "SurfacePixel chunk with no valid surface reference", this, &TYPEINFO, __func__, __FILE__, __LINE__);
					m_pDecoder->skip(header.size - dataInfo.encodedSize);
					break;
				}
			}

			auto it = m_surfaceDataBuffers.begin();
			while( it != m_surfaceDataBuffers.end() && it->pSurface != pSurface )
				it++;

			if( it == m_surfaceDataBuffers.end() )
			{
				Base::throwError(ErrorLevel::Error, ErrorCode::InvalidParam, "SurfacePixel chunk, but surface has not been prepared by preceeding SurfaceUpdate chunk", this, &TYPEINFO, __func__, __FILE__, __LINE__);
				m_pDecoder->skip(header.size - dataInfo.encodedSize);
				break;
			}

			_loadIntoDataBuffer( dataInfo, it->buffer, header.size - dataInfo.encodedSize);

			if(it->buffer.size > 0)
			{
				// Get bounds for rect and alloc pixelBuffer

				RectI bounds = it->rects[0];
				for( size_t i = 1 ; i < it->rects.size() ; i++ )
					bounds.growToContain(it->rects[i]);

				auto pixelBuffer = pSurface->allocPixelBuffer(bounds);
				int pixelBits = pSurface->pixelBits();

				// The surface might hold its pixels in another layout than the one streamed,
				// like when a backend doesn't support the format. Then we convert.

				bool bSameLayout = it->format == PixelFormat::Undefined ||
								   (it->format == pixelBuffer.format && it->colorSpace == pixelBuffer.colorSpace &&
									(it->bigEndian == pixelBuffer.bigEndian || pixelBits <= 8));

				auto srcDesc = Util::pixelFormatToDescription(bSameLayout ? pixelBuffer.format : it->format, bSameLayout ? pixelBuffer.bigEndian : it->bigEndian);

				// Go through rects and copy pixels

				uint8_t * pSource = it->buffer.pBuffer;
				for( RectI& rect : it->rects )
				{
					uint8_t * pDest = pixelBuffer.pixels + (rect.y - pixelBuffer.rect.y) * pixelBuffer.pitch + (rect.x - pixelBuffer.rect.x) * pixelBits/8;
					int srcSpan = PixelTools::bytesPerLine(srcDesc, rect.w);

					if( bSameLayout )
					{
						for( int i = 0 ; i < rect.h ; i++ )
						{
							memcpy(pDest, pSource, srcSpan );
							pSource += srcSpan;
							pDest += pixelBuffer.pitch;
						}
					}
					else
					{
						int dstPaletteSize = pSurface->paletteSize();

						PixelTools::copyPixels(rect.w, rect.h, pSource, srcDesc, it->colorSpace, 0, pixelBuffer.palette, pSurface->paletteSize(),
											   pDest, pixelBuffer.format, pixelBuffer.colorSpace, pixelBuffer.bigEndian,
											   pixelBuffer.pitch - PixelTools::bytesPerLine(*pSurface->pixelDescription(), rect.w),
											   const_cast<Color8*>(pixelBuffer.palette), dstPaletteSize, pSurface->paletteCapacity());
						pSource += srcSpan * rect.h;
					}
				}

				// Copy pixels into surface and clean up

				pSurface->pullPixels(pixelBuffer);
				pSurface->freePixelBuffer(pixelBuffer);

				m_surfaceDataBuffers.erase(it);
				m_updateObject = 0;
				m_updateCanvasRef = CanvasRef::None;
			}

			break;
		}

		case GfxStream::ChunkId::FillSurface:
		{
			uint16_t	objectId;
			RectI		region;
			Color		col;

			decoder >> objectId;
			decoder >> region;
			decoder >> col;

			if( objectId >= m_vObjects.size() || m_vObjects[objectId] == nullptr )
			{
				Base::throwError(ErrorLevel::Error, ErrorCode::InvalidParam, "FillSurface with invalid objectId", this, &TYPEINFO, __func__, __FILE__, __LINE__);
				break;
			}

			static_cast<Surface*>(m_vObjects[objectId].rawPtr())->fill(region, col);
			break;
		}
/*
		case GfxStream::ChunkId::CopySurface:
		{
			uint16_t	destSurfaceId;
			uint16_t	sourceSurfaceId;
			RectI		sourceRect;
			CoordI		dest;

			decoder >> destSurfaceId;
			decoder >> sourceSurfaceId;
			decoder >> sourceRect;
			decoder >> dest;

			Surface * pDest	  = m_vSurfaces[destSurfaceId];
			Surface * pSource = m_vSurfaces[sourceSurfaceId];

			pDest->copyFrom(pSource, sourceRect, dest);
			break;
		}
*/
		case GfxStream::ChunkId::DeleteSurface:
		{
			uint16_t	objectId;

			decoder >> objectId;

			// Might still be waiting for its palette.

			auto itPending = std::find_if(m_pendingSurfaces.begin(), m_pendingSurfaces.end(), [objectId](const PendingSurface& p) { return p.objectId == objectId; });
			if (itPending != m_pendingSurfaces.end())
			{
				m_pendingSurfaces.erase(itPending);
				break;
			}

			if( objectId >= m_vObjects.size() || m_vObjects[objectId] == nullptr || !m_vObjects[objectId]->isInstanceOf(Surface::TYPEINFO) )
			{
				Base::throwError(ErrorLevel::Warning, ErrorCode::InvalidParam, "DeleteSurface with invalid objectId", this, &TYPEINFO, __func__, __FILE__, __LINE__);
				break;
			}

			m_vObjects[objectId] = nullptr;
			break;
		}


		case GfxStream::ChunkId::CreateEdgemap:
		{
			uint16_t	objectId;
			SizeI		size;
			uint16_t	nbSegments;
			uint16_t	tiling;

			decoder >> objectId;
			decoder >> size;
			decoder >> nbSegments;
			decoder >> tiling;

			if (objectId >= m_vObjects.size() )
				m_vObjects.resize(objectId + 16, nullptr);
			else if( m_vObjects[objectId] != nullptr )
			{
				Base::throwError(ErrorLevel::Warning, ErrorCode::InvalidParam, "CreateEdgemap with objectId that already is in use. The old object will be replaced.", this, &TYPEINFO, __func__, __FILE__, __LINE__);
			}

			Edgemap::Blueprint		bp;
			
			bp.size = size;
			bp.segments = nbSegments;
			bp.tiling = (tiling != 0);
			
			m_vObjects[objectId] = m_pEdgemapFactory->createEdgemap(bp);
			break;
		}

		case GfxStream::ChunkId::SetEdgemapRenderSegments:
		{
			uint16_t	objectId;
			uint16_t	nbSegments;

			decoder >> objectId;
			decoder >> nbSegments;

			if( objectId >= m_vObjects.size() || m_vObjects[objectId] == nullptr )
			{
				Base::throwError(ErrorLevel::Error, ErrorCode::InvalidParam, "SetEdgemapRenderSegments with invalid objectId", this, &TYPEINFO, __func__, __FILE__, __LINE__);
				break;
			}

			static_cast<Edgemap*>(m_vObjects[objectId].rawPtr())->setRenderSegments(nbSegments);
			break;
		}

		case GfxStream::ChunkId::SetEdgemapColors:
		{
			uint16_t	objectId;
			int			begin;
			int			end;
			
			decoder >> objectId;
			decoder >> begin;
			decoder >> end;

			int nColors = end - begin;

			if( objectId >= m_vObjects.size() || m_vObjects[objectId] == nullptr )
			{
				Base::throwError(ErrorLevel::Error, ErrorCode::InvalidParam, "SetEdgemapColors with invalid objectId", this, &TYPEINFO, __func__, __FILE__, __LINE__);

				m_pDecoder->skip(sizeof(Color)*nColors);
				break;
			}

			int memAllocated = sizeof(Color)*nColors;
			auto * pColors = (Color*) Base::memStackAlloc(memAllocated);
			
			for( int i = 0 ; i < nColors ; i++ )
				decoder >> pColors[i];

			static_cast<Edgemap*>(m_vObjects[objectId].rawPtr())->setColors(begin, end, pColors);

			Base::memStackFree(memAllocated);
			break;
		}

		case GfxStream::ChunkId::SetEdgemapTint:
		{
			uint16_t	objectId;
			uint16_t	segment;

			decoder >> objectId;
			decoder >> segment;

			int nBytes = header.size - 4;

			if( objectId >= m_vObjects.size() || m_vObjects[objectId] == nullptr || nBytes <= 0 || nBytes > TintTools::c_maxSerializedTintBytes )
			{
				Base::throwError(ErrorLevel::Error, ErrorCode::InvalidParam, "SetEdgemapTint with invalid objectId or size", this, &TYPEINFO, __func__, __FILE__, __LINE__);

				if( nBytes > 0 )
					m_pDecoder->skip(nBytes);
				break;
			}

			uint8_t buffer[TintTools::c_maxSerializedTintBytes];
			decoder >> GfxStream::ReadBytes{ nBytes, buffer };

			int bytesRead;
			Tint_p pTint = TintTools::deserializeTint(buffer, bytesRead);

			auto pEdgemap = static_cast<Edgemap*>(m_vObjects[objectId].rawPtr());
			if( segment < pEdgemap->segments() )
				pEdgemap->setColors(segment, segment+1, &pTint);
			break;
		}
				
		case GfxStream::ChunkId::EdgemapUpdate:
		{
			uint16_t	objectId;
			uint8_t		edgeBegin;
			uint8_t		edgeEnd;
			uint16_t	sampleBegin;
			uint16_t	sampleEnd;

			decoder >> objectId;
			decoder >> edgeBegin;
			decoder >> edgeEnd;
			decoder >> sampleBegin;
			decoder >> sampleEnd;

			int nSamples = sampleEnd - sampleBegin;

			if( objectId >= m_vObjects.size() || m_vObjects[objectId] == nullptr )
			{
				Base::throwError(ErrorLevel::Error, ErrorCode::InvalidParam, "EdgemapUpdate with invalid objectId", this, &TYPEINFO, __func__, __FILE__, __LINE__);
				break;
			}

			m_edgemapDataBuffers.emplace_back(wax_static_cast<Edgemap_p>(m_vObjects[objectId]), edgeBegin, edgeEnd, sampleBegin, sampleEnd);

			m_updateObject = objectId;
			break;
		}
				
		case GfxStream::ChunkId::EdgemapSamples:
		{
			GfxStream::DataInfo dataInfo;
			decoder >> dataInfo;

			int objectId = dataInfo.objectId > 0 ? dataInfo.objectId : m_updateObject;

			if( objectId >= m_vObjects.size() || m_vObjects[objectId] == nullptr )
			{
				Base::throwError(ErrorLevel::Error, ErrorCode::InvalidParam, "EdgemapSamples with invalid objectId", this, &TYPEINFO, __func__, __FILE__, __LINE__);
				m_pDecoder->skip(header.size - dataInfo.encodedSize);
				break;
			}

			auto pEdgemap = wax_static_cast<Edgemap_p>(m_vObjects[objectId]);

			auto it = m_edgemapDataBuffers.begin();
			while( it != m_edgemapDataBuffers.end() && it->pEdgemap != pEdgemap )
				it++;

			if( it == m_edgemapDataBuffers.end() )
			{
				Base::throwError(ErrorLevel::Error, ErrorCode::InvalidParam, "EdgemapSamples chunk, but edgemap has not been prepared by preceeding EdgemapUpdate chunk", this, &TYPEINFO, __func__, __FILE__, __LINE__);
				m_pDecoder->skip(header.size - dataInfo.encodedSize);
				break;
			}

			_loadIntoDataBuffer( dataInfo, it->buffer, header.size - dataInfo.encodedSize);

			if (it->buffer.size > 0)
			{
				pEdgemap->importSamples(SampleOrigo::Top, (spx*) it->buffer.pBuffer, it->edgeBegin, it->edgeEnd, it->sampleBegin, it->sampleEnd, 1, (it->edgeEnd - it->edgeBegin));
				m_edgemapDataBuffers.erase(it);
			}

			break;
		}

		case GfxStream::ChunkId::DeleteEdgemap:
		{
			uint16_t	objectId;

			decoder >> objectId;

			if( objectId >= m_vObjects.size() || m_vObjects[objectId] == nullptr || !m_vObjects[objectId]->isInstanceOf(Edgemap::TYPEINFO) )
			{
				Base::throwError(ErrorLevel::Warning, ErrorCode::InvalidParam, "DeleteEdgemap with invalid objectId", this, &TYPEINFO, __func__, __FILE__, __LINE__);
				break;
			}

			m_vObjects[objectId] = nullptr;
			break;
		}

		case GfxStream::ChunkId::CreateWarpmap:
		{
			uint16_t	objectId;
			SizeI		size;
			int			nVertices, nTriangles;

			decoder >> objectId;
			decoder >> size;
			decoder >> nVertices;
			decoder >> nTriangles;

			if (objectId >= m_vObjects.size())
				m_vObjects.resize(objectId + 16, nullptr);
			else if (m_vObjects[objectId] != nullptr || _findWarpmapDataBuffer(objectId))
			{
				Base::throwError(ErrorLevel::Warning, ErrorCode::InvalidParam, "CreateWarpmap with objectId that already is in use. The old object will be replaced.", this, &TYPEINFO, __func__, __FILE__, __LINE__);
			}

			m_vObjects[objectId] = nullptr;

			auto it = std::remove_if(m_warpmapDataBuffers.begin(), m_warpmapDataBuffers.end(), [objectId](const WarpmapDataBuffer& b) { return b.objectId == objectId; });
			m_warpmapDataBuffers.erase(it, m_warpmapDataBuffers.end());

			if (!m_pBackend->warpmapFactory())
			{
				Base::throwError(ErrorLevel::Error, ErrorCode::FailedPrerequisite, "CreateWarpmap, but backend has no WarpmapFactory.", this, &TYPEINFO, __func__, __FILE__, __LINE__);
				break;
			}

			// Created when its content has arrived, with the periods that come with it.

			auto& pending = m_warpmapDataBuffers.emplace_back();
			pending.objectId = objectId;
			pending.bCreate = true;
			pending.blueprint.size = size;
			pending.blueprint.vertices = nVertices;
			pending.blueprint.triangles = nTriangles;
			break;
		}

		case GfxStream::ChunkId::WarpmapUpdate:
		{
			uint16_t	objectId, flags;
			int			firstVertex, nVertices, firstTriangle, nTriangles;
			int			uPeriod, vPeriod;

			decoder >> objectId;
			decoder >> flags;
			decoder >> firstVertex;
			decoder >> nVertices;
			decoder >> firstTriangle;
			decoder >> nTriangles;
			decoder >> uPeriod;
			decoder >> vPeriod;

			auto pData = _findWarpmapDataBuffer(objectId);

			if (!pData)
			{
				if (objectId >= m_vObjects.size() || m_vObjects[objectId] == nullptr || !m_vObjects[objectId]->isInstanceOf(Warpmap::TYPEINFO))
				{
					Base::throwError(ErrorLevel::Error, ErrorCode::InvalidParam, "WarpmapUpdate with invalid objectId", this, &TYPEINFO, __func__, __FILE__, __LINE__);
					break;
				}

				pData = &m_warpmapDataBuffers.emplace_back();
				pData->objectId = objectId;
			}
			else if (pData->bUpdate)
				Base::throwError(ErrorLevel::Warning, ErrorCode::InvalidParam, "WarpmapUpdate before content of previous update had arrived. It is dropped.", this, &TYPEINFO, __func__, __FILE__, __LINE__);

			pData->bUpdate = true;
			pData->flags = flags;
			pData->firstVertex = firstVertex;
			pData->nVertices = std::max(0, nVertices);
			pData->firstTriangle = firstTriangle;
			pData->nTriangles = std::max(0, nTriangles);
			pData->uPeriod = uPeriod;
			pData->vPeriod = vPeriod;
			pData->bVerticesLoaded = false;
			pData->bTrianglesLoaded = false;
			pData->vertices.size = 0;
			pData->triangles.size = 0;

			if (pData->nVertices == 0 && pData->nTriangles == 0)
				_applyWarpmapUpdate(pData);
			break;
		}

		case GfxStream::ChunkId::WarpmapVertices:
		case GfxStream::ChunkId::WarpmapTriangles:
		{
			bool bVertices = header.type == GfxStream::ChunkId::WarpmapVertices;

			GfxStream::DataInfo dataInfo;
			decoder >> dataInfo;

			uint16_t objectId = uint16_t(dataInfo.objectId);
			auto pData = _findWarpmapDataBuffer(objectId);

			if (!pData || !pData->bUpdate || (bVertices ? pData->nVertices : pData->nTriangles) == 0)
			{
				Base::throwError(ErrorLevel::Error, ErrorCode::InvalidParam, "WarpmapVertices or WarpmapTriangles without preceding WarpmapUpdate", this, &TYPEINFO, __func__, __FILE__, __LINE__);
				m_pDecoder->skip(header.size - dataInfo.encodedSize);
				break;
			}

			_loadIntoDataBuffer(dataInfo, bVertices ? pData->vertices : pData->triangles, header.size - dataInfo.encodedSize);

			if (!dataInfo.bLastChunk)
				break;

			if (bVertices)
				pData->bVerticesLoaded = true;
			else
				pData->bTrianglesLoaded = true;

			if ((pData->nVertices == 0 || pData->bVerticesLoaded) && (pData->nTriangles == 0 || pData->bTrianglesLoaded))
				_applyWarpmapUpdate(pData);
			break;
		}

		case GfxStream::ChunkId::DeleteWarpmap:
		{
			uint16_t	objectId;

			decoder >> objectId;

			auto pData = _findWarpmapDataBuffer(objectId);
			if( pData )
			{
				bool bCreate = pData->bCreate;
				m_warpmapDataBuffers.erase(m_warpmapDataBuffers.begin() + (pData - m_warpmapDataBuffers.data()));

				if( bCreate )
					break;											// Never created.
			}

			if( objectId >= m_vObjects.size() || m_vObjects[objectId] == nullptr || !m_vObjects[objectId]->isInstanceOf(Warpmap::TYPEINFO) )
			{
				Base::throwError(ErrorLevel::Warning, ErrorCode::InvalidParam, "DeleteWarpmap with invalid objectId", this, &TYPEINFO, __func__, __FILE__, __LINE__);
				break;
			}

			m_vObjects[objectId] = nullptr;
			break;
		}

		case GfxStream::ChunkId::CreateRastermap:
		{
			uint16_t	objectId, nColors, nEdges;
			SizeI		size;
			uint8_t		layout, bTiling;

			decoder >> objectId;
			decoder >> size;
			decoder >> nColors;
			decoder >> nEdges;
			decoder >> layout;
			decoder >> bTiling;

			if (objectId >= m_vObjects.size())
				m_vObjects.resize(objectId + 16, nullptr);
			else if (m_vObjects[objectId] != nullptr)
			{
				Base::throwError(ErrorLevel::Warning, ErrorCode::InvalidParam, "CreateRastermap with objectId that already is in use. The old object will be replaced.", this, &TYPEINFO, __func__, __FILE__, __LINE__);
			}

			m_vObjects[objectId] = nullptr;

			auto it = std::remove_if(m_rastermapDataBuffers.begin(), m_rastermapDataBuffers.end(), [objectId](const RastermapDataBuffer& b) { return b.objectId == objectId; });
			m_rastermapDataBuffers.erase(it, m_rastermapDataBuffers.end());

			RastermapFactory_p pFactory = m_pBackend->rastermapFactory();

			if (!pFactory)
			{
				Base::throwError(ErrorLevel::Error, ErrorCode::FailedPrerequisite, "CreateRastermap, but backend has no RastermapFactory.", this, &TYPEINFO, __func__, __FILE__, __LINE__);
				break;
			}

			if (layout > uint8_t(Rastermap::Layout::Simple))
			{
				Base::throwError(ErrorLevel::Error, ErrorCode::InvalidParam, "CreateRastermap with a layout that is not known.", this, &TYPEINFO, __func__, __FILE__, __LINE__);
				break;
			}

			Rastermap::Blueprint bp;

			bp.colors = nColors;
			bp.edges = nEdges;
			bp.layout = Rastermap::Layout(layout);
			bp.size = size;
			bp.tiling = (bTiling != 0);

			m_vObjects[objectId] = pFactory->createRastermap(bp);			// Null, with an error, if the blueprint doesn't hold.
			break;
		}

		case GfxStream::ChunkId::SetRastermapColors:
		{
			uint16_t	objectId, begin, end, filler;

			decoder >> objectId;
			decoder >> begin;
			decoder >> end;
			decoder >> filler;

			const int nBytes = header.size - 8;
			const int nColors = int(end) - int(begin);

			Rastermap * pRastermap = _rastermapOf(objectId);

			if (!pRastermap || nColors < 0 || nBytes != nColors * int(sizeof(Color)))
			{
				Base::throwError(ErrorLevel::Error, ErrorCode::InvalidParam, "SetRastermapColors with invalid objectId or size", this, &TYPEINFO, __func__, __FILE__, __LINE__);

				if (nBytes > 0)
					m_pDecoder->skip(nBytes);
				break;
			}

			int memAllocated = sizeof(Color) * nColors;
			auto * pColors = (Color*) Base::memStackAlloc(memAllocated);

			for (int i = 0; i < nColors; i++)
				decoder >> pColors[i];

			pRastermap->setColors(begin, end, pColors);						// Checks the range.

			Base::memStackFree(memAllocated);
			break;
		}

		case GfxStream::ChunkId::SetRastermapTint:
		{
			uint16_t	objectId, color;

			decoder >> objectId;
			decoder >> color;

			int nBytes = header.size - 4;

			Rastermap * pRastermap = _rastermapOf(objectId);

			if (!pRastermap || nBytes <= 0 || nBytes > TintTools::c_maxSerializedTintBytes)
			{
				Base::throwError(ErrorLevel::Error, ErrorCode::InvalidParam, "SetRastermapTint with invalid objectId or size", this, &TYPEINFO, __func__, __FILE__, __LINE__);

				if (nBytes > 0)
					m_pDecoder->skip(nBytes);
				break;
			}

			uint8_t buffer[TintTools::c_maxSerializedTintBytes];
			decoder >> GfxStream::ReadBytes{ nBytes, buffer };

			int bytesRead;
			Tint_p pTint = TintTools::deserializeTint(buffer, bytesRead);

			if (pTint && color < pRastermap->nbColors())
				pRastermap->setTint(color, pTint);
			break;
		}

		case GfxStream::ChunkId::RastermapUpdate:
		{
			uint16_t	objectId, kind;
			int			numbers[4];

			decoder >> objectId;
			decoder >> kind;
			decoder >> numbers[0];
			decoder >> numbers[1];
			decoder >> numbers[2];
			decoder >> numbers[3];

			Rastermap * pRastermap = _rastermapOf(objectId);

			// How much is to come, which is all there is to check until it has.

			int64_t expected = -1;

			if (pRastermap && numbers[0] >= 0 && numbers[1] >= 0 && numbers[2] >= 0 && numbers[3] >= 0)
			{
				if (kind == GfxStream::RastermapUpdateKind::Content)
					expected = (int64_t(numbers[0]) + int64_t(numbers[1]) * 2 + int64_t(numbers[2])) * 4 + ((int64_t(numbers[3]) + 3) & ~int64_t(3));
				else if (kind == GfxStream::RastermapUpdateKind::Samples && numbers[0] < numbers[1] && numbers[1] <= pRastermap->nbSamples())
					expected = int64_t(numbers[1] - numbers[0]) * pRastermap->rowEdges() * 4;
			}

			auto it = std::remove_if(m_rastermapDataBuffers.begin(), m_rastermapDataBuffers.end(), [objectId](const RastermapDataBuffer& b) { return b.objectId == objectId; });

			if (it != m_rastermapDataBuffers.end())
			{
				Base::throwError(ErrorLevel::Warning, ErrorCode::InvalidParam, "RastermapUpdate before the data of the previous update had arrived. It is dropped.", this, &TYPEINFO, __func__, __FILE__, __LINE__);
				m_rastermapDataBuffers.erase(it, m_rastermapDataBuffers.end());
			}

			if (expected <= 0 || expected > int64_t(1) << 30)
			{
				Base::throwError(ErrorLevel::Error, ErrorCode::InvalidParam, "RastermapUpdate with invalid objectId, kind or numbers", this, &TYPEINFO, __func__, __FILE__, __LINE__);
				break;
			}

			auto& pending = m_rastermapDataBuffers.emplace_back();

			pending.objectId = objectId;
			pending.kind = kind;
			pending.expectedBytes = int(expected);

			for (int i = 0; i < 4; i++)
				pending.numbers[i] = numbers[i];

			break;
		}

		case GfxStream::ChunkId::RastermapData:
		{
			GfxStream::DataInfo dataInfo;
			decoder >> dataInfo;

			auto pData = _findRastermapDataBuffer(uint16_t(dataInfo.objectId));

			// The buffer is as large as the stream says, which is to be what the update said,
			// or somewhat more if the data is compressed.

			if (!pData || dataInfo.bufferSize < pData->expectedBytes || int64_t(dataInfo.bufferSize) > int64_t(pData->expectedBytes) * 2 + 4096)
			{
				Base::throwError(ErrorLevel::Error, ErrorCode::InvalidParam, "RastermapData without a RastermapUpdate before it, or of another size than that said", this, &TYPEINFO, __func__, __FILE__, __LINE__);
				m_pDecoder->skip(header.size - dataInfo.encodedSize);

				if (pData)
					m_rastermapDataBuffers.erase(m_rastermapDataBuffers.begin() + (pData - m_rastermapDataBuffers.data()));
				break;
			}

			_loadIntoDataBuffer(dataInfo, pData->data, header.size - dataInfo.encodedSize);

			if (dataInfo.bLastChunk)
				_applyRastermapUpdate(pData);
			break;
		}

		case GfxStream::ChunkId::SetRastermapEdgeColors:
		{
			uint16_t	objectId, nEdges;

			decoder >> objectId;
			decoder >> nEdges;

			const int nBytes = header.size - 4;

			Rastermap * pRastermap = _rastermapOf(objectId);

			if (!pRastermap || nEdges > nBytes || nEdges > Rastermap::maxBandEdges())
			{
				Base::throwError(ErrorLevel::Error, ErrorCode::InvalidParam, "SetRastermapEdgeColors with invalid objectId or size", this, &TYPEINFO, __func__, __FILE__, __LINE__);

				if (nBytes > 0)
					m_pDecoder->skip(nBytes);
				break;
			}

			uint8_t colors[256];
			decoder >> GfxStream::ReadBytes{ nEdges, colors };

			if (nBytes > nEdges)
				m_pDecoder->skip(nBytes - nEdges);

			for (int edge = 0; edge < nEdges && edge < pRastermap->rowEdges(); edge++)
				pRastermap->setEdgeColor(edge, colors[edge]);
			break;
		}

		case GfxStream::ChunkId::SetRastermapRenderEdges:
		{
			uint16_t	objectId, nEdges;

			decoder >> objectId;
			decoder >> nEdges;

			Rastermap * pRastermap = _rastermapOf(objectId);

			if (!pRastermap)
			{
				Base::throwError(ErrorLevel::Error, ErrorCode::InvalidParam, "SetRastermapRenderEdges with invalid objectId", this, &TYPEINFO, __func__, __FILE__, __LINE__);
				break;
			}

			pRastermap->setRenderEdges(nEdges);
			break;
		}

		case GfxStream::ChunkId::DeleteRastermap:
		{
			uint16_t	objectId;

			decoder >> objectId;

			auto it = std::remove_if(m_rastermapDataBuffers.begin(), m_rastermapDataBuffers.end(), [objectId](const RastermapDataBuffer& b) { return b.objectId == objectId; });
			m_rastermapDataBuffers.erase(it, m_rastermapDataBuffers.end());

			if (!_rastermapOf(objectId))
			{
				Base::throwError(ErrorLevel::Warning, ErrorCode::InvalidParam, "DeleteRastermap with invalid objectId", this, &TYPEINFO, __func__, __FILE__, __LINE__);
				break;
			}

			m_vObjects[objectId] = nullptr;
			break;
		}

		default:
			// We don't know how to handle this, so let's just skip it

			m_pDecoder->skip(header.size);
			break;
		}

		return true;
	}

	//____ _rastermapOf() _______________________________________________________
	// The rastermap an objectId of the stream is, null if it is none.

	Rastermap * StreamPlayer::_rastermapOf( uint16_t objectId )
	{
		if (objectId >= m_vObjects.size() || m_vObjects[objectId] == nullptr || !m_vObjects[objectId]->isInstanceOf(Rastermap::TYPEINFO))
			return nullptr;

		return static_cast<Rastermap*>(m_vObjects[objectId].rawPtr());
	}

	//____ _findRastermapDataBuffer() ___________________________________________

	StreamPlayer::RastermapDataBuffer * StreamPlayer::_findRastermapDataBuffer( uint16_t objectId )
	{
		for( auto& data : m_rastermapDataBuffers )
			if( data.objectId == objectId )
				return &data;

		return nullptr;
	}

	//____ _applyRastermapUpdate() ______________________________________________
	/*
		Applies a RastermapUpdate whose data has all arrived, and drops the buffer. Content is
		checked by the rastermap as it takes it, see Rastermap::importContent(): nothing in it
		is relied on here but that it is as many bytes as the update said.
	*/

	void StreamPlayer::_applyRastermapUpdate( RastermapDataBuffer * pData )
	{
		Rastermap * pRastermap = _rastermapOf(pData->objectId);

		if (!pRastermap || pData->data.size != pData->expectedBytes)
		{
			Base::throwError(ErrorLevel::Error, ErrorCode::InvalidParam, "RastermapData is not as much as its RastermapUpdate said. The update is dropped.", this, &TYPEINFO, __func__, __FILE__, __LINE__);
		}
		else if (pData->kind == GfxStream::RastermapUpdateKind::Content)
		{
			const uint8_t * p = pData->data.pBuffer;

			Rastermap::Content content;

			content.nRows = pData->numbers[0];
			content.nBands = pData->numbers[1];
			content.nPositions = pData->numbers[2];
			content.nEdgeColors = pData->numbers[3];

			content.pRows = (const uint32_t*) p;
			p += size_t(content.nRows) * 4;

			content.pBands = (const uint32_t*) p;
			p += size_t(content.nBands) * 8;

			content.pPositions = (const spx*) p;
			p += size_t(content.nPositions) * 4;

			content.pEdgeColors = p;

			pRastermap->importContent(content);
		}
		else
		{
			const int nEdges = pRastermap->rowEdges();

			pRastermap->importSamples((const spx*) pData->data.pBuffer, 0, nEdges, pData->numbers[0], pData->numbers[1], 1, nEdges);
		}

		m_rastermapDataBuffers.erase(m_rastermapDataBuffers.begin() + (pData - m_rastermapDataBuffers.data()));
	}

	//____ _findWarpmapDataBuffer() _____________________________________________

	StreamPlayer::WarpmapDataBuffer * StreamPlayer::_findWarpmapDataBuffer( uint16_t objectId )
	{
		for( auto& data : m_warpmapDataBuffers )
			if( data.objectId == objectId )
				return &data;

		return nullptr;
	}

	//____ _applyWarpmapUpdate() ______________________________________________
	/*
		Applies a WarpmapUpdate whose content has all arrived, creating the Warpmap if it is new,
		and drops the buffer. Vertices are sequences of all x, y, u and v, w with
		WarpmapFlags::Weights and coverage with WarpmapFlags::Coverage, triangles of all a, b and c.
		See StreamWarpmap.
	*/

	void StreamPlayer::_applyWarpmapUpdate( WarpmapDataBuffer * pData )
	{
		uint16_t objectId = pData->objectId;

		const bool bWeights = (pData->flags & GfxStream::WarpmapFlags::Weights) != 0;
		const int nV = pData->nVertices, nT = pData->nTriangles;
		const bool bCoverage = (pData->flags & GfxStream::WarpmapFlags::Coverage) != 0;
		const int sequences = 4 + (bWeights ? 1 : 0) + (bCoverage ? 1 : 0);
		const int coverageSequence = bWeights ? 5 : 4;

		bool bOk = pData->vertices.size == nV * sequences * int(sizeof(int32_t)) &&
				   pData->triangles.size == nT * 3 * int(sizeof(int32_t));

		std::vector<Warpmap::Vertex> vertices(bOk ? nV : 0);
		std::vector<Warpmap::Triangle> triangles(bOk ? nT : 0);

		if (bOk)
		{
			auto pValues = (const int32_t*) pData->vertices.pBuffer;
			for (int i = 0; i < nV; i++)
				vertices[i] = { pValues[i], pValues[nV + i], pValues[nV * 2 + i], pValues[nV * 3 + i], bWeights ? pValues[nV * 4 + i] : Warpmap::weightOne,
								bCoverage ? pValues[nV * coverageSequence + i] : Warpmap::coverageOne };

			pValues = (const int32_t*) pData->triangles.pBuffer;
			for (int i = 0; i < nT * 3; i++)
			{
				if (uint32_t(pValues[i]) >= uint32_t(Warpmap::maxVertices))
					bOk = false;
			}

			for (int i = 0; i < nT; i++)
				triangles[i] = { pValues[i], pValues[nT + i], pValues[nT * 2 + i] };
		}

		if (!bOk)
			Base::throwError(ErrorLevel::Error, ErrorCode::InvalidParam, "WarpmapVertices or WarpmapTriangles don't match WarpmapUpdate", this, &TYPEINFO, __func__, __FILE__, __LINE__);

		if (bOk && pData->bCreate)
		{
			auto pFactory = m_pBackend->warpmapFactory();
			auto& bp = pData->blueprint;
			bp.uPeriod = pData->uPeriod;
			bp.vPeriod = pData->vPeriod;

			bool bAllVertices = pData->firstVertex == 0 && pData->nVertices == bp.vertices;
			bool bAllTriangles = pData->firstTriangle == 0 && pData->nTriangles == bp.triangles;

			Warpmap_p pWarpmap;
			if (bAllVertices && bAllTriangles)
				pWarpmap = pFactory->createWarpmap(bp, vertices.data(), triangles.data());
			else
			{
				pWarpmap = pFactory->createWarpmap(bp);
				if (pWarpmap && ((pData->nVertices > 0 && !pWarpmap->importVertices(pData->firstVertex, pData->nVertices, vertices.data())) ||
								 (pData->nTriangles > 0 && !pWarpmap->importTriangles(pData->firstTriangle, pData->nTriangles, triangles.data()))))
					Base::throwError(ErrorLevel::Error, ErrorCode::InvalidParam, "WarpmapUpdate with vertices or triangles outside the Warpmap", this, &TYPEINFO, __func__, __FILE__, __LINE__);
			}

			if (!pWarpmap)
				Base::throwError(ErrorLevel::Error, ErrorCode::InvalidParam, "CreateWarpmap with invalid parameters", this, &TYPEINFO, __func__, __FILE__, __LINE__);

			m_vObjects[objectId] = pWarpmap;
		}
		else if (bOk && objectId < m_vObjects.size() && m_vObjects[objectId] != nullptr)
		{
			auto pWarpmap = static_cast<Warpmap*>(m_vObjects[objectId].rawPtr());

			bool bAllVertices = pData->firstVertex == 0 && pData->nVertices == pWarpmap->vertexCount();
			bool bAllTriangles = pData->firstTriangle == 0 && pData->nTriangles == pWarpmap->triangleCount();

			bool bApplied;
			if ((bAllVertices || pData->nVertices == 0) && (bAllTriangles || pData->nTriangles == 0))
				bApplied = pWarpmap->importMesh(pData->nVertices > 0 ? vertices.data() : nullptr, pData->nTriangles > 0 ? triangles.data() : nullptr, pData->uPeriod, pData->vPeriod);
			else
			{
				bApplied = (pData->nVertices == 0 || pWarpmap->importVertices(pData->firstVertex, pData->nVertices, vertices.data())) &&
						   (pData->nTriangles == 0 || pWarpmap->importTriangles(pData->firstTriangle, pData->nTriangles, triangles.data()));

				if (bApplied && (pData->uPeriod != pWarpmap->uPeriod() || pData->vPeriod != pWarpmap->vPeriod()))
					bApplied = pWarpmap->setPeriods(pData->uPeriod, pData->vPeriod);
			}

			if (!bApplied)
				Base::throwError(ErrorLevel::Error, ErrorCode::InvalidParam, "WarpmapUpdate with vertices, triangles or periods outside the Warpmap", this, &TYPEINFO, __func__, __FILE__, __LINE__);
		}

		m_warpmapDataBuffers.erase(m_warpmapDataBuffers.begin() + (pData - m_warpmapDataBuffers.data()));
	}

	//____ _loadIntoDataBuffer() ________________________________________________

	bool StreamPlayer::_loadIntoDataBuffer( GfxStream::DataInfo& dataInfo, DataBuffer& buffer, int dataSize )
	{
		auto& decoder = * m_pDecoder;

		if( dataInfo.bFirstChunk )
		{
			if( buffer.capacity < dataInfo.bufferSize )
			{
				delete [] buffer.pBuffer;
				buffer.pBuffer = new uint8_t[dataInfo.bufferSize];
				buffer.capacity = dataInfo.bufferSize;
			}
			buffer.size = 0;
		}

		buffer.size = GfxStream::loadDecompressData(dataInfo, buffer.pBuffer, decoder.readPtr(), dataSize);

		decoder.skip(dataSize);
		return true;
	}

} //namespace wax
