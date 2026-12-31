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
#ifndef WAX_EDGEMAPFILEINSPECTOR_DOT_H
#define WAX_EDGEMAPFILEINSPECTOR_DOT_H
#pragma once

#include <wax_edgemapfileheader.h>
#include <wax_edgemap.h>
#include <wax_blob.h>

namespace wax
{
	class EdgemapFileInspector;
	typedef	StrongPtr<EdgemapFileInspector>	EdgemapFileInspector_p;
	typedef	WeakPtr<EdgemapFileInspector>	EdgemapFileInspector_wp;

	//____ EdgemapFileInspector _______________________________________________
	/**
	 * @brief Tells what an edgemap file (.wedg) holds without reading the edgemap.
	 *
	 * The blueprint of the edgemap, how many of its edges are drawn, and where the data of
	 * each section is in the file, how much there is and whether it is filtered or compressed.
	 * See wax_edgemapfileheader.h for the sections. extraData() gives the extra data of the
	 * application, decompressed.
	 *
	 * The file is checked as EdgemapReader checks it before decoding it: create() reports an
	 * error and returns null if its header is not as it should be or its sections end beyond
	 * it. Unlike EdgemapReader it doesn't need a Decompressor for its compressions, except for
	 * extraData() to decompress the extra data.
	 *
	 * Made of a file in memory, which the inspector reads from and is to outlive it, or of a
	 * Blob, which the inspector keeps.
	 */

	class EdgemapFileInspector : public Object
	{
	public:

		//.____ Definitions _______________________________________________________

		enum class Section
		{
			Positions,
			ColorIndex,
			Palette,
			Rows,
			Bands,
			Tints,
			ExtraData
		};

		//.____ Creation __________________________________________________________

		static EdgemapFileInspector_p	create( const void * pEdgemapFileInMemory, int nBytes );
		static EdgemapFileInspector_p	create( const Blob * pBlob );

		//.____ Identification ____________________________________________________

		const TypeInfo&			typeInfo(void) const override;
		const static TypeInfo	TYPEINFO;

		//.____ Content ___________________________________________________________

		Edgemap::Blueprint		edgemapBlueprint() const;

		int			versionNumber() const { return m_header.versionNumber; }
		int			renderEdges() const { return m_header.renderEdges; }
		int			maxEdges() const { return m_header.maxEdges; }		// The most edges in a band, the edges of a row with Layout::Simple.
		GfxFlip		flip() const { return EdgemapFile::flip(m_header); }	// How the edgemap is to be drawn, see EdgemapWriter.
		bool		hasTints() const { return m_header.tints.entries > 0; }

		int			fileBytes() const;									// The header and all data.

		int			sectionOffset( Section section ) const;			// From the start of the file.
		int			sectionBytes( Section section ) const;			// As stored, padding not included.
		int			sectionEntries( Section section ) const;			// Once decoded.
		bool		isSectionFiltered( Section section ) const;
		bool		isSectionCompressed( Section section ) const;

		int			extraDataOffset() const { return sectionOffset( Section::ExtraData ); }
		int			extraDataBytes() const { return sectionEntries( Section::ExtraData ); }		// Decompressed.
		bool		isExtraDataCompressed() const { return isSectionCompressed( Section::ExtraData ); }

		Blob_p		extraData() const;			// Decompressed, null if there is none or it can't be decompressed.

		const EdgemapFileHeader&	header() const { return m_header; }		// In the byte order of the machine.

	protected:

		EdgemapFileInspector( const uint8_t * pFile, const EdgemapFileHeader& header, const Blob * pBlob );
		virtual ~EdgemapFileInspector() {}

		static EdgemapFileInspector_p	_create( const void * pFile, int nBytes, const Blob * pBlob );

		EdgemapFileHeader	m_header;
		const uint8_t *		m_pFile;
		Blob_p				m_pBlob;			// Kept, if made of a Blob.
	};

} // namespace wax

#endif //WAX_EDGEMAPFILEINSPECTOR_DOT_H
