#include "../testframework.h"

class ChartTest : public TestCollection
{
public:
	ChartTest();
	~ChartTest();

	std::string name() const override { return "Chart Test"; };

private:

	bool areaChartInfiniteTest(std::ostream& output);
	bool areaChartOutsideRangeTest(std::ostream& output);
	bool areaChartTransitionTest(std::ostream& output);
	bool scrollChartInfiniteTest(std::ostream& output);
	bool scrollChartTimestampsTest(std::ostream& output);
	bool scrollChartLongPauseTest(std::ostream& output);
	bool noChartAreaTest(std::ostream& output);
	bool plotChartInfiniteTest(std::ostream& output);
	bool displayRangeTest(std::ostream& output);
	bool numberLayoutTest(std::ostream& output);
};
