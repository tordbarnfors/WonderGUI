#include "filter.h"

#include <wondergui.h>

#include <cstring>
#include <vector>

using namespace wg;
using namespace wax;

/*
	Filters: DeltaFilter writes what wax_deltafilter.h says, DeltaUnfilter makes it what it was
	again whatever the data and refuses what it can't, and Base finds Unfilters by their token.
*/

namespace
{
	using Bytes = std::vector<uint8_t>;

	//____ filter() / unfilter() ______________________________________________
	// Buffers of just the size needed, so that writing beyond them shows with a sanitizer.

	Bytes filter(Filter* pFilter, const Bytes& data)
	{
		Bytes room(pFilter->maxFilteredSize(int(data.size())));
		const int bytes = pFilter->filter(room.data(), data.data(), data.data() + data.size());
		if (bytes < 0 || bytes > int(room.size()))
			return {};
		room.resize(bytes);
		return room;
	}

	int unfilter(const Bytes& filtered, Bytes& dest)
	{
		return DeltaUnfilter::create()->unfilter(dest.data(), int(dest.size()), filtered.data(), filtered.data() + filtered.size());
	}

	DeltaFilter_p deltaFilter(int primSize, bool bGroup)
	{
		return DeltaFilter::create(WGBP(DeltaFilter, _.groupBytes = bGroup, _.primSize = primSize));
	}

	//____ XorUnfilter _________________________________________________________
	// An Unfilter of our own, only to be found.

	const uint32_t c_xorToken = wax::Util::makeEndianSpecificToken('X', 'O', 'R', '1');

	class XorUnfilter : public Unfilter
	{
	public:
		uint32_t idToken() const override { return c_xorToken; }
		int maxFilteredSize(int unfilteredSize) override { return unfilteredSize; }
		int unfilter(void*, int, const void*, const void*) override { return -1; }
	};

	struct ErrorCounter
	{
		ErrorCounter() : pOldHandler(wax::Base::errorHandler()) { wax::Base::setErrorHandler([this](wax::Error&) { nErrors++; }); }
		~ErrorCounter() { wax::Base::setErrorHandler(pOldHandler); }

		std::function<void(wax::Error&)>	pOldHandler;
		int									nErrors = 0;
	};
}

//____ Constructor ____________________________________________________________

FilterTest::FilterTest()
{
	ADD_TEST(formatTest);
	ADD_TEST(roundtripTest);
	ADD_TEST(damagedTest);
	ADD_TEST(lookupTest);
}

FilterTest::~FilterTest()
{
}

//____ formatTest() ___________________________________________________________
//
// Filtered data byte by byte, little-endian and zigzag coded, grouped and not, with a tail.

bool FilterTest::formatTest(std::ostream& output)
{
	const Bytes data = { 0x10, 0x01, 0x0F, 0x01, 0x0F, 0x02, 0x77 };		// 0x0110, 0x010F, 0x020F and a byte more.

	// Differences are 0x0110, -1 and 0x0100: 0x0220, 0x0001 and 0x0200 zigzag coded.

	TEST_ASSERT(filter(deltaFilter(2, false), data) == Bytes({ 2, 0, 1, 0x20, 0x02, 0x01, 0x00, 0x00, 0x02, 0x77 }));
	TEST_ASSERT(filter(deltaFilter(2, true), data) == Bytes({ 2, 1, 1, 0x20, 0x01, 0x00, 0x02, 0x00, 0x02, 0x77 }));

	// Three curves interleaved far apart: predicted three back, as all blocks but the start say.

	Bytes curves;
	for (int i = 0; i < 96; i++)
	{
		const uint32_t value = (i % 3) * 1000000 + (i / 3) * 5;
		for (int k = 0; k < 4; k++)
			curves.push_back(uint8_t(value >> (k * 8)));
	}

	auto pDefault = DeltaFilter::create();
	TEST_ASSERT(pDefault->primSize() == 4 && pDefault->isGroupingBytes());

	const Bytes filtered = filter(pDefault, curves);
	TEST_ASSERT(filtered.size() == 2 + 3 + curves.size());
	TEST_ASSERT(filtered[0] == 4 && filtered[1] == 1 && filtered[2] == 3 && filtered[3] == 3 && filtered[4] == 3);
	for (int i = 3; i < 96; i++)
		TEST_ASSERT(filtered[5 + i] == 10 && filtered[5 + 96 + i] == 0 && filtered[5 + 192 + i] == 0 && filtered[5 + 288 + i] == 0);

	ErrorCounter errors;
	TEST_ASSERT(deltaFilter(3, true) == nullptr && deltaFilter(0, true) == nullptr && errors.nErrors == 2);

	return true;
}

//____ roundtripTest() ________________________________________________________
//
// Any data of any size, also not a whole number of primitives, unfilters to what it was and
// never takes less than it did or more than maxFilteredSize() says.

bool FilterTest::roundtripTest(std::ostream& output)
{
	uint32_t random = 4711;
	auto next = [&random]() { random = random * 1103515245 + 12345; return random >> 8; };

	for (int primSize : { 1, 2, 4 })
	{
		for (bool bGroup : { false, true })
		{
			auto pFilter = deltaFilter(primSize, bGroup);

			for (int kind = 0; kind < 3; kind++)						// Noise, extremes and something smooth.
			{
				for (int size = 0; size < 600; size += (size < 140 ? 1 : 37))
				{
					Bytes data(size);
					for (int i = 0; i < size; i++)
						data[i] = kind == 0 ? uint8_t(next()) : kind == 1 ? ((next() & 1) ? 0xFF : ((next() & 1) ? 0x80 : 0)) : uint8_t((i % 12) * 20 + i / 12);

					const Bytes filtered = filter(pFilter, data);
					TEST_ASSERT(filtered.size() >= data.size() + 2);

					Bytes back(size);
					TEST_ASSERT(unfilter(filtered, back) == size && back == data);

					// Too little room is refused.

					if (size > 0)
					{
						Bytes small(size - 1);
						TEST_ASSERT(unfilter(filtered, small) == -1);
					}
				}
			}
		}
	}

	return true;
}

//____ damagedTest() __________________________________________________________
//
// Filtered data cut short or changed is refused or unfilters to something, within the room given.

bool FilterTest::damagedTest(std::ostream& output)
{
	uint32_t random = 99;
	auto next = [&random]() { random = random * 1103515245 + 12345; return random >> 8; };

	for (int primSize : { 1, 2, 4 })
	{
		Bytes data(403);
		for (auto& byte : data)
			byte = uint8_t(next());

		const Bytes filtered = filter(deltaFilter(primSize, true), data);

		for (size_t size = 0; size < filtered.size(); size++)
		{
			Bytes cut(filtered.begin(), filtered.begin() + size), dest(data.size());
			TEST_ASSERT(unfilter(cut, dest) < int(data.size()));
		}

		for (int round = 0; round < 2000; round++)
		{
			Bytes changed = filtered, dest(data.size());
			for (int i = 0; i < 3; i++)
				changed[next() % (round & 1 ? 16 : changed.size())] = uint8_t(next());
			TEST_ASSERT(unfilter(changed, dest) <= int(data.size()));
		}

		Bytes changed = filtered, dest(data.size());
		changed[0] = 3;													// Size of primitives.
		TEST_ASSERT(unfilter(changed, dest) == -1);
		changed = filtered;
		changed[1] = 2;													// A flag there is none of.
		TEST_ASSERT(unfilter(changed, dest) == -1);
		changed = filtered;
		changed[2] = 0;													// A lag of 0.
		TEST_ASSERT(unfilter(changed, dest) == -1);
	}

	return true;
}

//____ lookupTest() ___________________________________________________________

bool FilterTest::lookupTest(std::ostream& output)
{
	TEST_ASSERT(wax::Base::getUnfilter(DeltaFilter::ID_TOKEN) != nullptr);
	TEST_ASSERT(wax::Base::getUnfilter(DeltaFilter::ID_TOKEN) == wax::Base::getUnfilter(DeltaUnfilter::ID_TOKEN));
	TEST_ASSERT(wax::Base::getUnfilter(c_xorToken) == nullptr);

	StrongPtr<XorUnfilter> pXor(new XorUnfilter());
	wax::Base::addUnfilter(pXor);
	TEST_ASSERT(wax::Base::getUnfilter(c_xorToken) == pXor);

	return true;
}
