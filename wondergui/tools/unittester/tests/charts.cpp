#include "charts.h"

#include <wondergui.h>
#include <wg_meter.h>
#include <wg_softgfx.h>

#include <cmath>
#include <cstring>
#include <limits>
#include <string>
#include <vector>

using namespace wg;

/*
	Charts given values that can't be displayed as they are.

	- Infinite values are ordinary input, such as the -inf dB of silence. They are right outside
	  the edge of the chart on their side of the range, and NaN right outside the floor. So a
	  chart with them is to look the same as one given finite values that are there.
	- Finite values outside the range are where they are, however far away, as the lines from
	  them to what is displayed would get another slope otherwise.
	- A display range that isn't one is refused, and a chart without any area doesn't draw.

	What is compared is drawn by the same code, so it is to be the same to the level.
*/

namespace
{
	const SizeI	c_canvasSize = { 160, 140 };

	const float c_inf = std::numeric_limits<float>::infinity();
	const float c_nan = std::numeric_limits<float>::quiet_NaN();

	// Display range of the charts: silence is -inf dB.

	const float c_ceiling = 0.f;
	const float c_floor = -70.f;

	// Where infinite values are with outlines of one point: half of it and a pixel more outside
	// the range. A dB is two pixels.

	const float c_belowFloor = c_floor - 1.5f / 2;
	const float c_aboveCeiling = c_ceiling + 1.5f / 2;

	using Pixels = std::vector<uint8_t>;
	using Floats = std::vector<float>;

	//____ View _______________________________________________________________
	// A widget that covers a canvas, and time passing for it.

	class View
	{
	public:
		View( Widget * pWidget, SizeI size = c_canvasSize )
		{
			auto pBackend = SoftBackend::create();
			addDefaultSoftKernels(pBackend);
			m_pDevice = GfxDeviceGen2::create(pBackend);

			m_pCanvas = SoftSurface::create(WGBP(Surface, _.size = size, _.format = PixelFormat::ARGB_8, _.colorSpace = ColorSpace::Linear, _.canvas = true));
			m_pRoot = RootPanel::create(m_pCanvas, m_pDevice);
			m_pRoot->slot = pWidget;
		}

		~View()
		{
			m_pRoot->slot = nullptr;
		}

		void update( int microsec )
		{
			Base::update(Base::timestamp() + microsec);
			m_pRoot->render();
		}

		Pixels pixels()
		{
			// All of it anew.

			m_pDevice->beginRender();
			m_pDevice->beginCanvasUpdate(m_pCanvas);
			m_pDevice->setBlendMode(BlendMode::Replace);
			m_pDevice->fill(Color(500, 900, 1400, 4096));
			m_pDevice->setBlendMode(BlendMode::Blend);
			m_pDevice->endCanvasUpdate();
			m_pDevice->endRender();

			m_pRoot->addDirtyPatch(RectSPX({ 0, 0 }, m_pCanvas->pixelSize() * 64));
			m_pRoot->render();

			const SizeI size = m_pCanvas->pixelSize();

			Pixels out(size.w * size.h * 4);
			auto buffer = m_pCanvas->allocPixelBuffer();
			m_pCanvas->pushPixels(buffer);
			for( int y = 0 ; y < size.h ; y++ )
				std::memcpy(out.data() + y * size.w * 4, buffer.pixels + y * buffer.pitch, size.w * 4);
			m_pCanvas->freePixelBuffer(buffer);
			return out;
		}

	private:
		GfxDevice_p		m_pDevice;
		Surface_p		m_pCanvas;
		RootPanel_p		m_pRoot;
	};

	//____ compare() __________________________________________________________

	bool compare( std::ostream& output, const std::string& what, const Pixels& a, const Pixels& b )
	{
		int nDiff = 0;
		size_t first = 0;

		for( size_t i = 0 ; i < a.size() ; i++ )
		{
			if( a[i] != b[i] && nDiff++ == 0 )
				first = i / 4;
		}

		if( nDiff == 0 )
			return true;

		output << what << ": " << nDiff << " values differ, the first at pixel " << first % c_canvasSize.w << "," << first / c_canvasSize.w << "." << std::endl;
		return false;
	}

	bool isBlank( const Pixels& pixels )
	{
		for( size_t i = 4 ; i < pixels.size() ; i++ )
			if( pixels[i] != pixels[i-4] )
				return false;

		return true;
	}

	//____ finite() ___________________________________________________________
	// What values that are not finite are to look like.

	Floats finite( Floats values, float below = c_belowFloor, float above = c_aboveCeiling, float nan = c_belowFloor )
	{
		for( float& value : values )
		{
			if( std::isnan(value) )
				value = nan;
			else if( std::isinf(value) )
				value = value < 0 ? below : above;
		}

		return values;
	}

	//____ makeAreaChart() ____________________________________________________

	AreaChart_p makeAreaChart( const Floats& top, const Floats& bottom, float ceiling = c_ceiling, float floor = c_floor, bool bPreservePeaks = false,
							   const std::function<bool(int,bool,int,float*,int,float*)>& resampler = nullptr )
	{
		auto pChart = AreaChart::create(WGBP(AreaChart, _.displayCeiling = ceiling, _.displayFloor = floor, _.preservePeaks = bPreservePeaks,
											 _.resampler = resampler, _.edgemapFactory = SoftEdgemapFactory::create()));

		pChart->entries.pushBack(WGBP(AreaChartEntry, _.color = Color(4096, 800, 300, 4096), _.outlineColor = Color::White));
		pChart->entries.back().setTopSamples(int(top.size()), top.data());
		pChart->entries.back().setBottomSamples(int(bottom.size()), bottom.data());
		return pChart;
	}

	Pixels draw( Widget * pWidget )
	{
		return View(pWidget).pixels();
	}

	//____ ErrorCounter _______________________________________________________

	class ErrorCounter
	{
	public:
		ErrorCounter()	{ Base::setErrorHandler([this](Error& error) { nErrors++; }); }
		~ErrorCounter()	{ Base::setErrorHandler(nullptr); }

		int		nErrors = 0;
	};
}

//____ constructor ____________________________________________________________

ChartTest::ChartTest()
{
	ADD_TEST(areaChartInfiniteTest);
	ADD_TEST(areaChartOutsideRangeTest);
	ADD_TEST(areaChartTransitionTest);
	ADD_TEST(scrollChartInfiniteTest);
	ADD_TEST(scrollChartTimestampsTest);
	ADD_TEST(scrollChartLongPauseTest);
	ADD_TEST(noChartAreaTest);
	ADD_TEST(plotChartInfiniteTest);
	ADD_TEST(displayRangeTest);
	ADD_TEST(numberLayoutTest);
}

ChartTest::~ChartTest()
{
}

//____ areaChartInfiniteTest() ________________________________________________

bool ChartTest::areaChartInfiniteTest( std::ostream& output )
{
	const Floats top = { -10, -c_inf, -30, -20, -c_inf, -c_inf, -5, c_inf, -40, c_nan, -15 };
	const Floats bottom = { -60, -50, -c_inf };
	const Floats silence = { -c_inf };

	// Silence is nothing to see, not even an outline.

	TEST_ASSERT( isBlank(draw(makeAreaChart(silence, silence))) );
	TEST_ASSERT( isBlank(draw(makeAreaChart({ -c_inf, -c_inf, -c_inf }, silence))) );
	TEST_ASSERT( isBlank(draw(makeAreaChart({ c_nan, -c_inf }, { c_nan }))) );

	// But all of the chart is filled between silence and what is too loud.

	const Pixels full = draw(makeAreaChart({ c_inf }, silence));

	TEST_ASSERT( isBlank(full) );
	TEST_ASSERT( full != draw(makeAreaChart(silence, silence)) );

	for( bool bPreservePeaks : { false, true } )
	{
		const Pixels drawn = draw(makeAreaChart(top, bottom, c_ceiling, c_floor, bPreservePeaks));

		TEST_ASSERT( !isBlank(drawn) );

		if( !compare(output, "Infinite samples", drawn, draw(makeAreaChart(finite(top), finite(bottom), c_ceiling, c_floor, bPreservePeaks))) )
			return false;

		// With the floor as the greater value, NaN goes to the other side.

		if( !compare(output, "Infinite samples, upside down", draw(makeAreaChart(top, bottom, c_floor, c_ceiling, bPreservePeaks)),
					 draw(makeAreaChart(finite(top, c_belowFloor, c_aboveCeiling, c_aboveCeiling), finite(bottom), c_floor, c_ceiling, bPreservePeaks))) )
			return false;
	}

	// From a resampler.

	auto resampler = []( const Floats& values )
	{
		return [values]( int, bool, int nOutput, float * pOutput, int, float * )
		{
			for( int i = 0 ; i < nOutput ; i++ )
				pOutput[i] = values[i * int(values.size()) / nOutput];
			return true;
		};
	};

	return compare(output, "Infinite samples from resampler", draw(makeAreaChart({ 0, 0 }, { 0, 0 }, c_ceiling, c_floor, false, resampler(top))),
				   draw(makeAreaChart({ 0, 0 }, { 0, 0 }, c_ceiling, c_floor, false, resampler(finite(top)))));
}

//____ areaChartOutsideRangeTest() ____________________________________________
// A line between finite samples outside the range has the slope it has when they are displayed.

bool ChartTest::areaChartOutsideRangeTest( std::ostream& output )
{
	// One sample per pixel needs no interpolation between samples outside the range.

	Floats perPixel;
	for( int i = 0 ; i <= c_canvasSize.w ; i++ )
		perPixel.push_back( -1000.f + 2000.f * i / c_canvasSize.w );

	const Floats bottom = { c_belowFloor };

	const Pixels a = draw(makeAreaChart({ -1000, 1000 }, bottom));
	const Pixels b = draw(makeAreaChart(perPixel, bottom));

	// The line passes through the range within 6 pixels of the middle, so it is all or nothing
	// further away than that.

	TEST_ASSERT( !isBlank(a) );

	for( int y = 0 ; y < c_canvasSize.h ; y++ )
	{
		const size_t row = y * c_canvasSize.w * 4;

		TEST_ASSERT( std::memcmp(a.data() + row, b.data() + row, (c_canvasSize.w / 2 - 10) * 4) == 0 );
		TEST_ASSERT( std::memcmp(a.data() + row, a.data(), (c_canvasSize.w / 2 - 10) * 4) == 0 );
		TEST_ASSERT( std::memcmp(a.data() + row + (c_canvasSize.w / 2 + 10) * 4, b.data() + row + (c_canvasSize.w / 2 + 10) * 4, (c_canvasSize.w / 2 - 10) * 4) == 0 );
	}

	// As far away as they get, where positions don't fit in an spx.

	const float max = std::numeric_limits<float>::max();

	TEST_ASSERT( isBlank(draw(makeAreaChart({ -max, -max }, { -max }))) );
	TEST_ASSERT( !isBlank(draw(makeAreaChart({ -max, -20, max, -30 }, { -max }))) );

	return true;
}

//____ areaChartTransitionTest() ______________________________________________

bool ChartTest::areaChartTransitionTest( std::ostream& output )
{
	const Floats from = { -c_inf, -20, -c_inf, c_nan, -10 };
	const Floats to = { -10, -c_inf, -c_inf, -30, -40 };
	const Floats bottom = { c_belowFloor };

	auto pTransition = ValueTransition::create(1000000);

	auto pChart = makeAreaChart(from, bottom);
	auto pExpected = makeAreaChart(finite(from), bottom);

	View view(pChart);
	View expected(pExpected);

	const Floats finiteTo = finite(to);

	TEST_ASSERT( pChart->entries[0].transitionSamples(pTransition, int(to.size()), to.data(), 1, bottom.data()) );
	TEST_ASSERT( pExpected->entries[0].transitionSamples(pTransition, int(to.size()), finiteTo.data(), 1, bottom.data()) );

	for( int i = 0 ; i < 5 ; i++ )
	{
		if( !compare(output, "Transition, step " + std::to_string(i), view.pixels(), expected.pixels()) )
			return false;

		// Both receive the update.

		Base::update(Base::timestamp() + 300000);
	}

	TEST_ASSERT( !pChart->entries[0].isTransitioningSamples() );

	// The samples are still those that were set.

	const float * pSamples = std::get<1>(pChart->entries[0].topSamples());

	TEST_ASSERT( pSamples[0] == -10 && pSamples[1] == -c_inf && pSamples[2] == -c_inf && pSamples[3] == -30 && pSamples[4] == -40 );
	return true;
}

//____ Scroll charts __________________________________________________________

namespace
{
	AreaScrollChart_p makeScrollChart( Skin * pDisplaySkin = nullptr )
	{
		auto pChart = AreaScrollChart::create(WGBP(AreaScrollChart, _.displayCeiling = c_ceiling, _.displayFloor = c_floor, _.displaySkin = pDisplaySkin,
												   _.displayTime = 1600000, _.latency = 0, _.padWithLastSample = true, _.edgemapFactory = SoftEdgemapFactory::create()));

		pChart->entries.pushBack(WGBP(AreaScrollChartEntry, _.id = 0, _.color = Color(4096, 800, 300, 4096), _.outlineColor = Color::White,
									  _.defaultTopSample = c_belowFloor, _.defaultBottomSample = c_belowFloor));
		return pChart;
	}

	// The values as samples 100 ms apart, that is every 10 pixels. Rendered as it goes.

	Pixels scroll( const Floats& top, const Floats& bottom )
	{
		auto pChart = makeScrollChart();
		View view(pChart);

		Base::update(Base::timestamp() + 1000);
		pChart->start();

		for( size_t i = 0 ; i < top.size() ; i++ )
		{
			// Added ahead of time, so that the chart doesn't pad before they come.

			pChart->entries[0].addSampleWithTimestamp(Base::timestamp() + 200000, top[i], bottom[i]);

			for( int j = 0 ; j < 10 ; j++ )
				view.update(10000);
		}

		return view.pixels();
	}
}

//____ scrollChartInfiniteTest() ______________________________________________

bool ChartTest::scrollChartInfiniteTest( std::ostream& output )
{
	const Floats top = { -10, -c_inf, -30, -20, -c_inf, -c_inf, -5, c_inf, -40, c_nan, -15, -15, -15 };
	const Floats bottom = { -60, -c_inf, -50, -c_inf, -c_inf, -60, c_nan, -c_inf, -c_inf, -c_inf, -60, -60, -60 };
	const Floats silence(top.size(), -c_inf);

	const Pixels drawn = scroll(top, bottom);

	TEST_ASSERT( !isBlank(drawn) );
	TEST_ASSERT( isBlank(scroll(silence, silence)) );

	return compare(output, "Infinite samples", drawn, scroll(finite(top), finite(bottom)));
}

//____ scrollChartTimestampsTest() ____________________________________________
// Samples so close that they get the same timestamp, and those of no use.

bool ChartTest::scrollChartTimestampsTest( std::ostream& output )
{
	auto add = [&]( int nSamples, float sampleRate, bool bInvalid )
	{
		auto pChart = makeScrollChart();
		View view(pChart);

		view.update(1000);
		pChart->start();
		view.update(10000);

		const Floats samples(nSamples, -20.f);

		pChart->entries[0].clearSamples();
		pChart->entries[0].addSamples(nSamples, sampleRate, samples.data(), nullptr);

		if( bInvalid )
		{
			ErrorCounter errors;

			pChart->entries[0].addSamples(0, sampleRate, nullptr, nullptr);
			pChart->entries[0].addSamples(-1, sampleRate, nullptr, nullptr);

			if( errors.nErrors != 0 )
				return Pixels();

			for( float invalid : { 0.f, -44100.f, c_inf, c_nan } )
				pChart->entries[0].addSamples(nSamples, invalid, samples.data(), nullptr);

			if( errors.nErrors != 4 )
				return Pixels();
		}

		for( int i = 0 ; i < 20 ; i++ )
			view.update(10000);

		return view.pixels();
	};

	const Pixels drawn = add(1000, 20000000.f, false);

	TEST_ASSERT( !isBlank(drawn) );

	const Pixels drawn2 = add(1000, 20000000.f, true);

	TEST_ASSERT( !drawn2.empty() );
	return compare(output, "Adding nothing or with an invalid rate", drawn2, drawn);
}

//____ scrollChartLongPauseTest() _____________________________________________
// A chart that isn't updated for longer than there are microseconds in an int.

bool ChartTest::scrollChartLongPauseTest( std::ostream& output )
{
	auto pChart = makeScrollChart();
	View view(pChart);

	view.update(1000);
	pChart->start();
	view.update(10000);

	TEST_ASSERT( isBlank(view.pixels()) );

	Base::update(Base::timestamp() + int64_t(40) * 60 * 1000000);
	pChart->entries[0].addNowSample(-20, c_belowFloor);

	for( int i = 0 ; i < 50 ; i++ )
		view.update(10000);

	TEST_ASSERT( !isBlank(view.pixels()) );
	return true;
}

//____ noChartAreaTest() ______________________________________________________
// Labels and skins can leave no space for the chart.

bool ChartTest::noChartAreaTest( std::ostream& output )
{
	auto pNoSpace = ColorSkin::create(WGBP(ColorSkin, _.color = Color::Black, _.padding = { 0, 100, 0, 100 }));
	auto pNoHeight = ColorSkin::create(WGBP(ColorSkin, _.color = Color::Black, _.padding = { 100, 0, 100, 0 }));

	for( Skin_p pSkin : { Skin_p(pNoSpace), Skin_p(pNoHeight) } )
	{
		auto pScrollChart = makeScrollChart(pSkin);

		for( bool bGlow : { false, true } )
		{
			View view(pScrollChart);

			view.update(1000);
			pScrollChart->start();
			pScrollChart->glow.setActive(bGlow);

			for( int i = 0 ; i < 5 ; i++ )
			{
				pScrollChart->entries[0].addNowSample(-20, c_belowFloor);
				view.update(50000);
			}

			TEST_ASSERT( isBlank(view.pixels()) );
		}

		pScrollChart->glow.setActive(false);

		// Draws once there is some.

		View larger(pScrollChart, { 400, 400 });

		for( int i = 0 ; i < 5 ; i++ )
		{
			larger.update(50000);
			pScrollChart->entries[0].addNowSample(-20, c_belowFloor);
		}

		TEST_ASSERT( !isBlank(larger.pixels()) );

		// And when the space goes away while it scrolls.

		View smaller(pScrollChart);

		for( int i = 0 ; i < 5 ; i++ )
			smaller.update(50000);

		TEST_ASSERT( isBlank(smaller.pixels()) );

		// An AreaChart, that has its wave to make.

		auto pAreaChart = AreaChart::create(WGBP(AreaChart, _.displaySkin = pSkin, _.edgemapFactory = SoftEdgemapFactory::create()));
		pAreaChart->entries.pushBack(WGBP(AreaChartEntry, _.color = Color::White));
		pAreaChart->glow.setActive(true);

		TEST_ASSERT( isBlank(draw(pAreaChart)) );
	}

	return true;
}

//____ plotChartInfiniteTest() ________________________________________________

bool ChartTest::plotChartInfiniteTest( std::ostream& output )
{
	const float max = std::numeric_limits<float>::max();

	auto makeChart = []( std::vector<CoordF> points )
	{
		auto pChart = PlotChart::create(WGBP(PlotChart, _.displayCeiling = c_ceiling, _.displayFloor = c_floor));

		pChart->entries.pushBack(WGBP(PlotChartEntry, _.color = Color::White, _.radius = 5));
		pChart->entries.back().setSamples(int(points.size()), points.data());
		return pChart;
	};

	// Only what is in the chart is drawn, or reaches into it from right outside.

	const Pixels expected = draw(makeChart({ { 0.2f, -20.f }, { 0.5f, -40.f }, { 0.7f, -71.f }, { 1.02f, -30.f } }));

	TEST_ASSERT( !isBlank(expected) );

	if( !compare(output, "Infinite points", draw(makeChart({ { 0.1f, -c_inf }, { 0.2f, -20.f }, { 0.3f, c_inf }, { 0.4f, c_nan }, { 0.5f, -40.f }, { c_inf, -20.f },
				 { c_nan, -20.f }, { 0.7f, -71.f }, { 0.8f, max }, { max, -20.f }, { -max, -max }, { 1.02f, -30.f } })), expected) )
		return false;

	// From and to silence, which a point in the middle of the chart is halfway to when half of
	// the time has passed.

	auto pChart = makeChart({ { 0.5f, -c_inf }, { 0.8f, -20.f } });
	View view(pChart);

	std::vector<CoordF> to = { { 0.5f, -20.f }, { 0.8f, -c_inf } };

	pChart->entries[0].transitionSamples(CoordTransition::create(1000000, TransitionCurve::Linear), 2, to.data());

	// Right outside the floor is the radius, the outline and a pixel: 7 pixels or 3.5 dB.

	const float silence = c_floor - 3.5f;

	TEST_ASSERT( !isBlank(view.pixels()) );
	Base::update(Base::timestamp() + 500000);

	return compare(output, "Transition from and to infinite points", view.pixels(),
				   draw(makeChart({ { 0.5f, (silence - 20.f) / 2 }, { 0.8f, (silence - 20.f) / 2 } })));
}

//____ displayRangeTest() _____________________________________________________

bool ChartTest::displayRangeTest( std::ostream& output )
{
	const Floats top = { -10, -60, -30, -20 };
	const Floats bottom = { c_belowFloor };

	const Pixels expected = draw(makeAreaChart(top, bottom));

	auto pChart = makeAreaChart(top, bottom);
	pChart->xLines.pushBack(WGBP(GridLine, _.pos = -5000.f));
	pChart->xLines.pushBack(WGBP(GridLine, _.pos = -c_inf));
	pChart->yLines.pushBack(WGBP(GridLine, _.pos = -c_inf));
	pChart->yLines.pushBack(WGBP(GridLine, _.pos = c_nan));

	{
		ErrorCounter errors;

		pChart->setDisplayRange(-20.f, -20.f);
		pChart->setDisplayRange(0.f, -c_inf);
		pChart->setDisplayRange(c_inf, 0.f, ValueTransition::create(100000));
		pChart->setDisplayRange(c_nan, c_nan);

		TEST_ASSERT( errors.nErrors == 4 );
	}

	TEST_ASSERT( pChart->displayCeiling() == c_ceiling && pChart->displayFloor() == c_floor );

	if( !compare(output, "Invalid range set", draw(pChart), expected) )
		return false;

	// From the Blueprint, and one that has silence for floor gets the default.

	{
		ErrorCounter errors;

		auto pInvalid = makeAreaChart(top, bottom, 0.f, -c_inf);

		TEST_ASSERT( errors.nErrors == 1 );
		TEST_ASSERT( std::isfinite(pInvalid->displayFloor()) && pInvalid->displayFloor() != pInvalid->displayCeiling() );
		draw(pInvalid);
	}

	// Turned upside down through the moment where ceiling and floor are the same.

	View view(pChart);
	view.pixels();

	pChart->xLines.pushBack(WGBP(GridLine, _.pos = -35.f));
	pChart->setDisplayRange(c_floor, c_ceiling, ValueTransition::create(1000000, TransitionCurve::Linear));
	view.update(500000);

	TEST_ASSERT( pChart->displayCeiling() == pChart->displayFloor() );

	view.pixels();
	view.update(600000);

	TEST_ASSERT( pChart->displayCeiling() == c_floor && pChart->displayFloor() == c_ceiling );

	pChart->xLines.clear();
	pChart->yLines.clear();

	return compare(output, "Turned upside down", view.pixels(), draw(makeAreaChart(top, bottom, c_floor, c_ceiling)));
}

//____ numberLayoutTest() _____________________________________________________

bool ChartTest::numberLayoutTest( std::ostream& output )
{
	struct Layout : public BasicNumberLayout
	{
		Layout( const Blueprint& bp ) : BasicNumberLayout(bp) {}

		std::string text( double value ) const
		{
			char	buffer[c_bufferSize];
			Segment	segments[c_maxSegments];
			int		nbSegments = _valueToSegments(value, buffer, segments);

			std::string text;
			for( int i = 0 ; i < nbSegments ; i++ )
				text += segments[i].text;
			return text;
		}
	};

	StrongPtr<Layout> pLayout( new Layout(WGBP(BasicNumberLayout, _.decimalMin = 1, _.decimalMax = 2, _.suffix = " dB")) );

	TEST_ASSERT( pLayout->text(-12.5) == "-12.5 dB" );
	TEST_ASSERT( pLayout->text(0.0) == "0.0 dB" );
	TEST_ASSERT( pLayout->text(-std::numeric_limits<double>::infinity()) == "-inf dB" );
	TEST_ASSERT( pLayout->text(std::numeric_limits<double>::infinity()) == "inf dB" );
	TEST_ASSERT( pLayout->text(std::numeric_limits<double>::quiet_NaN()) == "nan dB" );
	TEST_ASSERT( pLayout->text(1e30) == "9 000 000 000 000 000 000.0 dB" );

	// Values that are limited to a range are so when they are NaN too.

	auto pMeter = Meter::create();
	pMeter->setValue(0.5f);
	pMeter->setValue(c_nan);
	TEST_ASSERT( pMeter->value() == 0.f );
	pMeter->setValue(c_inf);
	TEST_ASSERT( pMeter->value() == 1.f );
	return true;
}
