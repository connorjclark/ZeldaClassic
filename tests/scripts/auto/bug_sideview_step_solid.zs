#include "std.zh"
#include "auto/test_runner.zs"

// In sideview the Hero stands on top of the ground, below their hitbox, so 'Step->' and
// 'Step-> (Sensitive)' combo triggers on solid combos, sideview platforms and the tops of
// sideview ladders never went off. Now standing on one steps on it.
// https://discord.com/channels/876899628556091432/1580402096488972339
generic script bug_sideview_step_solid
{
	const int CMB_AIR = 3300;
	const int CMB_FLOOR = 3301;
	// Each step combo changes into the next combo (also solid) when stepped on.
	const int CMB_STEP = 3302;
	const int CMB_STEP_SENS = 3304;
	const int CMB_STEP_FFC = 3306;
	// Not solid, but the Hero can stand on top of them.
	const int CMB_STEP_PLATFORM = 3313;
	const int CMB_STEP_LADDER = 3315;
	// Not solid, and the Hero can't stand on them.
	const int CMB_STEP_NONSOLID = 3317;
	const int CMB_STEP_SENS_NONSOLID = 3319;
	// Only solid in their bottom half, so the Hero stands inside them. Each changes into the
	// next, to show how many times they were stepped on in one frame.
	const int CMB_HALF_STEP = 3310;

	const int STEP_COL = 5;
	const int FLOOR_ROW = 9;

	// Turns a combo into a blank one of the given type, with a visible tile.
	combodata setupCombo(int cid, int type)
	{
		combodata cd = Game->LoadComboData(cid);
		cd->Type = type;
		cd->Tile = Game->LoadComboData(12)->Tile;
		cd->Walk = 0;
		cd->Effect = 1111b;
		for (int i = 0; i < 16; i++)
			cd->Flags[i] = false;
		for (int i = 0; i < 4; i++)
			cd->Attributes[i] = 0;
		for (int i = 0; i < 8; i++)
			cd->Attribytes[i] = 0;
		return cd;
	}

	int pos(int col, int row)
	{
		return col + row * 16;
	}

	void Label(char32[] what)
	{
		printf("== %s\n", what);
	}

	void setupStep(int cid, int flag)
	{
		combodata cd = setupCombo(cid, CT_NONE);
		cd->Walk = 1111b;
		cd->TrigFlags[flag] = true;
		cd->TrigChange = 1;
		setupCombo(cid + 1, CT_NONE)->Walk = 1111b;
	}

	// The same, but not solid, and with an inherent flag that lets the Hero stand on it.
	void setupStandableStep(int cid, int inherent_flag)
	{
		setupStep(cid, TRIGFLAG_STEP);
		for (int i = 0; i < 2; i++)
		{
			combodata cd = Game->LoadComboData(cid + i);
			cd->Walk = 0;
			cd->Flag = inherent_flag;
		}
	}

	void setupFloor(int step)
	{
		mapdata scr = Game->LoadTempScreen(0);
		for (int i = 0; i < 176; i++)
			scr->ComboD[i] = CMB_AIR;
		for (int col = 0; col < 16; col++)
			scr->ComboD[pos(col, FLOOR_ROW)] = CMB_FLOOR;
		scr->ComboD[pos(STEP_COL, FLOOR_ROW)] = step;
	}

	// Builds a floor with the combo `step` in it, stands the Hero on the floor at x, and returns
	// whether the step combo was stepped on.
	bool steps(int step, int x)
	{
		setupFloor(step);
		Hero->X = x;
		Hero->Y = FLOOR_ROW * 16 - 16;
		Waitframes(5);
		bool stepped = Screen->ComboD[pos(STEP_COL, FLOOR_ROW)] != step;
		printf("x=%d: %s\n", x, stepped ? "stepped on" : "not stepped on");
		return stepped;
	}

	// The same, with a solid FFC in place of the combo in the floor.
	bool stepsFFC(int x)
	{
		setupFloor(CMB_AIR);
		ffc f = Screen->LoadFFC(1);
		f->Data = CMB_STEP_FFC;
		f->X = STEP_COL * 16;
		f->Y = FLOOR_ROW * 16;
		f->Flags[FFCF_SOLID] = true;
		Hero->X = x;
		Hero->Y = FLOOR_ROW * 16 - 16;
		Waitframes(5);
		bool stepped = f->Data != CMB_STEP_FFC;
		printf("ffc, x=%d: %s\n", x, stepped ? "stepped on" : "not stepped on");
		f->Data = 0;
		return stepped;
	}

	// Stands the Hero on a solid FFC that covers the non-solid combo `step`, and returns whether
	// the combo behind the FFC was stepped on.
	bool stepsBehindFFC(int step)
	{
		setupFloor(step);
		ffc f = Screen->LoadFFC(1);
		f->Data = CMB_FLOOR;
		f->X = STEP_COL * 16;
		f->Y = FLOOR_ROW * 16;
		f->Flags[FFCF_SOLID] = true;
		Hero->X = STEP_COL * 16;
		Hero->Y = FLOOR_ROW * 16 - 16;
		Waitframes(5);
		Test::AssertEqual(Hero->Y, FLOOR_ROW * 16 - 16, "the Hero stands on the FFC");
		bool stepped = Screen->ComboD[pos(STEP_COL, FLOOR_ROW)] != step;
		printf("behind ffc: %s\n", stepped ? "stepped on" : "not stepped on");
		f->Data = 0;
		return stepped;
	}

	void run()
	{
		Test::Init();

		setupCombo(CMB_AIR, CT_NONE);
		setupCombo(CMB_FLOOR, CT_NONE)->Walk = 1111b;
		setupStep(CMB_STEP, TRIGFLAG_STEP);
		setupStep(CMB_STEP_SENS, TRIGFLAG_STEP_SENS);
		setupStep(CMB_STEP_FFC, TRIGFLAG_STEP);
		setupStandableStep(CMB_STEP_PLATFORM, CF_SIDEVIEW_PLATFORM);
		setupStandableStep(CMB_STEP_LADDER, CF_SIDEVIEW_LADDER);
		setupStep(CMB_STEP_NONSOLID, TRIGFLAG_STEP);
		Game->LoadComboData(CMB_STEP_NONSOLID)->Walk = 0;
		setupStep(CMB_STEP_SENS_NONSOLID, TRIGFLAG_STEP_SENS);
		Game->LoadComboData(CMB_STEP_SENS_NONSOLID)->Walk = 0;
		for (int i = 0; i < 3; i++)
		{
			combodata cd = setupCombo(CMB_HALF_STEP + i, CT_NONE);
			cd->Walk = 1010b;
			if (i < 2)
			{
				cd->TrigFlags[TRIGFLAG_STEP_SENS] = true;
				cd->TrigChange = 1;
			}
		}

		dmapdata dm = Game->LoadDMapData(Test::TestingDmap);
		dm->Sideview = true;

		int on = STEP_COL * 16;
		int half_on = STEP_COL * 16 + 8;

		Label("Step->");
		Test::Assert(steps(CMB_STEP, on), "standing on it steps on it");
		Test::Assert(!steps(CMB_STEP, half_on), "standing half on it doesn't");

		Label("Step-> (Sensitive)");
		Test::Assert(steps(CMB_STEP_SENS, on), "standing on it steps on it");
		Test::Assert(steps(CMB_STEP_SENS, half_on), "standing half on it steps on it");
		Test::Assert(!steps(CMB_STEP_SENS, half_on + 8), "standing next to it doesn't");

		Label("Step-> on a sideview platform");
		Test::Assert(steps(CMB_STEP_PLATFORM, on), "standing on it steps on it");
		Test::Assert(!steps(CMB_STEP_PLATFORM, half_on), "standing half on it doesn't");

		Label("Step-> on a sideview ladder");
		Test::Assert(steps(CMB_STEP_LADDER, on), "standing on top of it steps on it");

		Label("Step-> on a solid FFC");
		Test::Assert(stepsFFC(on), "standing on it steps on it");

		Label("Step-> on a non-solid combo behind a solid FFC");
		Test::Assert(!stepsBehindFFC(CMB_STEP_NONSOLID), "standing on the FFC doesn't step on it");
		Test::Assert(!stepsBehindFFC(CMB_STEP_SENS_NONSOLID), "nor on a sensitive one");

		Label("Step-> (Sensitive) on a combo solid in its bottom half");
		setupFloor(CMB_HALF_STEP);
		Hero->X = on;
		Hero->Y = FLOOR_ROW * 16 - 8;
		int p = pos(STEP_COL, FLOOR_ROW);
		for (int i = 0; i < 10 && Screen->ComboD[p] == CMB_HALF_STEP; i++)
			Waitframe();
		printf("stepped on into combo %d\n", Screen->ComboD[p]);
		Test::Assert(Screen->ComboD[p] == CMB_HALF_STEP + 1, "stepped on only once in a frame");

		dm->Sideview = false;
		Test::End();
	}
}
