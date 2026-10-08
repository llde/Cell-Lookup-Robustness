#pragma once

#include <GameData.h>

struct TESFile
{
    enum
    {
        kFlag_IsMaster =	1 << 0,
        kFlag_Loaded =		1 << 2,
        kFlag_Active =		1 << 3
    };

    enum RecordFlags
    {
        // not sure what flags are specific to forms, references, or records, and what is shared
        kRecordFlags__FormFlags                = 0x000A8EE0, // flag bits copied from forms for form records
        kRecordFlags__FileFlags                = 0xFF000091, // flag bits copied from files for TES4 records  
        kRecordFlags_Ignored            = /*0C*/ 0x00001000, // record is ignored during loading
        kRecordFlags_Compressed         = /*12*/ 0x00040000, // record data is compressed using ZLib.  Note that group records cannot be compressed
    };

    struct	ChunkInfo
    {
        UInt32	type;		// e.g. 'GRUP', 'GLOB', etc
        UInt32	length;
    };

    struct	RecordInfo
    {
        ChunkInfo		chunkInfo;
        UInt32			recordFlags;
        UInt32			recordID;
        TrackingData	trackingData;
    };
    class GroupInfo : public RecordInfo
    {// size 18/18
        //     /*00*/ RecordInfo    // for group records, the size includes the 14 bytes of the header
        UInt32        recordOffset;   // used internally to track header offsets of all open groups
    };

    struct  SizeInfo
    {
        UInt32		fileSizeHigh;			// WIN32_FIND_DATA::nFileSizeHigh
        UInt32		fileSizeLow;			// WIN32_FIND_DATA::nFileSizeLow
    };

    // static members: B33C1C, B33C20
    typedef BSSimpleList<GroupInfo*> GroupList;

    UInt32	errorState;							// 000 appears to indicate status of file (open, closed, etc) 2, 9, 0C do stuff
    UInt32	ghostFileParent;							// 004
    UInt32	childThreadGhostFiles;							// 008
    BSFile*	unkFile00C;							// 00C
    BSFile* bsFile;  						// 010
    UInt32	unk014;							// 014
    UInt32	unk018;							// 018
    char	name[0x104];					// 01C
    char	filepath[0x104];				// 120 relative to "Oblivion\"
    UInt32	unk224;							// 224
    UInt32	unk228;							// 228 init to *(0xB055CC), seen 0x2800
    UInt32	unk22C[(0x23C - 0x22C) >> 2];	// 22C
    RecordInfo	currentRecordInfo;					// 23C
    ChunkInfo	currentChunk;					// 250
    UInt32               fileSize; // same as FileSizeLow in find data
    UInt32               currentRecordOffset; // offset of current record in file
    UInt32               currentChunkOffset; // offset of current chunk in record
    UInt32               fetchedChunkDataSize; // number of bytes read in last GetChunkData() call
    GroupInfo            unkFile268; // used when saving empty form records, e.g. for deleted forms
    UInt32               unkFile280; // used when saving empty form records, e.g. for deleted forms  //280
    GroupList            openGroups; // stack of open group records, from lowest level to highest //284
    bool                 headerRead; // set after header has been successfully parsed //28C
    UInt8                padFile28D[3];
    WIN32_FIND_DATA	findData;				// 290
    UInt32	version;						// 3D0 plugin version (0.8/1.0)
    UInt32	formCount;						// 3D4 record/form count
    UInt32	nextFormID;						// 3D8 used by TESFile::sub_486BF0 in the editor
    UInt32	flags;							// 3DC
    tList<char>		masterList;				// 3E0 linked list of .esm dependencies
    tList<SizeInfo>	masterSizeInfo;			// 3E8 linked list of file size info for above list
    UInt32	idx;							// 3F0
    void	* unk3F4;						// 3F4
    UInt32	unk3F8;							// 3F8
    UInt32	unk3FC;							// 3FC
    UInt8	fileIndex;							// 400 init to -1
    UInt8	pad401[3];
    BSStringT	authorName;						// 404
    BSStringT	modDescription;					// 40C

    void* currentRecordDCBuffer;		 // buffer for decompressed record data //414
    UInt32 currentRecordDCLength; // length of decompressed record data //418
    //TESFile*             unkFile41C; // file this object was cloned from. used for local copies of network files?  COEF also report this member increasing the max size


    UInt32 GetCurrentRecordType(){
        return ThisStdCall(0x004511C0, this);
    }

    bool NextGroup(){
        return ThisStdCall(0x00451580, this);
    }
    UInt32 GetCurrrentChunkType(){
        return (UInt32)ThisStdCall(0x004510B0, this);
    }
    UInt8 GetCurrentChunkData(char *Dst, UInt32 length){
        return ThisStdCall(0x00450C20, this, Dst, length);
    }
    bool NextChunk(){
        return ThisStdCall(0x0044FEA0, this);
    }
    void GoToRecordBeginning(){
        ThisStdCall(0x00451160, this);
    }
    bool NextRecordEx(bool arg){
        return ThisStdCall(0x004518B0, this, arg);
    }

    bool FindForm(TESForm* form){
        return ThisStdCall(0x00451920, this, form);
    }

    void JumpToRecord(UInt32 offset){
        ThisStdCall(0x00451460, this, offset);
    }
};


STATIC_ASSERT(offsetof(TESFile, currentChunk) == 0x250);
STATIC_ASSERT(offsetof(TESFile, currentRecordOffset) == 0x25C);
STATIC_ASSERT(offsetof(TESFile, unkFile268) == 0x268);
STATIC_ASSERT(offsetof(TESFile, headerRead) == 0x28C);

STATIC_ASSERT(sizeof(TESFile) == 0x41C);

