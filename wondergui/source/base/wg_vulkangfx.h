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

#ifndef WG_VULKANGFX_DOT_H
#define WG_VULKANGFX_DOT_H
#pragma once

#include <wax_vulkanbackend.h>
#include <wax_vulkancontext.h>
#include <wax_vulkanedgemap.h>
#include <wax_vulkanedgemapfactory.h>
#include <wax_vulkansurface.h>
#include <wax_vulkansurfacefactory.h>
#include <wax_vulkanwarpmap.h>
#include <wax_vulkanwarpmapfactory.h>

#include <wg_wax.h>

//____ vulkangfx _____________________________________________________________
//
// Brings the Wax extension vulkangfx (Vulkan) into the wg namespace,
// so its classes can be used as wg::VulkanBackend etc.
//
// The project must also link the extension and have its folder among its
// include paths. Internal helpers of the extension are left out.

namespace wg
{

	//____ wax_vulkanbackend.h ___________________________________________________

	using wax::VulkanBackend_p;
	using wax::VulkanBackend_wp;
	using wax::VulkanBackend;

	//____ wax_vulkancontext.h ___________________________________________________

	using wax::VulkanContext;

	//____ wax_vulkanedgemap.h ___________________________________________________

	using wax::VulkanEdgemap_p;
	using wax::VulkanEdgemap_wp;
	using wax::VulkanEdgemap;

	//____ wax_vulkanedgemapfactory.h ____________________________________________

	using wax::VulkanEdgemapFactory_p;
	using wax::VulkanEdgemapFactory_wp;
	using wax::VulkanEdgemapFactory;

	//____ wax_vulkansurface.h ___________________________________________________

	using wax::VulkanSurface_p;
	using wax::VulkanSurface_wp;
	using wax::VulkanSurface;

	//____ wax_vulkansurfacefactory.h ____________________________________________

	using wax::VulkanSurfaceFactory_p;
	using wax::VulkanSurfaceFactory_wp;
	using wax::VulkanSurfaceFactory;

	//____ wax_vulkanwarpmap.h ___________________________________________________

	using wax::VulkanWarpmap_p;
	using wax::VulkanWarpmap_wp;
	using wax::VulkanWarpmap;

	//____ wax_vulkanwarpmapfactory.h ____________________________________________

	using wax::VulkanWarpmapFactory_p;
	using wax::VulkanWarpmapFactory_wp;
	using wax::VulkanWarpmapFactory;
}

#endif //WG_VULKANGFX_DOT_H
