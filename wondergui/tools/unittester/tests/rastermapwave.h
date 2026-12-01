#include "../testframework.h"

class RastermapWaveTest : public TestCollection
{
public:
	RastermapWaveTest();
	~RastermapWaveTest();

	std::string name() const override { return "RastermapWave Test"; };

private:

	bool heldRastermapTest(std::ostream& output);
	bool drawnTwiceTest(std::ostream& output);
	bool asEdgemapWaveTest(std::ostream& output);
	bool flipTest(std::ostream& output);
	bool tintTest(std::ostream& output);
	bool origoTest(std::ostream& output);
	bool updateTest(std::ostream& output);
	bool areaChartTest(std::ostream& output);
};
