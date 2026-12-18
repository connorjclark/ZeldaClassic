// npcdata had no usable size flags: SizeFlag[] was declared on ffc instead.

#include "std.zh"
#include "auto/test_runner.zs"

generic script bug_npcdata_size_flags
{
	void run()
	{
		Test::Init();

		int id = NPC_OCTOROCK1S;
		npcdata nd = Game->LoadNPCData(id);
		nd->HitWidth = 32;
		nd->HitHeight = 24;
		nd->TileWidth = 2;

		nd->SizeFlags = SZFLAG_HIT_WIDTH | SZFLAG_HIT_HEIGHT;
		Test::AssertEqual(nd->SizeFlags, SZFLAG_HIT_WIDTH | SZFLAG_HIT_HEIGHT, "SizeFlags");
		Test::Assert(nd->GetSizeFlag(id, SZFLAG_HIT_WIDTH), "GetSizeFlag(SZFLAG_HIT_WIDTH)");
		Test::Assert(!nd->GetSizeFlag(id, SZFLAG_TILEWIDTH), "!GetSizeFlag(SZFLAG_TILEWIDTH)");

		// Only the sizes whose flags are set apply to a new npc.
		npc n = Screen->CreateNPC(id);
		Test::AssertEqual(n->HitWidth, 32, "npc->HitWidth");
		Test::AssertEqual(n->HitHeight, 24, "npc->HitHeight");
		Test::AssertEqual(n->TileWidth, 1, "npc->TileWidth");
		Remove(n);

		Test::End();
	}
}
