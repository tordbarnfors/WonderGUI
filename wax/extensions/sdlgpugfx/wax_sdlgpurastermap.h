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
#ifndef WAX_SDLGPURASTERMAP_DOT_H
#define WAX_SDLGPURASTERMAP_DOT_H
#pragma once

#include <wax_gpurastermap.h>
#include <wax_sdlgpucontext.h>
#include <vector>

namespace wax
{

	class SdlGpuRastermap;
	typedef StrongPtr<SdlGpuRastermap> SdlGpuRastermap_p;
	typedef WeakPtr<SdlGpuRastermap> SdlGpuRastermap_wp;

	//____ SdlGpuRastermap ____________________________________________________
	/**
	 * @brief Rastermap for SdlGpuBackend.
	 *
	 * Its content is laid out by GpuRastermap in memory, as that of SdlGpuEdgemap, since
	 * SDL_GPU has no buffers the CPU can write to where the GPU reads them. It is uploaded
	 * whole to a storage buffer when a session that draws it ends, if it has changed. The
	 * upload cycles the buffer, so sessions still in flight keep reading what they had.
	 *
	 * Needs the device set by SdlGpuBackend::setDevice().
	 */

	class SdlGpuRastermap : public GpuRastermap
	{
		friend class SdlGpuBackend;

	public:

		//.____ Creation __________________________________________

		static SdlGpuRastermap_p	create(const Blueprint& blueprint);

		//.____ Identification __________________________________________

		const TypeInfo& typeInfo(void) const override;
		const static TypeInfo   TYPEINFO;

	protected:

		SdlGpuRastermap(const Blueprint& bp);
		~SdlGpuRastermap();

		float *		_allocBuffer( size_t bytes ) override;
		void		_commitBuffer() override;

		void		_contentUpdated() override;
		void		_samplesUpdated(int sampleBegin, int sampleEnd) override;
		void		_edgeColorsUpdated() override;
		void		_colorsUpdated(int begin, int end) override;

		// For SdlGpuBackend: has the content uploaded, if changed, and the buffer the shaders read.

		void			_recordUpload( SdlGpuContext::BufferUploads& uploads );
		SDL_GPUBuffer *	_buffer() const { return m_pBuffer; }

		std::vector<float>	m_content;				// What GpuRastermap fills in.
		std::vector<float>	m_newContent;			// Between _allocBuffer() and _commitBuffer().
		bool				m_bChanged = true;		// m_content has changed since uploaded.

		SDL_GPUBuffer *		m_pBuffer = nullptr;	// The size of m_content.
	};

} // namespace wax
#endif // WAX_SDLGPURASTERMAP_DOT_H
