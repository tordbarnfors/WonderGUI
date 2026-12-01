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
#include <wax_sdlgpurastermap.h>
#include <wax_base.h>

namespace wax
{

	const TypeInfo SdlGpuRastermap::TYPEINFO = { "SdlGpuRastermap", &GpuRastermap::TYPEINFO };

	//____ create() ______________________________________________________________

	SdlGpuRastermap_p	SdlGpuRastermap::create(const Blueprint& blueprint)
	{
		if (!_validateBlueprint(blueprint))
			return nullptr;

		return SdlGpuRastermap_p(new SdlGpuRastermap(blueprint));
	}

	//____ constructor ___________________________________________________________

	SdlGpuRastermap::SdlGpuRastermap(const Blueprint& bp) : GpuRastermap(bp)
	{
		// Without a buffer SdlGpuBackend draws nothing for the rastermap.

		if( !SdlGpuContext::isReady() )
		{
			Base::throwError(ErrorLevel::Error, ErrorCode::FailedPrerequisite,
				"No SDL_GPU device set. SdlGpuBackend::setDevice() must be called before any rastermap is created.",
				this, &TYPEINFO, __func__, __FILE__, __LINE__);
			return;
		}

		_createContent();
	}

	//____ destructor ____________________________________________________________

	SdlGpuRastermap::~SdlGpuRastermap()
	{
		if( m_pBuffer && SdlGpuContext::device() )
			SDL_ReleaseGPUBuffer( SdlGpuContext::device(), m_pBuffer );		// Once the GPU is done with it.
	}

	//____ typeInfo() ____________________________________________________________

	const TypeInfo& SdlGpuRastermap::typeInfo(void) const
	{
		return TYPEINFO;
	}

	//____ _allocBuffer() ________________________________________________________

	float * SdlGpuRastermap::_allocBuffer( size_t bytes )
	{
		m_newContent.assign(bytes / sizeof(float), 0.f);
		return m_newContent.data();
	}

	//____ _commitBuffer() _______________________________________________________
	//
	// A buffer of the new size, which SDL_GPU keeps for the GPU as long as it reads the old one.

	void SdlGpuRastermap::_commitBuffer()
	{
		m_content.swap(m_newContent);		// Keeps where the content is, which GpuRastermap points at.
		m_newContent.clear();
		m_newContent.shrink_to_fit();
		m_bChanged = true;

		SDL_GPUDevice * pDevice = SdlGpuContext::device();

		if( m_pBuffer )
			SDL_ReleaseGPUBuffer( pDevice, m_pBuffer );

		SDL_GPUBufferCreateInfo info = {};
		info.usage = SDL_GPU_BUFFERUSAGE_GRAPHICS_STORAGE_READ;
		info.size = uint32_t(m_content.size() * sizeof(float));

		m_pBuffer = SDL_CreateGPUBuffer( pDevice, &info );
		WAX_SDL_CHECK( m_pBuffer != nullptr, "Creating the buffer of a rastermap" );
	}

	//____ what has changed ______________________________________________________

	void SdlGpuRastermap::_contentUpdated()
	{
		GpuRastermap::_contentUpdated();
		m_bChanged = true;
	}

	void SdlGpuRastermap::_samplesUpdated(int sampleBegin, int sampleEnd)
	{
		GpuRastermap::_samplesUpdated(sampleBegin, sampleEnd);
		m_bChanged = true;
	}

	void SdlGpuRastermap::_edgeColorsUpdated()
	{
		GpuRastermap::_edgeColorsUpdated();
		m_bChanged = true;
	}

	void SdlGpuRastermap::_colorsUpdated(int begin, int end)
	{
		GpuRastermap::_colorsUpdated(begin, end);
		m_bChanged = true;
	}

	//____ _recordUpload() _______________________________________________________
	//
	// The whole of it, as most changes touch most of it.

	void SdlGpuRastermap::_recordUpload( SdlGpuContext::BufferUploads& uploads )
	{
		if( !m_bChanged || !m_pBuffer )
			return;

		uploads.add( m_pBuffer, 0, m_content.data(), uint32_t(m_content.size() * sizeof(float)), true );
		m_bChanged = false;
	}

} // namespace wax
