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
#include <wax_vulkanrastermap.h>
#include <wax_base.h>

namespace wax
{

	const TypeInfo VulkanRastermap::TYPEINFO = { "VulkanRastermap", &GpuRastermap::TYPEINFO };

	//____ create() ______________________________________________________________

	VulkanRastermap_p	VulkanRastermap::create(const Blueprint& blueprint)
	{
		if (!_validateBlueprint(blueprint))
			return nullptr;

		return VulkanRastermap_p(new VulkanRastermap(blueprint));
	}

	//____ constructor ___________________________________________________________

	VulkanRastermap::VulkanRastermap(const Blueprint& bp) : GpuRastermap(bp)
	{
		// Without a buffer VulkanBackend draws nothing for the rastermap.

		if( !VulkanContext::isReady() )
		{
			Base::throwError(ErrorLevel::Error, ErrorCode::FailedPrerequisite,
				"No Vulkan device set. VulkanBackend::setDevice() must be called before any rastermap is created.",
				this, &TYPEINFO, __func__, __FILE__, __LINE__);
			return;
		}

		_createContent();
	}

	//____ destructor ____________________________________________________________

	VulkanRastermap::~VulkanRastermap()
	{
		VulkanContext::destroyLater( m_buffer );
		VulkanContext::destroyLater( m_newBuffer );
	}

	//____ typeInfo() ____________________________________________________________

	const TypeInfo& VulkanRastermap::typeInfo(void) const
	{
		return TYPEINFO;
	}

	//____ _allocBuffer() ________________________________________________________
	//
	//TODO: There is one buffer and two frames in flight, so importing samples can change what
	// the GPU is still reading for the previous frame, as for VulkanEdgemap.

	float * VulkanRastermap::_allocBuffer( size_t bytes )
	{
		VulkanContext::destroyLater( m_newBuffer );

		if( !VulkanContext::createBuffer( bytes, VK_BUFFER_USAGE_STORAGE_BUFFER_BIT, VulkanContext::Memory::HostWrite, m_newBuffer ) )
		{
			if( !VulkanContext::isDeviceLost() )
				Base::throwError(ErrorLevel::Error, ErrorCode::RenderFailure, "Failed to create buffer for rastermap.",
					this, &TYPEINFO, __func__, __FILE__, __LINE__);

			return nullptr;
		}

		return (float*) m_newBuffer.pMapped;
	}

	//____ _commitBuffer() _______________________________________________________

	void VulkanRastermap::_commitBuffer()
	{
		VulkanContext::destroyLater( m_buffer );		// The GPU may still be reading it.

		m_buffer = m_newBuffer;
		m_newBuffer = VulkanContext::Buffer();
	}

} // namespace wax
