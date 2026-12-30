#pragma once
#include "fat/ff.h"
#include "DsMenuText.h"

/// Changes to the files on the card. All of it only on the io thread. A game always
/// takes its saves along, and nothing is ever written over.
namespace FileOperations
{
    /// @brief A game or folder, as the scan of the card found it.
    struct Item
    {
        const char* path;
        /// @brief Where its entry is on the card, to be sure that the path opens it: a
        ///        short name with accents can open another file.
        DWORD dirSector;
        DWORD dirSectorOffset;
        bool isFolder;
        /// @brief Whether .sav1 to .sav9 and the saves folder are for this file.
        bool hasSaveSlots;
        /// @brief Whether .sav is for this file.
        bool hasSave;
    };

    /// @brief Whether \p name can be given to a file or folder of the player.
    /// @param error Why not, only set when this returns \c false.
    bool IsAllowedName(const char* name, bool isFolder, DsText& error);

    /// @brief Gives an item a new path, in the same folder or another one.
    /// @param withPictures Takes the player's own cover, icon and banner and the choice of
    ///        cheats along, which go by the file name.
    /// @return \c DsText::Done, or what went wrong. Then all is as it was. A game also doesn't
    ///         get a name that a save there already has, since it would start on that save.
    DsText Rename(const Item& item, const char* newPath, bool withPictures);

    /// @brief Deletes a game with its saves, or a folder with nothing in it.
    /// @param withCheats Forgets which cheats were on for its saves.
    DsText Delete(const Item& item, bool withCheats);

    /// @brief Deletes one save of a game, next to the game and in the saves folder.
    DsText DeleteSave(const Item& item, u32 slot);

    DsText CreateFolder(const char* path);
}
