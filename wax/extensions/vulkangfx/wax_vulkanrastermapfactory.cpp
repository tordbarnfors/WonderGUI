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
#include <wax_vulkanrastermapfactory.h>
#include <wax_vulkanrastermap.h>

namespace wax
{

	const TypeInfo VulkanRastermapFactory::TYPEINFO = { "VulkanRastermapFactory", &RastermapFactory::TYPEINFO };

	//____ typeInfo() _________________________________________________________

	const TypeInfo& VulkanRastermapFactory::typeInfo(void) const
	{
		return TYPEINFO;
	}

	//____ createRastermap() __________________________________________________

	Rastermap_p VulkanRastermapFactory::createRastermap(const Rastermap::Blueprint& blueprint)
	{
		return VulkanRastermap::create(blueprint);
	}
}
