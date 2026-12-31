#include "../testframework.h"

class EdgemapFileTest : public TestCollection
{
public:
	EdgemapFileTest();
	~EdgemapFileTest();

	std::string name() const override { return "EdgemapFile Test"; };

private:

	bool complexTest(std::ostream& output);
	bool simpleTest(std::ostream& output);
	bool headerTest(std::ostream& output);
	bool streamTest(std::ostream& output);
	bool filterTest(std::ostream& output);
	bool edgeColorsTest(std::ostream& output);
	bool flipTest(std::ostream& output);
	bool damagedTest(std::ostream& output);
	bool inspectorTest(std::ostream& output);
	bool cApiTest(std::ostream& output);
};
