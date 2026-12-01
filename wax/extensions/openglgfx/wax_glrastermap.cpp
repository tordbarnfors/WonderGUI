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
#include <wax_glrastermap.h>
#include <wax_base.h>

#include <cstring>

namespace wax
{

	const TypeInfo GlRastermap::TYPEINFO = { "GlRastermap", &GpuRastermap::TYPEINFO };


	//____ create() ______________________________________________________________

	GlRastermap_p	GlRastermap::create(const Blueprint& blueprint)
	{
		if (!_validateBlueprint(blueprint))
			return nullptr;

		return GlRastermap_p(new GlRastermap(blueprint));
	}

	//____ constructor ___________________________________________________________

	GlRastermap::GlRastermap(const Blueprint& bp) : GpuRastermap(bp)
	{
		GLint oldTexture;
		glGetIntegerv(GL_TEXTURE_BINDING_BUFFER, &oldTexture);

		glGenBuffers(1, &m_bufferId);
		glGenTextures(1, &m_textureId);

		// A buffer only exists once it has been bound.

		glBindBuffer(GL_TEXTURE_BUFFER, m_bufferId);
		glBindBuffer(GL_TEXTURE_BUFFER, 0);

		glBindTexture(GL_TEXTURE_BUFFER, m_textureId);
		glTexBuffer(GL_TEXTURE_BUFFER, GL_RGBA32F, m_bufferId);
		glBindTexture(GL_TEXTURE_BUFFER, GLuint(oldTexture));

		_createContent();
	}

	//____ destructor ____________________________________________________________

	GlRastermap::~GlRastermap()
	{
		glDeleteTextures( 1, &m_textureId );
		glDeleteBuffers(1, &m_bufferId);
	}

	//____ typeInfo() ____________________________________________________________

	const TypeInfo& GlRastermap::typeInfo(void) const
	{
		return TYPEINFO;
	}

	//____ _allocBuffer() ________________________________________________________

	float * GlRastermap::_allocBuffer( size_t bytes )
	{
		m_newContent.assign(bytes / sizeof(float), 0.f);
		return m_newContent.data();
	}

	//____ _commitBuffer() _______________________________________________________

	void GlRastermap::_commitBuffer()
	{
		m_content.swap(m_newContent);		// Keeps where the content is, which GpuRastermap points at.
		m_newContent.clear();
		m_newContent.shrink_to_fit();
		m_bChanged = true;
	}

	//____ what has changed ______________________________________________________

	void GlRastermap::_contentUpdated()
	{
		GpuRastermap::_contentUpdated();
		m_bChanged = true;
	}

	void GlRastermap::_samplesUpdated(int sampleBegin, int sampleEnd)
	{
		GpuRastermap::_samplesUpdated(sampleBegin, sampleEnd);
		m_bChanged = true;
	}

	void GlRastermap::_edgeColorsUpdated()
	{
		GpuRastermap::_edgeColorsUpdated();
		m_bChanged = true;
	}

	void GlRastermap::_colorsUpdated(int begin, int end)
	{
		GpuRastermap::_colorsUpdated(begin, end);
		m_bChanged = true;
	}

	//____ _upload() _____________________________________________________________
	//
	// Called by GlBackend when it renders a draw that reads the rastermap, which is when the content
	// should be read, see the Wax design. The whole of it, as most changes touch most of it.

	void GlRastermap::_upload()
	{
		if (!m_bChanged)
			return;

		glBindBuffer(GL_TEXTURE_BUFFER, m_bufferId);
		glBufferData(GL_TEXTURE_BUFFER, GLsizeiptr(m_content.size() * sizeof(float)), m_content.data(), GL_DYNAMIC_DRAW);
		glBindBuffer(GL_TEXTURE_BUFFER, 0);

		m_bChanged = false;
	}

} // namespace wax

