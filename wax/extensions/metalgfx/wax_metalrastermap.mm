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
#include <wax_metalrastermap.h>
#include <wax_metalbackend.h>
#include <wax_base.h>

namespace wax
{

const TypeInfo MetalRastermap::TYPEINFO = { "MetalRastermap", &GpuRastermap::TYPEINFO };

//____ create() ______________________________________________________________

MetalRastermap_p	MetalRastermap::create( const Blueprint& blueprint )
{
	if( !_validateBlueprint(blueprint) )
		return nullptr;

	return MetalRastermap_p( new MetalRastermap(blueprint) );
}

//____ constructor ___________________________________________________________

MetalRastermap::MetalRastermap(const Blueprint& bp) : GpuRastermap(bp)
{
	// Without a buffer MetalBackend draws nothing for the rastermap.

	if( MetalBackend::s_metalDevice == nil )
	{
		Base::throwError(ErrorLevel::Error, ErrorCode::FailedPrerequisite,
			"No Metal device set. MetalBackend::setMetalDevice() must be called before any rastermap is created.",
			this, &TYPEINFO, __func__, __FILE__, __LINE__);
		return;
	}

	_createContent();
}

//____ destructor ____________________________________________________________

MetalRastermap::~MetalRastermap()
{
	[m_buffer release];
	[m_newBuffer release];
}

//____ typeInfo() ____________________________________________________________

const TypeInfo& MetalRastermap::typeInfo(void) const
{
	return TYPEINFO;
}

//____ _allocBuffer() ________________________________________________________

float * MetalRastermap::_allocBuffer( size_t bytes )
{
	[m_newBuffer release];

	m_newBuffer = [MetalBackend::s_metalDevice newBufferWithLength:bytes options:MTLResourceStorageModeShared];
	return m_newBuffer ? (float *) [m_newBuffer contents] : nullptr;
}

//____ _commitBuffer() _______________________________________________________
//
// Command buffers that have encoded the old buffer keep it until they are done with it.

void MetalRastermap::_commitBuffer()
{
	[m_buffer release];

	m_buffer = m_newBuffer;
	m_newBuffer = nil;
}

} // namespace wax
