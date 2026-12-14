#include "BreakpointsDisplay.h"
#include "../Basic/Texthook/Texthook.h"
#include "../Basic/Framehook/Framehook.h"
#include "../Basic/Boxhook/Boxhook.h"
#include "../../D2Ptrs.h"
#include "../../BH.h"

using namespace Drawing;

namespace {

struct BpStep {
	int need;
	int frames;
};

struct Hands {
	int wsmR;
	int wsmL;
	int iasR;
	int iasL;
	int wcR;
	int wcL;
	bool hasR;
	bool hasL;
	bool occR;
	bool occL;
	bool twoR;
	bool twoL;
	bool throwR;
	bool throwL;
};

struct AtkOut {
	double frames;
	double aps;
	wchar_t text[48];
};

enum {
	WC_HTH = 0,
	WC_1HS,
	WC_1HT,
	WC_2HS,
	WC_2HT,
	WC_STF,
	WC_BOW,
	WC_XBW,
	WC_HT1,
	WC_COUNT
};

// d2.lc weapon rows. Class order there is Amazon, Assassin, Barbarian, Druid, Necromancer, Paladin, Sorceress.
static const int kFrames[9][7][2] = {
	{{13, 13}, {11, 12}, {12, 12}, {16, 16}, {15, 15}, {14, 14}, {16, 16}},
	{{0, 0}, {11, 12}, {0, 0}, {0, 0}, {0, 0}, {0, 0}, {0, 0}},
	{{16, 16}, {15, 15}, {16, 16}, {19, 19}, {19, 19}, {15, 15}, {20, 20}},
	{{20, 20}, {23, 23}, {18, 18}, {21, 21}, {23, 23}, {18, 19}, {24, 24}},
	{{15, 15}, {15, 15}, {16, 16}, {19, 19}, {19, 19}, {17, 17}, {19, 19}},
	{{18, 18}, {23, 23}, {19, 19}, {23, 23}, {24, 24}, {20, 20}, {23, 23}},
	{{20, 20}, {19, 19}, {19, 19}, {17, 17}, {20, 20}, {18, 18}, {18, 18}},
	{{14, 14}, {16, 16}, {15, 15}, {16, 16}, {18, 18}, {16, 16}, {17, 17}},
	{{20, 20}, {21, 21}, {20, 20}, {20, 20}, {20, 20}, {20, 20}, {20, 20}},
};
static const int kThrowFrames[7] = {16, 16, 16, 18, 20, 16, 20};
static const int kAction[9][7] = {
	{8, 6, 6, 8, 8, 7, 9},
	{0, 0, 0, 0, 0, 0, 0},
	{10, 7, 7, 9, 9, 7, 12},
	{12, 11, 8, 10, 11, 8, 14},
	{9, 7, 7, 8, 9, 8, 11},
	{11, 10, 9, 9, 10, 8, 13},
	{12, 9, 9, 9, 11, 9, 11},
	{6, 7, 7, 8, 9, 8, 9},
	{9, 10, 10, 10, 11, 10, 11},
};
static const int kStartFrame[9] = {1, 0, 2, 2, 2, 2, 2, 0, 0};
static const int kSeq[5][9] = {
	{0, 0, 0, 0, 21, 24, 0, 0, 0},
	{0, 0, 0, 0, 18, 21, 0, 0, 0},
	{12, 12, 16, 0, 0, 0, 0, 0, 0},
	{0, 0, 17, 17, 17, 0, 0, 0, 0},
	{0, 0, 12, 0, 12, 0, 0, 0, 0},
};

static const BpStep kFbrAmazonSwing[] = {
	{0, 17}, {4, 16}, {6, 15}, {11, 14}, {15, 13}, {23, 12}, {29, 11}, {40, 10}, {56, 9}, {80, 8}, {120, 7}, {200, 6}
};
static const BpStep kFbrStandard[] = {
	{0, 5}, {13, 4}, {32, 3}, {86, 2}
};
static const BpStep kFbrPaladinHoly[] = {
	{0, 2}, {86, 1}
};
static const BpStep kFbrBarbarian[] = {
	{0, 7}, {9, 6}, {20, 5}, {42, 4}, {86, 3}
};
static const BpStep kFbrSorceress[] = {
	{0, 9}, {7, 8}, {15, 7}, {27, 6}, {48, 5}, {86, 4}, {200, 3}
};
static const BpStep kFbrHuman[] = {
	{0, 11}, {6, 10}, {13, 9}, {20, 8}, {32, 7}, {52, 6}, {86, 5}, {174, 4}
};
static const BpStep kFbrWerebear[] = {
	{0, 12}, {5, 11}, {10, 10}, {16, 9}, {27, 8}, {40, 7}, {65, 6}, {109, 5}
};
static const BpStep kFbrVampire[] = {
	{0, 15}, {2, 14}, {6, 13}, {10, 12}, {16, 11}, {24, 10}, {34, 9}, {48, 8}, {72, 7}, {117, 6}
};

static void ApplyBp(int stat, const BpStep* steps, int count, int& frames, std::string& next) {
	int i = 0;
	while (i + 1 < count && stat >= steps[i + 1].need)
		++i;
	frames = steps[i].frames;
	if (i + 1 >= count || steps[i + 1].need > 200)
		next = "MAX";
	else
		next = std::to_string(steps[i + 1].need - stat);
}

// Gear, shield, and aura stats live on the unit's full list. The base-list
// reader misses fanaticism and the other attack-rate auras.
static int UnitStat(UnitAny* unit, int stat) {
	if (!unit)
		return 0;
	return (int)D2COMMON_GetUnitStat(unit, stat, 0);
}

static int WeaponClassId(DWORD code) {
	switch (code & 0x00FFFFFF) {
	case 0x736831: return WC_1HS; // 1hs
	case 0x746831: return WC_1HT; // 1ht
	case 0x736832: return WC_2HS; // 2hs
	case 0x746832: return WC_2HT; // 2ht
	case 0x667473: return WC_STF; // stf
	case 0x776F62: return WC_BOW; // bow
	case 0x776278: return WC_XBW; // xbw
	case 0x317468: return WC_HT1; // ht1
	case 0x327468: return WC_HT1; // ht2, same A1 timing
	case 0x736A31: return WC_1HT; // 1js
	case 0x746A31: return WC_1HT; // 1jt
	case 0x737331: return WC_1HT; // 1ss
	case 0x747331: return WC_1HT; // 1st
	default: return WC_1HS;
	}
}

enum SkillKind {
	SK_STD = 0,
	SK_THROW,
	SK_KICK,
	SK_SMITE,
	SK_TRAP,
	SK_WOLF,
	SK_JAB,
	SK_ZEAL,
	SK_FURY,
	SK_TALON,
	SK_STRAFE,
	SK_FEND,
	SK_FRENZY,
	SK_DTHROW,
	SK_CLAW,
	SK_WW,
	SK_FERAL,
	SK_SEQ
};

// One-hit sequences from the 1.13c sequence dump. Sacrifice is the only one
// that uses attack rate. The others play at the plain rate of 100.
enum SeqId {
	SEQ_NONE = 0,
	SEQ_SAC,
	SEQ_CHARGE,
	SEQ_LEAP,
	SEQ_LEAPATK,
	SEQ_BLADE,
	SEQ_FLIGHT
};

static int EiasOf(int ias) {
	if (ias <= 0)
		return ias;
	int eff = 120 * ias / (ias + 120);
	if (eff > 75)
		eff = 75;
	return eff;
}

static int ClampAccel(int v) {
	if (v > 175)
		return 175;
	if (v < 15)
		return 15;
	return v;
}

static int CalcClassOf(int charClass) {
	static const int map[7] = {0, 6, 4, 5, 2, 3, 1};
	if (charClass < 0 || charClass > 6)
		return 0;
	return map[charClass];
}

static int CalcWepOf(int wc) {
	static const int map[WC_COUNT] = {0, 2, 4, 3, 5, 6, 7, 8, 1};
	if (wc < 0 || wc >= WC_COUNT)
		return 0;
	return map[wc];
}

static bool IsThrowCode(DWORD code) {
	switch (code & 0x00FFFFFF) {
	case 0x736A31: // 1js
	case 0x746A31: // 1jt
	case 0x737331: // 1ss
	case 0x747331: // 1st
		return true;
	default:
		return false;
	}
}

static SkillKind KindForSkill(int id) {
	switch (id) {
	case 2: return SK_THROW;
	case 15: // Poison Javelin
	case 20: // Lightning Bolt
	case 25: // Plague Javelin
	case 35: // Lightning Fury
	case 131: // Ethereal Throw
		return SK_THROW;
	case 10: return SK_JAB;
	case 26: return SK_STRAFE;
	case 30: return SK_FEND;
	case 96: // Sacrifice
	case 106: // Charge
	case 130: // Leap
	case 142: // Leap Attack
	case 266: // Blade Fury
	case 275: // Dragon Flight
		return SK_SEQ;
	case 97: return SK_SMITE;
	case 105: return SK_ZEAL;
	case 139: return SK_DTHROW;
	case 145: return SK_FRENZY;
	case 148: return SK_WW;
	case 232: return SK_FERAL;
	case 238:
	case 242: return SK_WOLF;
	case 248: return SK_FURY;
	case 251: // Fire Trauma
	case 256: // Shock Field
	case 257: // Blade Sentinel
	case 261: // Charged Bolt Sentry
	case 262: // Wake of Fire Sentry
	case 271: // Lightning Sentry
	case 272: // Inferno Sentry
	case 276: // Death Sentry
		return SK_TRAP;
	case 255: return SK_TALON;
	case 260: return SK_CLAW;
	case 270: return SK_KICK;
	default: return SK_STD;
	}
}

static SeqId SeqForSkill(int id) {
	switch (id) {
	case 96: return SEQ_SAC;
	case 106: return SEQ_CHARGE;
	case 130: return SEQ_LEAP;
	case 142: return SEQ_LEAPATK;
	case 266: return SEQ_BLADE;
	case 275: return SEQ_FLIGHT;
	default: return SEQ_NONE;
	}
}

// Length of one play of the sequence for this weapon. Zero means the dump has
// no row for that weapon, and the caller keeps the normal swing.
static int SequenceLength(SeqId seq, int wc, bool throwing) {
	switch (seq) {
	case SEQ_SAC:
		if (wc == WC_1HS) return 7;
		if (wc == WC_2HS) return 8;
		if (wc == WC_HTH) return 14;
		return 0;
	case SEQ_CHARGE:
		if (wc == WC_HTH || wc == WC_1HS || wc == WC_1HT || wc == WC_2HS || wc == WC_2HT || wc == WC_STF)
			return 15;
		return 0;
	case SEQ_LEAP:
		return 15;
	case SEQ_LEAPATK:
		if (throwing || wc == WC_HTH || wc == WC_HT1)
			return 22;
		if (wc == WC_1HS || wc == WC_1HT)
			return 25;
		if (wc == WC_2HS)
			return 27;
		if (wc == WC_2HT || wc == WC_STF)
			return 28;
		return 0;
	case SEQ_BLADE:
		return 19;
	case SEQ_FLIGHT:
		return 23;
	default:
		return 0;
	}
}

static bool UsesStartFrame(SkillKind kind) {
	return kind == SK_STD || kind == SK_WOLF || kind == SK_ZEAL || kind == SK_FURY
		|| kind == SK_STRAFE || kind == SK_FEND || kind == SK_FERAL;
}

static int Fpa(int fpd, int accel, int start, int calcClass, int wepType, SkillKind kind, int form, int weaponIas, int wsm) {
	int anim = 256;
	bool seq = kind == SK_KICK || kind == SK_JAB || kind == SK_FRENZY || kind == SK_DTHROW || kind == SK_CLAW || kind == SK_WW || kind == SK_SEQ;
	if (calcClass == 1 && wepType == 1 && !seq)
		anim = 208;
	if (kind == SK_TRAP)
		anim = 128;
	if ((form == 1 || form == 2) && kind != SK_SEQ) {
		int base = fpd;
		if (wepType == 3 && calcClass >= 0 && calcClass < 7)
			base = kFrames[2][calcClass][0];
		int inner = (100 + weaponIas - wsm) * anim / 100;
		if (inner < 1)
			inner = 1;
		int mid = (256 * base) / inner;
		if (mid < 1)
			mid = 1;
		anim = (256 * (form == 1 ? 10 : 9)) / mid;
		if (anim < 1)
			anim = 1;
		fpd = form == 1 ? 12 : 13;
		if (kind == SK_WOLF)
			fpd = 10;
		if (form == 2 && kind == SK_FURY && start == 0)
			fpd = 7;
		start = 0;
	}
	int rate = anim * accel / 100;
	if (rate < 1)
		rate = 1;
	if (kind == SK_WW)
		return (256 * fpd) / rate;
	if (kind == SK_FERAL) {
		int a = (256 * 7 + rate - 1) / rate;
		int numer = 256 * 13 - rate * a;
		int b = numer > 0 ? (numer + 2 * rate - 1) / (2 * rate) : 0;
		int fpa = a + b - 1;
		return fpa < 1 ? 1 : fpa;
	}
	int span = fpd - start;
	if (span < 1)
		span = 1;
	int fpa = (span * 256 + rate - 1) / rate - 1;
	return fpa < 1 ? 1 : fpa;
}

static int WhirlFrames(int temp) {
	int frames = 4;
	if (temp > 11) frames = 6;
	if (temp > 14) frames = 8;
	if (temp > 17) frames = 10;
	if (temp > 19) frames = 12;
	if (temp > 22) frames = 14;
	if (temp > 25) frames = 16;
	return frames;
}

static double ApsFrom(double frames) {
	if (frames <= 0)
		return 0;
	return (int)(100.0 * 25.0 / frames) / 100.0;
}

static void FormatFrames(wchar_t* buf, int count, double frames) {
	int scaled = (int)(frames * 100.0 + 0.5);
	if (scaled % 100 == 0)
		swprintf_s(buf, count, L"%d", scaled / 100);
	else
		swprintf_s(buf, count, L"%.2f", frames);
}

static ItemsTxt* WeaponRow(UnitAny* item) {
	if (!item || !p_D2COMMON_ItemTxt || !*p_D2COMMON_ItemTxt || !p_D2COMMON_WeaponsTxtRecords)
		return nullptr;
	int weapons = (int)*p_D2COMMON_WeaponsTxtRecords;
	if (weapons <= 0 || (int)item->dwTxtFileNo >= weapons)
		return nullptr;
	return &(*p_D2COMMON_ItemTxt)[item->dwTxtFileNo];
}

static int HandClass(const ItemsTxt* row, bool offOccupied);

static bool IsTwoHandClass(int wc) {
	return wc == WC_2HS || wc == WC_2HT || wc == WC_STF || wc == WC_BOW || wc == WC_XBW;
}

static void EquippedAttack(UnitAny* unit, bool secondary, int& wsm, int& wc) {
	wsm = 0;
	wc = WC_HTH;
	if (!unit || !unit->pInventory)
		return;

	int rightSlot = secondary ? EQUIP_RIGHT_SECONDARY : EQUIP_RIGHT_PRIMARY;
	int leftSlot = secondary ? EQUIP_LEFT_SECONDARY : EQUIP_LEFT_PRIMARY;
	ItemsTxt* right = nullptr;
	ItemsTxt* left = nullptr;
	bool rightOcc = false;
	bool leftOcc = false;

	for (UnitAny* item = D2COMMON_GetItemFromInventory(unit->pInventory); item; item = D2COMMON_GetNextItemFromInventory(item)) {
		if (!item->pItemData || item->pItemData->ItemLocation != STORAGE_NULL)
			continue;
		int body = item->pItemData->BodyLocation;
		bool isRight = body == rightSlot;
		bool isLeft = body == leftSlot;
		if (!isRight && !isLeft)
			continue;
		if (isRight)
			rightOcc = true;
		else
			leftOcc = true;
		ItemsTxt* row = WeaponRow(item);
		if (!row)
			continue;
		if (isRight)
			right = row;
		else
			left = row;
	}

	int rightWc = right ? HandClass(right, leftOcc) : WC_HTH;
	int leftWc = left ? HandClass(left, rightOcc) : WC_HTH;
	bool leftMain = (IsTwoHandClass(leftWc) && !IsTwoHandClass(rightWc)) || (!right && left);
	ItemsTxt* main = leftMain ? left : (right ? right : left);
	if (!main)
		return;
	int mainWc = leftMain ? leftWc : rightWc;
	if (IsTwoHandClass(mainWc)) {
		wc = mainWc;
		wsm = (int)main->dwspeed;
		return;
	}

	ItemsTxt* off = (right && left) ? left : nullptr;
	bool offOccupied = right ? leftOcc : rightOcc;
	if (off) {
		wsm = ((int)main->dwspeed + (int)off->dwspeed) / 2;
		wc = WeaponClassId(main->dwwclass);
		if (WeaponClassId(main->dwwclass) == WC_HT1 && WeaponClassId(off->dwwclass) == WC_HT1)
			wc = WC_HT1;
		return;
	}

	bool twoHand = main->b2handed || main->b1or2handed;
	DWORD code = (twoHand && !offOccupied) ? main->dw2handedwclass : main->dwwclass;
	wc = WeaponClassId(code);
	wsm = (int)main->dwspeed;
}

static int HandClass(const ItemsTxt* row, bool offOccupied) {
	if (!row)
		return WC_HTH;
	// A staff, bow, or polearm keeps its two-handed swing. Only a weapon
	// that can be held in one hand changes class when the other hand is full.
	bool pureTwo = row->b2handed && !row->b1or2handed;
	bool twoHand = pureTwo || row->b1or2handed;
	DWORD code = (pureTwo || (twoHand && !offOccupied)) ? row->dw2handedwclass : row->dwwclass;
	return WeaponClassId(code);
}

static void ReadHands(UnitAny* unit, bool secondary, Hands& hands) {
	hands.wsmR = hands.wsmL = 0;
	hands.iasR = hands.iasL = 0;
	hands.wcR = hands.wcL = WC_HTH;
	hands.hasR = hands.hasL = false;
	hands.occR = hands.occL = false;
	hands.twoR = hands.twoL = false;
	hands.throwR = hands.throwL = false;
	if (!unit || !unit->pInventory)
		return;

	int rightSlot = secondary ? EQUIP_RIGHT_SECONDARY : EQUIP_RIGHT_PRIMARY;
	int leftSlot = secondary ? EQUIP_LEFT_SECONDARY : EQUIP_LEFT_PRIMARY;
	ItemsTxt* right = nullptr;
	ItemsTxt* left = nullptr;
	UnitAny* rightItem = nullptr;
	UnitAny* leftItem = nullptr;

	for (UnitAny* item = D2COMMON_GetItemFromInventory(unit->pInventory); item; item = D2COMMON_GetNextItemFromInventory(item)) {
		if (!item->pItemData || item->pItemData->ItemLocation != STORAGE_NULL)
			continue;
		int body = item->pItemData->BodyLocation;
		bool isRight = body == rightSlot;
		bool isLeft = body == leftSlot;
		if (!isRight && !isLeft)
			continue;
		if (isRight)
			hands.occR = true;
		else
			hands.occL = true;
		ItemsTxt* row = WeaponRow(item);
		if (!row)
			continue;
		if (isRight) {
			right = row;
			rightItem = item;
		}
		else {
			left = row;
			leftItem = item;
		}
	}

	if (right) {
		hands.hasR = true;
		hands.wsmR = (int)right->dwspeed;
		hands.iasR = UnitStat(rightItem, STAT_IAS);
		hands.wcR = HandClass(right, hands.occL);
		hands.throwR = IsThrowCode(right->dwwclass);
		if (left && WeaponClassId(right->dwwclass) == WC_HT1 && WeaponClassId(left->dwwclass) == WC_HT1)
			hands.wcR = WC_HT1;
		hands.twoR = IsTwoHandClass(hands.wcR);
	}
	if (left) {
		hands.hasL = true;
		hands.wsmL = (int)left->dwspeed;
		hands.iasL = UnitStat(leftItem, STAT_IAS);
		hands.wcL = HandClass(left, hands.occR);
		hands.throwL = IsThrowCode(left->dwwclass);
		hands.twoL = IsTwoHandClass(hands.wcL);
	}
}

static Skill* SkillOn(UnitAny* unit, bool right) {
	if (!unit || !unit->pInfo)
		return nullptr;
	return right ? unit->pInfo->pRightSkill : unit->pInfo->pLeftSkill;
}

static Skill* ActiveSkill(UnitAny* unit) {
	Skill* left = SkillOn(unit, false);
	int leftId = (left && left->pSkillInfo) ? left->pSkillInfo->wSkillId : 0;
	if (KindForSkill(leftId) != SK_STD)
		return left;
	Skill* right = SkillOn(unit, true);
	int rightId = (right && right->pSkillInfo) ? right->pSkillInfo->wSkillId : 0;
	if (KindForSkill(rightId) != SK_STD)
		return right;
	return left ? left : right;
}

static void ComputeAttack(int charClass, int form, SkillKind kind, const Hands& hands, int totalIas, int skillRate, SeqId seq, int skillLevel, AtkOut& out) {
	bool leftMain = (hands.twoL && !hands.twoR) || (!hands.hasR && hands.hasL);
	bool dual = hands.hasR && hands.hasL && !hands.twoR && !hands.twoL;
	bool barbOrSin = charClass == 4 || charClass == 6;
	int wsm = leftMain ? hands.wsmL : (hands.hasR ? hands.wsmR : hands.wsmL);
	int wsm2 = hands.wsmL;
	int weaponIas = leftMain ? hands.iasL : (hands.hasR ? hands.iasR : hands.iasL);
	int mainWc = leftMain ? hands.wcL : (hands.hasR ? hands.wcR : (hands.hasL ? hands.wcL : WC_HTH));
	int wep = CalcWepOf(mainWc);
	if (dual && barbOrSin) {
		wsm = (hands.wsmR + hands.wsmL) / 2 + hands.wsmR - hands.wsmL;
		wsm2 = (hands.wsmR + hands.wsmL) / 2;
		weaponIas = hands.iasR;
	}

	int primaryIas = totalIas - (dual ? hands.iasL : 0);
	int secondaryIas = totalIas - (dual ? hands.iasR : 0);
	if (primaryIas < 0)
		primaryIas = 0;
	if (secondaryIas < 0)
		secondaryIas = 0;

	int extra = 0;
	if (kind == SK_JAB || kind == SK_FRENZY || kind == SK_DTHROW || kind == SK_CLAW || kind == SK_WW)
		extra -= 30;
	if (kind == SK_SEQ && seq == SEQ_SAC)
		extra -= 30;
	if (kind == SK_KICK)
		extra -= 40;
	// The attackrate stat is already the acceleration the game swings with:
	// 100, minus weapon speed, plus skill and aura bonuses. Item IAS is the
	// only piece still applied on top, through the 120 curve.
	// Charge, Leap, Leap Attack, Blade Fury and Dragon Flight do not set
	// UseAttackRate, so they play at a flat 100 and ignore weapon speed and IAS.
	int accel = ClampAccel(skillRate + extra + EiasOf(primaryIas));
	int accel2 = ClampAccel(skillRate + extra + EiasOf(secondaryIas));
	if (kind == SK_SEQ && seq != SEQ_SAC) {
		accel = 100;
		accel2 = 100;
	}

	int cc = CalcClassOf(charClass);
	int start = 0;
	if ((cc == 0 || cc == 6) && UsesStartFrame(kind) && wep >= 0 && wep < 9)
		start = kStartFrame[wep];

	int mode0 = (wep >= 0 && wep < 9) ? kFrames[wep][cc][0] : 15;
	int mode1 = (wep >= 0 && wep < 9) ? kFrames[wep][cc][1] : mode0;
	if (mode0 < 1)
		mode0 = 15;
	if (mode1 < 1)
		mode1 = mode0;

	double shown = 0;
	out.text[0] = 0;

	if (kind == SK_WW) {
		if (!hands.hasR && !hands.hasL) {
			shown = 10;
		}
		else {
			int wwAccel = 100 + weaponIas - (hands.hasR ? hands.wsmR : hands.wsmL);
			int temp = Fpa(mode0, wwAccel, start, cc, wep, SK_WW, form, weaponIas, hands.hasR ? hands.wsmR : hands.wsmL);
			shown = WhirlFrames(temp);
			if (dual) {
				int wepL = CalcWepOf(hands.wcL);
				int framesL = kFrames[wepL][cc][0];
				if (framesL < 1)
					framesL = mode0;
				int tempL = Fpa(framesL, 100 + hands.iasL - hands.wsmL, start, cc, wepL, SK_WW, form, hands.iasL, hands.wsmL);
				shown = (shown + WhirlFrames(tempL)) / 4.0;
			}
		}
	}
	else if (kind == SK_ZEAL) {
		int action = kAction[wep][cc];
		if (action < 1)
			action = mode0;
		int r1 = Fpa(action, accel, start, cc, wep, kind, form, weaponIas, wsm) + 1;
		int r2 = Fpa(action, accel, 0, cc, wep, kind, form, weaponIas, wsm) + 1;
		int r3 = Fpa(mode0, accel, 0, cc, wep, kind, form, weaponIas, wsm);
		swprintf_s(out.text, L"%d/%d/%d/%d/%d", r1, r2, r2, r2, r3);
		shown = (r1 + r2 * 3.0 + r3) / 5.0;
	}
	else if (kind == SK_FURY) {
		int r1 = Fpa(mode0, accel, 0, cc, wep, kind, form, weaponIas, wsm) + 1;
		int r3 = Fpa(mode0, accel, 1, cc, wep, kind, form, weaponIas, wsm);
		swprintf_s(out.text, L"%d/%d/%d/%d/%d", r1, r1, r1, r1, r3);
		shown = (r1 * 4.0 + r3) / 5.0;
	}
	else if (kind == SK_TALON) {
		int kicks = 3 + skillLevel / 10;
		if (kicks > 7)
			kicks = 7;
		if (kicks < 1)
			kicks = 1;
		int r1 = Fpa(4, accel, 0, cc, wep, kind, form, weaponIas, wsm) + 1;
		int r3 = Fpa(13, accel, 0, cc, wep, kind, form, weaponIas, wsm);
		wchar_t* cursor = out.text;
		size_t room = 48;
		for (int hit = 0; hit < kicks; ++hit) {
			int part = (hit + 1 == kicks) ? r3 : r1;
			int wrote = swprintf_s(cursor, room, hit == 0 ? L"%d" : L"/%d", part);
			if (wrote < 0)
				break;
			cursor += wrote;
			room -= wrote;
		}
		shown = (r1 * (double)(kicks - 1) + r3) / (double)kicks;
	}
	else if (kind == SK_STRAFE) {
		int action = kAction[wep][cc];
		if (action < 1)
			action = mode0;
		int cap = accel > 149 ? 149 : accel;
		int r1 = Fpa(action, cap, start, cc, wep, kind, form, weaponIas, wsm) + 1;
		int rollback = (int)((256.0 * start + (256 * cap / 100) * (r1)) / 256.0 * 0.5);
		int r2 = Fpa(action, cap, rollback, cc, wep, kind, form, weaponIas, wsm) + 1;
		rollback = (int)((256.0 * rollback + (256 * cap / 100) * r2) / 256.0 * 0.5);
		int r3 = Fpa(action, cap, rollback, cc, wep, kind, form, weaponIas, wsm) + 1;
		rollback = (int)((256.0 * rollback + (256 * cap / 100) * r3) / 256.0 * 0.5);
		int r4 = Fpa(action, cap, rollback, cc, wep, kind, form, weaponIas, wsm) + 1;
		rollback = (int)((256.0 * rollback + (256 * cap / 100) * r4) / 256.0 * 0.5);
		int r5 = Fpa(mode0, cap, rollback, cc, wep, kind, form, weaponIas, wsm);
		if (r2 == 5 && r3 == 4) {
			r3 = 5;
			r5 = 13;
		}
		swprintf_s(out.text, L"%d/%d/%d/%d/%d", r1, r2, r3, r4, r5);
		shown = (r1 + r2 + r3 * 4.0 + r4 * 3.0 + r5) / 10.0;
	}
	else if (kind == SK_FEND) {
		int action = kAction[wep][cc];
		if (action < 1)
			action = mode0;
		int r1 = Fpa(action, accel, start, cc, wep, kind, form, weaponIas, wsm) + 1;
		int rollback = (int)((256.0 * start + (256 * accel / 100) * r1) / 256.0 * 0.25);
		int r2 = Fpa(action, accel, rollback, cc, wep, kind, form, weaponIas, wsm) + 1;
		rollback = (int)((256.0 * rollback + (256 * accel / 100) * r2) / 256.0 * 0.25);
		int r3 = Fpa(mode0, accel, rollback, cc, wep, kind, form, weaponIas, wsm);
		swprintf_s(out.text, L"%d/%d/%d", r1, r2, r3);
		shown = (r1 + r2 + r3) / 2.0;
	}
	else if (kind == SK_JAB || kind == SK_FRENZY || kind == SK_DTHROW || kind == SK_CLAW) {
		int seqIndex = kind == SK_JAB ? 1 : (kind == SK_CLAW ? 2 : (kind == SK_FRENZY ? 3 : 4));
		int frames = kSeq[seqIndex][wep];
		if (kind == SK_CLAW && dual)
			frames = 16;
		if (frames < 1)
			frames = mode0;
		int result = Fpa(frames, accel, 0, cc, wep, kind, form, weaponIas, wsm) + 1;
		if (kind == SK_JAB)
			shown = (int)(100 * result / 3) / 100.0;
		else
			shown = result / 2.0;
	}
	else if (kind == SK_SEQ) {
		bool throwing = leftMain ? hands.throwL : hands.throwR;
		int frames = SequenceLength(seq, mainWc, throwing);
		if (frames < 1)
			frames = mode0;
		shown = Fpa(frames, accel, 0, cc, wep, kind, form, weaponIas, wsm);
	}
	else if (kind == SK_THROW) {
		shown = Fpa(kThrowFrames[cc], accel, start, cc, wep, kind, form, weaponIas, wsm);
	}
	else if (kind == SK_KICK) {
		shown = Fpa(13, accel, start, cc, wep, kind, form, weaponIas, wsm);
	}
	else if (kind == SK_SMITE) {
		shown = Fpa(12, accel, start, cc, wep, kind, form, weaponIas, wsm);
	}
	else if (kind == SK_TRAP) {
		shown = Fpa(8, accel, start, cc, wep, kind, form, weaponIas, wsm);
	}
	else {
		double first = Fpa(mode0, accel, start, cc, wep, kind, form, weaponIas, wsm);
		shown = first;
		if (form == 0 && kind == SK_STD) {
			double second = Fpa(mode1, accel, start, cc, wep, kind, form, weaponIas, wsm);
			shown = (first + second) / 2.0;
			if (dual) {
				double off = Fpa(12, accel2, 0, cc, wep, kind, form, hands.iasL, wsm2);
				shown = (shown + off) / 2.0;
			}
		}
	}

	if (shown < 1)
		shown = 1;
	out.frames = shown;
	out.aps = ApsFrom(shown);
	if (out.text[0] == 0)
		FormatFrames(out.text, 48, shown);
}

}

BreakpointsDisplay* BreakpointsDisplay::display = nullptr; // Corrected initialization

BreakpointsDisplay::BreakpointsDisplay(std::string name2) {
	int yPos = 10;
	int width = 165;

	InitializeCriticalSection(&crit);
	SetY(yPos);
	SetXSize(width);

	LoadConfig();

	SetName(name2);
	SetActive(true);
	SetMinimized(true);

	display = this;
}

BreakpointsDisplay::~BreakpointsDisplay() {
	Lock();
	// Remove all hooks associated with the display
	while (!Hooks.empty()) { // Changed condition
		delete Hooks.front(); // Corrected iterator usage
		Hooks.pop_front(); // Added to remove the element from the list
	}
	Unlock();
	DeleteCriticalSection(&crit);
}

void BreakpointsDisplay::LoadConfig() {
	int height = 300;
	int xPos = 5;
	SetX(xPos);
	SetYSize(height);
}

void BreakpointsDisplay::SetX(unsigned int newX) {
	if (newX <= Hook::GetScreenWidth()) { // Unsigned comparison correction
		Lock();
		x = newX;
		Unlock();
	}
}

void BreakpointsDisplay::SetY(unsigned int newY) {
	if (newY <= Hook::GetScreenHeight()) { // Unsigned comparison correction
		Lock();
		y = newY + 51;
		Unlock();
	}
}

void BreakpointsDisplay::SetXSize(unsigned int newXSize) {
	if (newXSize <= (Hook::GetScreenWidth() - GetX())) { // Unsigned comparison correction
		Lock();
		xSize = newXSize - 38;
		Unlock();
	}
}

void BreakpointsDisplay::SetYSize(unsigned int newYSize) {
	if (newYSize <= (Hook::GetScreenHeight() - GetY())) { // Unsigned comparison correction
		Lock();
		ySize = newYSize;
		Unlock();
	}
}

bool BreakpointsDisplay::InRange(unsigned int x, unsigned int y) {
	return IsActive() &&
		x >= GetX() && y >= GetY() &&
		x <= GetX() + GetXSize() && y <= GetY() + GetYSize();
}

void BreakpointsDisplay::Draw() {
	display->Lock();
	display->OnDraw();
	display->Unlock();
}

void BreakpointsDisplay::OnDraw() {
	UnitAny* unit = D2CLIENT_GetPlayerUnit();
	if (!unit)
		return;

	// Check if the character screen is open
	if (!D2CLIENT_GetUIState(0x02)) {
		return;  // Exit if the character screen is not open
	}

	int column1 = GetX() + 5;
	int column2 = column1 + 25;

	if (D2CLIENT_GetUIState(UI_MERC)) {
		unit = D2CLIENT_GetMercUnit();
		if (!unit)
			return;
	}
	for (auto& hook : Hooks) {
		hook->OnDraw();
	}

	int y = GetY();
	RECT pRect{};
	pRect.left = GetX();
	pRect.top = y;
	pRect.right = x + GetXSize();
	pRect.bottom = y + GetYSize();

	Drawing::Boxhook::Draw(GetX(), GetY(), GetXSize(), GetYSize(), White, Drawing::BTThreeFourths);
	Drawing::Framehook::DrawRectStub(&pRect);

	BnetData* pData = (*p_D2LAUNCH_BnData);

	int currentFCR = static_cast<int>(D2COMMON_GetUnitStat(unit, STAT_FASTERCAST, 0)); // Casting to int
	int currentFCRFrames = 0;
	std::string nextBreakpointFCR;
	int currentFHR = static_cast<int>(D2COMMON_GetUnitStat(unit, STAT_FASTERHITRECOVERY, 0)); // Casting to int
	int currentFHRFrames = 0;
	std::string nextBreakpointFHR;



	// Calculate current frames for each character class
	switch (pData->nCharClass) {
	case 0: // Amazon
		if (currentFCR >= 152) {
			currentFCRFrames = 11;
			nextBreakpointFCR = "MAX";
		}
		else if (currentFCR >= 99) {
			currentFCRFrames = 12;
			nextBreakpointFCR = std::to_string(152 - currentFCR);
		}
		else if (currentFCR >= 68) {
			currentFCRFrames = 13;
			nextBreakpointFCR = std::to_string(99 - currentFCR);
		}
		else if (currentFCR >= 48) {
			currentFCRFrames = 14;
			nextBreakpointFCR = std::to_string(68 - currentFCR);
		}
		else if (currentFCR >= 32) {
			currentFCRFrames = 15;
			nextBreakpointFCR = std::to_string(48 - currentFCR);
		}
		else if (currentFCR >= 22) {
			currentFCRFrames = 16;
			nextBreakpointFCR = std::to_string(32 - currentFCR);
		}
		else if (currentFCR >= 14) {
			currentFCRFrames = 17;
			nextBreakpointFCR = std::to_string(22 - currentFCR);
		}
		else if (currentFCR >= 7) {
			currentFCRFrames = 18;
			nextBreakpointFCR = std::to_string(14 - currentFCR);
		}
		else {
			currentFCRFrames = 19;
			nextBreakpointFCR = std::to_string(7 - currentFCR);
		}

		if (currentFHR >= 600) {
			currentFHRFrames = 3;
			nextBreakpointFHR = "MAX";
		}
		else if (currentFHR >= 174) {
			currentFHRFrames = 4;
			nextBreakpointFHR = std::to_string(600 - currentFHR);
		}
		else if (currentFHR >= 86) {
			currentFHRFrames = 5;
			nextBreakpointFHR = std::to_string(174 - currentFHR);
		}
		else if (currentFHR >= 52) {
			currentFHRFrames = 6;
			nextBreakpointFHR = std::to_string(86 - currentFHR);
		}
		else if (currentFHR >= 32) {
			currentFHRFrames = 7;
			nextBreakpointFHR = std::to_string(52 - currentFHR);
		}
		else if (currentFHR >= 20) {
			currentFHRFrames = 8;
			nextBreakpointFHR = std::to_string(32 - currentFHR);
		}
		else if (currentFHR >= 13) {
			currentFHRFrames = 9;
			nextBreakpointFHR = std::to_string(20 - currentFHR);
		}
		else if (currentFHR >= 6) {
			currentFHRFrames = 10;
			nextBreakpointFHR = std::to_string(13 - currentFHR);
		}
		else {
			currentFHRFrames = 11;
			nextBreakpointFHR = std::to_string(6 - currentFHR);
		}
		break;
	case 1: // Sorceress
		if (D2CLIENT_GetPlayerUnit()->pInfo->pRightSkill->pSkillInfo->wSkillId == 0x35 ||
			D2CLIENT_GetPlayerUnit()->pInfo->pLeftSkill->pSkillInfo->wSkillId == 0x35 ||
			D2CLIENT_GetPlayerUnit()->pInfo->pRightSkill->pSkillInfo->wSkillId == 0x31 ||
			D2CLIENT_GetPlayerUnit()->pInfo->pLeftSkill->pSkillInfo->wSkillId == 0x31) {
			if (currentFCR >= 194) {
				currentFCRFrames = 11;
				nextBreakpointFCR = "MAX";
			}
			else if (currentFCR >= 117) {
				currentFCRFrames = 12;
				nextBreakpointFCR = std::to_string(194 - currentFCR);
			}
			else if (currentFCR >= 78) {
				currentFCRFrames = 13;
				nextBreakpointFCR = std::to_string(117 - currentFCR);
			}
			else if (currentFCR >= 52) {
				currentFCRFrames = 14;
				nextBreakpointFCR = std::to_string(78 - currentFCR);
			}
			else if (currentFCR >= 35) {
				currentFCRFrames = 15;
				nextBreakpointFCR = std::to_string(52 - currentFCR);
			}
			else if (currentFCR >= 23) {
				currentFCRFrames = 16;
				nextBreakpointFCR = std::to_string(35 - currentFCR);
			}
			else if (currentFCR >= 15) {
				currentFCRFrames = 17;
				nextBreakpointFCR = std::to_string(23 - currentFCR);
			}
			else if (currentFCR >= 7) {
				currentFCRFrames = 18;
				nextBreakpointFCR = std::to_string(15 - currentFCR);
			}
			else {
				currentFCRFrames = 19;
				nextBreakpointFCR = std::to_string(9 - currentFCR);
			}
		}
		else {
			if (currentFCR >= 200) {
				currentFCRFrames = 7;
				nextBreakpointFCR = "MAX";
			}
			else if (currentFCR >= 105) {
				currentFCRFrames = 8;
				nextBreakpointFCR = std::to_string(200 - currentFCR);
			}
			else if (currentFCR >= 63) {
				currentFCRFrames = 9;
				nextBreakpointFCR = std::to_string(105 - currentFCR);
			}
			else if (currentFCR >= 37) {
				currentFCRFrames = 10;
				nextBreakpointFCR = std::to_string(63 - currentFCR);
			}
			else if (currentFCR >= 20) {
				currentFCRFrames = 11;
				nextBreakpointFCR = std::to_string(37 - currentFCR);
			}
			else if (currentFCR >= 9) {
				currentFCRFrames = 12;
				nextBreakpointFCR = std::to_string(20 - currentFCR);
			}
			else {
				currentFCRFrames = 13;
				nextBreakpointFCR = std::to_string(9 - currentFCR);
			}
		}
		if (currentFHR >= 1480) {
			currentFHRFrames = 4;
			nextBreakpointFHR = "MAX";
		}
		else if (currentFHR >= 280) {
			currentFHRFrames = 5;
			nextBreakpointFHR = std::to_string(1480 - currentFHR);
		}
		else if (currentFHR >= 142) {
			currentFHRFrames = 6;
			nextBreakpointFHR = std::to_string(280 - currentFHR);
		}
		else if (currentFHR >= 86) {
			currentFHRFrames = 7;
			nextBreakpointFHR = std::to_string(142 - currentFHR);
		}
		else if (currentFHR >= 60) {
			currentFHRFrames = 8;
			nextBreakpointFHR = std::to_string(86 - currentFHR);
		}
		else if (currentFHR >= 42) {
			currentFHRFrames = 9;
			nextBreakpointFHR = std::to_string(60 - currentFHR);
		}
		else if (currentFHR >= 30) {
			currentFHRFrames = 10;
			nextBreakpointFHR = std::to_string(42 - currentFHR);
		}
		else if (currentFHR >= 20) {
			currentFHRFrames = 11;
			nextBreakpointFHR = std::to_string(30 - currentFHR);
		}
		else if (currentFHR >= 14) {
			currentFHRFrames = 12;
			nextBreakpointFHR = std::to_string(20 - currentFHR);
		}
		else if (currentFHR >= 9) {
			currentFHRFrames = 13;
			nextBreakpointFHR = std::to_string(14 - currentFHR);
		}
		else if (currentFHR >= 5) {
			currentFHRFrames = 14;
			nextBreakpointFHR = std::to_string(9 - currentFHR);
		}
		else {
			currentFHRFrames = 15;
			nextBreakpointFHR = std::to_string(5 - currentFHR);
		}

		break;

	case 2: // Necromancer
		if (D2COMMON_GetUnitState(unit, 176)) { // Vampire form
			if (currentFCR >= 180) {
				currentFCRFrames = 13;
				nextBreakpointFCR = "MAX";
			}
			else if (currentFCR >= 120) {
				currentFCRFrames = 14;
				nextBreakpointFCR = std::to_string(180 - currentFCR);
			}
			else if (currentFCR >= 86) {
				currentFCRFrames = 15;
				nextBreakpointFCR = std::to_string(120 - currentFCR);
			}
			else if (currentFCR >= 65) {
				currentFCRFrames = 16;
				nextBreakpointFCR = std::to_string(86 - currentFCR);
			}
			else if (currentFCR >= 48) {
				currentFCRFrames = 17;
				nextBreakpointFCR = std::to_string(65 - currentFCR);
			}
			else if (currentFCR >= 35) {
				currentFCRFrames = 18;
				nextBreakpointFCR = std::to_string(48 - currentFCR);
			}
			else if (currentFCR >= 24) {
				currentFCRFrames = 19;
				nextBreakpointFCR = std::to_string(35 - currentFCR);
			}
			else if (currentFCR >= 18) {
				currentFCRFrames = 20;
				nextBreakpointFCR = std::to_string(24 - currentFCR);
			}
			else if (currentFCR >= 11) {
				currentFCRFrames = 21;
				nextBreakpointFCR = std::to_string(18 - currentFCR);
			}
			else if (currentFCR >= 6) {
				currentFCRFrames = 22;
				nextBreakpointFCR = std::to_string(11 - currentFCR);
			}
			else {
				currentFCRFrames = 23;
				nextBreakpointFCR = std::to_string(6 - currentFCR);
			}
		}
		else { // Human form (default)
			if (currentFCR >= 125) {
				currentFCRFrames = 9;
				nextBreakpointFCR = "MAX";
			}
			else if (currentFCR >= 75) {
				currentFCRFrames = 10;
				nextBreakpointFCR = std::to_string(125 - currentFCR);
			}
			else if (currentFCR >= 48) {
				currentFCRFrames = 11;
				nextBreakpointFCR = std::to_string(75 - currentFCR);
			}
			else if (currentFCR >= 30) {
				currentFCRFrames = 12;
				nextBreakpointFCR = std::to_string(48 - currentFCR);
			}
			else if (currentFCR >= 18) {
				currentFCRFrames = 13;
				nextBreakpointFCR = std::to_string(30 - currentFCR);
			}
			else if (currentFCR >= 9) {
				currentFCRFrames = 14;
				nextBreakpointFCR = std::to_string(18 - currentFCR);
			}
			else {
				currentFCRFrames = 15;
				nextBreakpointFCR = std::to_string(9 - currentFCR);
			}
		}
		if (currentFHR >= 377) {
			currentFHRFrames = 4;
			nextBreakpointFHR = "MAX";
		}
		else if (currentFHR >= 152) {
			currentFHRFrames = 5;
			nextBreakpointFHR = std::to_string(377 - currentFHR);
		}
		else if (currentFHR >= 86) {
			currentFHRFrames = 6;
			nextBreakpointFHR = std::to_string(152 - currentFHR);
		}
		else if (currentFHR >= 56) {
			currentFHRFrames = 7;
			nextBreakpointFHR = std::to_string(86 - currentFHR);
		}
		else if (currentFHR >= 39) {
			currentFHRFrames = 8;
			nextBreakpointFHR = std::to_string(56 - currentFHR);
		}
		else if (currentFHR >= 26) {
			currentFHRFrames = 9;
			nextBreakpointFHR = std::to_string(39 - currentFHR);
		}
		else if (currentFHR >= 16) {
			currentFHRFrames = 10;
			nextBreakpointFHR = std::to_string(26 - currentFHR);
		}
		else if (currentFHR >= 10) {
			currentFHRFrames = 11;
			nextBreakpointFHR = std::to_string(16 - currentFHR);
		}
		else if (currentFHR >= 5) {
			currentFHRFrames = 12;
			nextBreakpointFHR = std::to_string(10 - currentFHR);
		}
		else {
			currentFHRFrames = 13;
			nextBreakpointFHR = std::to_string(5 - currentFHR);
		}

		break;
	case 3: // Paladin
		if (currentFCR >= 125) {
			currentFCRFrames = 9;
			nextBreakpointFCR = "MAX";
		}
		else if (currentFCR >= 75) {
			currentFCRFrames = 10;
			nextBreakpointFCR = std::to_string(125 - currentFCR);
		}
		else if (currentFCR >= 48) {
			currentFCRFrames = 11;
			nextBreakpointFCR = std::to_string(75 - currentFCR);
		}
		else if (currentFCR >= 30) {
			currentFCRFrames = 12;
			nextBreakpointFCR = std::to_string(48 - currentFCR);
		}
		else if (currentFCR >= 18) {
			currentFCRFrames = 13;
			nextBreakpointFCR = std::to_string(30 - currentFCR);
		}
		else if (currentFCR >= 9) {
			currentFCRFrames = 14;
			nextBreakpointFCR = std::to_string(18 - currentFCR);
		}
		else {
			currentFCRFrames = 15;
			nextBreakpointFCR = std::to_string(9 - currentFCR);
		}
		if (currentFHR >= 4680) {
			currentFHRFrames = 2;
			nextBreakpointFHR = "MAX";
		}
		else if (currentFHR >= 200) {
			currentFHRFrames = 3;
			nextBreakpointFHR = std::to_string(4680 - currentFHR);
		}
		else if (currentFHR >= 86) {
			currentFHRFrames = 4;
			nextBreakpointFHR = std::to_string(200 - currentFHR);
		}
		else if (currentFHR >= 48) {
			currentFHRFrames = 5;
			nextBreakpointFHR = std::to_string(86 - currentFHR);
		}
		else if (currentFHR >= 27) {
			currentFHRFrames = 6;
			nextBreakpointFHR = std::to_string(48 - currentFHR);
		}
		else if (currentFHR >= 15) {
			currentFHRFrames = 7;
			nextBreakpointFHR = std::to_string(27 - currentFHR);
		}
		else if (currentFHR >= 7) {
			currentFHRFrames = 8;
			nextBreakpointFHR = std::to_string(15 - currentFHR);
		}
		else {
			currentFHRFrames = 9;
			nextBreakpointFHR = std::to_string(7 - currentFHR);
		}

		break;
	case 4: // Barbarian
		if (currentFCR >= 200) {
			currentFCRFrames = 7;
			nextBreakpointFCR = "MAX";
		}
		else if (currentFCR >= 105) {
			currentFCRFrames = 8;
			nextBreakpointFCR = std::to_string(200 - currentFCR);
		}
		else if (currentFCR >= 63) {
			currentFCRFrames = 9;
			nextBreakpointFCR = std::to_string(105 - currentFCR);
		}
		else if (currentFCR >= 37) {
			currentFCRFrames = 10;
			nextBreakpointFCR = std::to_string(63 - currentFCR);
		}
		else if (currentFCR >= 20) {
			currentFCRFrames = 11;
			nextBreakpointFCR = std::to_string(37 - currentFCR);
		}
		else if (currentFCR >= 9) {
			currentFCRFrames = 12;
			nextBreakpointFCR = std::to_string(20 - currentFCR);
		}
		else {
			currentFCRFrames = 13;
			nextBreakpointFCR = std::to_string(9 - currentFCR);
		}
		if (currentFHR >= 4680) {
			currentFHRFrames = 2;
			nextBreakpointFHR = "MAX";
		}
		else if (currentFHR >= 200) {
			currentFHRFrames = 3;
			nextBreakpointFHR = std::to_string(4680 - currentFHR);
		}
		else if (currentFHR >= 86) {
			currentFHRFrames = 4;
			nextBreakpointFHR = std::to_string(200 - currentFHR);
		}
		else if (currentFHR >= 48) {
			currentFHRFrames = 5;
			nextBreakpointFHR = std::to_string(86 - currentFHR);
		}
		else if (currentFHR >= 27) {
			currentFHRFrames = 6;
			nextBreakpointFHR = std::to_string(48 - currentFHR);
		}
		else if (currentFHR >= 15) {
			currentFHRFrames = 7;
			nextBreakpointFHR = std::to_string(27 - currentFHR);
		}
		else if (currentFHR >= 7) {
			currentFHRFrames = 8;
			nextBreakpointFHR = std::to_string(15 - currentFHR);
		}
		else {
			currentFHRFrames = 9;
			nextBreakpointFHR = std::to_string(7 - currentFHR);
		}
		break;
	case 5: // Druid
		if (D2COMMON_GetUnitState(unit, 139)) { // Werewolf form
			if (currentFCR >= 157) {
				currentFCRFrames = 9;
				nextBreakpointFCR = "MAX";
			}
			else if (currentFCR >= 95) {
				currentFCRFrames = 10;
				nextBreakpointFCR = std::to_string(157 - currentFCR);
			}
			else if (currentFCR >= 60) {
				currentFCRFrames = 11;
				nextBreakpointFCR = std::to_string(95 - currentFCR);
			}
			else if (currentFCR >= 40) {
				currentFCRFrames = 12;
				nextBreakpointFCR = std::to_string(60 - currentFCR);
			}
			else if (currentFCR >= 26) {
				currentFCRFrames = 13;
				nextBreakpointFCR = std::to_string(40 - currentFCR);
			}
			else if (currentFCR >= 14) {
				currentFCRFrames = 14;
				nextBreakpointFCR = std::to_string(26 - currentFCR);
			}
			else if (currentFCR >= 6) {
				currentFCRFrames = 15;
				nextBreakpointFCR = std::to_string(14 - currentFCR);
			}
			else {
				currentFCRFrames = 16;
				nextBreakpointFCR = std::to_string(6 - currentFCR);
			}
			if (currentFHR >= 280) {
				currentFHRFrames = 2;
				nextBreakpointFHR = "MAX";
			}
			else if (currentFHR >= 86) {
				currentFHRFrames = 3;
				nextBreakpointFHR = std::to_string(280 - currentFHR);
			}
			else if (currentFHR >= 42) {
				currentFHRFrames = 4;
				nextBreakpointFHR = std::to_string(86 - currentFHR);
			}
			else if (currentFHR >= 20) {
				currentFHRFrames = 5;
				nextBreakpointFHR = std::to_string(42 - currentFHR);
			}
			else if (currentFHR >= 9) {
				currentFHRFrames = 6;
				nextBreakpointFHR = std::to_string(20 - currentFHR);
			}
			else {
				currentFHRFrames = 7;
				nextBreakpointFHR = std::to_string(9 - currentFHR);
			}
		}
		else if (D2COMMON_GetUnitState(unit, 140)) { // Werebear form
			if (currentFCR >= 163) {
				currentFCRFrames = 9;
				nextBreakpointFCR = "MAX";
			}
			else if (currentFCR >= 99) {
				currentFCRFrames = 10;
				nextBreakpointFCR = std::to_string(163 - currentFCR);
			}
			else if (currentFCR >= 63) {
				currentFCRFrames = 11;
				nextBreakpointFCR = std::to_string(99 - currentFCR);
			}
			else if (currentFCR >= 40) {
				currentFCRFrames = 12;
				nextBreakpointFCR = std::to_string(63 - currentFCR);
			}
			else if (currentFCR >= 26) {
				currentFCRFrames = 13;
				nextBreakpointFCR = std::to_string(40 - currentFCR);
			}
			else if (currentFCR >= 15) {
				currentFCRFrames = 14;
				nextBreakpointFCR = std::to_string(26 - currentFCR);
			}
			else if (currentFCR >= 7) {
				currentFCRFrames = 15;
				nextBreakpointFCR = std::to_string(15 - currentFCR);
			}
			else {
				currentFCRFrames = 16;
				nextBreakpointFCR = std::to_string(7 - currentFCR);
			}
			if (currentFHR >= 360) {
				currentFHRFrames = 4;
				nextBreakpointFHR = "MAX";
			}
			else if (currentFHR >= 152) {
				currentFHRFrames = 5;
				nextBreakpointFHR = std::to_string(360 - currentFHR);
			}
			else if (currentFHR >= 86) {
				currentFHRFrames = 6;
				nextBreakpointFHR = std::to_string(152 - currentFHR);
			}
			else if (currentFHR >= 54) {
				currentFHRFrames = 7;
				nextBreakpointFHR = std::to_string(86 - currentFHR);
			}
			else if (currentFHR >= 37) {
				currentFHRFrames = 8;
				nextBreakpointFHR = std::to_string(54 - currentFHR);
			}
			else if (currentFHR >= 24) {
				currentFHRFrames = 9;
				nextBreakpointFHR = std::to_string(37 - currentFHR);
			}
			else if (currentFHR >= 16) {
				currentFHRFrames = 10;
				nextBreakpointFHR = std::to_string(24 - currentFHR);
			}
			else if (currentFHR >= 10) {
				currentFHRFrames = 11;
				nextBreakpointFHR = std::to_string(16 - currentFHR);
			}
			else if (currentFHR >= 5) {
				currentFHRFrames = 12;
				nextBreakpointFHR = std::to_string(10 - currentFHR);
			}
			else {
				currentFHRFrames = 13;
				nextBreakpointFHR = std::to_string(5 - currentFHR);
			}
		}
		else { // Human form (default)
			if (currentFCR >= 163) {
				currentFCRFrames = 10;
				nextBreakpointFCR = "MAX";
			}
			else if (currentFCR >= 99) {
				currentFCRFrames = 11;
				nextBreakpointFCR = std::to_string(163 - currentFCR);
			}
			else if (currentFCR >= 68) {
				currentFCRFrames = 12;
				nextBreakpointFCR = std::to_string(99 - currentFCR);
			}
			else if (currentFCR >= 46) {
				currentFCRFrames = 13;
				nextBreakpointFCR = std::to_string(68 - currentFCR);
			}
			else if (currentFCR >= 30) {
				currentFCRFrames = 14;
				nextBreakpointFCR = std::to_string(46 - currentFCR);
			}
			else if (currentFCR >= 19) {
				currentFCRFrames = 15;
				nextBreakpointFCR = std::to_string(30 - currentFCR);
			}
			else if (currentFCR >= 10) {
				currentFCRFrames = 16;
				nextBreakpointFCR = std::to_string(19 - currentFCR);
			}
			else if (currentFCR >= 4) {
				currentFCRFrames = 17;
				nextBreakpointFCR = std::to_string(10 - currentFCR);
			}
			else {
				currentFCRFrames = 18;
				nextBreakpointFCR = std::to_string(4 - currentFCR);
			}
			if (currentFHR >= 456) {
				currentFHRFrames = 4;
				nextBreakpointFHR = "MAX";
			}
			else if (currentFHR >= 174) {
				currentFHRFrames = 5;
				nextBreakpointFHR = std::to_string(456 - currentFHR);
			}
			else if (currentFHR >= 99) {
				currentFHRFrames = 6;
				nextBreakpointFHR = std::to_string(174 - currentFHR);
			}
			else if (currentFHR >= 63) {
				currentFHRFrames = 7;
				nextBreakpointFHR = std::to_string(99 - currentFHR);
			}
			else if (currentFHR >= 42) {
				currentFHRFrames = 8;
				nextBreakpointFHR = std::to_string(63 - currentFHR);
			}
			else if (currentFHR >= 29) {
				currentFHRFrames = 9;
				nextBreakpointFHR = std::to_string(42 - currentFHR);
			}
			else if (currentFHR >= 19) {
				currentFHRFrames = 10;
				nextBreakpointFHR = std::to_string(29 - currentFHR);
			}
			else if (currentFHR >= 13) {
				currentFHRFrames = 11;
				nextBreakpointFHR = std::to_string(19 - currentFHR);
			}
			else if (currentFHR >= 7) {
				currentFHRFrames = 12;
				nextBreakpointFHR = std::to_string(13 - currentFHR);
			}
			else if (currentFHR >= 3) {
				currentFHRFrames = 13;
				nextBreakpointFHR = std::to_string(7 - currentFHR);
			}
			else {
				currentFHRFrames = 14;
				nextBreakpointFHR = std::to_string(3 - currentFHR);
			}

		}
		break;

	case 6: // Assassin
		if (currentFCR >= 174) {
			currentFCRFrames = 9;
			nextBreakpointFCR = "MAX";
		}
		else if (currentFCR >= 102) {
			currentFCRFrames = 10;
			nextBreakpointFCR = std::to_string(174 - currentFCR);
		}
		else if (currentFCR >= 65) {
			currentFCRFrames = 11;
			nextBreakpointFCR = std::to_string(102 - currentFCR);
		}
		else if (currentFCR >= 42) {
			currentFCRFrames = 12;
			nextBreakpointFCR = std::to_string(65 - currentFCR);
		}
		else if (currentFCR >= 27) {
			currentFCRFrames = 13;
			nextBreakpointFCR = std::to_string(42 - currentFCR);
		}
		else if (currentFCR >= 16) {
			currentFCRFrames = 14;
			nextBreakpointFCR = std::to_string(27 - currentFCR);
		}
		else if (currentFCR >= 8) {
			currentFCRFrames = 15;
			nextBreakpointFCR = std::to_string(16 - currentFCR);
		}
		else {
			currentFCRFrames = 16;
			nextBreakpointFCR = std::to_string(8 - currentFCR);
		}
		if (currentFHR >= 4680) {
			currentFHRFrames = 2;
			nextBreakpointFHR = "MAX";
		}
		else if (currentFHR >= 200) {
			currentFHRFrames = 3;
			nextBreakpointFHR = std::to_string(4680 - currentFHR);
		}
		else if (currentFHR >= 86) {
			currentFHRFrames = 4;
			nextBreakpointFHR = std::to_string(200 - currentFHR);
		}
		else if (currentFHR >= 48) {
			currentFHRFrames = 5;
			nextBreakpointFHR = std::to_string(86 - currentFHR);
		}
		else if (currentFHR >= 27) {
			currentFHRFrames = 6;
			nextBreakpointFHR = std::to_string(48 - currentFHR);
		}
		else if (currentFHR >= 15) {
			currentFHRFrames = 7;
			nextBreakpointFHR = std::to_string(27 - currentFHR);
		}
		else if (currentFHR >= 7) {
			currentFHRFrames = 8;
			nextBreakpointFHR = std::to_string(15 - currentFHR);
		}
		else {
			currentFHRFrames = 9;
			nextBreakpointFHR = std::to_string(7 - currentFHR);
		}
		break;
	}

	// Now you can use currentFCR and nextBreakpointFCR in your text drawing function
	//HEADER
	Texthook::Draw(column1, (y += 8), None, 6, Gold,
		L"Breakpoints");
	Texthook::Draw(column1, (y += 2), None, 6, Black,
		L"_______________________");
	//FCR SECTION
	Texthook::Draw(column1, (y += 12), None, 6, Gold, L"FCR:\377c0 %d%%", currentFCR);
	Texthook::Draw(column2, (y += 16), None, 6, Gold,
		L"\377c0Frames:%d",
		currentFCRFrames);
	Texthook::Draw(column2, (y += 16), None, 6, Gold,
		L"\377c0Next BP:%s%S%s",
		(nextBreakpointFCR == "MAX" ? L"" : L"+"),
		nextBreakpointFCR.c_str(),
		(nextBreakpointFCR == "MAX" ? L"" : L"%"));
	Texthook::Draw(column1, (y += 2), None, 6, Black,
		L"_______________________");
	//FBR SECTION
	int fbr = UnitStat(unit, STAT_FASTERBLOCK);
	int fbrFrames = 0;
	std::string nextFbr = "MAX";
	int charClass = pData ? pData->nCharClass : 0;
	// Attack animations read the primary hand. Weapon swap parks the other
	// set in the secondary slots, and reading those was scoring that weapon.
	bool secondary = false;
	int wsm = 0;
	int wc = WC_HTH;
	EquippedAttack(unit, secondary != 0, wsm, wc);

	const BpStep* fbrSteps = kFbrStandard;
	int fbrCount = sizeof(kFbrStandard) / sizeof(kFbrStandard[0]);
	if (charClass == 0 && wc == WC_1HS) {
		fbrSteps = kFbrAmazonSwing;
		fbrCount = sizeof(kFbrAmazonSwing) / sizeof(kFbrAmazonSwing[0]);
	}
	else if (charClass == 1 || (charClass == 5 && D2COMMON_GetUnitState(unit, 139))) {
		fbrSteps = kFbrSorceress;
		fbrCount = sizeof(kFbrSorceress) / sizeof(kFbrSorceress[0]);
	}
	else if (charClass == 2 && D2COMMON_GetUnitState(unit, 176)) {
		fbrSteps = kFbrVampire;
		fbrCount = sizeof(kFbrVampire) / sizeof(kFbrVampire[0]);
	}
	else if (charClass == 2 || charClass == 5) {
		if (charClass == 5 && D2COMMON_GetUnitState(unit, 140)) {
			fbrSteps = kFbrWerebear;
			fbrCount = sizeof(kFbrWerebear) / sizeof(kFbrWerebear[0]);
		}
		else {
			fbrSteps = kFbrHuman;
			fbrCount = sizeof(kFbrHuman) / sizeof(kFbrHuman[0]);
		}
	}
	else if (charClass == 3 && D2COMMON_GetUnitState(unit, 101)) {
		fbrSteps = kFbrPaladinHoly;
		fbrCount = sizeof(kFbrPaladinHoly) / sizeof(kFbrPaladinHoly[0]);
	}
	else if (charClass == 4) {
		fbrSteps = kFbrBarbarian;
		fbrCount = sizeof(kFbrBarbarian) / sizeof(kFbrBarbarian[0]);
	}
	ApplyBp(fbr, fbrSteps, fbrCount, fbrFrames, nextFbr);

	Texthook::Draw(column1, (y += 12), None, 6, Gold, L"Block Rate:\377c0 %d%%", fbr);
	Texthook::Draw(column2, (y += 16), None, 6, Gold,
		L"\377c0Frames:%d",
		fbrFrames);
	Texthook::Draw(column2, (y += 16), None, 6, Gold,
		L"\377c0Next BP:%s%S%s",
		(nextFbr == "MAX" ? L"" : L"+"),
		nextFbr.c_str(),
		(nextFbr == "MAX" ? L"" : L"%"));
	Texthook::Draw(column1, (y += 2), None, 6, Black,
		L"_______________________");
	//FHR SECTION
	Texthook::Draw(column1, (y += 12), None, 6, Gold, L"FHR:\377c0 %d%%", currentFHR);
	Texthook::Draw(column2, (y += 16), None, 6, Gold,
		L"\377c0Frames:%d",
		currentFHRFrames);
	Texthook::Draw(column2, (y += 16), None, 6, Gold,
		L"\377c0Next BP:%s%S%s",
		(nextBreakpointFHR == "MAX" ? L"" : L"+"),
		nextBreakpointFHR.c_str(),
		(nextBreakpointFHR == "MAX" ? L"" : L"%"));
	Texthook::Draw(column1, (y += 2), None, 6, Black,
		L"_______________________");
	//FRW SECTION. Run/Walk has no frame breakpoints.
	Texthook::Draw(column1, (y += 12), None, 6, Gold, L"Run/Walk:\377c0 %d%%",
		UnitStat(unit, STAT_FASTERRUNWALK));
	Texthook::Draw(column1, (y += 2), None, 6, Black,
		L"_______________________");
	// IAS from gear, attack rate from skills and auras, weapon speed from what is equipped.
	int ias = UnitStat(unit, STAT_IAS);
	int skillRate = UnitStat(unit, STAT_ATTACKRATE);
	if (charClass < 0 || charClass > 6)
		charClass = 0;
	int form = 0;
	if (D2COMMON_GetUnitState(unit, 140))
		form = 1;
	else if (D2COMMON_GetUnitState(unit, 139))
		form = 2;
	Hands hands;
	ReadHands(unit, secondary != 0, hands);
	Skill* skill = ActiveSkill(unit);
	int skillId = (skill && skill->pSkillInfo) ? skill->pSkillInfo->wSkillId : 0;
	SkillKind kind = KindForSkill(skillId);
	SeqId seq = SeqForSkill(skillId);
	int skillLevel = (skill && unit) ? D2COMMON_GetSkillLevel(unit, skill, TRUE) : 0;
	if (skillLevel < 0)
		skillLevel = 0;
	AtkOut atk;
	ComputeAttack(charClass, form, kind, hands, ias, skillRate, seq, skillLevel, atk);
	std::string nextIas = "MAX";
	bool iasMatters = kind != SK_WW && !(kind == SK_SEQ && seq != SEQ_SAC);
	if (ias < 200 && iasMatters) {
		for (int n = ias + 1; n <= 200; ++n) {
			AtkOut trial;
			ComputeAttack(charClass, form, kind, hands, n, skillRate, seq, skillLevel, trial);
			if (trial.aps > atk.aps + 0.001) {
				nextIas = std::to_string(n - ias);
				break;
			}
		}
	}
	Texthook::Draw(column1, (y += 12), None, 6, Gold, L"IAS:\377c0 %d%%", ias);
	Texthook::Draw(column2, (y += 16), None, 6, Gold, L"\377c0Frames:%s", atk.text);
	Texthook::Draw(column2, (y += 16), None, 6, Gold, L"\377c0APS:%.2f", atk.aps);
	Texthook::Draw(column2, (y += 16), None, 6, Gold,
		L"\377c0Next BP:%s%S%s",
		(nextIas == "MAX" ? L"" : L"+"),
		nextIas.c_str(),
		(nextIas == "MAX" ? L"" : L"%"));
	Texthook::Draw(column1, (y += 2), None, 6, Black,
		L"_______________________");
	y += 8;

}


   // ... existing code ...
   bool BreakpointsDisplay::KeyClick(bool up, unsigned char key, long param) {
       // Implement the functionality here
       return false; // Placeholder return value
   }
   // ... existing code ...
bool BreakpointsDisplay::Click(bool up, unsigned int mouseX, unsigned int mouseY) {
	display->Lock();
	bool block = display->OnClick(up, mouseX, mouseY);
	display->Unlock();
	return block;
}

bool BreakpointsDisplay::OnClick(bool up, unsigned int x, unsigned int y) {
	UnitAny* unit = D2CLIENT_GetPlayerUnit();
	if (!unit)
		return false;

	return false;
}