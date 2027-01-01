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
#include <wax_filter.h>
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
	 * Nothing is filtered or compressed unless asked for. A filter and a compressor can be given
	 * for each section. A filter doesn't make the file smaller by itself, but has the compressor
	 * do better: a DeltaFilter and an LZCompressor for positions, rows and bands take most files
	 * to between a tenth and a third of their bytes. Primitives of four bytes, the default of
	 * DeltaFilter, suit all three.
	 *
	 * Filters and compressors get the data as it is in the file, which is little-endian: a
	 * compressor that reads values rather than bytes, as SPXCompressor does, makes files that are
	 * only read right on little-endian machines when written on a big-endian one.
	 */

	class EdgemapWriter : public Object
	{
	public:

		//.____ Blueprint _________________________________________________________

		struct Blueprint
		{
			Compressor_p		bandCompressor;
			Filter_p			bandFilter;
			Compressor_p		colorIndexCompressor;
			Filter_p			colorIndexFilter;
			Compressor_p		extrasCompressor;
			Filter_p			extrasFilter;
			Finalizer_p			finalizer = nullptr;
			Compressor_p		paletteCompressor;
			Filter_p			paletteFilter;
			Compressor_p		positionCompressor;
			Filter_p			positionFilter;
			Compressor_p		rowCompressor;
			Filter_p			rowFilter;
			Compressor_p		tintCompressor;
			Filter_p			tintFilter;
		};

		//.____ Creation __________________________________________________________

		static EdgemapWriter_p	create() { return create( Blueprint() ); }
		static EdgemapWriter_p	create( const Blueprint& blueprint );

		//.____ Identification ____________________________________________________

		const TypeInfo&			typeInfo(void) const override;
		const static TypeInfo	TYPEINFO;

		//.____ Misc ______________________________________________________________

		bool			writeEdgemapToStream( std::ostream& stream, Edgemap * pEdgemap, int extraDataSize = 0, const char * pExtraData = nullptr );
		Blob_p			writeEdgemapToBlob( Edgemap * pEdgemap, int extraDataSize = 0, const char * pExtraData = nullptr );

	protected:

		EdgemapWriter( const Blueprint& bp );
		virtual ~EdgemapWriter() {}

		// Writes the header, as stored, and the data into a buffer on the MemStack of Base,
		// which is released with Base::memStackFree( bufferBytes ). Returns null, with an
		// error reported, if there is no edgemap.

		char *			_encode( Edgemap * pEdgemap, int extraDataSize, const char * pExtraData, int& fileBytes, int& bufferBytes );

		Compressor_p	m_pCompressors[EdgemapFile::c_nbSections];		// In order of the sections.
		Filter_p		m_pFilters[EdgemapFile::c_nbSections];
	};

} // namespace wax

#endif //WAX_EDGEMAPWRITER_DOT_H
