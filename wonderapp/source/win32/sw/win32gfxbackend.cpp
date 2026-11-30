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

#include <win32gfxbackend.h>

#include <wondergui.h>

#include <wax_softkernels_default.h>
#include <wax_softsurfacefactory.h>
#include <wax_softedgemapfactory.h>
#include <wax_softrastermapfactory.h>
#include <wax_softbackend.h>

using namespace wg;

//____ initGfxBackend() _______________________________________________________

void initGfxBackend()
{
	auto pFactory = wax::SoftSurfaceFactory::create();
	Base::setDefaultSurfaceFactory(pFactory);

	auto pBackend = wax::SoftBackend::create();

	addDefaultSoftKernels(pBackend);

	auto pGfxDevice = wg::GfxDeviceGen2::create(pBackend);
	Base::setDefaultDevice(pGfxDevice);

	auto pEdgemapFactory = wax::SoftEdgemapFactory::create();
	Base::setDefaultEdgemapFactory(pEdgemapFactory);
	Base::setDefaultRastermapFactory(wax::SoftRastermapFactory::create());

	Base::setDefaultWarpmapFactory(pBackend->warpmapFactory());
}

//____ exitGfxBackend() _______________________________________________________

void exitGfxBackend()
{
}

//____ updateGfxBackend() _____________________________________________________

void updateGfxBackend()
{
}
