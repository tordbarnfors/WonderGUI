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
#ifndef	WAX_STREAMPLAYER_DOT_H
#define	WAX_STREAMPLAYER_DOT_H
#pragma once

#include <wax_object.h>
#include <wax_gfxstream.h>
#include <wax_streamsink.h>
#include <wax_streamdecoder.h>
#include <wax_backend.h>
#include <wax_patches.h>
#include <wax_compression.h>
#include <wax_warpmap.h>

#include <vector>
#include <tuple>

namespace wax
{

	class StreamPlayer;
	typedef	StrongPtr<StreamPlayer>	StreamPlayer_p;
	typedef	WeakPtr<StreamPlayer>	StreamPlayer_wp;

	class StreamPlayer : public Object, protected StreamSink::Holder
	{
	public:

		//.____ Blueprint ___________________________________________________________
/*

	TODO: Implement!!!

		struct Blueprint
		{
			std::function<void(const CanvasInfo * pBegin, const CanvasInfo * pEnd)> canvasInfoCallback;
			Backend_p				backend;
			EdgemapFactory_p			edgemapFactory;
			Finalizer_p					finalizer = nullptr;
			int							maxDirtyRects = 64;
			bool						storeDirtyRects = false;
			SurfaceFactory_p			surfaceFactory;
		};
*/
		//.____ Creation ____________________________________________________________

		static StreamPlayer_p	create(Backend * pBackend, SurfaceFactory * pSurfaceFactory, EdgemapFactory * pEdgemapFactory);

		//.____ Components __________________________________________________________

		StreamSink		input;

		//.____ Identification ______________________________________________________

		const TypeInfo&		typeInfo(void) const override;
		const static TypeInfo	TYPEINFO;

		//.____ Misc ________________________________________________________________

		void	setStoreDirtyRects(bool bStore);
		void	setMaxDirtyRects(int max);

		std::tuple<int, const RectI*> dirtyRects(CanvasRef canvas);
		void	clearDirtyRects();

		void	setCanvasInfoCallback( const std::function<void(const CanvasInfo * pBegin, const CanvasInfo * pEnd)>& callback );
		void	setFenceCallback( const std::function<void(uint16_t fenceID, uint32_t fenceValue)>& callback );

		void	reset();
		
		const std::vector<Object_p>& objects() const { return m_vObjects; }

	protected:
		StreamPlayer(Backend * pDevice, SurfaceFactory * pSurfaceFactory, EdgemapFactory * pEdgemapFactory);
		~StreamPlayer();

		void	_processStreamChunks(const uint8_t* pBegin, const uint8_t* pEnd) override;
		bool	_playChunk();

		struct DataBuffer
		{
			DataBuffer() = default;
			DataBuffer(const DataBuffer&) = delete;
			DataBuffer& operator=(const DataBuffer&) = delete;

			DataBuffer(DataBuffer&& o) noexcept
				: pBuffer(o.pBuffer), capacity(o.capacity), size(o.size)
			{
				o.pBuffer = nullptr; o.capacity = 0; o.size = 0;
			}

			~DataBuffer() { delete [] pBuffer; }

			DataBuffer& operator=(DataBuffer&& o) noexcept
			{
				if (this != &o) {
					delete[] pBuffer;
					pBuffer = o.pBuffer; capacity = o.capacity; size = o.size;
					o.pBuffer = nullptr; o.capacity = 0; o.size = 0;
				}
				return *this;
			}

			void release() { delete [] pBuffer; pBuffer = nullptr; capacity = 0; size = 0; }

			void reset(int minCapacity)
			{
				if( minCapacity > capacity )
				{
					delete [] pBuffer;
					pBuffer = new uint8_t[minCapacity];
					capacity = minCapacity;
					size = 0;
				}
			}

			uint8_t *	pBuffer = nullptr;
			int			capacity = 0;
			int			size = 0;			// Stays zero until buffer filled and data decompressed.
		};

//		bool	_loadChunkIntoDataBuffer( DataBuffer& buffer, int chunkDataSize );
		bool	_loadIntoDataBuffer( GfxStream::DataInfo& dataInfo, DataBuffer& buffer, int chunkDataSize );


		StreamDecoder_p		m_pDecoder;
		Backend_p		m_pBackend;
		SurfaceFactory_p	m_pSurfaceFactory;
		EdgemapFactory_p	m_pEdgemapFactory;

		std::vector<Object_p>	m_vObjects;		// Surfaces and Edgemaps.

		std::vector<Object*>	m_vActionObjects;

		DataBuffer				m_objectsDataBuffer;
		DataBuffer				m_rectsDataBuffer;
		DataBuffer				m_transformsDataBuffer;
		DataBuffer				m_colorsDataBuffer;
		DataBuffer				m_commandsDataBuffer;

		uint16_t				m_updateObject = 0;						// ObjectID from latest SurfaceUpdate, SurfaceUpdate2 and EdgemapUpdate. Needed for pixels when stream has old-format DataInfo.
		CanvasRef				m_updateCanvasRef = CanvasRef::None;	// Used when doing SurfaceUpdate against a canvasRef.

		struct SurfaceDataBuffer
		{
			SurfaceDataBuffer(const Surface_p& pSurface) : pSurface(pSurface) {}

			Surface_p			pSurface;
			std::vector<RectI>	rects;
			DataBuffer			buffer;

			// Layout of the streamed pixels, which might differ from the surface they go into.
			// Undefined format means same as the surface (old style SurfaceUpdate).

			PixelFormat			format = PixelFormat::Undefined;
			ColorSpace			colorSpace = ColorSpace::Undefined;
			bool				bigEndian = false;
		};

		struct EdgemapDataBuffer
		{
			EdgemapDataBuffer(const Edgemap_p& pEdgemap, int edgeBegin, int edgeEnd, int sampleBegin, int sampleEnd)
			  :	pEdgemap(pEdgemap),
				edgeBegin(edgeBegin),
				edgeEnd(edgeEnd),
				sampleBegin(sampleBegin),
				sampleEnd(sampleEnd) {}

			Edgemap_p			pEdgemap;

			int					edgeBegin;
			int					edgeEnd;
			int					sampleBegin;
			int					sampleEnd;

			DataBuffer			buffer;
		};

		std::vector<SurfaceDataBuffer>	m_surfaceDataBuffers;

		// Surfaces with a palette are created once their SurfacePalette chunks have arrived.

		struct PendingSurface
		{
			uint16_t			objectId;
			Surface::Blueprint	blueprint;
			DataBuffer			palette;
		};

		std::vector<PendingSurface>		m_pendingSurfaces;
		std::vector<EdgemapDataBuffer>	m_edgemapDataBuffers;

		// An update of a Warpmap is applied once all its vertices and triangles have arrived. A
		// Warpmap is created then, with its content, so CreateWarpmap only leaves its blueprint here.

		struct WarpmapDataBuffer
		{
			uint16_t			objectId = 0;
			bool				bCreate = false;
			Warpmap::Blueprint	blueprint;					// For bCreate.
			bool				bUpdate = false;			// WarpmapUpdate has arrived.
			uint16_t			flags = 0;					// GfxStream::WarpmapFlags.
			int					firstVertex = 0;
			int					nVertices = 0;
			int					firstTriangle = 0;
			int					nTriangles = 0;
			spx					uPeriod = 0;
			spx					vPeriod = 0;
			bool				bVerticesLoaded = false;
			bool				bTrianglesLoaded = false;
			DataBuffer			vertices;
			DataBuffer			triangles;
		};

		std::vector<WarpmapDataBuffer>	m_warpmapDataBuffers;

		// What a RastermapUpdate said is coming, kept until all of it has: the content of a
		// rastermap, or samples. See GfxStream::RastermapUpdateKind.

		struct RastermapDataBuffer
		{
			uint16_t			objectId = 0;
			uint16_t			kind = 0;
			int					numbers[4] = { 0, 0, 0, 0 };
			int					expectedBytes = 0;
			DataBuffer			data;
		};

		std::vector<RastermapDataBuffer>	m_rastermapDataBuffers;

		Rastermap *				_rastermapOf( uint16_t objectId );
		RastermapDataBuffer *	_findRastermapDataBuffer( uint16_t objectId );
		void					_applyRastermapUpdate( RastermapDataBuffer * pData );

		WarpmapDataBuffer *	_findWarpmapDataBuffer( uint16_t objectId );
		void				_applyWarpmapUpdate( WarpmapDataBuffer * pData );


		Backend::SessionInfo	m_sessionInfo;			// Temporary for BeginSession/UpdateRects
		DataBuffer			m_updateRectsDataBuffer;

		CanvasRef			m_baseCanvasRef;
		Surface_p			m_baseCanvasSurface;

		// Handling of skipping

		bool				m_bSkip = false;								// Set if chunks should be skipped (for error handling)
		bool				m_bSkipEndInclusive = false;					// True = skipp chunk with m_skipEndId.
		bool				m_bSkipQuietly = false;							// Don't warn about each chunk skipped, the reason was reported once.
		GfxStream::ChunkId	m_skipEndId = GfxStream::ChunkId::OutOfData;


		// For multi-chunk drawing operations (DrawSegments, FlipDrawSegments, DrawWave and FlipDrawWave), telling which one we are receiving edge samples for.
		
		GfxStream::ChunkId			m_drawTypeInProgress = GfxStream::ChunkId::OutOfData;
		
		char *	m_pTempBuffer = nullptr;
		int		m_bytesLoaded;
		int		m_bufferSize;
		int		m_streamMajorVersion = 0;
		int		m_streamMinorVersion = 0;

		static const int	c_minProtocolVersion = 0x0305;				// 3.5: Commands refer to objects by index in the object table. Older streams are refused.

		bool				m_bStoreDirtyRects = false;
		int					m_maxDirtyRects = 64;
		PatchesSPX			m_dirtyRects[CanvasRef_size];

		std::function<void(const CanvasInfo * pBegin, const CanvasInfo * pEnd)>	m_canvasInfoCallback;
		std::function<void(uint16_t fenceID, uint32_t fenceValue)> m_fenceCallback;
	};

}

#endif // WAX_STREAMPLAYER_DOT_H
