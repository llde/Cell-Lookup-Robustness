#pragma once
#include <GameForms.h>
#include "TESFile.h"
#include <concurrent_unordered_map.h>

class TESWorldSpaceEx : public TESForm
{
public:
	TESWorldSpaceEx();
	~TESWorldSpaceEx();


	// bases
	TESFullName	fullName;	// 018
	TESTexture	texture;	// 024

	// members
	NiTPointerMap<TESObjectCELL>* cellMap;	// 030 - key is coordinates of cell: (x << 16 + y)
	TESObjectCELL* unk034;			// 034 - pointer to TESObjectCELL (always zero so far). May be the Persistant TESOBjectCELL
	NiTPointerMap <void>	map;		// 038 - NiTPointerMap<int, class TESTerrainLODQuadRoot *>
	TESWorldSpace* worldSpace048;	// 048
	UInt32			unk04C[(0x58 - 0x4C) >> 2];	// 04C
	TESClimate* climate;			// 058
	UInt32			worldFlags;			// 05C
	UInt32			unk060;				// 060
	NiTPointerMap <void> map064;		// 064 - $NiTPointerMap@IPAV?$BSSimpleList@PAVTESObjectREFR@@@@@@
	Character* character;		// 074
	void* ptr078;			// 078
	TESWorldSpace* parentWorldspace;	// 07C
	TESWaterForm* WaterForm;
	UInt32 unk084[5];
	float unk9C[4];   //WRLD bounds - Checks seems to imply this bounds cannot become bigger 
	std::map<UInt8 , std::map<std::tuple<SInt32,SInt32>, UInt32>>* cellOffsetsArray; //Repurposed
	float unk0AC[4];  //WRLD ESM Bounds - There are no sanity checks, but are setted only for ESM. //TODO: with the removal of only 1 ESM per wordspace this may need to change
	std::map<UInt8, UInt32>* recordOffsetsFromBeginningOfFiles;   //Repurposed 
	BSStringT			editorID;			// 0C0
	NiTPointerMap <void> map0C8;		// 0C8 - ?$NiTPointerMap@I_N@@
	UInt32			unk0D8[(0xE0 - 0xD8) >> 2];	// 0D8


	static inline int (__cdecl * CalcExtGroupBlockKey)(int x, int y) = (int (__cdecl*)(int,int))0x004C97A0;
	static inline int (__cdecl * CalcExtGroupSubBlockKey)(int x, int y) = (int (__cdecl*)(int,int)) 0x004C97C0;

};
class TESObjectCELLEx : public TESObjectCELL
{
public:
	struct LightingData
	{
		RGBA		ambient;
		RGBA		directional;
		RGBA		fog;
		float		fogNear;
		float		fogFar;
		UInt32		rotXY;
		UInt32		rotZ;
		float		directionalFade;
		float		fogClipDistance;
		std::map<UInt8,UInt32>* 		cellOffset;
	};
};