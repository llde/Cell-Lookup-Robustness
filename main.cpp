#include "obse/PluginAPI.h"
#include "obse/CommandTable.h"

#if OBLIVION
#include "obse/GameAPI.h"
#else
#include "obse_editor/EditorAPI.h"
#endif

#include "obse/GameForms.h"
#include "TESFile.h"
#include "TESWorldSpaceEx.h"
#include <obse_common/SafeWrite.h>

#include <ppl.h>
#include <concrt.h>
#include <concrtrm.h>
#include <concurrent_unordered_map.h>
using namespace concurrency;

IDebugLog		gLog("Cell Lookup Robustness.log");

PluginHandle  g_pluginHandle = kPluginHandle_Invalid;

int (* PrintMessageLog)(const char* fmt, ...) = (int ( *)(const char*, ...))0x004A7A60;

static bool UseWRLDOffsetsInFiles; // Keep the offset of the world frome very file if true.  
static bool GenerateAndUseOffsets;  //If True generate and use new offsets (require UseWRLDOffsetsInFiles), if False stub the entire offset reading and usage (vanilla too). 
static bool UsePerFileInteriorCellOffset; 
static bool TreatAllFilesLikeMAsterFiles; //Will change the check for ESP to return like record inside are records from ESM. To properly be used we need probably to properly address Cell offsets?
/*if GenerateAndUseOffsets is true, UseWRLDOffsetsInFiles must be true too  */


static void __fastcall TESWorldSpace_SaveOffsets(TESWorldSpaceEx* This, TESFile* file ){
	if(!This->recordOffsetsFromBeginningOfFiles){
		This->recordOffsetsFromBeginningOfFiles = new std::map<UInt8 , UInt32>();
	}
	if (This->recordOffsetsFromBeginningOfFiles->empty() ||  !This->recordOffsetsFromBeginningOfFiles->contains(file->fileIndex)) {
//		_MESSAGE("Loading offset from TESFIle %02x %s  %u for WRLD %s", file->fileIndex ,file->name, file->currentRecordOffset, This->GetEditorName());
		This->recordOffsetsFromBeginningOfFiles->insert_or_assign(file->fileIndex, file->currentRecordOffset);
	}
}

UInt32 WRLDOffsetReturn = 0x004F1EC9;
static __declspec(naked) void Hook_TESWorldSpace_SaveWRLDOffsets(void){
	__asm {
		pushad
		mov edx, edi
		mov ecx, esi
		call TESWorldSpace_SaveOffsets
		popad
		jmp [WRLDOffsetReturn]
	}
}

const char* Text = "Orcodiavolo %x";
static bool __fastcall Hook_TESWorldSpace_SeekRecordOffsets(TESWorldSpaceEx* This, UInt32 edx, TESFile* a2) {
//	__asm {int 3}
	if (!a2) return false;
//	_MESSAGE("WRLD %s   %f %f  %f %f" , This->GetEditorName(), This->unk9C[0],This->unk9C[1],This->unk9C[2],This->unk9C[3]);
//	_MESSAGE("WRLD %s   %f %f  %f %f" , This->GetEditorName(), This->unk0AC[0],This->unk0AC[1],This->unk0AC[2],This->unk0AC[3]);
	if (This->recordOffsetsFromBeginningOfFiles && This->recordOffsetsFromBeginningOfFiles->contains(a2->fileIndex)) {
		UInt32& offset = This->recordOffsetsFromBeginningOfFiles->at(a2->fileIndex);
		bool res = ThisStdCall(0x00451460, a2, offset);
		if (res) {
	//		_MESSAGE("Jumping to offset from TESFIle %02x %s for WRLD %s", a2->fileIndex, a2->name, This->GetEditorName());
			if (ThisStdCall(0x004511C0, a2) != FormType::kFormType_WorldSpace) {
				_MESSAGE("[ERR] Wrong Type");
				return false;
			}
			if (a2->currentRecordInfo.recordID != This->refID) {
				_MESSAGE("[ERR] Mismatched ID %08X %08X", This->refID, a2->currentRecordInfo.recordID);
				return false;
			}
		}
		else {
			_MESSAGE("[ERR] Failed Jumping to offset from TESFIle %02x %s for WRLD %s", a2->fileIndex ,a2->name, This->GetEditorName());
		}
		return res ;
	}
	/*if (This->recordOffsetsFromBeginningOfFiles) {
		return ThisStdCall(0x0044FAA0, a2) && ThisStdCall(0x00451460, a2, This->recordOffsetsFromBeginningOfFiles) && ThisStdCall(0x004511C0, a2) == 0x35 && a2->currentRecordInfo.recordID == This->refID;
	}*/
	_MESSAGE("[ERR] No offset found for wrld %s file %s  %x  %x", This->GetEditorName() , a2->name, This->recordOffsetsFromBeginningOfFiles, This->cellOffsetsArray);
	return false;
}

static bool __fastcall Hook_TESForm_IsFromMasterFile(TESForm* form) {
	return true;
}

UInt32 ReturnEndPostFixUp = 0x004F3268;

static int __fastcall ReportOffsetMissing(TESWorldSpaceEx* file){
	return PrintMessageLog("No OFST records for Worldspace %s (%08X)", file->GetEditorName(), file->refID);
}

static void __declspec(naked) Hook_TESWorldSpace_DoPostFixups() {
	__asm {
		mov ecx, esi
		call ReportOffsetMissing
		jmp [ReturnEndPostFixUp]
	}
}

UInt32* dword_B06048 = (UInt32*)0x00B06048; //CELL
UInt32* dword_B05E20 = (UInt32*)0x00B05E20; //GRUP
UInt32* dword_B0609C = (UInt32*)0x00B0609C; //TLOD
UInt32* roadRecordId = (UInt32*)0x00B060A8; //ROAD

static void __fastcall TESWorldSpace_SaveCellOffsets(TESWorldSpaceEx* This, TESFile* file ){
	UInt32 oofset = file->currentRecordOffset;
	if(!This->cellOffsetsArray) This->cellOffsetsArray = new std::map<UInt8 , std::map<std::tuple<SInt32,SInt32>, UInt32>>();
	file->FindForm(This);
	file->NextRecordEx(true);
	/*These 2 lines should gurantee the file is at first WRLD record  */
	//GRUP 1. These should be the main group of a wrld containing ROAD,persistant cell and cell blocks
	UInt32& wrldOffset = This->recordOffsetsFromBeginningOfFiles->at(file->fileIndex);
	std::map<std::tuple<SInt32,SInt32>, UInt32> cellOffsetsArray = std::map<std::tuple<SInt32,SInt32>, UInt32>();
	bool alreadyFixedUp = false;
	while(true){
		UInt32 type =  file->currentRecordInfo.chunkInfo.type;
	//	_MESSAGE("%c%c%c%c", ((char*)&type)[0],  ((char*)&type)[1], ((char*)&type)[2], ((char*)&type)[3] );
		if(type == *dword_B05E20){
			switch (file->currentRecordInfo.recordID) {
				case 0: //This sometimes is encountered on WRLD with only a single persistant cell. Maybe it indicate EndOfFile in ESPs?
					break;
				case 1: //WRLD SUB GRUP. RecordFlags is WRLD formid
				case 4: //BLOCK SUBGRUP (may appear without 6 prior if persistant cell not present), flags is SInt16 x,y to be read as a single int
				case 5: //SUBBLOCK SUBGRUP  flags is SInt16 x,y to be read as a single int
		//			_MESSAGE("%x", file->currentRecordInfo.recordID);
		//			_MESSAGE("%x", file->currentRecordInfo.recordFlags);
					file->NextRecordEx(true);
					continue;
				case 6: //CELL GRUP (contain single cells recordFlags is CELL formid (this may have been done becouse a CELL doesn't only have a CELL record but also a list of references)) Are CELLs record always at the beginning  of this group?
					file->NextGroup(); //Why this instead of  NextRecordEx? This lower chunklength by 0x14
					continue;
				default:
					_MESSAGE("[ERROR] Group type %x %x unhandled", file->currentRecordInfo.recordID, file->currentRecordInfo.recordFlags);
					break;
			}
		}
		if(type == *roadRecordId || type == *dword_B0609C){
			file->NextRecordEx(true);
		}
		else if (type == 0x4C4C4543 && (file->currentRecordInfo.recordFlags & 0x400) != 0){
			file->NextRecordEx(true);
		}
		else if(type == 0x4C4C4543) {//CELL
			SInt32 coords[2] = {0,0};
			for (UInt32 i = file->GetCurrrentChunkType(); i; i = file->GetCurrrentChunkType() ){
				//0x44494445  should be chunk type Data (sorted)
				//0x524C4358 is XCLR (REgion)
 				if ( i == 0x434C4358)
				{
					file->GetCurrentChunkData((char *)&coords, 8u);
					break;
				}

				if(!file->NextChunk()){
						break;
				}
			}
			//_MESSAGE("Process Cell %d %d , file %s", coords[0],coords[1], file->name);
			file->GoToRecordBeginning();
			UInt32 currentCellOffsetForFile =  file->currentRecordOffset  - wrldOffset;
			auto s = std::make_pair(coords[0], coords[1]);
			if(cellOffsetsArray.contains(s)) _MESSAGE("[ERROR] offset for same cell position in grid already exist");
			cellOffsetsArray.insert_or_assign(s, currentCellOffsetForFile);

			file->NextRecordEx(true);

		}
		else {
			break;
		}
	}
	file->JumpToRecord(oofset);
	if(!cellOffsetsArray.empty())
		This->cellOffsetsArray->insert_or_assign(file->fileIndex, cellOffsetsArray);
	_MESSAGE("Generated %u offsets for worldspace %s  %s", cellOffsetsArray.size() ,This->GetEditorName(), file->name);
	//_MESSAGE("%s %s %s %s", dword_B05E20, dword_B06048, dword_B0609C, dword_B060A8);
}
 
static UInt32 ReturnOnWRLDLoad = 0x004F21D6;
static void __declspec(naked) Hook_TESWorldSpace_SaveOffsetsOnFileLoad() {
	__asm {
		pushad
		mov ecx,esi
		mov edx,edi
		call TESWorldSpace_SaveCellOffsets
		popad
		mov     ecx, [esi+30h]
		cmp     [ecx+0Ch], ebx
		jmp [ReturnOnWRLDLoad]
	}
}

static void __fastcall TESWorldSpace_StubOffsets(TESWorldSpaceEx* This, TESFile* file ){
	file->FindForm(This);
	This->cellOffsetsArray = nullptr;
}
static void __declspec(naked) Hook_TESWorldSpace_StubOffset() {
	__asm {
		pushad
		mov ecx,esi
		mov edx,edi
		call TESWorldSpace_StubOffsets
		popad
		mov     ecx, [esi+30h]
		cmp     [ecx+0Ch], ebx
		jmp [ReturnOnWRLDLoad]
	}
}

/*
static bool __fastcall  TESWorldSpace_FindCellInWorlspace_NoOffsetLookup(TESWorldSpaceEx* This, UInt32 edx ,TESFile* file, UInt32 x, UInt32 y){
	if(file) return false;
	UInt32 block = TESWorldSpaceEx::CalcExtGroupBlockKey(x,y);
	UInt32 subBlock = TESWorldSpaceEx::CalcExtGroupSubBlockKey(x,y);
	if(!file->FindForm(This)) return false; //The WRLD was actually not found in file. Techincally never... but better safe then sorry
	file->NextRecordEx(true);
	while(true){
		while(true){
			_MESSAGE("%u", *dword_B05E20);
			if(file->currentChunk.type != *dword_B05E20) 
		}
	}
	return false;
}*/

static bool __fastcall  TESWorldSpace_FindCellInWorlspace_OffsetLookup(TESWorldSpaceEx* This, UInt32 edx ,TESFile* file, SInt32 x, SInt32 y){
	//if(!file) return false;
	if(This->cellOffsetsArray && This->recordOffsetsFromBeginningOfFiles){
		if(This->recordOffsetsFromBeginningOfFiles->contains(file->fileIndex)){
			UInt32& wrldOffset = This->recordOffsetsFromBeginningOfFiles->at(file->fileIndex);
			if(This->cellOffsetsArray->contains(file->fileIndex)){
				auto& fileOffsetArray = This->cellOffsetsArray->at(file->fileIndex);
				auto key = std::make_pair(x,y);
				if(fileOffsetArray.contains(key)){
					UInt32&  offset = fileOffsetArray.at(key);
					file->JumpToRecord(offset + wrldOffset);
					return true;
				}
	//			_MESSAGE("No offset for cell on this file %s %s %d-%d", file->name, This->GetEditorName(), x,y);
				return false;
			}
			_MESSAGE("No offsets for this file");
			return false;
		}
		_MESSAGE("No WRLD offset for file");
		return false;
	}
	_MESSAGE("No offset for cell lookup");
	return false;
}

//Check   sub_4D1570, there are some sus stuffs about cells


static bool __fastcall  TESObjectCELL_FindInFileFast(TESObjectCELL* This, UInt32 edx ,TESFile* file){
	if(This->IsInterior()){
		_MESSAGE("Called for interior %p %s. Offset %08X File : %s. Called from %08X", This, This->GetEditorID(), This->cellData.lighting->unk028, file->name, _ReturnAddress());
	}
	else {
		_MESSAGE("Called for Exterior Cell from %08X", _ReturnAddress());
	}
	if((This->flags0 & TESObjectCELL::TESObjectCELL::CellFlags::kFlags0_Interior) == TESObjectCELL::CellFlags::kFlags0_Interior){
		TESObjectCELLEx::LightingData* lightData = reinterpret_cast<TESObjectCELLEx::LightingData*>(This->cellData.lighting);
		if(lightData->cellOffset->contains(file->fileIndex)){
			UInt32 offset= lightData->cellOffset->at(file->fileIndex);
			if(offset == 0) {
				_MESSAGE("Offset is 0 but cannot be 0");
				return false;
			} 
			file->JumpToRecord(offset);
		}
		else {
			_MESSAGE("No offset found for Cell and file");
			return false;
		}
	}
	else {
		UInt32 x = This->cellData.coords->x,  y = This->cellData.coords->y;
		TESWorldSpace* world = This->worldSpace;
		if(world){
			UInt8 retn = ThisStdCallRetn<UInt8>(0x004EF520, world, file, x,y);
		} 
	}
	bool isGood = file->GetCurrentRecordType() == kFormType_Cell && file->currentRecordInfo.recordID == This->refID;
	if(isGood) _MESSAGE("Lookup good");
	else _MESSAGE("Lookup failed");
	return isGood;
}


static bool __fastcall  TESObjectCELL_LoadForm(TESObjectCELL* This, UInt32 edx ,TESFile* file){
	UInt32 offst = file->currentRecordOffset;
	return ThisStdCallRetn<UInt8>(0x004CD600 , This, file);
}
static UInt32 TESObjectCELL_LoadFormReturnAfterOffsetSave = 0x004CD645; 
static void __declspec(naked) TESObjectCELL_GeneratePerFileOffset_GetOffsetFromFile(void){
	__asm {
		mov eax, [ebx + 0x25C] // TESFile::currentRecordOffset;
		mov [ebp - 0x8] , eax    // -0x8 == var_8  aka currentRecordOffset in the local var zone
		jmp [TESObjectCELL_LoadFormReturnAfterOffsetSave]
	}
}

//TODO: This is used by TESObjectCELL_CopyFrom too. Check if to add an explicit hook to deallocate the offset map in the case. 
//It may be not used however...cells are quite static. Maybe cloned cells? they are possible but not that much useful
static TESObjectCELL::LightingData*  __fastcall TESObjectCELL_ResetCoordOrLight(TESObjectCELL* This){
	UInt32 retn = (UInt32)_ReturnAddress();
	_MESSAGE("ResetCoordOrLight called from %08X for %08X %s . %08X", retn, This, This->GetEditorID(),This->cellData.lighting);
	bool interiorCell = (This->flags0 & TESObjectCELL::CellFlags::kFlags0_Interior) == TESObjectCELL::CellFlags::kFlags0_Interior;
	UInt32 isAlloc = 0;
	if(!This->cellData.lighting) {
		if(interiorCell){
			This->cellData.lighting = static_cast<TESObjectCELL::LightingData*>(FormHeap_Allocate(sizeof(TESObjectCELL::LightingData)));
			isAlloc = 1;
		}
		else{
			This->cellData.coords = static_cast<TESObjectCELL::CellCoordinates*>(FormHeap_Allocate(sizeof(TESObjectCELL::CellCoordinates)));
		}
	}
	if(!This->cellData.lighting) return nullptr; // Bail out if allocator fails.
	if(interiorCell){
		void* savedUnk028 = This->cellData.lighting->unk028;
//		_MESSAGE("B %08X %u", This->cellData.lighting->unk028, isAlloc );
		memset(This->cellData.lighting, 0, sizeof(TESObjectCELL::LightingData));
		This->cellData.lighting->directionalFade = 1.0f;
		if(!isAlloc) This->cellData.lighting->unk028 = savedUnk028;
//		_MESSAGE("A %08X", This->cellData.lighting->unk028 );
	}
	else {
		memset(This->cellData.coords, 0, sizeof(TESObjectCELL::CellCoordinates));
	}
	return This->cellData.lighting; //Arbitrary choice of union discriminant
}

static void __fastcall TESObjectCELL_StoreOffsets(TESObjectCELL* This, UInt32 edx, TESFile* file,  UInt32 offset ){
	//WE are already in interior cells here
	TESObjectCELLEx::LightingData* lightData = reinterpret_cast<TESObjectCELLEx::LightingData*>(This->cellData.lighting);
	if(!lightData->cellOffset){
		_MESSAGE("Regenerate offsets for CELL %s", This->GetEditorID());
		lightData->cellOffset = new std::map<UInt8 , UInt32>();
	}
	_MESSAGE("CELL %08X %s : Save offset %08X for file  %s", This, This->GetEditorID() , offset ,file->name);
	lightData->cellOffset->insert_or_assign(file->fileIndex, offset);
}

static UInt32 TESObjectCELL_LoadFormReturnAfterOffsetStore = 0x004CD92D; 

static void __declspec(naked) TESObjectCELL_GeneratePerFileOffset_SaveNewOffsetInCell(void){
	__asm {
		pushad 
		mov  ecx, [ebp - 0x8] //Stored offset. Saved before continuing the cycle
		push ecx
		mov ecx, [ebp + 0x8]  //the TESFile pointer
		push ecx
		mov  ecx, edi
		call TESObjectCELL_StoreOffsets
		
	}
	_MESSAGE("Return to address %08X", _ReturnAddress());
	__asm {
		popad
		jmp [TESObjectCELL_LoadFormReturnAfterOffsetStore]
	}
}

static TESObjectCELL* __fastcall TESObjectCELL_Destructor(TESObjectCELL* This, UInt32 edx, bool deallocate){
	_MESSAGE("call destructor for CELL %08X %s dealloc: %u", This, This->GetEditorID(), deallocate);
	//TODO THIS NEED TO DEALLOCATE THE NEW MAP TOO. Do this is called only on game shutdown?
	return ThisStdCallRetn<TESObjectCELL*>(0x004D55E0, This, deallocate);
}

static bool __fastcall TESObjectCELL_CopyFrom(TESObjectCELL* This, UInt32 edx, TESObjectCELL* other){
	_MESSAGE("Copy for CELL %08X %s other: %08X  %s", This, This->GetEditorID(), other);
	return ThisStdCallRetn<bool>(0x004CDFF0, This, other);
}

//Avoid deleting the cellData
static void __fastcall TESObjectCELL_DestroyAllComponents(TESObjectCELL* This){
	_MESSAGE("DestroyAllComponents: Return to address %08X", _ReturnAddress());
	ThisStdCall(0x0041E450, &This->extraData);
}


void InstallPatches(){
	/*PRevent modlist clear when encountering an ESM flagged file, prevent ESM editing worldpsace bug if CELL and WRDL offsets are stubbed or properly implemented*/
	WriteRelJump(0x0046B74E, 0x0046B755);

	WriteRelJump(0x004F2150, 0x004F21B6); //TESWorldSpace::Load Skip OFST Offset Loading. Offsets will be regenerated at runtime as the current offsets cannot be used 
//	WriteRelJump(0x004F2192, 0x004F2198); //This only skip assignation, better to use only the hook before

	//The skipped code inside DoPostFixup create and assign offsets to the worldspace. This happens when the worldspace doesn't have an OFST record (or it's prevented loading)  and on ESM and WRLD bounds are inside a certain values (Tamriel IS)
	// Taking info from the first file were the worldspace is defined (but with the last ecnountered wrld record offset)
	WriteRelJump(0x004F2E7A, (UInt32)Hook_TESWorldSpace_DoPostFixups );

	// Fast Cell lookup, remove the isMaster requirement. This is a TESObjectCELL, and work for interior and exterior cells.
	// TODO maybe split checks if the custom routines for either WRLD or interior CELLS are disabled
	WriteRelJump(0x004CC5DC, 0x004CC5E7);

	/**
	This code seems to initialize a CELL object based on the data  of the last master in  the LO. In vanilla code theres only 1 ESM.
	IT do however iterate on all files in the modlist for the worldspace 
	We should probably make this construct from the last override?
	Also this wouldn't work if a CELL was defined in an ESP...
	Check wethever the code is actually being hit
		*/
	//	WriteRelJump(0x004F16D5, 0x004F16E4); //Disabling Is_Master check; Useful? Seems the code here iterate on all modlist of a CELL record, and build something only if from master. But if override file 0 is a ùESP all sunsequent files are necessarely ESP so the loop is bogus

//FIXME: TODO Force off bCheckOffsetOnLoad as sanity check
	if(UseWRLDOffsetsInFiles){
		_MESSAGE("[INFO] Use custom WRLD record offset routine, use fast offset for multiple files");
		/*Change offset to WRLD functionality to be per file */
		WriteRelJump(0x004F1EB2, (UInt32)Hook_TESWorldSpace_SaveWRLDOffsets );
		WriteRelJump(0x004EF740, (UInt32)Hook_TESWorldSpace_SeekRecordOffsets);
	}

	if(!UseWRLDOffsetsInFiles && GenerateAndUseOffsets){
		_MESSAGE("[WARN] Cannot use offset lookup when multifile wrld offset are disabled. Non offset lookup used");
	}
	if(UseWRLDOffsetsInFiles && GenerateAndUseOffsets){
		//TESWorldSpace::Load Generate Offsets (intercept after full WRLD record Load, before assigning cellmap)
		WriteRelJump(0x004F21D0, (UInt32)Hook_TESWorldSpace_SaveOffsetsOnFileLoad ); 
		WriteRelJump(0x004EF520, (UInt32)TESWorldSpace_FindCellInWorlspace_OffsetLookup ); //Use Fast path for Cell Lookup
		_MESSAGE("[INFO]  Use advanced per file, per worldspace offsets for fast search");
	}
	else {
		_MESSAGE("[INFO]  Use always non offset path for world cell lookup");
		WriteRelJump(0x004EF533, 0x004EF58B); //Always skip fast path and use slow search for every file
		WriteRelJump(0x004F21D0, (UInt32)Hook_TESWorldSpace_StubOffset ); 
		//WriteRelJump(0x004EF520, (UInt32)TESWorldSpace_FindCellInWorlspace_NoOffsetLookup ); //Stop the Fast path for Cell Lookup
	}
	if(UsePerFileInteriorCellOffset){
		_MESSAGE("[INFO] Use per-file offsets for interior cells");
		SafeWrite32(0x00A46A3C , TESObjectCELL_FindInFileFast);
		WriteRelJump(0x004CD62A, TESObjectCELL_GeneratePerFileOffset_GetOffsetFromFile);
		WriteRelJump(0x004CD732, TESObjectCELL_GeneratePerFileOffset_SaveNewOffsetInCell);
		SafeWrite32(0x00A469E4 , TESObjectCELL_Destructor);
		SafeWrite32(0x00A46A88, TESObjectCELL_CopyFrom ); //Seems uncalled. In case how should we handle the offset map copy?
		WriteRelJump(0x004CA710 , TESObjectCELL_ResetCoordOrLight); 
		SafeWrite8(0x004CD850, 0x24); //XCLL  (lighting data) chunks, read 0x28 byte of data, but only 0x24 byte actually defined in the chunk
		SafeWrite32(0x00A469EC, TESObjectCELL_DestroyAllComponents ); 

	//TODO Interior CELL LightingData include an Offset for the interior CELL used in TESObjectCELL::FindInFileFast
	}

//	WriteRelJump(0x004DB4F7, 0x004DB507);  //IsPersistantRef GetISMaster check

//	WriteRelJump(0x0044FAA0, (UInt32)Hook_TESForm_IsFromMasterFile);

//	WriteRelJump(0x00412990, (UInt32)Hook_TESForm_IsFromMasterFile);
	//TODO TESWorldSpace::DoPostFixups have a offset check for masters when bCheckCellOffsetsOnInit ini settings is 1. USe this settings to see if to generate or not offsets?
}


extern "C" {

bool OBSEPlugin_Query(const OBSEInterface * obse, PluginInfo * info)
{
	_MESSAGE("Plugin query");

	// fill out the info structure
	info->infoVersion = PluginInfo::kInfoVersion;
	info->name = "Cell Lookup Robustness";
	info->version = MAKE_OBLIVION_VERSION(1,1,0);

	// version checks
	if(!obse->isEditor)
	{
		if(obse->obseVersion < OBSE_VERSION_INTEGER)
		{
			_ERROR("OBSE version too old (got %u expected at least %u)", obse->obseVersion, OBSE_VERSION_INTEGER);
			return false;
		}

#if OBLIVION
		if(obse->oblivionVersion != OBLIVION_VERSION)
		{
			_ERROR("incorrect Oblivion version (got %08X need %08X)", obse->oblivionVersion, OBLIVION_VERSION);
			return false;
		}
#endif
	}
	else
	{
		// no version checks needed for editor
	}

	// version checks pass

	return true;
}



char inipath[] = "Data\\obse\\plugins\\Cell Lookup Robustness.ini";

bool OBSEPlugin_Load(const OBSEInterface * obse)
{
	g_pluginHandle = obse->GetPluginHandle();
	if(obse->isEditor){
		_MESSAGE("[INFO] Plugin self-disabled for editor");
		return true;
	}
	char filename[MAX_PATH];
	char *pch;
	GetModuleFileNameA(NULL, filename, MAX_PATH);
	pch = strrchr(filename, '\\') + 1;
	strcpy_s(pch, MAX_PATH - ((UInt32)pch - (UInt32)filename), inipath);
	_MESSAGE("[INFO] Load configuration from  %s", filename);
	UseWRLDOffsetsInFiles = GetPrivateProfileIntA("Main", "UseWRLDOffsetsForAllFiles", 1, filename);
	GenerateAndUseOffsets = GetPrivateProfileIntA("Main", "GenerateAndUseOffsetsForAllFiles", 1, filename);
	//Unused
	UsePerFileInteriorCellOffset = GetPrivateProfileIntA("Main", "UsePerFileInteriorCellOffset", 0, filename);
	TreatAllFilesLikeMAsterFiles = GetPrivateProfileIntA("Main", "TreatAllFilesLikeMAsterFiles", 0, filename);

	InstallPatches();
	return true;
}

};
