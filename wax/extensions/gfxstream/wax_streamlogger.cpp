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
#include <wax_streamlogger.h>
#include <wax_tinttools.h>
#include <wax_backend.h>

#include <assert.h>

#include <iomanip>

namespace wax
{

	const TypeInfo StreamLogger::TYPEINFO = { "StreamLogger", &Object::TYPEINFO };


	//____ create() ___________________________________________________________

	StreamLogger_p StreamLogger::create(std::ostream& out)
	{
		return new StreamLogger(out);
	}

	//____ constructor _____________________________________________________________

	StreamLogger::StreamLogger(std::ostream& out) : m_charStream(out), input(this)
	{
		out << std::boolalpha;

		m_pDecoder = StreamDecoder::create();
	}

	//____ Destructor _________________________________________________________

	StreamLogger::~StreamLogger()
	{
	}

	//____ typeInfo() _________________________________________________________

	const TypeInfo& StreamLogger::typeInfo(void) const
	{
		return TYPEINFO;
	}

	//____ resetCounters() ____________________________________________________

	void StreamLogger::resetCounters()
	{
		m_streamOffset = 0;
		m_chunkNb = 0;
		m_beginRenderNb = 0;
	}



	//____ _processStreamChunks() _____________________________________________

	void StreamLogger::_processStreamChunks(const uint8_t* pBegin, const uint8_t* pEnd)
	{
		m_pDecoder->setInput(pBegin, pEnd);

		while (_logChunk() == true);
	}

	//____ _logChunk() ____________________________________________________________

	bool StreamLogger::_logChunk()
	{
		auto& decoder = * m_pDecoder;

		int chunkSize = decoder.chunkSize();

		GfxStream::Header header;
		decoder >> header;

		if (header.type == GfxStream::ChunkId::OutOfData)
			return false;

		if (m_bDisplayChunkNb)
			m_charStream << std::setw(6) << std::setfill('0') << m_chunkNb << ": ";


		if( m_bDisplayStreamOffset )
			m_charStream << std::setw(8) << std::setfill('0') << m_streamOffset << " - ";

		if (header.type >= GfxStream::ChunkId_min && header.type <= GfxStream::ChunkId_max)
		{			
			m_charStream << toString(header.type);

			if (header.type == GfxStream::ChunkId::BeginRender)
			{
				m_beginRenderNb++;
				m_charStream << " [" << m_beginRenderNb << "]";
			}

			m_charStream << std::endl;
		}

		switch (header.type)
		{
			case GfxStream::ChunkId::ProtocolVersion:
				uint16_t	version;

				decoder >> version;
				m_charStream << "    version     = " << (version / 256) << "." << (version%256) << std::endl;
				break;

			case GfxStream::ChunkId::CanvasList:
			{
				uint16_t nbCanvases;

				decoder >> nbCanvases;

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

					m_charStream << "    " << toString((CanvasRef) ref) << ": size = (" << size.w << "," << size.h << "), scale = " << scale << ", format = " << toString(format)
								 << ", colorSpace = " << toString(colorSpace) << ", bigEndian = " << (bigEndian != 0) << std::endl;
				}
				break;
			}

			case GfxStream::ChunkId::Tick:
			{
				int32_t	tick;
				decoder >> tick;
				m_charStream << "    " << tick << " microsec passed." << std::endl;
				break;
			}

			case GfxStream::ChunkId::Fence:
			{
				uint16_t	fenceID;
				uint32_t	fenceValue;

				decoder >> fenceID;
				decoder >> fenceValue;

				m_charStream << "    id: " << fenceID << ", value: " << fenceValue << std::endl;
				break;
			}
				
			case GfxStream::ChunkId::BeginRender:
				break;

			case GfxStream::ChunkId::EndRender:
				break;

			case GfxStream::ChunkId::BeginSession:
			{
				Backend::SessionInfo sessionInfo;

				// Temporary storage for variables that is stored in smaller uints than in SessionInfo

				uint16_t	objectId;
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
				int			nLineCoords;
				int			nLineClipRects;
				int			nRects;
				int			nColors;

				uint16_t	nTransforms;
				uint16_t	nObjects;

				decoder >> objectId;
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
				decoder >> nLineCoords;

				decoder >> nLineClipRects;
				decoder >> nRects;
				decoder >> nColors;
				decoder >> nTransforms;
				decoder >> nObjects;

				uint16_t	nShapeDraws = 0;
				uint16_t	nShapeTints = 0;
				int32_t		nShapeSegments = 0;

				if( header.size >= 48 )
				{
					decoder >> nShapeDraws;
					decoder >> nShapeTints;
					decoder >> nShapeSegments;
				}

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

				m_charStream << "    canvasObject = " << objectId << std::endl;
				m_charStream << "    canvasRef = " << toString(canvasRef) << std::endl;
				m_charStream << "    nUpdateRects " << nUpdateRects << std::endl;

				m_charStream << "    nSetCanvas = " << nSetCanvas << std::endl;
				m_charStream << "    nStateChanges = " << nStateChanges << std::endl;
				m_charStream << "    nLines = " << nLines << std::endl;
				m_charStream << "    nFill = " << nFill << std::endl;
				m_charStream << "    nBlit = " << nBlit << std::endl;
				m_charStream << "    nBlur = " << nBlur << std::endl;
				m_charStream << "    nEdgemapDraws = " << nEdgemapDraws << std::endl;
				m_charStream << "    nLineCoords = " << nLineCoords << std::endl;
				m_charStream << "    nLineClipRects = " << nLineClipRects << std::endl;
				m_charStream << "    nRects = " << nRects << std::endl;
				m_charStream << "    nColors = " << nColors << std::endl;
				m_charStream << "    nTransforms = " << nTransforms << std::endl;
				m_charStream << "    nObjects = " << nObjects << std::endl;
				m_charStream << "    nShapeDraws = " << nShapeDraws << std::endl;
				m_charStream << "    nShapeTints = " << nShapeTints << std::endl;
				m_charStream << "    nShapeSegments = " << nShapeSegments << std::endl;
				m_charStream << "    nWarpDraws = " << nWarpDraws << std::endl;

				break;
			}

			case GfxStream::ChunkId::EndSession:
				break;

			case GfxStream::ChunkId::SetCanvas:
			{
				uint16_t	objectId;
				CanvasRef	canvasRef;
				uint8_t		dummy;

				decoder >> objectId;
				decoder >> canvasRef;
				decoder >> dummy;

				m_charStream << "    objectId = " << objectId << std::endl <<"    ref = " << toString((CanvasRef) canvasRef) << std::endl;
				break;
			}

			case GfxStream::ChunkId::Objects:
			{
				int toSkip = _readPrintDataInfo(header.size);
				decoder.skip(toSkip);
				break;
			}

			case GfxStream::ChunkId::Rects:
			{
				int toSkip = _readPrintDataInfo(header.size);
				decoder.skip(toSkip);
				break;
			}

			case GfxStream::ChunkId::Colors:
			{
				int toSkip = _readPrintDataInfo(header.size);
				decoder.skip(toSkip);
				break;
			}

			case GfxStream::ChunkId::Transforms:
			{
				int toSkip = _readPrintDataInfo(header.size);
				decoder.skip(toSkip);
				break;
			}

			case GfxStream::ChunkId::Commands:
			{
				int toSkip = _readPrintDataInfo(header.size);
				decoder.skip(toSkip);
				break;
			}

			case GfxStream::ChunkId::UpdateRects:
			{
				int toSkip = _readPrintDataInfo(header.size);
				decoder.skip(toSkip);
				break;
			}


			case GfxStream::ChunkId::CreateSurface:
			{
				uint16_t	surfaceId;
				Surface::Blueprint	bp;

				uint8_t		bigEndian;

				decoder >> surfaceId;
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

				m_charStream << "    surfaceId   = " << surfaceId << std::endl;
				m_charStream << "    canvas      = " << bp.canvas << std::endl;
				m_charStream << "    dynamic     = " << bp.dynamic << std::endl;
				m_charStream << "    format      = " << toString(bp.format) << std::endl;
				m_charStream << "    colorSpace  = " << toString(bp.colorSpace) << std::endl;
				m_charStream << "    bigEndian   = " << (bigEndian != 0) << std::endl;
				m_charStream << "    identity    = " << bp.identity << std::endl;
				m_charStream << "    mipmap      = " << bp.mipmap << std::endl;
				m_charStream << "    sampling    = " << toString(bp.sampleMethod) << std::endl;
				m_charStream << "    scale       = " << bp.scale << std::endl;
				m_charStream << "    size        = " << bp.size.w << ", " << bp.size.h << std::endl;
				m_charStream << "    tiling      = " << bp.tiling << std::endl;
				m_charStream << "    paletteCap. = " << bp.paletteCapacity << std::endl;
				m_charStream << "    paletteSize = " << bp.paletteSize << std::endl;

				if( !bp.fillColor.isUndefined() )
					_printColor("    fillColor  ", bp.fillColor);

				break;
			}
				
			case GfxStream::ChunkId::SurfaceUpdate:
			{
				uint16_t	surfaceId;
				RectI		region;

				decoder >> surfaceId;
				decoder >> region;

				m_charStream << "    surfaceId   = " << surfaceId << std::endl;
				_printRect( "    region     ", region );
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

				m_charStream << "    canvasRef = " << toString(canvasRef) << std::endl;
				m_charStream << "    surfaceId = " << surfaceId << std::endl;
				m_charStream << "    nbRects   = " << nRects << std::endl;
				m_charStream << "    format    = " << toString(format) << ", " << toString(colorSpace) << (bigEndian ? ", big endian" : "") << std::endl;

				_readPrintRects("    rects", nRects);
				break;
			}

			case GfxStream::ChunkId::SurfacePixels:
			case GfxStream::ChunkId::SurfacePalette:
			{
				int toSkip = _readPrintDataInfo(header.size);
				decoder.skip(toSkip);
				break;
			}

			case GfxStream::ChunkId::FillSurface:
			{
				uint16_t	surfaceId;
				RectI		region;
				Color		col;

				decoder >> surfaceId;
				decoder >> region;
				decoder >> col;

				m_charStream << "    surfaceId   = " << surfaceId << std::endl;
				_printRect( "    region     ", region );
				_printColor("    color      ", col );
				break;
			}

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

				m_charStream << "    destSurface = " << destSurfaceId << std::endl;
				m_charStream << "    srcSurface  = " << sourceSurfaceId << std::endl;
				_printRect( "    source     ", sourceRect );
				m_charStream << "    dest        = " << dest.x << ", " << dest.y << std::endl;
				break;
			}

			case GfxStream::ChunkId::DeleteSurface:
			{
				uint16_t	surfaceId;
				decoder >> surfaceId;

				m_charStream << "    surfaceId   = " << surfaceId << std::endl;
				break;
			}

			case GfxStream::ChunkId::CreateEdgemap:
			{

				uint16_t	edgemapId;
				SizeI		size;
				uint16_t	nbSegments;
				uint16_t	tiling;

				decoder >> edgemapId;
				decoder >> size;
				decoder >> nbSegments;
				decoder >> tiling;

				m_charStream << "    edgemapId   = " << edgemapId << std::endl;
				m_charStream << "    size        = " << size.w << ", " << size.h << std::endl;
				m_charStream << "    segments    = " << nbSegments << std::endl;
				m_charStream << "    tiling      = " << (tiling ? "true" : "false") << std::endl;
				break;
			}

			case GfxStream::ChunkId::SetEdgemapRenderSegments:
			{
				uint16_t	edgemapId;
				uint16_t	segments;

				decoder >> edgemapId;
				decoder >> segments;

				m_charStream << "    edgemapId  = " << edgemapId << std::endl;
				m_charStream << "    segments    = " << segments << std::endl;
				break;
			}

			case GfxStream::ChunkId::SetEdgemapColors:
			{
				uint16_t	edgemapId;
				int			begin;
				int			end;
				
				decoder >> edgemapId;
				decoder >> begin;
				decoder >> end;

				m_charStream << "    edgemapId  = " << edgemapId << std::endl;
				m_charStream << "    begin       = " << begin << std::endl;
				m_charStream << "    end         = " << end << std::endl;

				Color col;
				int nColors = end - begin;
				for( int i = 0 ; i < nColors ; i++ )
				{
					char tmp[16];
					snprintf(tmp,16,"    %i", i);

					decoder >> col;
					_printColor(tmp, col);
				}

				break;
			}

			case GfxStream::ChunkId::SetEdgemapTint:
			{
				uint16_t	edgemapId;
				uint16_t	segment;

				decoder >> edgemapId;
				decoder >> segment;

				int nBytes = header.size - 4;

				m_charStream << "    edgemapId  = " << edgemapId << std::endl;
				m_charStream << "    segment    = " << segment << std::endl;

				if( nBytes <= 0 || nBytes > TintTools::c_maxSerializedTintBytes )
				{
					m_charStream << "    ERROR: Invalid size of tint data: " << nBytes << " bytes." << std::endl;
					if( nBytes > 0 )
						decoder.skip(nBytes);
					break;
				}

				uint8_t buffer[TintTools::c_maxSerializedTintBytes];
				decoder >> GfxStream::ReadBytes{ nBytes, buffer };

				int bytesRead;
				Tint_p pTint = TintTools::deserializeTint(buffer, bytesRead);

				auto printTint = [&](Tint* p, const char* indent)
				{
					m_charStream << indent << "shape = " << toString(p->shape()) << ", spread = " << toString(p->spread())
						<< ", radiusMode = " << toString(p->radiusMode()) << std::endl;
					m_charStream << indent << "begin = " << p->begin().x << ", " << p->begin().y << "  end = " << p->end().x << ", " << p->end().y
						<< "  center = " << p->center().x << ", " << p->center().y << "  radius = " << p->radius().w << ", " << p->radius().h << std::endl;

					for( int i = 0 ; i < p->nbStops() ; i++ )
					{
						char tmp[64];
						snprintf(tmp, 64, "%sstop %f", indent, p->stops()[i].pos);
						_printColor(tmp, p->stops()[i].color);
					}
				};

				if( !pTint )
					m_charStream << "    tint       = none" << std::endl;
				else if( pTint->isMix() )
				{
					m_charStream << "    tint       = mix of " << pTint->nbMixComponents() << std::endl;
					for( int i = 0 ; i < pTint->nbMixComponents() ; i++ )
					{
						m_charStream << "      weight " << pTint->mixWeight(i) << ":" << std::endl;
						printTint(pTint->mixComponent(i), "        ");
					}
				}
				else
					printTint(pTint, "    ");
				break;
			}

			case GfxStream::ChunkId::EdgemapUpdate:
			{
				uint16_t	edgemapId;
				uint8_t		edgeBegin;
				uint8_t		edgeEnd;
				uint16_t	sampleBegin;
				uint16_t	sampleEnd;

				decoder >> edgemapId;
				decoder >> edgeBegin;
				decoder >> edgeEnd;
				decoder >> sampleBegin;
				decoder >> sampleEnd;

				m_charStream << "    edgemapId  = " << edgemapId << std::endl;
				m_charStream << "    edgeBegin   = " << int(edgeBegin) << std::endl;
				m_charStream << "    edgeEnd     = " << int(edgeEnd) << std::endl;
				m_charStream << "    sampleBegin = " << sampleBegin << std::endl;
				m_charStream << "    sampleEnd   = " << sampleEnd << std::endl;

				break;
			}

			case GfxStream::ChunkId::EdgemapSamples:
			{
				int toSkip = _readPrintDataInfo(header.size);
				decoder.skip(toSkip);
				break;
			}

			case GfxStream::ChunkId::DeleteEdgemap:
			{
				uint16_t	edgemapId;

				decoder >> edgemapId;
				m_charStream << "    edgemapId  = " << edgemapId << std::endl;
				break;
			}

			case GfxStream::ChunkId::CreateWarpmap:
			{
				uint16_t	warpmapId;
				SizeI		size;
				int			nVertices, nTriangles;

				decoder >> warpmapId;
				decoder >> size;
				decoder >> nVertices;
				decoder >> nTriangles;

				m_charStream << "    warpmapId   = " << warpmapId << std::endl;
				m_charStream << "    size        = " << size.w << ", " << size.h << std::endl;
				m_charStream << "    vertices    = " << nVertices << std::endl;
				m_charStream << "    triangles   = " << nTriangles << std::endl;
				break;
			}

			case GfxStream::ChunkId::WarpmapUpdate:
			{
				uint16_t	warpmapId, flags;
				int			firstVertex, nVertices, firstTriangle, nTriangles;
				int			uPeriod, vPeriod;

				decoder >> warpmapId;
				decoder >> flags;
				decoder >> firstVertex;
				decoder >> nVertices;
				decoder >> firstTriangle;
				decoder >> nTriangles;
				decoder >> uPeriod;
				decoder >> vPeriod;

				m_charStream << "    warpmapId   = " << warpmapId << std::endl;
				m_charStream << "    flags       = " << flags << ((flags & GfxStream::WarpmapFlags::Weights) ? " (weights)" : "") << ((flags & GfxStream::WarpmapFlags::Coverage) ? " (coverage)" : "") << std::endl;
				m_charStream << "    vertices    = " << firstVertex << " + " << nVertices << std::endl;
				m_charStream << "    triangles   = " << firstTriangle << " + " << nTriangles << std::endl;
				m_charStream << "    periods     = " << uPeriod << ", " << vPeriod << std::endl;
				break;
			}

			case GfxStream::ChunkId::WarpmapVertices:
			case GfxStream::ChunkId::WarpmapTriangles:
			{
				int toSkip = _readPrintDataInfo(header.size);
				decoder.skip(toSkip);
				break;
			}

			case GfxStream::ChunkId::DeleteWarpmap:
			{
				uint16_t	warpmapId;

				decoder >> warpmapId;
				m_charStream << "    warpmapId  = " << warpmapId << std::endl;
				break;
			}

			case GfxStream::ChunkId::CreateRastermap:
			{
				uint16_t	rastermapId, nColors, nEdges;
				SizeI		size;
				uint8_t		layout, bTiling;

				decoder >> rastermapId;
				decoder >> size;
				decoder >> nColors;
				decoder >> nEdges;
				decoder >> layout;
				decoder >> bTiling;

				m_charStream << "    rastermapId = " << rastermapId << std::endl;
				m_charStream << "    size        = " << size.w << ", " << size.h << std::endl;
				m_charStream << "    colors      = " << nColors << std::endl;
				m_charStream << "    edges       = " << nEdges << std::endl;
				m_charStream << "    layout      = " << (layout == 0 ? "Complex" : layout == 1 ? "Simple" : "unknown") << std::endl;
				m_charStream << "    tiling      = " << int(bTiling) << std::endl;
				break;
			}

			case GfxStream::ChunkId::SetRastermapColors:
			{
				uint16_t	rastermapId, begin, end, filler;

				decoder >> rastermapId;
				decoder >> begin;
				decoder >> end;
				decoder >> filler;

				m_charStream << "    rastermapId = " << rastermapId << std::endl;
				m_charStream << "    begin       = " << begin << std::endl;
				m_charStream << "    end         = " << end << std::endl;

				decoder.skip(header.size - 8);
				break;
			}

			case GfxStream::ChunkId::SetRastermapTint:
			{
				uint16_t	rastermapId, color;

				decoder >> rastermapId;
				decoder >> color;

				m_charStream << "    rastermapId = " << rastermapId << std::endl;
				m_charStream << "    color       = " << color << std::endl;
				m_charStream << "    tint bytes  = " << header.size - 4 << std::endl;

				decoder.skip(header.size - 4);
				break;
			}

			case GfxStream::ChunkId::RastermapUpdate:
			{
				uint16_t	rastermapId, kind;
				int			numbers[4];

				decoder >> rastermapId;
				decoder >> kind;
				decoder >> numbers[0];
				decoder >> numbers[1];
				decoder >> numbers[2];
				decoder >> numbers[3];

				m_charStream << "    rastermapId = " << rastermapId << std::endl;

				if (kind == GfxStream::RastermapUpdateKind::Content)
				{
					m_charStream << "    kind        = Content" << std::endl;
					m_charStream << "    rows        = " << numbers[0] << std::endl;
					m_charStream << "    bands       = " << numbers[1] << std::endl;
					m_charStream << "    positions   = " << numbers[2] << std::endl;
					m_charStream << "    edgeColors  = " << numbers[3] << std::endl;
				}
				else if (kind == GfxStream::RastermapUpdateKind::Samples)
				{
					m_charStream << "    kind        = Samples" << std::endl;
					m_charStream << "    sampleBegin = " << numbers[0] << std::endl;
					m_charStream << "    sampleEnd   = " << numbers[1] << std::endl;
				}
				else
					m_charStream << "    kind        = " << kind << " (unknown)" << std::endl;

				break;
			}

			case GfxStream::ChunkId::RastermapData:
			{
				int toSkip = _readPrintDataInfo(header.size);
				decoder.skip(toSkip);
				break;
			}

			case GfxStream::ChunkId::SetRastermapEdgeColors:
			{
				uint16_t	rastermapId, nEdges;

				decoder >> rastermapId;
				decoder >> nEdges;

				m_charStream << "    rastermapId = " << rastermapId << std::endl;
				m_charStream << "    edges       = " << nEdges << std::endl;

				decoder.skip(header.size - 4);
				break;
			}

			case GfxStream::ChunkId::SetRastermapRenderEdges:
			{
				uint16_t	rastermapId, nEdges;

				decoder >> rastermapId;
				decoder >> nEdges;

				m_charStream << "    rastermapId = " << rastermapId << std::endl;
				m_charStream << "    renderEdges = " << nEdges << std::endl;
				break;
			}

			case GfxStream::ChunkId::DeleteRastermap:
			{
				uint16_t	rastermapId;

				decoder >> rastermapId;
				m_charStream << "    rastermapId = " << rastermapId << std::endl;
				break;
			}

			default:
			{
				m_charStream << "Unknown Chunk Type: " << (int) header.type << std::endl;
				m_charStream << "    size: " << (int)header.size << std::endl;

				decoder.skip(header.size);
				break;
			}				
		}

		m_streamOffset += chunkSize;
		m_chunkNb++;
		return true;
	}

	//____ readPrintPatches() _________________________________________________

	int StreamLogger::_readPrintPatches()
	{
		uint16_t	nPatches;
		RectI		patch;

		*m_pDecoder >> nPatches;

		if (nPatches == 0)
		{
			m_charStream << "    zero patches!" << std::endl;
			return 0;
		}

		*m_pDecoder >> patch;
		m_charStream << "    patches     = " << patch.x << ", " << patch.y << ", " << patch.w << ", " << patch.h << std::endl;

		for (int i = 1; i < nPatches; i++)
		{
			*m_pDecoder >> patch;
			m_charStream << "                  " << patch.x << ", " << patch.y << ", " << patch.w << ", " << patch.h << std::endl;
		}

		return nPatches;
	}

	//____ _readPrintDataInfo() _______________________________________________

	int StreamLogger::_readPrintDataInfo(int chunkDataSize )
	{
		GfxStream::DataInfo dataInfo;
		*m_pDecoder >> dataInfo;

		int payloadSize = chunkDataSize - dataInfo.encodedSize - dataInfo.bPadded;

		char compStr[5];

		* (uint32_t *) compStr = dataInfo.compression;
		compStr[4] = 0;

		m_charStream << "    objectId = " << dataInfo.objectId << std::endl;
		m_charStream << "    payload size = " << payloadSize << " bytes" << std::endl;
		m_charStream << "    bufferSize = " << dataInfo.bufferSize << " bytes" << std::endl;
		m_charStream << "    chunkOffset = " << dataInfo.chunkOffset << std::endl;
		m_charStream << "    compression = " << compStr << ", bFirstChunk = " << dataInfo.bFirstChunk << ", bLastChunk = " << dataInfo.bLastChunk << ", bPadded = " << dataInfo.bPadded << std::endl;

		return payloadSize + int(dataInfo.bPadded);
	}


	//____ readPrintRects() _________________________________________________

	void StreamLogger::_readPrintRects( const char * label, int nRects )
	{
		RectI		rect;

		if (nRects == 0)
		{
			m_charStream << label << " = none" << std::endl;
			return;
		}

		*m_pDecoder >> rect;
		m_charStream << label << " = " << rect.x << ", " << rect.y << ", " << rect.w << ", " << rect.h << std::endl;

		for (int i = 1; i < nRects; i++)
		{
			*m_pDecoder >> rect;
			m_charStream << "                  " << rect.x << ", " << rect.y << ", " << rect.w << ", " << rect.h << std::endl;
		}
	}

	//____ _printRect() _________________________________________________

	void StreamLogger::_printRect( const char * header, const RectI& rect )
	{
		m_charStream << header << " = " << rect.x << ", " << rect.y << ", " << rect.w << ", " << rect.h << std::endl;
	}

	void StreamLogger::_printRect( const char * header, const RectF& rect )
	{
		m_charStream << header << " = " << rect.x << ", " << rect.y << ", " << rect.w << ", " << rect.h << std::endl;
	}

	//____ _printColor() _________________________________________________

	void StreamLogger::_printColor( const char * header, Color color )
	{
		m_charStream << header << " = " << (int)color.r << ", " << (int)color.g << ", " << (int)color.b << ", " << (int)color.a << std::endl;
	}

	//____ _printBorder() _________________________________________________

	void StreamLogger::_printBorder( const char * header, const BorderI& border )
	{
		m_charStream << header << " = " << border.top << ", " << border.right << ", " << border.bottom << ", " << border.left << std::endl;
	}

	void StreamLogger::_printBorder(const char* header, const Border& border)
	{
		m_charStream << header << " = " << border.top << ", " << border.right << ", " << border.bottom << ", " << border.left << std::endl;
	}

	//____ _printSPX() ___________________________________________________

	void StreamLogger::_printSPX( spx value )
	{
		switch( m_spxPrintMode )
		{
			default:
			case 0:
				m_charStream << value;
				break;
			case 1:
			{
				int integer = value / 64;
				int decimal = value % 64;
				m_charStream << integer << ":" << decimal;
				break;
			}
			case 2:
			{
				int integer = value / 64;
				int decimal = value % 64;
				m_charStream << integer;
				if( decimal != 0 )
					m_charStream << ":" << decimal;
				break;
			}
		}
	}

} //namespace wax
