// Covers the light of a sprite on the ways of drawing a sprite that skip the usual draw.
//
// What is drawn can't be read back by a script, so the drawing is covered by the screen hashes
// that the replay records. Each `phase` is held for a few frames. Phases given the same letter
// are meant to look identical, which was checked by comparing their hashes when this was recorded.

#include "std.zh"
#include "auto/test_runner.zs"

generic script api_sprite
{
	// The "dark room" bit of the first set of screen flags.
	const int SCREEN_FLAG_DARK = 0x04;

	void run()
	{
		Test::Init();

		// Something for the light to show: a fire tile next to where the sprites go, and one
		// under them (a cloaked enemy is a distortion of what is under it).
		combodata cd = Game->LoadComboData(101);
		cd->Tile = 65;
		Screen->ComboD[4 * 16 + 6] = 101;
		Screen->ComboC[4 * 16 + 6] = 8;
		Screen->ComboD[4 * 16 + 7] = 101;
		Screen->ComboC[4 * 16 + 7] = 8;

		Hero->X = 32;
		Hero->Y = 32;
		setDark(true);
		phase("nothing lit (a)");

		// A bomb blast draws itself.
		lweapon blast = makeBlast();
		phase("blast: dark (a)");
		blast->Remove();
		blast = makeBlast();
		blast->LightRadius = 40;
		phase("blast: light");
		blast->Remove();

		// So does a cloaked enemy.
		npc enemy = makeEnemy();
		enemy->BFlags[15] = true; // drawn cloaked
		Waitframes(60);
		phase("npc: cloaked, dark (a)");
		enemy->LightRadius = 40;
		phase("npc: cloaked light");
		enemy->Remove();

		// And an enemy that is never drawn.
		enemy = makeEnemy();
		enemy->LightRadius = 40;
		enemy->BFlags[0] = true; // never drawn
		Waitframes(60);
		phase("npc: never drawn light");
		enemy->Remove();
		setDark(false);

		Test::End();
	}

	void setDark(bool dark)
	{
		Game->FFRules[qr_NEW_DARKROOM] = true;
		mapdata m = Game->LoadTempScreen(0);
		if (dark)
			m->Flags[0] |= SCREEN_FLAG_DARK;
		else
			m->Flags[0] &= ~SCREEN_FLAG_DARK;
	}

	void phase(char32[] name)
	{
		printf("[phase] %s\n", name);
		Waitframes(3);
	}

	lweapon makeBlast()
	{
		lweapon blast = Screen->CreateLWeapon(LW_BOMBBLAST);
		blast->X = 96;
		blast->Y = 64;
		return blast;
	}

	npc makeEnemy()
	{
		npc enemy = Screen->CreateNPC(NPC_ARMOS);
		enemy->X = 96;
		enemy->Y = 64;
		enemy->Step = 0;
		return enemy;
	}
}
