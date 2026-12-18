// Tests for scalar scripting registers that are hard to reach from an auto script test.
// The ones ZScript can reach easily are covered by auto script tests (tests/scripts/auto).
// Registers that need an enemy or an item can't be tested here, since constructing one needs a
// loaded quest.
//
// Run with `zplayer -test-zc <tests dir>`.

#include "base/qrs.h"
#include "base/zdefs.h"
#include "gamedata.h"
#include "test_runner/test_runner.h"
#include "zc/ffscript.h"
#include "zc/zelda.h"
#include <fmt/format.h>
#include <string>
#include <vector>

extern refInfo *ri;
extern int32_t directItemA, directItemB, directItemX, directItemY;

namespace {

struct Checker
{
	TestResults tr{};
	std::vector<std::string> failures;

	template <typename T>
	void expect_eq(T actual, T expected, const char* what)
	{
		tr.total++;
		if (actual != expected)
		{
			tr.failed++;
			failures.push_back(fmt::format("{}: expected {} but got {}", what, expected, actual));
		}
	}
};

// Hero->SetItemSlot(item, slot, force): force is the value being set, and was read from
// a register that scripts don't always set.
void test_set_item_slot(Checker& c)
{
	gamedata test_game{};
	gamedata* old_game = game;
	game = &test_game;
	auto old_bwpn = Bwpn, old_awpn = Awpn, old_xwpn = Xwpn, old_ywpn = Ywpn;
	auto old_direct_b = directItemB, old_direct_a = directItemA, old_direct_x = directItemX, old_direct_y = directItemY;

	const int itm = 5;
	ri->d[rINDEX] = itm * 10000;
	ri->d[rINDEX2] = 0; // the B button
	// Junk in the register force used to be read from: "requires inventory", which the
	// hero doesn't have.
	ri->d[rEXP1] = 1 * 10000;
	set_register(SETITEMSLOT, 0);
	c.expect_eq<int>(game->forced_bwpn, itm, "SetItemSlot with force 0 sets the slot");

	ri->d[rINDEX2] = 1 * 10000; // the A button
	set_register(SETITEMSLOT, 1 * 10000);
	c.expect_eq<int>(game->forced_awpn, -1, "SetItemSlot with force 1 needs the item");

	// The Y button's item went on the X button.
	ri->d[rINDEX2] = 3 * 10000;
	directItemX = directItemY = -1;
	set_register(SETITEMSLOT, 0);
	c.expect_eq<int>(directItemY, itm, "SetItemSlot sets the Y button");
	c.expect_eq<int>(directItemX, -1, "SetItemSlot for Y leaves X alone");

	// Clearing a slot (item -1) took the last item out of the inventory.
	game->item[MAXITEMS-1] = true;
	ri->d[rINDEX] = -1 * 10000;
	for (int slot = 0; slot < 4; slot++)
	{
		ri->d[rINDEX2] = slot * 10000;
		set_register(SETITEMSLOT, 0);
	}
	c.expect_eq<bool>(game->item[MAXITEMS-1], true, "SetItemSlot with item -1 leaves the inventory alone");
	c.expect_eq<int>(game->forced_bwpn, -1, "SetItemSlot with item -1 clears the slot");

	Bwpn = old_bwpn; Awpn = old_awpn; Xwpn = old_xwpn; Ywpn = old_ywpn;
	directItemB = old_direct_b; directItemA = old_direct_a; directItemX = old_direct_x; directItemY = old_direct_y;
	game = old_game;
}

// Game->FFRules[]: some rules are copied elsewhere when a game starts, and setting one must
// update that copy too, or the change does nothing.
void test_ffrules_apply(Checker& c)
{
	const int wipe_rules[] = {qr_COOLSCROLL, qr_OVALWIPE, qr_TRIANGLEWIPE, qr_SMASWIPE, qr_FADEBLACKWIPE};
	bool old_wipe_rules[5];
	for (int i = 0; i < 5; i++)
		old_wipe_rules[i] = get_qr(wipe_rules[i]);
	bool old_bszelda = get_qr(qr_BSZELDA);
	auto old_coolscroll = COOLSCROLL;
	auto old_bsz = BSZ;

	auto set_rule = [](int rule, bool value) {
		ri->d[rINDEX] = rule * 10000;
		set_register(FFRULE, value ? 10000 : 0);
	};

	for (int rule : wipe_rules)
		set_rule(rule, false);
	c.expect_eq<int>(COOLSCROLL, 0, "FFRules turns off every wipe");

	set_rule(qr_TRIANGLEWIPE, true);
	c.expect_eq<int>(COOLSCROLL, 4, "FFRules turns on the triangle wipe");

	set_rule(qr_FADEBLACKWIPE, true);
	c.expect_eq<int>(COOLSCROLL, 4 | 16, "FFRules adds the fade to black wipe");

	set_rule(qr_TRIANGLEWIPE, false);
	c.expect_eq<int>(COOLSCROLL, 16, "FFRules turns off the triangle wipe");

	set_rule(qr_BSZELDA, true);
	c.expect_eq<bool>(BSZ, true, "FFRules turns on BS-Zelda animation");
	set_rule(qr_BSZELDA, false);
	c.expect_eq<bool>(BSZ, false, "FFRules turns off BS-Zelda animation");

	for (int i = 0; i < 5; i++)
		set_qr(wipe_rules[i], old_wipe_rules[i]);
	set_qr(qr_BSZELDA, old_bszelda);
	COOLSCROLL = old_coolscroll;
	BSZ = old_bsz;
}

} // end namespace

TestResults test_scalar_registers([[maybe_unused]] bool verbose)
{
	Checker c;

	refInfo test_ri{};
	refInfo* old_ri = ri;
	ri = &test_ri;

	test_set_item_slot(c);
	test_ffrules_apply(c);

	ri = old_ri;

	for (auto& failure : c.failures)
		fmt::println("{}", failure);
	return c.tr;
}
