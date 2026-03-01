This is an xOBSE Plugin that change how Oblivion search for a CELL data inside one of the files inside the load order, fixing an old bug in the process

The explaination:
Some time ago I started to investigate the difference between how ESM and ESP are treated inside the game code. We already know there was some differences, as ESM suffered a critical issue ESP didn't have.

If you modded the game already you alredy know that an ESM cannot edit a worldspace defined by another ESM. The sole definition of an override record (even without CELL defined) without changes is enough to trigger this bug.

There are 3 components of this bug:
The first is depending on the record modlist. Each record have a list of mods that define that particular record. This list is used for the various loading routines to reconstruct the various changes. When an ESM was overriding a Worldspace record, the game was clearing the existing modlist. 
This means that the original master was erased, and by consequence all the  worldspace cell defined in the original (except the persistant special cell) fail to load.

The second component is the world offset:
Every worldspace  have a field that represent the offset of the world record inside the ESM file. Having a worldspace in multiple ESM cause the offset to being overrode, and the original game routine utterly fail to find the correct record in the original ESM in the case.

The third component is the Exterior Cell offset.
Despite the name this offset doens't live inside the cell, but inside the worldspace. There is an array contain the cell offset in the ESM depending on the x,y coordinates in the gird. When a worldspace is redefined in another ESM this offset array get replaced.  
This offset array is controlled by the OFST record, and contain the offset of the cell inside the file from the WRLD record. 

The solution:
The solution is twofold:
First we need to prevent the modlist clear when encountering an ESM override. 

Then the second part is to change how the offset loading and cell lookup works.
After stubbing the OFST loading and the possible auto regeneration routine, we can proceed in 2 ways.
We can change the routine for both the world and cell offsets,  making them  per-file.
So we start registering for both WRLD and CELL offsets an map instead of an array, with key the file modId (index from the load order) and register every time a world or a cell are encountered in a file. This is of course for both ESP and ESM, unlocking a fast path for all files, and possibly improving stuttering in some settings during exterior transition

The second possibility is to put all cell lookups use the normal iterating path, even if the file is an ESM. This also correct the bug in exam.

Both possibilities are implemented in the plugin, by default the offset mode is selected.
Set GenerateAndUseOffsetsForAllFiles=0 in the INI file, to use the normal lookup for cell.
Set UseWRLDOffsetsForAllFiles=0 to use the normal routine for WRLD offsets. (While this is required for cell offset lookup, it can be used with normal cell lookup too)




