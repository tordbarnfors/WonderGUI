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
#include <wax_c_edgemapfileinspector.h>
#include <wax_edgemapfileinspector.h>

using namespace wax;

inline EdgemapFileInspector* getPtr(wax_obj obj) {
	return static_cast<EdgemapFileInspector*>(reinterpret_cast<Object*>(obj));
}

static wax_obj retained( Object * pObject )
{
	if( !pObject )
		return nullptr;

	pObject->retain();
	return static_cast<Object*>(pObject);
}

wax_obj wax_createEdgemapFileInspector( const void * pData, int nBytes )
{
	return retained( EdgemapFileInspector::create(pData, nBytes) );
}

wax_obj wax_createEdgemapFileInspectorFromBlob( wax_obj blob )
{
	return retained( EdgemapFileInspector::create(static_cast<Blob*>(reinterpret_cast<Object*>(blob))) );
}

wax_edgemapBP wax_edgemapFileBlueprint( wax_obj edgemapFileInspector )
{
	const Edgemap::Blueprint bp = getPtr(edgemapFileInspector)->edgemapBlueprint();

	wax_edgemapBP out;
	out.colors = bp.colors;
	out.edges = bp.edges;
	out.layout = (wax_edgemapLayout) bp.layout;
	out.size.w = bp.size.w;
	out.size.h = bp.size.h;
	out.tiling = bp.tiling;
	return out;
}

wax_gfxFlip wax_edgemapFileFlip( wax_obj edgemapFileInspector )
{
	return (wax_gfxFlip) getPtr(edgemapFileInspector)->flip();
}

int wax_edgemapFileRenderEdges( wax_obj edgemapFileInspector )
{
	return getPtr(edgemapFileInspector)->renderEdges();
}

int wax_edgemapFileMaxEdges( wax_obj edgemapFileInspector )
{
	return getPtr(edgemapFileInspector)->maxEdges();
}

int wax_edgemapFileBytes( wax_obj edgemapFileInspector )
{
	return getPtr(edgemapFileInspector)->fileBytes();
}

int wax_edgemapFileSectionOffset( wax_obj edgemapFileInspector, wax_edgemapFileSection section )
{
	return getPtr(edgemapFileInspector)->sectionOffset( (EdgemapFileInspector::Section) section );
}

int wax_edgemapFileSectionBytes( wax_obj edgemapFileInspector, wax_edgemapFileSection section )
{
	return getPtr(edgemapFileInspector)->sectionBytes( (EdgemapFileInspector::Section) section );
}

int wax_edgemapFileSectionEntries( wax_obj edgemapFileInspector, wax_edgemapFileSection section )
{
	return getPtr(edgemapFileInspector)->sectionEntries( (EdgemapFileInspector::Section) section );
}

int wax_isEdgemapFileSectionFiltered( wax_obj edgemapFileInspector, wax_edgemapFileSection section )
{
	return getPtr(edgemapFileInspector)->isSectionFiltered( (EdgemapFileInspector::Section) section );
}

int wax_isEdgemapFileSectionCompressed( wax_obj edgemapFileInspector, wax_edgemapFileSection section )
{
	return getPtr(edgemapFileInspector)->isSectionCompressed( (EdgemapFileInspector::Section) section );
}

wax_obj wax_edgemapFileExtraData( wax_obj edgemapFileInspector )
{
	return retained( getPtr(edgemapFileInspector)->extraData() );
}
