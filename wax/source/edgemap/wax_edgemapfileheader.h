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
#ifndef WAX_EDGEMAPFILEHEADER_DOT_H
#define WAX_EDGEMAPFILEHEADER_DOT_H
#pragma once

#include <cstdint>
#include <wax_types.h>
#include <wax_util.h>

namespace wax
{

/*
	An edgemap file (.wedg) holds an Edgemap as it is kept: its blueprint, its colors and Tints,
	how many of its edges are drawn and its content, see Edgemap. Nothing of how it was made.

	All of it is little-endian, whatever the machine that wrote it. EdgemapReader and
	EdgemapWriter swap bytes on big-endian machines. The identifier and the tokens of filters
	and compressions are four characters, in that order in the file, which is what
	Util::makeEndianSpecificToken() gives in memory on any machine, so they are never swapped.

	The header comes first. Its sections are in the order of the data after the header, and so
	are the bytes of data each has, at the top of the header. A file stores the header up to and
	including its last section that has data, and headerBytes says how much that is: a section
	left out has its default values. Positions, ColorIndex and Palette are always there, so the
	header is at least c_minHeaderBytes and at most sizeof(EdgemapFileHeader).

	Data of each section follows the one before it, padded to a multiple of four bytes. The bytes
	of a section include its padding, and paddingBytes of the section says how much of it that is.
	Data is filtered first, if the section has a filter, then compressed, if it has a compression:
	the token of a Compressor, which the reader needs a Decompressor of, see Base::getDecompressor().
	decompressMargin is how many bytes beyond the data the Decompressor may write.

	What the sections hold, decoded, and what their entries are:

	- Positions: spx, int32. With Layout::Complex, Edgemap::Content::pPositions. With Layout::Simple
	  the samples, sample after sample, each with all edges from the left, see Edgemap::samples().
	- ColorIndex: uint8, Edgemap::Content::pEdgeColors. With Layout::Simple the color right of
	  each edge, one entry for each.
	- Palette: the colors of the edgemap, as Color keeps them: int16 b, g, r and a. One to
	  Edgemap::maxColors() of them.
	- Rows: uint32, Edgemap::Content::pRows. One for each row, only with Layout::Complex.
	- Bands: two uint32 for each band, Edgemap::Content::pBands. Only with Layout::Complex.
	- Tints: one for each color of the palette, as TintTools::serializeTint() writes them, with
	  no components for a color that is flat, or no entries if all are. Entries are Tints.
	- ExtraData: bytes of the application, which the edgemap knows nothing of.

	The flip is how the edgemap is to be drawn to look as intended, a GfxFlip as its number in
	GfxFlip, for one that has been made turned or mirrored: a line of text has far fewer edges in
	a row with a row for each column of its pixels. It says nothing of how the data is stored and
	an Edgemap doesn't know of it: it is given to the writer and had back from the reader.

	The filter 'EDGD' is for Positions only. Each position is stored as how far it is from where
	it is predicted to be, as a variable length integer (zigzag, seven bits a byte, the least
	significant first). Positions are gone through band by band, the top list of a band and then
	its bottom list, each list only the first time a band has it, and after the bands the
	positions no band has, in order, each predicted by the one before it. The bottom list of a band
	is predicted by its top list, edge by edge. A top list is predicted by the bottom list of the
	last band before it with edges: edge by edge if they have as many edges, otherwise its first
	position by the first of that list and the others each by the one before it in the list.
	Where there is nothing to predict by, the prediction is 0. With Layout::Simple, where each row
	is a band with the samples of the row at its top and those of the next row at its bottom, a
	position is predicted by the same edge at the sample before, and at the first sample by the
	edge left of it.
*/

//____ EdgemapFileSection _____________________________________________________

struct EdgemapFileSection
{
	int32_t			entries				= 0;		// Once decoded.
	uint32_t		filter				= Util::makeEndianSpecificToken( 'N','O','N','E' );
	uint32_t		compression			= Util::makeEndianSpecificToken( 'N','O','N','E' );
	int16_t			decompressMargin	= 0;
	int8_t			paddingBytes		= 0;
	int8_t			reserved			= 0;
};

//____ EdgemapFileHeader ______________________________________________________

struct EdgemapFileHeader
{
	uint32_t		identifier				= Util::makeEndianSpecificToken( 'W','E','D','G' );
	int16_t			versionNumber			= 1;
	int16_t			headerBytes				= 0;

	int32_t			positionBytes			= 0;		// Bytes of data of each section, including padding.
	int32_t			colorIndexBytes			= 0;
	int32_t			paletteBytes			= 0;
	int32_t			rowBytes				= 0;
	int32_t			bandBytes				= 0;
	int32_t			tintBytes				= 0;
	int32_t			extraDataBytes			= 0;

	int32_t			width					= 0;
	int32_t			height					= 0;
	uint8_t			layout					= 0;		// Edgemap::Layout.

	uint8_t			flags					= 0;		// Bit 0: tiling. Bits 4-7: GfxFlip. Others are 0. See EdgemapFile::flip().
	uint8_t			maxEdges				= 0;		// Edges of a row with Layout::Simple, otherwise most edges of a band. Only information.
	uint8_t			renderEdges				= 255;		// See Edgemap::setRenderEdges(). 255 for all.

	//	-- 48 bytes, sections from here.

	EdgemapFileSection	positions;
	EdgemapFileSection	colorIndex;
	EdgemapFileSection	palette;

	//	-- 96 bytes, the least a header can be.

	EdgemapFileSection	rows;
	EdgemapFileSection	bands;
	EdgemapFileSection	tints;
	EdgemapFileSection	extraData;

	//	-- 160 bytes.
};

static_assert(sizeof(EdgemapFileSection) == 16, "A section of an edgemap file header is 16 bytes.");
static_assert(sizeof(EdgemapFileHeader) == 160, "An edgemap file header is 160 bytes at most.");

//____ EdgemapFile ____________________________________________________________
//
// What EdgemapReader and EdgemapWriter share.

namespace EdgemapFile
{
	const int		c_minHeaderBytes = 96;
	const int		c_sectionsOffset = 48;
	const int		c_nbSections = 7;

	const uint32_t	c_tokenNone = Util::makeEndianSpecificToken( 'N','O','N','E' );
	const uint32_t	c_tokenPositionFilter = Util::makeEndianSpecificToken( 'E','D','G','D' );

	const uint8_t	c_flagTiling = 0x01;
	const uint8_t	c_unusedFlags = 0x0E;
	const int		c_flipShift = 4;

	inline bool		isTiling( const EdgemapFileHeader& header ) { return (header.flags & c_flagTiling) != 0; }
	inline GfxFlip	flip( const EdgemapFileHeader& header ) { return GfxFlip(header.flags >> c_flipShift); }

	enum Section { Positions, ColorIndex, Palette, Rows, Bands, Tints, ExtraData };		// In the order of the file.

	const int		c_entryBytes[c_nbSections] = { 4, 1, 8, 4, 8, 0, 1 };				// Of each entry decoded, 0 for Tints, which differ.
	const int		c_messageRoom = 64;

	inline EdgemapFileSection*			sections( EdgemapFileHeader& header ) { return &header.positions; }
	inline const EdgemapFileSection*	sections( const EdgemapFileHeader& header ) { return &header.positions; }
	inline int32_t*						sectionBytes( EdgemapFileHeader& header ) { return &header.positionBytes; }
	inline const int32_t*				sectionBytes( const EdgemapFileHeader& header ) { return &header.positionBytes; }

	// Where the data of a section begins, from the start of the file.

	int			sectionOffset( const EdgemapFileHeader& header, int section );

	// Reads the header at the start of a file of nBytes, as much of it as is stored, into header,
	// in the byte order of the machine, with the default values of what is left out. Returns null,
	// or what is wrong.

	const char*	readHeader( const void * pFile, int nBytes, EdgemapFileHeader& header );

	// Checks that a header is one that can be read, with dataBytes of data after it: that its
	// sections are as their entries say, as far as can be told without decoding them, and are
	// in the data. With bDecompressors, also that Base has a Decompressor for each compression.
	// Returns null, or what is wrong, written into pMessage, which is to have room for
	// c_messageRoom characters, where it says which compression.

	const char*	checkHeader( const EdgemapFileHeader& header, int dataBytes, bool bDecompressors, char * pMessage );

	// Swaps the byte order of all but the identifier and the tokens. For big-endian machines,
	// done to a header as it is read and before it is written.

	void		swapHeader( EdgemapFileHeader& header );

	// Swaps the byte order of nEntries entries of two or four bytes, in place.

	void		swap16( void * pData, int nEntries );
	void		swap32( void * pData, int nEntries );

	// Bytes of a Tint as TintTools::serializeTint() writes it, from p, or -1 if it isn't one or
	// ends after pEnd. With bSwap the byte order of its values is swapped, in place.

	int			tintBytes( uint8_t * p, const uint8_t * pEnd, bool bSwap );

	// The 'EDGD' filter. With pBands null the positions are those of Layout::Simple with
	// simpleEdges edges. encodePositions() writes to pDest, which is to have room for five
	// bytes a position, and returns how many it wrote. decodePositions() writes nPositions
	// positions to pDest from what pSource up to pSourceEnd has, and returns false if it does
	// not hold them, ends before them or is more than them, or a band has its lists outside
	// them. pVisited is room for a byte a position, for both.

	int			encodePositions( uint8_t * pDest, const spx * pPositions, int nPositions, const uint32_t * pBands, int nBands, int simpleEdges, uint8_t * pVisited );
	bool		decodePositions( spx * pDest, int nPositions, const uint8_t * pSource, const uint8_t * pSourceEnd, const uint32_t * pBands, int nBands, int simpleEdges, uint8_t * pVisited );
}

} // namespace wax

#endif //WAX_EDGEMAPFILEHEADER_DOT_H
