#include "edgemapfile.h"

#include <wondergui.h>
#include <wax_softedgemapfactory.h>
#include <wax_device_gen2.h>
#include <wax_softbackend.h>
#include <wax_softkernels_default.h>
#include <wax_softsurface.h>
#include <wax_edgemap.h>
#include <wax_edgemapfigure.h>
#include <wax_edgemapreader.h>
#include <wax_edgemapwriter.h>
#include <wax_edgemapfileinspector.h>
#include <wax_tinttools.h>
#include <wax_deltafilter.h>
#include <wax_lzcompression.h>
#include <wax_rlecompression.h>
#include <wax_c.h>
#include <wax_c_object.h>

#include <algorithm>
#include <cmath>
#include <cstring>
#include <sstream>
#include <vector>

using namespace wg;
using namespace wax;

/*
	Edgemap files: edgemaps written by EdgemapWriter and read by EdgemapReader are the same as
	those written, with whatever filter and compressors, the file is laid out as
	wax_edgemapfileheader.h says, and damaged files are refused without reading outside them.
*/

namespace
{
	//____ figureEdgemap() ____________________________________________________
	// An edgemap of Layout::Complex with four colors, two of them Tints.

	Edgemap_p figureEdgemap(EdgemapFactory* pFactory)
	{
		auto pFigure = EdgemapFigure::create(WGBP(EdgemapFigure, _.axis = Axis::X, _.factory = pFactory));

		const CoordSPX triangle[3] = { { 64 * 5, 64 * 70 }, { 64 * 90, 64 * 10 + 17 }, { 64 * 60 + 33, 64 * 95 } };

		pFigure->addEllipse({ 64 * 3 + 20, 64 * 4, 64 * 80, 64 * 50 + 9 }, Color(4096, 200, 200, 4096));
		pFigure->addRing({ 64 * 20, 64 * 30 + 5, 64 * 70, 64 * 60 }, 64 * 6, Color(200, 4096, 200, 3000));
		pFigure->addPolygon(3, triangle, Color(200, 200, 4096, 4096));
		pFigure->addRect({ 64 * 40 + 13, 64 * 40, 64 * 30, 64 * 12 }, Color(1000, 1000, 1000, 2000));
		pFigure->generate();

		Edgemap_p pEdgemap = pFigure->edgemap();

		const Tint_p pLinear = Tint::create({ { 0.f, Color(4096, 4096, 4096, 4096) }, { 0.5f, Color(4096, 500, 3000, 2500) }, { 1.f, Color(200, 200, 1500, 4096) } }, { 0, 0 }, { 1, 1 });
		const Tint_p pRadial = Tint::create(WGBP(Tint, _.shape = TintShape::Radial, _.spread = TintSpread::Reflect, _.stops = { { 0.f, Color(4096, 4096, 4096, 4096) }, { 1.f, Color(4096, 1000, 200, 800) } }));

		pEdgemap->setTint(1, pLinear);
		pEdgemap->setTint(3, Tint::mix(pLinear, pRadial, 0.3f));
		return pEdgemap;
	}

	//____ simpleEdgemap() ____________________________________________________
	// An edgemap of Layout::Simple with three edges and two colors, samples outside it too.

	Edgemap_p simpleEdgemap(EdgemapFactory* pFactory, bool bTiling)
	{
		auto pEdgemap = pFactory->createEdgemap(WGBP(Edgemap, _.colors = 2, _.edges = 3, _.layout = Edgemap::Layout::Simple, _.size = { 60, 40 }, _.tiling = bTiling));

		const int nSamples = pEdgemap->nbSamples();
		std::vector<spx> samples(nSamples * 3);

		for (int i = 0; i < nSamples; i++)
		{
			const spx middle = spx(64 * 30 + 64 * 40 * std::sin(i * 0.3));
			samples[i * 3] = middle - 64 * 5 - (i % 7);
			samples[i * 3 + 1] = middle;
			samples[i * 3 + 2] = middle + 64 * 2 + (i % 3) * 21;
		}

		pEdgemap->importSamples(samples.data(), 0, 3, 0, nSamples, 1, 3);
		pEdgemap->setColor(0, Color(4096, 2000, 100, 4096));
		pEdgemap->setColor(1, Color(10, 20, 30, 40));
		pEdgemap->setEdgeColor(0, 2);
		pEdgemap->setEdgeColor(1, 0);
		pEdgemap->setEdgeColor(2, 1);
		return pEdgemap;
	}

	//____ tintBytes() ________________________________________________________

	std::vector<uint8_t> tintBytes(const Tint* pTint)
	{
		std::vector<uint8_t> bytes(TintTools::c_maxSerializedTintBytes);
		bytes.resize(TintTools::serializeTint(pTint, bytes.data()));
		return bytes;
	}

	//____ sameEdgemap() ______________________________________________________
	// The same blueprint, colors, Tints, render edges and content.

	bool sameEdgemap(Edgemap* pA, Edgemap* pB)
	{
		if (!pA || !pB || pA->pixelSize() != pB->pixelSize() || pA->axis() != pB->axis() || pA->layout() != pB->layout() || pA->isTiling() != pB->isTiling() ||
			pA->nbColors() != pB->nbColors() || pA->rowEdges() != pB->rowEdges() || pA->renderEdges() != pB->renderEdges() || pA->hasTints() != pB->hasTints())
			return false;

		for (int i = 0; i < pA->nbColors(); i++)
		{
			if (pA->colors()[i] != pB->colors()[i] || tintBytes(pA->tints()[i]) != tintBytes(pB->tints()[i]))
				return false;
		}

		const Edgemap::Content a = pA->content(), b = pB->content();

		auto same = [](const void* p1, int n1, const void* p2, int n2, int bytes) { return n1 == n2 && (n1 == 0 || std::memcmp(p1, p2, size_t(n1) * bytes) == 0); };

		return same(a.pRows, a.nRows, b.pRows, b.nRows, 4) && same(a.pBands, a.nBands, b.pBands, b.nBands, 8) &&
			same(a.pPositions, a.nPositions, b.pPositions, b.nPositions, 4) && same(a.pEdgeColors, a.nEdgeColors, b.pEdgeColors, b.nEdgeColors, 1);
	}

	//____ writers() __________________________________________________________
	// Writers of all kinds: plain, filtered and compressed in different ways.

	std::vector<EdgemapWriter_p> writers()
	{
		Compressor_p pLZ = LZCompressor::create();
		Compressor_p pRLE = RLECompressor::create(WGBP(RLECompressor, _.primSize = 4));
		Filter_p pDelta = DeltaFilter::create();
		Filter_p pDelta1 = DeltaFilter::create(WGBP(DeltaFilter, _.primSize = 1));
		Filter_p pDelta2 = DeltaFilter::create(WGBP(DeltaFilter, _.groupBytes = false, _.primSize = 2));

		return {
			EdgemapWriter::create(),
			EdgemapWriter::create(WGBP(EdgemapWriter, _.positionFilter = pDelta)),
			EdgemapWriter::create(WGBP(EdgemapWriter, _.positionCompressor = pLZ, _.positionFilter = pDelta)),
			EdgemapWriter::create(WGBP(EdgemapWriter, _.bandCompressor = pLZ, _.colorIndexCompressor = pLZ, _.extrasCompressor = pLZ, _.paletteCompressor = pLZ,
									   _.positionCompressor = pLZ, _.rowCompressor = pLZ, _.tintCompressor = pLZ)),
			EdgemapWriter::create(WGBP(EdgemapWriter, _.bandCompressor = pRLE, _.paletteCompressor = pRLE, _.positionCompressor = pRLE, _.rowCompressor = pRLE)),
			EdgemapWriter::create(WGBP(EdgemapWriter, _.bandFilter = pDelta, _.colorIndexFilter = pDelta1, _.extrasFilter = pDelta1, _.paletteFilter = pDelta2,
									   _.positionFilter = pDelta, _.rowFilter = pDelta, _.tintFilter = pDelta)),
			EdgemapWriter::create(WGBP(EdgemapWriter, _.bandCompressor = pLZ, _.bandFilter = pDelta, _.colorIndexCompressor = pLZ, _.colorIndexFilter = pDelta1,
									   _.extrasCompressor = pLZ, _.extrasFilter = pDelta1, _.paletteCompressor = pLZ, _.paletteFilter = pDelta2,
									   _.positionCompressor = pLZ, _.positionFilter = pDelta, _.rowCompressor = pLZ, _.rowFilter = pDelta, _.tintCompressor = pLZ, _.tintFilter = pDelta))
		};
	}

	//____ ReverseFilter / ReverseUnfilter ____________________________________
	// A filter as an application can have: the bytes backwards, after one that says so. With
	// bShrink it leaves that one and more out, which filters may not.

	const uint32_t c_reverseToken = wax::Util::makeEndianSpecificToken('R', 'E', 'V', 'S');

	class ReverseFilter : public Filter
	{
	public:
		ReverseFilter(bool bShrink) : m_bShrink(bShrink) {}

		uint32_t idToken() const override { return c_reverseToken; }
		int maxFilteredSize(int unfilteredSize) override { return unfilteredSize + 1; }

		int filter(void* pDest, const void* pBegin, const void* pEnd) override
		{
			auto p = (uint8_t*) pDest;
			*p++ = 'R';
			std::reverse_copy((const uint8_t*) pBegin, (const uint8_t*) pEnd, p);
			const int bytes = int((const uint8_t*) pEnd - (const uint8_t*) pBegin);
			return m_bShrink ? bytes - 1 : bytes + 1;
		}

		bool	m_bShrink;
	};

	class ReverseUnfilter : public Unfilter
	{
	public:
		uint32_t idToken() const override { return c_reverseToken; }
		int maxFilteredSize(int unfilteredSize) override { return unfilteredSize + 1; }

		int unfilter(void* pDest, int destSize, const void* pBegin, const void* pEnd) override
		{
			const int bytes = int((const uint8_t*) pEnd - (const uint8_t*) pBegin) - 1;
			if (bytes < 0 || bytes > destSize || *(const uint8_t*) pBegin != 'R')
				return -1;
			std::reverse_copy((const uint8_t*) pBegin + 1, (const uint8_t*) pEnd, (uint8_t*) pDest);
			return bytes;
		}
	};

	//____ readU16() / readI32() ______________________________________________
	// Little-endian, whatever the machine.

	int readU16(const uint8_t* p) { return p[0] | (p[1] << 8); }
	int32_t readI32(const uint8_t* p) { return int32_t(uint32_t(p[0]) | (uint32_t(p[1]) << 8) | (uint32_t(p[2]) << 16) | (uint32_t(p[3]) << 24)); }

	void writeI32(uint8_t* p, int32_t value) { for (int i = 0; i < 4; i++) p[i] = uint8_t(uint32_t(value) >> (i * 8)); }

	//____ ErrorCounter _______________________________________________________

	struct ErrorCounter
	{
		ErrorCounter() : pOldHandler(wax::Base::errorHandler()) { wax::Base::setErrorHandler([this](wax::Error&) { nErrors++; }); }
		~ErrorCounter() { wax::Base::setErrorHandler(pOldHandler); }

		std::function<void(wax::Error&)>	pOldHandler;
		int									nErrors = 0;
	};
}

//____ Constructor ____________________________________________________________

EdgemapFileTest::EdgemapFileTest()
{
	ADD_TEST(complexTest);
	ADD_TEST(simpleTest);
	ADD_TEST(headerTest);
	ADD_TEST(streamTest);
	ADD_TEST(filterTest);
	ADD_TEST(edgeColorsTest);
	ADD_TEST(axisTest);
	ADD_TEST(damagedTest);
	ADD_TEST(inspectorTest);
	ADD_TEST(cApiTest);
}

EdgemapFileTest::~EdgemapFileTest()
{
}

//____ complexTest() __________________________________________________________
//
// An edgemap of Layout::Complex, with Tints, some edges not drawn and extra data, read back
// the same with every kind of writer, by the factory of the reader or the default one.

bool EdgemapFileTest::complexTest(std::ostream& output)
{
	auto pFactory = SoftEdgemapFactory::create();
	auto pEdgemap = figureEdgemap(pFactory);

	TEST_ASSERT(pEdgemap && pEdgemap->nbColors() == 4 && pEdgemap->hasTints() && pEdgemap->nbBands() > 0);

	pEdgemap->setRenderEdges(5);

	const char extra[] = "Extra data of the application.";
	auto pReader = EdgemapReader::create(WGBP(EdgemapReader, _.factory = pFactory));

	for (auto& pWriter : writers())
	{
		auto pBlob = pWriter->writeEdgemapToBlob(pEdgemap, sizeof(extra), extra);
		TEST_ASSERT(pBlob != nullptr);

		auto pRead = pReader->readEdgemapFromBlob(pBlob);
		TEST_ASSERT(sameEdgemap(pEdgemap, pRead));
		TEST_ASSERT(pRead->maxEdges() == pEdgemap->maxEdges() && pRead->nbBands() == pEdgemap->nbBands() && pRead->nbEdges() == pEdgemap->nbEdges());

		// Extra data is at the end, its bytes in the header.

		auto p = (const uint8_t*) pBlob->data();
		const int extraBytes = readI32(p + 32);
		TEST_ASSERT(extraBytes > 0 && extraBytes % 4 == 0 && extraBytes < int(pBlob->size()));
	}

	// Without a factory, by the default one.

	auto pBlob = EdgemapWriter::create()->writeEdgemapToBlob(pEdgemap);
	auto pRead = EdgemapReader::create()->readEdgemapFromBlob(pBlob);
	TEST_ASSERT(sameEdgemap(pEdgemap, pRead));

	// An edgemap without content, and one with no Tints, all edges drawn.

	auto pEmpty = pFactory->createEdgemap(WGBP(Edgemap, _.size = { 7, 3 }));
	TEST_ASSERT(sameEdgemap(pEmpty, pReader->readEdgemapFromBlob(EdgemapWriter::create()->writeEdgemapToBlob(pEmpty))));

	pEdgemap->setColor(1, Color(1, 2, 3, 4));					// Flat again.
	pEdgemap->setColor(3, Color(4096, 0, 4096, 0));
	pEdgemap->setRenderEdges(255);
	TEST_ASSERT(!pEdgemap->hasTints());

	for (auto& pWriter : writers())
		TEST_ASSERT(sameEdgemap(pEdgemap, pReader->readEdgemapFromBlob(pWriter->writeEdgemapToBlob(pEdgemap))));

	return true;
}

//____ simpleTest() ___________________________________________________________
//
// Edgemaps of Layout::Simple, tiling and not, with samples outside the edgemap.

bool EdgemapFileTest::simpleTest(std::ostream& output)
{
	auto pFactory = SoftEdgemapFactory::create();
	auto pReader = EdgemapReader::create(WGBP(EdgemapReader, _.factory = pFactory));

	for (bool bTiling : { false, true })
	{
		auto pEdgemap = simpleEdgemap(pFactory, bTiling);
		pEdgemap->setRenderEdges(2);

		for (auto& pWriter : writers())
		{
			auto pRead = pReader->readEdgemapFromBlob(pWriter->writeEdgemapToBlob(pEdgemap));
			TEST_ASSERT(sameEdgemap(pEdgemap, pRead));
			TEST_ASSERT(std::memcmp(pRead->samples(0), pEdgemap->samples(0), sizeof(spx) * pEdgemap->nbSamples() * 3) == 0);
		}
	}

	return true;
}

//____ headerTest() ___________________________________________________________
//
// The file as wax_edgemapfileheader.h has it: little-endian, as much of the header as its last
// section with data needs, the data of each section after it in order, padded to four bytes.

bool EdgemapFileTest::headerTest(std::ostream& output)
{
	auto pFactory = SoftEdgemapFactory::create();
	auto pComplex = figureEdgemap(pFactory);
	auto pSimple = simpleEdgemap(pFactory, false);
	auto pWriter = EdgemapWriter::create();

	const char extra[] = "x";

	struct Case
	{
		Edgemap*	pEdgemap;
		int			extraBytes;
		int			headerBytes;
	};

	std::vector<Case> cases = { { pSimple, 0, 96 }, { pSimple, 1, 160 }, { pComplex, 1, 160 } };

	for (const Case& c : cases)
	{
		auto pBlob = pWriter->writeEdgemapToBlob(c.pEdgemap, c.extraBytes, extra);
		auto p = (const uint8_t*) pBlob->data();

		TEST_ASSERT(std::memcmp(p, "WEDG", 4) == 0 && readU16(p + 4) == 1 && readU16(p + 6) == c.headerBytes);
		TEST_ASSERT(readI32(p + 36) == c.pEdgemap->pixelSize().w && readI32(p + 40) == c.pEdgemap->pixelSize().h);
		TEST_ASSERT(p[44] == uint8_t(c.pEdgemap->layout()) && p[47] == 255);

		const int entryBytes[7] = { 4, 1, 8, 4, 8, 0, 1 };		// Tints differ.

		int total = 0;
		for (int i = 0; i < 7; i++)
		{
			const int bytes = readI32(p + 8 + i * 4);
			TEST_ASSERT(bytes % 4 == 0);
			TEST_ASSERT(c.headerBytes >= 48 + (i + 1) * 16 || bytes == 0);

			if (c.headerBytes >= 48 + (i + 1) * 16)
			{
				const uint8_t* pSection = p + 48 + i * 16;
				const int dataBytes = readI32(pSection) * entryBytes[i];

				TEST_ASSERT(std::memcmp(pSection + 4, "NONE", 4) == 0 && std::memcmp(pSection + 8, "NONE", 4) == 0);
				TEST_ASSERT(entryBytes[i] == 0 || (bytes == ((dataBytes + 3) & ~3) && pSection[14] == bytes - dataBytes));
			}
			total += bytes;
		}

		TEST_ASSERT(c.headerBytes + total == int(pBlob->size()));

		if (c.extraBytes)
			TEST_ASSERT(std::memcmp(p + c.headerBytes + total - readI32(p + 32), extra, c.extraBytes) == 0);
	}

	// The palette of the simple one, little-endian int16 b, g, r, a, right after the positions
	// and color index.

	{
		auto pBlob = pWriter->writeEdgemapToBlob(pSimple);
		auto p = (const uint8_t*) pBlob->data();
		const uint8_t* pPalette = p + 96 + readI32(p + 8) + readI32(p + 12);
		const uint8_t second[8] = { 30, 0, 20, 0, 10, 0, 40, 0 };
		TEST_ASSERT(readI32(p + 48) == pSimple->nbSamples() * 3 && readI32(p + 64) == 3 && readI32(p + 80) == 2 && p[46] == 3);
		TEST_ASSERT(std::memcmp(pPalette + 8, second, 8) == 0);
		TEST_ASSERT(readI32(p + 96) == pSimple->samples(0)[0]);
	}

	// Tints make the header 144 bytes, rows and bands 128.

	{
		auto pBlob = pWriter->writeEdgemapToBlob(pComplex);
		TEST_ASSERT(readU16((const uint8_t*) pBlob->data() + 6) == 144);

		pComplex->setColor(1, Color::Red);
		pComplex->setColor(3, Color::Green);
		pBlob = pWriter->writeEdgemapToBlob(pComplex);
		TEST_ASSERT(readU16((const uint8_t*) pBlob->data() + 6) == 128);
	}

	return true;
}

//____ streamTest() ___________________________________________________________
//
// Files after each other in a stream are read one by one, each to its end.

bool EdgemapFileTest::streamTest(std::ostream& output)
{
	auto pFactory = SoftEdgemapFactory::create();
	auto pComplex = figureEdgemap(pFactory);
	auto pSimple = simpleEdgemap(pFactory, true);
	auto pReader = EdgemapReader::create(WGBP(EdgemapReader, _.factory = pFactory));

	const char extra[] = "Some extra data, of an odd length";

	for (auto& pWriter : writers())
	{
		std::stringstream stream;

		TEST_ASSERT(pWriter->writeEdgemapToStream(stream, pComplex, sizeof(extra), extra));
		TEST_ASSERT(pWriter->writeEdgemapToStream(stream, pSimple));
		TEST_ASSERT(pWriter->writeEdgemapToStream(stream, pComplex));

		TEST_ASSERT(sameEdgemap(pComplex, pReader->readEdgemapFromStream(stream)));
		TEST_ASSERT(sameEdgemap(pSimple, pReader->readEdgemapFromStream(stream)));
		TEST_ASSERT(sameEdgemap(pComplex, pReader->readEdgemapFromStream(stream)));

		ErrorCounter errors;
		TEST_ASSERT(pReader->readEdgemapFromStream(stream) == nullptr && errors.nErrors == 1);
	}

	return true;
}

//____ filterTest() ___________________________________________________________
//
// Sections filtered by DeltaFilter compress to less than without it, also those of edgemaps with
// lists shared in ways the generators don't make are read back the same, and filters can be of
// our own.

bool EdgemapFileTest::filterTest(std::ostream& output)
{
	auto pFactory = SoftEdgemapFactory::create();
	auto pReader = EdgemapReader::create(WGBP(EdgemapReader, _.factory = pFactory));
	Compressor_p pLZ = LZCompressor::create();
	Filter_p pDelta = DeltaFilter::create();
	auto pPlain = EdgemapWriter::create();
	auto pCompressed = EdgemapWriter::create(WGBP(EdgemapWriter, _.positionCompressor = pLZ));
	auto pFiltered = EdgemapWriter::create(WGBP(EdgemapWriter, _.positionCompressor = pLZ, _.positionFilter = pDelta));

	auto positionBytes = [](const Blob* pBlob) { return readI32((const uint8_t*) pBlob->data() + 8); };

	for (Edgemap_p pEdgemap : { figureEdgemap(pFactory), simpleEdgemap(pFactory, false) })
	{
		auto pBlob = pFiltered->writeEdgemapToBlob(pEdgemap);
		TEST_ASSERT(positionBytes(pBlob) * 2 < positionBytes(pPlain->writeEdgemapToBlob(pEdgemap)));
		TEST_ASSERT(positionBytes(pBlob) * 3 < positionBytes(pCompressed->writeEdgemapToBlob(pEdgemap)) * 2);
		TEST_ASSERT(std::memcmp((const uint8_t*) pBlob->data() + 52, "DLTALZWG", 8) == 0);
		TEST_ASSERT(sameEdgemap(pEdgemap, pReader->readEdgemapFromBlob(pBlob)));
	}

	// Content imported as it is: bands that share lists out of order, a band of another number
	// of edges, an empty row, positions no band has and positions far apart.

	auto pEdgemap = pFactory->createEdgemap(WGBP(Edgemap, _.colors = 3, _.size = { 200, 4 }));

	const uint32_t rows[4] = { (0 << 8) | 2, 0, (2 << 8) | 1, (3 << 8) | 1 };
	const uint32_t bands[8] = {							// Where the top list is, then colors, edges and height - 1.
		10, 0u | (2u << 18) | (31u << 26),				// Top at 10, bottom at 12, half a row.
		12, 2u | (2u << 18) | (31u << 26),				// Top at 12, shared with the bottom of the one before.
		0, 4u | (3u << 18) | (63u << 26),				// Top at 0, three edges.
		6, 7u | (1u << 18) | (63u << 26)				// Top at 6, one edge. Positions 8 and 9 have no band.
	};
	const spx positions[16] = { 100, 6400, 12800, 0, 12799, 64, 5000, 5001, 999, 1, 640, 700, 3200, 3300, 64 * 200, 0 };
	const uint8_t colors[8] = { 1, 2, 0, 3, 1, 1, 2, 3 };

	Edgemap::Content content;
	content.pRows = rows;
	content.nRows = 4;
	content.pBands = bands;
	content.nBands = 4;
	content.pPositions = positions;
	content.nPositions = 16;
	content.pEdgeColors = colors;
	content.nEdgeColors = 8;

	TEST_ASSERT(pEdgemap->importContent(content));

	for (auto& pWriter : writers())
		TEST_ASSERT(sameEdgemap(pEdgemap, pReader->readEdgemapFromBlob(pWriter->writeEdgemapToBlob(pEdgemap))));

	// A filter of our own, read only once Base has its Unfilter, and one that makes data smaller.

	{
		const char extra[] = "extra";
		Filter_p pReverse(new ReverseFilter(false)), pShrink(new ReverseFilter(true));
		auto pBlob = EdgemapWriter::create(WGBP(EdgemapWriter, _.bandCompressor = pLZ, _.bandFilter = pReverse, _.extrasFilter = pReverse, _.positionFilter = pReverse))->writeEdgemapToBlob(pEdgemap, sizeof(extra), extra);
		auto pInspector = EdgemapFileInspector::create(pBlob);

		ErrorCounter errors;
		TEST_ASSERT(pInspector && pInspector->isSectionFiltered(EdgemapFileInspector::Section::Bands));
		TEST_ASSERT(pReader->readEdgemapFromBlob(pBlob) == nullptr && errors.nErrors == 1);
		TEST_ASSERT(pInspector->extraData() == nullptr && errors.nErrors == 2);

		wax::Base::addUnfilter(Unfilter_p(new ReverseUnfilter()));
		TEST_ASSERT(sameEdgemap(pEdgemap, pReader->readEdgemapFromBlob(pBlob)));
		TEST_ASSERT(std::memcmp(pInspector->extraData()->data(), extra, sizeof(extra)) == 0 && errors.nErrors == 2);

		TEST_ASSERT(EdgemapWriter::create(WGBP(EdgemapWriter, _.positionFilter = pShrink))->writeEdgemapToBlob(pEdgemap) == nullptr && errors.nErrors == 3);
	}

	return true;
}

//____ edgeColorsTest() _______________________________________________________
//
// An edge with a color beyond those of the edgemap has none right of it. It is kept as it is
// in a file, and drawn as if it was 0.

bool EdgemapFileTest::edgeColorsTest(std::ostream& output)
{
	auto pFactory = SoftEdgemapFactory::create();
	auto pReader = EdgemapReader::create(WGBP(EdgemapReader, _.factory = pFactory));

	auto pBackend = SoftBackend::create();
	addDefaultSoftKernels(pBackend);
	auto pDevice = GfxDeviceGen2::create(pBackend);

	const uint32_t rows[2] = { 1, 1 };
	const uint32_t bands[2] = { 0, (2u << 18) | (63u << 26) };
	const spx positions[4] = { 64 * 2, 64 * 5, 64 * 2, 64 * 5 };
	const uint8_t colors[2] = { 1, 200 };

	Edgemap::Content content;
	content.pRows = rows;
	content.nRows = 2;
	content.pBands = bands;
	content.nBands = 1;
	content.pPositions = positions;
	content.nPositions = 4;
	content.pEdgeColors = colors;
	content.nEdgeColors = 2;

	auto pComplex = pFactory->createEdgemap(WGBP(Edgemap, _.size = { 8, 2 }));
	auto pSimple = pFactory->createEdgemap(WGBP(Edgemap, _.edges = 2, _.layout = Edgemap::Layout::Simple, _.size = { 8, 2 }));

	const spx samples[2] = { 64 * 2, 64 * 5 };
	for (int i = 0; i < 3; i++)
		pSimple->importSamples(samples, 0, 2, i, i + 1, 1, 2);

	TEST_ASSERT(pComplex->importContent(content) && pSimple->setEdgeColor(0, 1) && pSimple->setEdgeColor(1, 200) && !pSimple->setEdgeColor(1, 256));

	for (Edgemap* pEdgemap : { pComplex.rawPtr(), pSimple.rawPtr() })
	{
		pEdgemap->setColor(0, Color::White);

		auto pRead = pReader->readEdgemapFromBlob(EdgemapWriter::create()->writeEdgemapToBlob(pEdgemap));
		TEST_ASSERT(sameEdgemap(pEdgemap, pRead));

		auto pCanvas = SoftSurface::create(WGBP(Surface, _.size = { 8, 2 }, _.format = PixelFormat::ARGB_8, _.canvas = true));

		pDevice->beginRender();
		pDevice->beginCanvasUpdate(pCanvas);
		pDevice->fill(Color::Black);
		pDevice->drawEdgemap({ 0, 0 }, pRead);
		pDevice->endCanvasUpdate();
		pDevice->endRender();

		auto buffer = pCanvas->allocPixelBuffer();
		pCanvas->pushPixels(buffer);
		for (int x = 0; x < 8; x++)
			TEST_ASSERT(buffer.pixels[x * 4] == (x >= 2 && x < 5 ? 255 : 0));
		pCanvas->freePixelBuffer(buffer);
	}

	return true;
}

//____ axisTest() _____________________________________________________________
//
// Edgemaps with Axis::Y, which is bit 1 of the flags: read back with their axis, their size as
// seen and a row for each column.

bool EdgemapFileTest::axisTest(std::ostream& output)
{
	auto pFactory = SoftEdgemapFactory::create();
	auto pReader = EdgemapReader::create(WGBP(EdgemapReader, _.factory = pFactory));

	auto pX = figureEdgemap(pFactory);
	const SizeI size = pX->pixelSize();
	TEST_ASSERT(pX->axis() == Axis::X && size.w != size.h);

	auto pComplex = pFactory->createEdgemap(WGBP(Edgemap, _.axis = Axis::Y, _.colors = pX->nbColors(), _.size = { size.h, size.w }));
	pComplex->setColors(0, pX->nbColors(), pX->colors());
	pComplex->setTints(0, pX->nbColors(), pX->tints());
	TEST_ASSERT(pComplex->importContent(pX->content()));

	std::vector<Edgemap_p> edgemaps = { pComplex };

	for (bool bTiling : { false, true })
	{
		auto p = pFactory->createEdgemap(WGBP(Edgemap, _.axis = Axis::Y, _.edges = 1, _.layout = Edgemap::Layout::Simple, _.size = { 30, 9 }, _.tiling = bTiling));
		TEST_ASSERT(p->nbSamples() == (bTiling ? 30 : 31));

		for (int i = 0; i < p->nbSamples(); i++)
		{
			const spx sample = (i * 37) % (9 * 64);
			p->importSamples(&sample, 0, 1, i, i + 1);
		}
		edgemaps.push_back(p);
	}

	for (Edgemap* pEdgemap : { edgemaps[0].rawPtr(), edgemaps[1].rawPtr(), edgemaps[2].rawPtr() })
	{
		for (auto& pWriter : writers())
		{
			auto pBlob = pWriter->writeEdgemapToBlob(pEdgemap);
			auto p = (const uint8_t*) pBlob->data();
			TEST_ASSERT(p[45] == (pEdgemap->isTiling() ? 3 : 2) && readI32(p + 36) == pEdgemap->pixelSize().w && readI32(p + 40) == pEdgemap->pixelSize().h);

			auto pRead = pReader->readEdgemapFromBlob(pBlob);
			TEST_ASSERT(sameEdgemap(pEdgemap, pRead) && pRead->axis() == Axis::Y);

			const Edgemap::Blueprint bp = EdgemapFileInspector::create(pBlob)->edgemapBlueprint();
			TEST_ASSERT(bp.axis == Axis::Y && bp.size == pEdgemap->pixelSize());
		}
	}

	return true;
}

//____ damagedTest() __________________________________________________________
//
// Files cut short, with bytes changed, or not as the header says, are refused with an error,
// or read if they still hold an edgemap, without reading or writing outside what they have.
// Only files without compression are changed at random, see KNOWN_ISSUES.md.

bool EdgemapFileTest::damagedTest(std::ostream& output)
{
	auto pFactory = SoftEdgemapFactory::create();
	auto pReader = EdgemapReader::create(WGBP(EdgemapReader, _.factory = pFactory));
	auto pComplex = figureEdgemap(pFactory);
	auto pSimple = simpleEdgemap(pFactory, false);

	const char extra[] = "extra";

	std::vector<Blob_p> files;
	for (Edgemap* pEdgemap : { pComplex.rawPtr(), pSimple.rawPtr() })
	{
		files.push_back(EdgemapWriter::create()->writeEdgemapToBlob(pEdgemap, sizeof(extra), extra));
		files.push_back(writers()[5]->writeEdgemapToBlob(pEdgemap, sizeof(extra), extra));		// All sections filtered, none compressed.
	}

	ErrorCounter errors;

	for (auto& pFile : files)
	{
		const int size = int(pFile->size());
		std::vector<char> data((const char*) pFile->data(), (const char*) pFile->data() + size);

		// Cut short anywhere: refused, each with an error.

		for (int bytes = 0; bytes < size; bytes++)
		{
			std::vector<char> cut(data.begin(), data.begin() + bytes);			// A buffer of its own, so that reading beyond it shows with a sanitizer.
			const int errorsBefore = errors.nErrors;
			TEST_ASSERT(pReader->readEdgemapFromMemory(cut.data(), bytes) == nullptr && errors.nErrors > errorsBefore);
		}

		// Bytes changed at random: read or refused, but nothing goes wrong.

		uint32_t random = 12345;
		auto next = [&random]() { random = random * 1103515245 + 12345; return random >> 8; };

		for (int round = 0; round < 3000; round++)
		{
			std::vector<char> changed = data;
			const int nChanges = 1 + next() % 4;

			for (int i = 0; i < nChanges; i++)
			{
				const int at = next() % (round < 1500 ? std::min(size, 160) : size);		// The header half of the time.
				changed[at] = char(next());
			}

			auto pRead = pReader->readEdgemapFromMemory(changed.data(), size);

			if (pRead)
				TEST_ASSERT(pRead->nbColors() > 0);
		}
	}

	// Particular ways of not being as the header says.

	auto refused = [&](const std::vector<char>& data) {
		const int errorsBefore = errors.nErrors;
		return pReader->readEdgemapFromMemory(data.data(), int(data.size())) == nullptr && errors.nErrors > errorsBefore;
	};

	const std::vector<char> plain((const char*) files[0]->data(), (const char*) files[0]->data() + files[0]->size());
	TEST_ASSERT(pReader->readEdgemapFromMemory(plain.data(), int(plain.size())) != nullptr);

	auto changed = [&](int offset, int32_t value) { std::vector<char> data = plain; writeI32((uint8_t*) data.data() + offset, value); return data; };
	auto changed8 = [&](int offset, uint8_t value) { std::vector<char> data = plain; data[offset] = char(value); return data; };

	TEST_ASSERT(refused(changed8(0, 'X')));										// Identifier.
	TEST_ASSERT(refused(changed8(4, 2)));										// Version.
	TEST_ASSERT(refused(changed8(6, 100)));										// Header bytes.
	TEST_ASSERT(refused(changed8(6, 112)));										// A section left out that has data.
	TEST_ASSERT(refused(changed(8, readI32((const uint8_t*) plain.data() + 8) + 4)));	// More positions than there are.
	TEST_ASSERT(refused(changed(36, 0)));										// Width.
	TEST_ASSERT(refused(changed(40, readI32((const uint8_t*) plain.data() + 40) + 1)));		// Height, not as many rows.
	TEST_ASSERT(refused(changed8(44, 2)));										// Layout.
	TEST_ASSERT(refused(changed8(45, 0x04)));									// A flag there is none of.
	TEST_ASSERT(refused(changed8(45, 0x02)));									// The other axis, with as many rows as it was high.
	TEST_ASSERT(refused(changed(48, readI32((const uint8_t*) plain.data() + 48) + 1)));		// Positions not as many as their bytes.
	TEST_ASSERT(refused(changed(52, 0x41544C44)));								// Filtered by DeltaFilter, which the positions aren't.
	TEST_ASSERT(refused(changed(52, 0x5A5A5A5A)));								// A filter nobody knows.
	TEST_ASSERT(refused(changed(56, 0x5A5A5A5A)));								// A compression nobody knows.
	TEST_ASSERT(refused(changed(80, 0)));										// No colors.
	TEST_ASSERT(refused(changed(128, 3)));										// Tints, not as many as colors.

	// A color beyond 4096.

	{
		auto p = (const uint8_t*) plain.data();
		const int headerBytes = readU16(p + 6);
		std::vector<char> data = plain;
		writeI32((uint8_t*) data.data() + headerBytes + readI32(p + 8) + readI32(p + 12), 4097);
		TEST_ASSERT(refused(data));
	}

	return true;
}

//____ inspectorTest() ________________________________________________________
//
// What EdgemapFileInspector tells of a file is what was written: the blueprint, render edges,
// where each section is and how it is stored, and the extra data, decompressed.

bool EdgemapFileTest::inspectorTest(std::ostream& output)
{
	using Section = EdgemapFileInspector::Section;

	auto pFactory = SoftEdgemapFactory::create();
	auto pComplex = figureEdgemap(pFactory);
	auto pSimple = simpleEdgemap(pFactory, true);

	pComplex->setRenderEdges(7);

	const char extra[] = "Extra data that is the same over and over, over and over, over and over.";

	for (Edgemap* pEdgemap : { pComplex.rawPtr(), pSimple.rawPtr() })
	{
		int writer = 0;
		for (auto& pWriter : writers())
		{
			auto pBlob = pWriter->writeEdgemapToBlob(pEdgemap, sizeof(extra), extra);
			auto pInspector = EdgemapFileInspector::create(pBlob);
			TEST_ASSERT(pInspector != nullptr);

			const Edgemap::Blueprint bp = pInspector->edgemapBlueprint();
			TEST_ASSERT(bp.size == pEdgemap->pixelSize() && bp.colors == pEdgemap->nbColors() && bp.layout == pEdgemap->layout() &&
						bp.edges == pEdgemap->rowEdges() && bp.tiling == pEdgemap->isTiling());
			TEST_ASSERT(pInspector->renderEdges() == pEdgemap->renderEdges() && pInspector->hasTints() == pEdgemap->hasTints() && pInspector->versionNumber() == 1);
			TEST_ASSERT(pInspector->maxEdges() == (pEdgemap->layout() == Edgemap::Layout::Simple ? pEdgemap->rowEdges() : pEdgemap->maxEdges()));
			TEST_ASSERT(pInspector->fileBytes() == int(pBlob->size()));

			// Sections one after another, each padded, the last one ending the file.

			const Edgemap::Content content = pEdgemap->content();
			const bool bSimple = pEdgemap->layout() == Edgemap::Layout::Simple;

			TEST_ASSERT(pInspector->sectionOffset(Section::Positions) == pInspector->header().headerBytes);
			for (int i = 0; i < 6; i++)
			{
				const int bytes = pInspector->sectionBytes(Section(i));
				TEST_ASSERT(pInspector->sectionOffset(Section(i + 1)) == pInspector->sectionOffset(Section(i)) + ((bytes + 3) & ~3));
			}
			TEST_ASSERT(pInspector->sectionOffset(Section::ExtraData) + ((pInspector->sectionBytes(Section::ExtraData) + 3) & ~3) == pInspector->fileBytes());

			TEST_ASSERT(pInspector->sectionEntries(Section::Positions) == (bSimple ? pEdgemap->nbSamples() * pEdgemap->rowEdges() : content.nPositions));
			TEST_ASSERT(pInspector->sectionEntries(Section::ColorIndex) == content.nEdgeColors && pInspector->sectionEntries(Section::Palette) == pEdgemap->nbColors());
			TEST_ASSERT(pInspector->sectionEntries(Section::Rows) == (bSimple ? 0 : content.nRows) && pInspector->sectionEntries(Section::Bands) == (bSimple ? 0 : content.nBands));
			TEST_ASSERT(pInspector->sectionEntries(Section::Tints) == (pEdgemap->hasTints() ? pEdgemap->nbColors() : 0));

			TEST_ASSERT(pInspector->isSectionFiltered(Section::Positions) == (writer == 1 || writer == 2 || writer >= 5) && pInspector->isSectionFiltered(Section::Palette) == (writer >= 5));
			TEST_ASSERT(pInspector->isSectionCompressed(Section::Positions) == (writer >= 2 && writer != 5) && pInspector->isExtraDataCompressed() == (writer == 3 || writer == 6));
			TEST_ASSERT(pInspector->sectionBytes(Section::ExtraData) == (writer == 3 || writer >= 5 ? pInspector->sectionBytes(Section::ExtraData) : int(sizeof(extra))));

			// The extra data, decompressed, also from the file in memory.

			auto pExtra = pInspector->extraData();
			TEST_ASSERT(pExtra && pExtra->size() == int(sizeof(extra)) && std::memcmp(pExtra->data(), extra, sizeof(extra)) == 0);
			TEST_ASSERT(pInspector->extraDataBytes() == int(sizeof(extra)) && pInspector->extraDataOffset() == pInspector->sectionOffset(Section::ExtraData));

			auto pInMemory = EdgemapFileInspector::create(pBlob->data(), int(pBlob->size()));
			pExtra = pInMemory ? pInMemory->extraData() : nullptr;
			TEST_ASSERT(pExtra && std::memcmp(pExtra->data(), extra, sizeof(extra)) == 0);

			writer++;
		}
	}

	// No extra data, and files that are not as they should be.

	auto pPlain = EdgemapWriter::create()->writeEdgemapToBlob(pComplex);
	TEST_ASSERT(EdgemapFileInspector::create(pPlain)->extraData() == nullptr);

	{
		ErrorCounter errors;
		TEST_ASSERT(EdgemapFileInspector::create(pPlain->data(), int(pPlain->size()) - 1) == nullptr && errors.nErrors == 1);
		TEST_ASSERT(EdgemapFileInspector::create(pPlain->data(), 40) == nullptr && errors.nErrors == 2);
		TEST_ASSERT(EdgemapFileInspector::create(nullptr) == nullptr && errors.nErrors == 3);
	}

	// A compression without a Decompressor: inspected, but neither read nor decompressed.

	{
		auto pBlob = EdgemapWriter::create()->writeEdgemapToBlob(pComplex, sizeof(extra), extra);
		auto p = (uint8_t*) pBlob->data();
		std::memcpy(p + 48 + 6 * 16 + 8, "ZZZZ", 4);

		ErrorCounter errors;
		auto pInspector = EdgemapFileInspector::create(pBlob);
		TEST_ASSERT(pInspector && pInspector->isExtraDataCompressed() && errors.nErrors == 0);
		TEST_ASSERT(pInspector->extraData() == nullptr && errors.nErrors == 1);
		TEST_ASSERT(EdgemapReader::create()->readEdgemapFromBlob(pBlob) == nullptr && errors.nErrors == 2);
	}

	return true;
}

//____ cApiTest() _____________________________________________________________

bool EdgemapFileTest::cApiTest(std::ostream& output)
{
	auto handle = [](Object* pObject) { return (wax_obj) pObject; };

	auto pFactory = SoftEdgemapFactory::create();
	auto pEdgemap = figureEdgemap(pFactory);

	wax_deltaFilterBP filterBP = { 1, 4 };
	wax_obj filter = wax_createDeltaFilter(&filterBP);
	wax_obj compressor = wax_createLZCompressor();
	TEST_ASSERT(filter != nullptr && compressor != nullptr);

	wax_edgemapWriterBP writerBP = {};
	writerBP.positionCompressor = compressor;
	writerBP.positionFilter = filter;
	writerBP.rowFilter = filter;
	wax_obj writer = wax_createEdgemapWriter(&writerBP);
	wax_release(filter);
	wax_release(compressor);

	const char extra[] = "C";
	wax_obj blob = wax_writeEdgemapToBlob(writer, handle(pEdgemap), sizeof(extra), extra);
	TEST_ASSERT(blob != nullptr);

	auto pBlob = static_cast<Blob*>(reinterpret_cast<Object*>(blob));
	TEST_ASSERT(std::memcmp((const char*) pBlob->data() + 52, "DLTALZWG", 8) == 0);

	wax_edgemapReaderBP readerBP = { handle(pFactory) };
	wax_obj reader = wax_createEdgemapReader(&readerBP);

	wax_obj inspector = wax_createEdgemapFileInspectorFromBlob(blob);
	TEST_ASSERT(inspector != nullptr);

	const wax_edgemapBP bp = wax_edgemapFileBlueprint(inspector);
	TEST_ASSERT(bp.colors == pEdgemap->nbColors() && bp.size.w == pEdgemap->pixelSize().w && bp.size.h == pEdgemap->pixelSize().h && bp.layout == WAX_EDGEMAPLAYOUT_COMPLEX && bp.axis == WAX_AXIS_X && wax_edgemapAxis(handle(pEdgemap)) == WAX_AXIS_X);
	TEST_ASSERT(wax_edgemapFileBytes(inspector) == int(pBlob->size()) && wax_isEdgemapFileSectionFiltered(inspector, WAX_EDGEMAPFILESECTION_POSITIONS));
	TEST_ASSERT(wax_edgemapFileSectionEntries(inspector, WAX_EDGEMAPFILESECTION_PALETTE) == pEdgemap->nbColors());

	wax_obj extraBlob = wax_edgemapFileExtraData(inspector);
	TEST_ASSERT(extraBlob && std::memcmp(static_cast<Blob*>(reinterpret_cast<Object*>(extraBlob))->data(), extra, sizeof(extra)) == 0);
	wax_release(extraBlob);
	wax_obj fromBlob = wax_readEdgemapFromBlob(reader, blob);
	wax_obj fromMemory = wax_readEdgemapFromMemory(reader, (const char*) pBlob->data(), int(pBlob->size()));

	TEST_ASSERT(sameEdgemap(pEdgemap, static_cast<Edgemap*>(reinterpret_cast<Object*>(fromBlob))));
	TEST_ASSERT(sameEdgemap(pEdgemap, static_cast<Edgemap*>(reinterpret_cast<Object*>(fromMemory))));

	wax_release(fromBlob);
	wax_release(fromMemory);
	wax_release(inspector);
	wax_release(blob);
	wax_release(reader);
	wax_release(writer);
	return true;
}
