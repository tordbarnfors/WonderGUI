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
#ifndef WAX_EDGEMAPWRITER_DOT_H
#define WAX_EDGEMAPWRITER_DOT_H
#pragma once

#include <ostream>

#include <wax_edgemapfileheader.h>
#include <wax_edgemap.h>
#include <wax_compression.h>
#include <wax_blob.h>

namespace wax
{
	class EdgemapWriter;
	typedef	StrongPtr<EdgemapWriter>	EdgemapWriter_p;
	typedef	WeakPtr<EdgemapWriter>		EdgemapWriter_wp;

	//____ EdgemapWriter ______________________________________________________
	/**
	 * @brief Writes edgemaps to edgemap files (.wedg), see wax_edgemapfileheader.h.
	 *
	 * An edgemap is written as it is kept: its blueprint, its colors and Tints, how many of
	 * its edges are drawn and its content. Extra data of the application can be written with
	 * it, which EdgemapReader leaves for the application to read, see EdgemapFileInspector.
	 *
	 * An edgemap that has been made turned or mirrored can have the flip to draw it with, see
	 * Device::flipDrawEdgemap(), saved in the file. The edgemap is written as it is all the same.
	 *
	 * Nothing is filtered or compressed unless asked for. filterPositions has the positions
	 * stored as how far each is from where it is predicted, which takes them to a quarter to a
	 * half of their bytes, and a compressor can be given for each section. They compress
	 * the data as it is in the file, which is little-endian: a compressor that reads values
	 * rather than bytes, as SPXCompressor does, makes files that are only read right on
	 * little-endian machines when written on a big-endian one.
	 */

	class EdgemapWriter : public Object
	{
	public:

		//.____ Blueprint _________________________________________________________

		struct Blueprint
		{
			Compressor_p		bandCompressor;
			Compressor_p		colorIndexCompressor;
			Compressor_p		extrasCompressor;
			bool				filterPositions = false;
			Finalizer_p			finalizer = nullptr;
			Compressor_p		paletteCompressor;
			Compressor_p		positionCompressor;
			Compressor_p		rowCompressor;
			Compressor_p		tintCompressor;
		};

		//.____ Creation __________________________________________________________

		static EdgemapWriter_p	create() { return create( Blueprint() ); }
		static EdgemapWriter_p	create( const Blueprint& blueprint );

		//.____ Identification ____________________________________________________

		const TypeInfo&			typeInfo(void) const override;
		const static TypeInfo	TYPEINFO;

		//.____ Misc ______________________________________________________________

		bool			writeEdgemapToStream( std::ostream& stream, Edgemap * pEdgemap, int extraDataSize = 0, const char * pExtraData = nullptr, GfxFlip flip = GfxFlip::None );
		Blob_p			writeEdgemapToBlob( Edgemap * pEdgemap, int extraDataSize = 0, const char * pExtraData = nullptr, GfxFlip flip = GfxFlip::None );

	protected:

		EdgemapWriter( const Blueprint& bp );
		virtual ~EdgemapWriter() {}

		// Writes the header, as stored, and the data into a buffer on the MemStack of Base,
		// which is released with Base::memStackFree( bufferBytes ). Returns null, with an
		// error reported, if there is no edgemap.

		char *			_encode( Edgemap * pEdgemap, int extraDataSize, const char * pExtraData, GfxFlip flip, int& fileBytes, int& bufferBytes );

		Compressor_p	m_pCompressors[EdgemapFile::c_nbSections];		// In order of the sections.
		bool			m_bFilterPositions;
	};

} // namespace wax

#endif //WAX_EDGEMAPWRITER_DOT_H
