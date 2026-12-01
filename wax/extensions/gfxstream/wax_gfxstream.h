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
#ifndef	WAX_STREAM_DOT_H
#define	WAX_STREAM_DOT_H
#pragma once

#include <wax_types.h>
#include <wax_util.h>

#include <assert.h>
#include <cstring>


#define WAX_GFXSTREAM_USE_SURFACE_UPDATE2

namespace wax
{
	class GfxStream
	{
	public:
		static constexpr int	c_maxBlockSize = 1024+256;		// Includes the block headers! Palettes are sent in SurfacePalette chunks, split like pixels.

		static constexpr int	c_maxClipRects = 256;		// Largest number of patches allowed for a drawing primitive.


		//____ Data ________________________________________________________

		struct Data
		{
			uint8_t*	pBegin;
			uint8_t*	pEnd;
		};

		//____ ChunkId ____________________________________________________

		enum class ChunkId : uint8_t    // Can't use autoExtras, change min/max/size and toString() manually!!!
		{
			OutOfData = 0,

			ProtocolVersion = 1,
			CanvasList = 2,
			Tick = 3,

			BeginRender = 4,
			EndRender = 5,
			BeginSession = 6,
			EndSession = 7,
			SetCanvas = 8,
			Objects = 9,
			Rects = 10,
			Colors = 11,
			Transforms = 12,
			Commands = 13,
			UpdateRects = 14,

			CreateSurface = 15,
			SurfaceUpdate = 16,
			SurfacePixels = 17,
			FillSurface = 18,
			CopySurface = 19,
			DeleteSurface = 20,

			CreateEdgemap = 21,
			SetEdgemapRenderSegments = 22,
			SetEdgemapColors = 23,
			EdgemapUpdate = 24,
			EdgemapSamples = 25,
			DeleteEdgemap = 26,

			SurfaceUpdate2 = 27,
			Fence = 28,
			SetEdgemapTint = 29,
			SurfacePalette = 30,		// Palette of surface just created, split over chunks like SurfacePixels.

			CreateWarpmap = 31,			// Since 3.4. Followed by WarpmapUpdate, WarpmapVertices and WarpmapTriangles with all its content.
			WarpmapUpdate = 32,			// Flags (see WarpmapFlags), vertices and triangles that following WarpmapVertices and WarpmapTriangles chunks hold, and periods.
			WarpmapVertices = 33,		// Vertices as sequences of all x, y, u, v, then w with WarpmapFlags::Weights and coverage with WarpmapFlags::Coverage, int32 each, split over chunks like EdgemapSamples. Compressed by MeshCompressor.
			WarpmapTriangles = 34,		// Triangles as sequences of all a, b and c, int32 each, split over chunks like EdgemapSamples. Compressed by MeshCompressor.
			DeleteWarpmap = 35,

			CreateRastermap = 36,			// Since 3.6. Size, number of colors, edges of a row, layout and whether it tiles: what its blueprint has.
			SetRastermapColors = 37,		// Colors begin up to end, which makes them flat.
			SetRastermapTint = 38,			// A Tint for one color, serialized by TintTools.
			RastermapUpdate = 39,			// What the RastermapData chunks that follow hold, see RastermapUpdateKind.
			RastermapData = 40,				// All of the content as it is kept, or samples, split over chunks like EdgemapSamples.
			SetRastermapEdgeColors = 41,	// With Layout::Simple: what is right of each edge, a byte each.
			SetRastermapRenderEdges = 42,
			DeleteRastermap = 43
		};

		const static ChunkId      ChunkId_min      = ChunkId::OutOfData;
		const static ChunkId      ChunkId_max      = ChunkId::DeleteRastermap;
		const static int          ChunkId_size     = (int)ChunkId::DeleteRastermap + 1;

		struct SPX
		{
			SPX() {}
			SPX(spx v) : value(v) {}
			
			operator spx() const {return value;}
			
			spx value;
		};

		// What a RastermapUpdate says is coming, followed by four numbers:
		//
		// - Content: all of the content of a rastermap with Layout::Complex as it is kept, see
		//   Rastermap::Content. The numbers are how many rows, bands, positions and entries of
		//   color it has. The data is the row words, then two words for each band, then the
		//   positions, 32 bits each, and then the entries of color, a byte each, with bytes
		//   added to make them a whole number of words.
		// - Samples: samples of a rastermap with Layout::Simple, all edges of them. The numbers
		//   are the first sample and the one after the last, and two that are 0. The data is
		//   the positions, 32 bits each, sample by sample.

		struct RastermapUpdateKind
		{
			static constexpr uint16_t	Content = 0;
			static constexpr uint16_t	Samples = 1;
		};

		// Flags of a WarpmapUpdate. Bits that aren't known are ignored.

		struct WarpmapFlags
		{
			static constexpr uint16_t	Weights = 1;		// Vertices have weights, otherwise they are all Warpmap::weightOne.
			static constexpr uint16_t	Coverage = 2;		// Vertices have coverage, otherwise they are all Warpmap::coverageOne.
		};

		enum class SpxFormat : uint8_t
		{
			Int32_dec = 0,			// 32 bit signed subpixel values.
			Uint16_dec = 1,			// 16 bit unsigned pixel values.
			Int16_int = 2,			// 16 bit signed pixel values.
			Uint8_int = 3,			// 8 bit unsigned pixel values.
//			Delta16_dec = 4,		// 16 bit delta subpixel values.
//			Delta16_int = 5,		// 16 bit delta pixel values.
//			Delta8_dec = 6,			// 8 bit delta subpixel values.
//			Delta8_int = 7			// 8 bit delta pixel values.
		};

		struct Header
		{
			ChunkId			type;
			uint8_t			dummy;		// 8 bits of future use data. Should be set to 0.
    		int				size;
		};

		struct DataInfo
		{
			int16_t		objectId;		// Object for which this buffer contains data
			int32_t		bufferSize;		// Size of buffer needed to read content
			int32_t		chunkOffset;	// Offset of this chunk.
			uint32_t	compression;	// TokenID for compression used.
			int32_t		dataStart;		// Offset at which receive data will start, which can be decompressed to buffers start.
			bool		bFirstChunk;
			bool		bLastChunk;
			bool		bPadded;
			uint8_t		encodedSize;	// Read only. Set by decoder. Size in stream for this DataInfo. Depends on version of stream.
			uint8_t		chunkComp;		// Read only. Set by decoder. SPX-compression used for this specific chunk in old, deprecated stream format.
		};

		struct WriteBytes
		{
			int				bytes;
			const void *	pBuffer;
		};

		struct ReadBytes
		{
			int				bytes;
			void *			pBuffer;
		};
		
		struct ReadSpxField
		{
			int				size;
			SpxFormat		spxFormat;
			spx *			pField;
		};



		class Chunk
		{
		public:

			GfxStream::ChunkId	type() const { return m_type; }

			int			chunkSize() const
			{
				return m_size + 4;
			}

			uint8_t		dummy() const
			{
				return m_dummy;
			}

			int			dataSize() const
			{
				return m_size;
			}

			void*		data()
			{
					return ((uint8_t*)this) + 4;
			}

			Chunk *		next() const
			{
				return (Chunk*) (((uint8_t*)this) + (m_size + 4));
			}


		protected:
			GfxStream::ChunkId	m_type;
			uint8_t				m_dummy;
			uint16_t			m_size;
		};



		class iterator
		{
		public:
			iterator(void* pChunk) : m_pChunk((Chunk*)pChunk) {}


			inline Chunk operator*() const
			{
				return *m_pChunk;
			}

			inline Chunk* operator->() const
			{
				return m_pChunk;
			}

			inline iterator& operator++()
			{
				m_pChunk = m_pChunk->next();
				return *this;
			}

			inline iterator operator++(int)
			{
				iterator it = *this;
				m_pChunk = m_pChunk->next();
				return it;
			}

			inline bool operator==(const iterator& rhs) const
			{
				return m_pChunk == rhs.m_pChunk;
			}

			inline bool operator!=(const iterator& rhs) const
			{
				return m_pChunk != rhs.m_pChunk;
			}

			inline bool operator< (const iterator& rhs) const { return m_pChunk < rhs.m_pChunk; }
			inline bool operator> (const iterator& rhs) const { return m_pChunk > rhs.m_pChunk; }
			inline bool operator<=(const iterator& rhs) const { return m_pChunk <= rhs.m_pChunk; }
			inline bool operator>=(const iterator& rhs) const { return m_pChunk >= rhs.m_pChunk; }

			inline operator uint8_t*() const
			{
				return (uint8_t*) m_pChunk;
			}


		protected:
			Chunk* m_pChunk;

			virtual void	_inc() {};
	
		};

		static const int ColorSize = 8;
		static const int NinePatchSize = 16 + 8 + 10 + 10;
		static const int DataInfoSize = 20;
		static const int HeaderSize = 4;

		inline static GfxStream::ChunkId chunkType(const uint8_t* pChunk)
		{
			return (GfxStream::ChunkId) pChunk[0];
		}

		inline static int chunkSize(const uint8_t* pChunk)
		{
			return (*(uint16_t*)&pChunk[2]) + 4;
		}

		inline static int headerSize(const uint8_t* pChunk)
		{
			return 4;
		}

		inline static int dataSize(const uint8_t* pChunk)
		{
			return *(uint16_t*)&pChunk[2];
		}
		
		inline static int spxSize(SpxFormat spxFormat)
		{
			static const int size[4] = {4,2,2,1};
		
			return size[int(spxFormat)];
		}

		inline static void createChunk( void * pDest, ChunkId type, int dataSize, void * pData )
		{
			assert( reinterpret_cast<uintptr_t>(pDest) % 2 == 0 );
			assert( reinterpret_cast<uintptr_t>(pData) % 2 == 0 );
			assert( dataSize % 2 == 0 );

			((uint8_t*)pDest)[0] = (uint8_t) type;
			((uint8_t*)pDest)[1] = 0;
			((uint16_t*)pDest)[1] = dataSize;

			uint16_t * pWrite = &((uint16_t*)pDest)[2];

			if( dataSize <= 16 )
			{
				uint16_t * pRead = (uint16_t*) pData;
				uint16_t * pEnd = pRead + (dataSize/2);

				while( pRead < pEnd )
					* pWrite++ = * pRead++;
			}
			else
				memcpy( pWrite, pData, dataSize );
		}


		static DataInfo readDataInfo(const uint8_t* pChunkData);
		static int		loadDecompressData( DataInfo& dataInfo, uint8_t * pBuffer, const uint8_t * pSource, int bytes );

	};

	const char * toString(GfxStream::ChunkId);
};


#endif //WAX_STREAM_DOT_H
