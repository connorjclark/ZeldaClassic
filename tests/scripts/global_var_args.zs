// The compiler mistook the number of a global variable for a register when it was the last argument
// of a built-in function, or was assigned in an argument, and left out the code that uses it. Many
// functions take their last argument in register 2, so the second global variable broke.

#include "std.zh"

int g0;
int g1;
int g2;
int g3;
int g4;
int g5;
int g6;

global script test
{
	void run()
	{
		Trace(g0);
		Trace(g1);
		Trace(g2);
		Trace(g3);
		Trace(g4);
		Trace(g5);
		Trace(g6);

		int x = 5;
		Trace(g0 = x);
		Trace(g1 = x);
		Trace(g2 = x);
		Trace(g3 = x);

		Hero->SetItemSlot(1, 2, g0);
		Hero->SetItemSlot(1, 2, g1);
		Hero->SetItemSlot(1, 2, g2);
		strncmp("a", "b", g0);
		strncmp("a", "b", g1);
		strncmp("a", "b", g2);
	}
}
