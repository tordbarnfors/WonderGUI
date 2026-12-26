#include "../testframework.h"

class EdgemapWaveTest : public TestCollection
{
public:
	EdgemapWaveTest();
	~EdgemapWaveTest();

	std::string name() const override { return "EdgemapWave Test"; };

private:

	bool heldEdgemapTest(std::ostream& output);
	bool drawnTwiceTest(std::ostream& output);
	bool linesTest(std::ostream& output);
	bool flipTest(std::ostream& output);
	bool tintTest(std::ostream& output);
	bool origoTest(std::ostream& output);
	bool outsideTest(std::ostream& output);
	bool updateTest(std::ostream& output);
	bool areaChartTest(std::ostream& output);
};
