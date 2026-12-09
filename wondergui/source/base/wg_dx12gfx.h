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

#ifndef WG_DX12GFX_DOT_H
#define WG_DX12GFX_DOT_H
#pragma once

#include <wax_dx12backend.h>
#include <wax_dx12edgemap.h>
#include <wax_dx12edgemapfactory.h>
#include <wax_dx12surface.h>
#include <wax_dx12surfacefactory.h>
#include <wax_dx12warpmap.h>
#include <wax_dx12warpmapfactory.h>

#include <wg_wax.h>

//____ dx12gfx _______________________________________________________________
//
// Brings the Wax extension dx12gfx (DirectX 12) into the wg namespace,
// so its classes can be used as wg::DX12Backend etc.
//
// The project must also link the extension and have its folder among its
// include paths. Internal helpers of the extension are left out.

namespace wg
{

	//____ wax_dx12backend.h _____________________________________________________

	using wax::DX12Backend_p;
	using wax::DX12Backend_wp;
	using wax::DX12Backend;

	//____ wax_dx12edgemap.h _____________________________________________________

	using wax::DX12Edgemap_p;
	using wax::DX12Edgemap_wp;
	using wax::DX12Edgemap;

	//____ wax_dx12edgemapfactory.h ______________________________________________

	using wax::DX12EdgemapFactory_p;
	using wax::DX12EdgemapFactory_wp;
	using wax::DX12EdgemapFactory;

	//____ wax_dx12surface.h _____________________________________________________

	using wax::DX12Surface_p;
	using wax::DX12Surface_wp;
	using wax::DX12Surface;

	//____ wax_dx12surfacefactory.h ______________________________________________

	using wax::DX12SurfaceFactory_p;
	using wax::DX12SurfaceFactory_wp;
	using wax::DX12SurfaceFactory;

	//____ wax_dx12warpmap.h _____________________________________________________

	using wax::DX12Warpmap_p;
	using wax::DX12Warpmap_wp;
	using wax::DX12Warpmap;

	//____ wax_dx12warpmapfactory.h ______________________________________________

	using wax::DX12WarpmapFactory_p;
	using wax::DX12WarpmapFactory_wp;
	using wax::DX12WarpmapFactory;
}

#endif //WG_DX12GFX_DOT_H
