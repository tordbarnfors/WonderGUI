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
#include <wax_c_streamsplitter.h>
#include <wax_streamsplitter.h>

using namespace wax;

inline StreamSplitter* getPtr(wax_obj obj) {
	return static_cast<StreamSplitter*>(reinterpret_cast<Object*>(obj));
}

wax_obj wax_createStreamSplitter()
{
	auto p = StreamSplitter::create();
	if( !p )
		return nullptr;

	p->retain();
	return p.rawPtr();
}

wax_obj wax_createStreamSplitterWithOutputs(wax_component output1, wax_component output2)
{
	StreamSink_p pSink1(reinterpret_cast<Object*>(output1.object), *reinterpret_cast<StreamSink*>(output1.pInterface));
	StreamSink_p pSink2(reinterpret_cast<Object*>(output2.object), *reinterpret_cast<StreamSink*>(output2.pInterface));

	auto p = StreamSplitter::create( { pSink1, pSink2 });
	if( !p )
		return nullptr;

	p->retain();
	return p.rawPtr();
}

wax_component wax_getStreamSplitterInput(wax_obj streamSplitter)
{
	auto p = getPtr(streamSplitter);
	return { static_cast<Object*>(p), &p->input };
}

void wax_clearStreamSplitterOutputs(wax_obj streamSplitter)
{
	getPtr(streamSplitter)->clearOutputs();

}

void wax_addStreamSplitterOutput(wax_obj streamSplitter, wax_component output)
{
	StreamSink_p pSink(reinterpret_cast<Object*>(output.object), *reinterpret_cast<StreamSink*>(output.pInterface));
	getPtr(streamSplitter)->addOutput(pSink);

}

void wax_removeStreamSplitterOutput(wax_obj streamSplitter, wax_component output)
{
	StreamSink_p pSink(reinterpret_cast<Object*>(output.object), *reinterpret_cast<StreamSink*>(output.pInterface));
	getPtr(streamSplitter)->removeOutput(pSink);
}
