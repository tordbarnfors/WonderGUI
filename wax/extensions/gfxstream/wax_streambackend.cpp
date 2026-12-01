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
#include <cstring>
#include <algorithm>

#include <wax_streambackend.h>
#include <wax_remotesurface.h>
#include <wax_mirrorsurface.h>
#include <wax_streamedgemap.h>
#include <wax_remotesurfacefactory.h>
#include <wax_streamedgemapfactory.h>
#include <wax_streamwarpmap.h>
#include <wax_streamwarpmapfactory.h>
#include <wax_streamrastermap.h>
#include <wax_streamrastermapfactory.h>
#include <wax_base.h>

#include <assert.h>

namespace wax
{

	const TypeInfo StreamBackend::TYPEINFO = { "StreamBackend", &Object::TYPEINFO };


	//____ create() ___________________________________________________________

	StreamBackend_p StreamBackend::create(StreamEncoder * pEncoder, int maxEdges )
	{
		return new StreamBackend(pEncoder, maxEdges);
	}

	StreamBackend_p StreamBackend::create(const Blueprint& blueprint)
	{
		return new StreamBackend(blueprint);
	}


	//____ constructor _____________________________________________________________

	StreamBackend::StreamBackend(StreamEncoder * pEncoder, int maxEdges)
	{
		m_pEncoder = pEncoder;
		m_maxEdges = maxEdges;

		(*m_pEncoder) << GfxStream::Header{ GfxStream::ChunkId::ProtocolVersion, 0, 2 };
		(*m_pEncoder) << (uint16_t) 0x0306;		// 3.6: Rastermaps. 3.5: Commands refer to objects by index in the object table.
	}

	StreamBackend::StreamBackend(const Blueprint& bp)
	{
		m_pEncoder = bp.encoder;
		m_maxEdges = bp.maxEdges;

		m_pCommandCompressor 	= bp.commandCompressor;
		m_pObjectCompressor		= bp.objectCompressor;
		m_pRectCompressor		= bp.rectCompressor;		// Both for render rects and update rects.
		m_pTransformCompressor	= bp.transformCompressor;
		m_pColorCompressor		= bp.colorCompressor;

		(*m_pEncoder) << GfxStream::Header{ GfxStream::ChunkId::ProtocolVersion, 0, 2 };
		(*m_pEncoder) << (uint16_t) 0x0306;		// 3.6: Rastermaps. 3.5: Commands refer to objects by index in the object table.
	}


	//____ Destructor _________________________________________________________

	StreamBackend::~StreamBackend()
	{
	}

	//____ typeInfo() _________________________________________________________

	const TypeInfo& StreamBackend::typeInfo(void) const
	{
		return TYPEINFO;
	}

	//____ beginRender() _________________________________________________________

	void StreamBackend::beginRender()
	{
		(*m_pEncoder) << GfxStream::Header{ GfxStream::ChunkId::BeginRender, 0, 0 };
	}

	//____ endRender() ___________________________________________________________

	void StreamBackend::endRender()
	{
		(*m_pEncoder) << GfxStream::Header{ GfxStream::ChunkId::EndRender, 0, 0 };

		m_pEncoder->flush();
	}

	//____ beginSession() ________________________________________________________

	void StreamBackend::beginSession( CanvasRef canvasRef, Surface * pCanvas, int nUpdateRects, const RectSPX * pUpdateRects, const SessionInfo * pInfo )
	{
		(*m_pEncoder) << GfxStream::Header{ GfxStream::ChunkId::BeginSession, 0, 52 };

		(*m_pEncoder) << (pCanvas ? static_cast<RemoteSurface*>(pCanvas)->inStreamId() : (uint16_t) 0);
		(*m_pEncoder) << canvasRef;
		(*m_pEncoder) << (uint8_t) 0;				// Filler to align.

		(*m_pEncoder) << (uint16_t) nUpdateRects;

		(*m_pEncoder) << (uint16_t) pInfo->nSetCanvas;
		(*m_pEncoder) << (uint16_t) pInfo->nStateChanges;
		(*m_pEncoder) << (uint16_t) pInfo->nLines;
		(*m_pEncoder) << (uint16_t) pInfo->nFill;
		(*m_pEncoder) << (uint16_t) pInfo->nBlit;
		(*m_pEncoder) << (uint16_t) pInfo->nBlur;
		(*m_pEncoder) << (uint16_t) pInfo->nEdgemapDraws;
		(*m_pEncoder) << (int32_t) pInfo->nLineCoords;

		(*m_pEncoder) << (int32_t) pInfo->nLineClipRects;
		(*m_pEncoder) << (int32_t) pInfo->nRects;
		(*m_pEncoder) << (int32_t) pInfo->nColors;
		(*m_pEncoder) << (uint16_t) pInfo->nTransforms;
		(*m_pEncoder) << (uint16_t) pInfo->nObjects;

		(*m_pEncoder) << (uint16_t) std::min(pInfo->nShapeDraws, 0xFFFF);			// Since 3.3
		(*m_pEncoder) << (uint16_t) std::min(pInfo->nShapeTints, 0xFFFF);
		(*m_pEncoder) << (int32_t) pInfo->nShapeSegments;

		(*m_pEncoder) << (uint16_t) std::min(pInfo->nWarpDraws, 0xFFFF);			// Since 3.4
		(*m_pEncoder) << (uint16_t) 0;												// Filler to align.

		if( nUpdateRects > 0 )
			_compressSplitAndEncode( m_pEncoder, GfxStream::ChunkId::UpdateRects, 0, m_pRectCompressor, (const spx*) pUpdateRects, (const spx*) (pUpdateRects + nUpdateRects) );
	}

	//____ endSession() __________________________________________________________

	void StreamBackend::endSession()
	{
		(*m_pEncoder) << GfxStream::Header{ GfxStream::ChunkId::EndSession, 0, 0 };
	}

	//____ setCanvas() ___________________________________________________________

	void StreamBackend::setCanvas( Surface * pSurface )
	{
		uint16_t size = 2 + 2;

		(*m_pEncoder) << GfxStream::Header{ GfxStream::ChunkId::SetCanvas, 0, size };
		(*m_pEncoder) << (pSurface ? static_cast<RemoteSurface*>(pSurface)->inStreamId() : (uint16_t) 0);
		(*m_pEncoder) << CanvasRef::None;
		(*m_pEncoder) << (uint8_t) 0;				// Filler to align.
	}

	void StreamBackend::setCanvas( CanvasRef ref )
	{
		uint16_t size = 2 + 1 + 1;

		(*m_pEncoder) << GfxStream::Header{ GfxStream::ChunkId::SetCanvas, {}, size };
		(*m_pEncoder) << (uint16_t) 0;				// Surface ID
		(*m_pEncoder) << ref;
		(*m_pEncoder) << (uint8_t) 0;				// Filler to align.
	}

	//____ setObjects() __________________________________________________________

	void StreamBackend::setObjects(Object* const * pBeg, Object* const * pEnd)
	{
		m_objects.resize(pEnd-pBeg);

		auto it = m_objects.begin();

		for( auto p = pBeg ; p < pEnd ; p++ )
		{
			Object * pObj = * p;

			if( pObj == nullptr )
				* it++ = 0;
			else if( pObj->typeInfo() == RemoteSurface::TYPEINFO )
				* it++ = static_cast<RemoteSurface*>(pObj)->inStreamId();
			else if (pObj->typeInfo() == MirrorSurface::TYPEINFO)
				*it++ = static_cast<MirrorSurface*>(pObj)->inStreamId();
			else if( pObj->typeInfo() == StreamEdgemap::TYPEINFO )
				* it++ = static_cast<StreamEdgemap*>(pObj)->inStreamId();
			else if( pObj->typeInfo() == StreamWarpmap::TYPEINFO )
				* it++ = static_cast<StreamWarpmap*>(pObj)->inStreamId();
			else if( pObj->typeInfo() == StreamRastermap::TYPEINFO )
				* it++ = static_cast<StreamRastermap*>(pObj)->inStreamId();
			else
			{
				Base::throwError(ErrorLevel::Error, ErrorCode::InvalidParam, "Unknown object type in object list.", this, &StreamBackend::TYPEINFO, __func__, __FILE__, __LINE__);				
				return;
			}
		}

		_compressSplitAndEncode( m_pEncoder, GfxStream::ChunkId::Objects, 0, m_pObjectCompressor, m_objects.data(), m_objects.data() + m_objects.size() );
	}

	//____ setRects() ___________________________________________________________

	void StreamBackend::setRects(const RectSPX* pBeg, const RectSPX* pEnd)
	{
		_compressSplitAndEncode( m_pEncoder, GfxStream::ChunkId::Rects, 0, m_pRectCompressor, pBeg, pEnd );
	}

	//____ setColors() ___________________________________________________________

	void StreamBackend::setColors(const Color* pBeg, const Color* pEnd)
	{
		_compressSplitAndEncode( m_pEncoder, GfxStream::ChunkId::Colors, 0, m_pColorCompressor, pBeg, pEnd );
	}

	//____ setTransforms() _______________________________________________________

	void StreamBackend::setTransforms(const Transform * pBeg, const Transform * pEnd)
	{
		_compressSplitAndEncode( m_pEncoder, GfxStream::ChunkId::Transforms, 0, m_pTransformCompressor, pBeg, pEnd );
	}

	//____ processCommands() _____________________________________________________

	void StreamBackend::processCommands( const uint16_t* pBeg, const uint16_t * pEnd, int version)
	{
		_compressSplitAndEncode( m_pEncoder, GfxStream::ChunkId::Commands, 0, m_pCommandCompressor, pBeg, pEnd );
	}

	//____ defineCanvas() ________________________________________________________

	bool StreamBackend::defineCanvas( CanvasRef ref, RemoteSurface * pSurface )
	{
		auto it = std::find_if(m_definedCanvases.begin(), m_definedCanvases.end(), [ref](CanvasInfo& entry) { return (ref == entry.ref); });

		if (it == m_definedCanvases.end())
		{
			if (pSurface)
				m_definedCanvases.push_back(CanvasInfo(ref, pSurface, pSurface->pixelSize() * 64, pSurface->pixelFormat(), pSurface->scale(),
													   pSurface->colorSpace(), pSurface->isBigEndian()));
		}
		else
		{
			if (pSurface)
			{
				it->pSurface = pSurface;
				it->size = pSurface->pixelSize() * 64;
				it->scale = pSurface->scale();
				it->format = pSurface->pixelFormat();
				it->colorSpace = pSurface->colorSpace();
				it->bigEndian = pSurface->isBigEndian();
			}
			else
			{
				m_definedCanvases.erase(it);
			}
		}

		return true;
	}

	bool StreamBackend::defineCanvas( CanvasRef ref, const SizeI& pixelSize, PixelFormat pixelFormat, int scale, ColorSpace colorSpace, bool bBigEndian )
	{
		auto it = std::find_if( m_definedCanvases.begin(), m_definedCanvases.end(), [ref] (CanvasInfo& entry) { return (ref == entry.ref); } );

		if( it == m_definedCanvases.end() )
		{
			if( !pixelSize.isEmpty() )
				m_definedCanvases.push_back( CanvasInfo( ref, nullptr, pixelSize * 64, pixelFormat, scale,
														 colorSpace == ColorSpace::Undefined ? ColorSpace::sRGB : colorSpace, bBigEndian ) );
		}
		else
		{
			if( !pixelSize.isEmpty() )
			{
				it->pSurface = nullptr;
				it->size = pixelSize * 64;
				it->scale = scale;
				it->format = pixelFormat;
				it->colorSpace = colorSpace == ColorSpace::Undefined ? ColorSpace::sRGB : colorSpace;
				it->bigEndian = bBigEndian;
			}
			else
			{
				m_definedCanvases.erase(it);
			}
		}

		return true;
	}

	//____ canvasInfo() __________________________________________________________

	const CanvasInfo * StreamBackend::canvasInfo(CanvasRef ref) const
	{
		auto it = std::find_if(m_definedCanvases.begin(), m_definedCanvases.end(), [ref](const CanvasInfo& entry) { return (ref == entry.ref); });

		if (it != m_definedCanvases.end())
			return &(*it);

		return nullptr;
	}

	//____ encodeCanvasList() ______________________________________________________

	void StreamBackend::encodeCanvasList()
	{
		(*m_pEncoder) << GfxStream::Header{ GfxStream::ChunkId::CanvasList, 0, (uint16_t)(m_definedCanvases.size()*16)+2 };

		(*m_pEncoder) << (uint16_t) m_definedCanvases.size();

		for( auto& canvas : m_definedCanvases )
		{
			(*m_pEncoder) << (uint16_t) canvas.ref;
			(*m_pEncoder) << canvas.size;
			(*m_pEncoder) << (uint16_t) canvas.scale;
			(*m_pEncoder) << canvas.format;
			(*m_pEncoder) << canvas.colorSpace;
			(*m_pEncoder) << (uint8_t) canvas.bigEndian;
		}
	}

	//____ encodeTick() _____________________________________________________

	void StreamBackend::encodeTick(int32_t microsecPassed)
	{
		(*m_pEncoder) << GfxStream::Header{ GfxStream::ChunkId::Tick, 0, 4 };
		(*m_pEncoder) << microsecPassed;
	}

	//____ surfaceFactory() ______________________________________________________

	SurfaceFactory_p StreamBackend::surfaceFactory()
	{
		if( !m_pSurfaceFactory )
			m_pSurfaceFactory = RemoteSurfaceFactory::create(m_pEncoder);

		return m_pSurfaceFactory;
	}

	//____ edgemapFactory() ______________________________________________________

	EdgemapFactory_p StreamBackend::edgemapFactory()
	{
		if( !m_pEdgemapFactory )
			m_pEdgemapFactory = StreamEdgemapFactory::create(m_pEncoder);

		return m_pEdgemapFactory;
	}

	//____ rastermapFactory() ____________________________________________________

	RastermapFactory_p StreamBackend::rastermapFactory()
	{
		if( !m_pRastermapFactory )
			m_pRastermapFactory = StreamRastermapFactory::create(m_pEncoder);

		return m_pRastermapFactory;
	}

	//____ warpmapFactory() ______________________________________________________

	WarpmapFactory_p StreamBackend::warpmapFactory()
	{
		if( !m_pWarpmapFactory )
			m_pWarpmapFactory = StreamWarpmapFactory::create(m_pEncoder);

		return m_pWarpmapFactory;
	}

	//____ maxEdges() ____________________________________________________________

	int StreamBackend::maxEdges() const
	{
		return m_maxEdges;
	}

	//____ canBeBlitSource() ___________________________________________

	bool StreamBackend::canBeBlitSource(const TypeInfo& type) const
	{
		return (type == RemoteSurface::TYPEINFO || type == MirrorSurface::TYPEINFO );
	}

	//____ canBeCanvas() ______________________________________________

	bool StreamBackend::canBeCanvas(const TypeInfo& type) const
	{
		return (type == RemoteSurface::TYPEINFO);
	}

	//____ waitForCompletion() ___________________________________________________

	void StreamBackend::waitForCompletion()
	{
		return;
	}

	//____ _compressSplitAndEncode() _____________________________________________________

	void StreamBackend::_compressSplitAndEncode( StreamEncoder * pEncoder, GfxStream::ChunkId chunkType, uint16_t objectID, Compressor * pCompressor, const void * _pBeg, const void * _pEnd )
	{
		char * pBeg = (char *) _pBeg;
		char * pEnd = (char *) _pEnd;

		int memStackAllocated = 0;
		int	workBufferSize = int(pEnd - pBeg);
		int dataStart = 0;


		uint32_t compression = Util::makeEndianSpecificToken( 'N','O','N','E' );

		if( pCompressor )
		{
			memStackAllocated = pCompressor->maxCompressedSize(int(pEnd - pBeg));
			auto pBuffer = Base::memStackAlloc(memStackAllocated);

			int size = pCompressor->compress(pBuffer, _pBeg, _pEnd );
			pBeg = (char *) pBuffer;
			pEnd = pBeg + size;

			workBufferSize = memStackAllocated;
			compression = pCompressor->idToken();
			dataStart = workBufferSize - size;
		}

		char * p = pBeg;

		int maxBytesInChunk = (GfxStream::c_maxBlockSize - 4 - GfxStream::DataInfoSize );

		while( p < pEnd )
		{
			int bytesOfData = std::min(int(pEnd-p),maxBytesInChunk);
			int padding = (bytesOfData & 0x1);

			(*pEncoder) << GfxStream::Header{ chunkType, 0, (uint16_t) bytesOfData + GfxStream::DataInfoSize + padding };

			GfxStream::DataInfo info;
			info.objectId = objectID;
			info.bufferSize = workBufferSize;
			info.chunkOffset = int(p - pBeg) + dataStart;
			info.compression = compression;
			info.dataStart = dataStart;
			info.bFirstChunk = (bool)(p == pBeg);
			info.bLastChunk = (bool)(p + bytesOfData == pEnd);
			info.bPadded = (padding > 0);

			(*pEncoder) << info;
			(*pEncoder) << GfxStream::WriteBytes{ bytesOfData, (void *) p };

			if( padding > 0 )
				(*pEncoder) << (uint8_t) 0;

			p += bytesOfData;
		}

		Base::memStackFree(memStackAllocated);
	}

} // namespace wax
