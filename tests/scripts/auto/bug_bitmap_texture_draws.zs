// bitmap->Quad, Triangle, Quad3D and Triangle3D looked up the bitmap given as
// their texture by the wrong id, so they either used some other bitmap or fell
// back to texturing with a tile.

#include "std.zh"
#include "auto/test_runner.zs"

generic script bug_bitmap_texture_draws
{
	int CountColor(bitmap b, int color)
	{
		int count = 0;
		for (int y = 0; y < 32; y += 2)
		{
			for (int x = 0; x < 32; x += 2)
			{
				if (b->GetPixel(x, y) == color)
					++count;
			}
		}
		return count;
	}

	// These looked up a bitmap by the wrong id too.
	void CheckOtherFunctions()
	{
		const int COLOR = 0x21;
		bitmap source = Game->CreateBitmap(32, 32);
		bitmap plane = Game->CreateBitmap(256, 176);
		source->Rectangle(0, 0, 0, 31, 31, COLOR, 1, 0, 0, 0, true, OP_OPAQUE);
		Waitframe();
		source->DrawPlane(0, plane, 8, 16, 0, 0, 16, 8, 16, 1, 16, 1, false);

		Screen->SetRenderTarget(RT_BITMAP1);
		Screen->Rectangle(0, 0, 0, 31, 31, COLOR, 1, 0, 0, 0, true, OP_OPAQUE);
		Screen->SetRenderTarget(RT_SCREEN);
		bitmap old = Game->LoadBitmapID(RT_BITMAP1);
		bitmap copy = Game->CreateBitmap(32, 32);
		old->Blit(0, copy, 0, 0, 32, 32, 0, 0, 32, 32, 0, 0, 0, 0, 0, false);
		Waitframe();

		Test::AssertEqual(source->CountColor(source, 0, 0, COLOR, COLOR), 1024, "bitmap->CountColor");
		int count = 0;
		for (int y = 0; y < 176; y += 4)
		{
			for (int x = 0; x < 256; x += 4)
			{
				if (plane->GetPixel(x, y) == COLOR)
					count += 1;
			}
		}
		printf("DrawPlane: %d pixels\n", count);
		Test::Assert(count > 0, "bitmap->DrawPlane did not use its source bitmap");
		Test::AssertEqual(CountColor(copy, COLOR), 256, "blit from RT_BITMAP1");
	}

	void run()
	{
		Test::Init();

		const int COLOR = 0x21;
		bitmap tex = Game->CreateBitmap(16, 16);
		tex->Rectangle(0, 0, 0, 15, 15, COLOR, 1, 0, 0, 0, true, OP_OPAQUE);
		Waitframe();

		bitmap quad = Game->CreateBitmap(32, 32);
		bitmap tri = Game->CreateBitmap(32, 32);
		bitmap quad3d = Game->CreateBitmap(32, 32);
		bitmap tri3d = Game->CreateBitmap(32, 32);

		quad->Quad(0, 0, 0, 31, 0, 31, 31, 0, 31, 1, 1, 0, 0, 0, PT_TEXTURE, tex);
		tri->Triangle(0, 0, 0, 31, 0, 0, 31, 1, 1, 0, 0, 0, PT_TEXTURE, tex);

		int quad_pos[] = {0, 0, 1, 31, 0, 1, 31, 31, 1, 0, 31, 1};
		int quad_uv[] = {0, 0, 15, 0, 15, 15, 0, 15};
		int quad_cs[] = {0, 0, 0, 0};
		int size[] = {1, 1};
		quad3d->Quad3D(0, quad_pos, quad_uv, quad_cs, size, 0, 0, PT_TEXTURE, tex);

		int tri_pos[] = {0, 0, 1, 31, 0, 1, 0, 31, 1};
		int tri_uv[] = {0, 0, 15, 0, 0, 15};
		int tri_cs[] = {0, 0, 0};
		tri3d->Triangle3D(0, tri_pos, tri_uv, tri_cs, size, 0, 0, PT_TEXTURE, tex);
		Waitframe();

		Test::Assert(CountColor(quad, COLOR) > 0, "bitmap->Quad did not use the texture bitmap");
		Test::Assert(CountColor(tri, COLOR) > 0, "bitmap->Triangle did not use the texture bitmap");
		Test::Assert(CountColor(quad3d, COLOR) > 0, "bitmap->Quad3D did not use the texture bitmap");
		Test::Assert(CountColor(tri3d, COLOR) > 0, "bitmap->Triangle3D did not use the texture bitmap");

		CheckOtherFunctions();

		Test::End();
	}
}
