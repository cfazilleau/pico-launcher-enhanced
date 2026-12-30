#include "common.h"
#include <memory>
#include <string.h>
#include "core/StringUtil.h"
#include "fat/Directory.h"
#include "romBrowser/SaveFileName.h"
#include "settings/ThemeFolderRules.h"
#include "FileOperations.h"

#define PATH_LENGTH 256
/// The file itself, its ten saves in both places, and three pictures.
#define MAX_FILES   24

namespace
{
    /// Everything a change needs, on the heap: the io thread has a small stack.
    struct Job
    {
        FILINFO info;
        Directory directory;
        u32 fileCount;
        char oldPaths[MAX_FILES][PATH_LENGTH];
        char newPaths[MAX_FILES][PATH_LENGTH];
    };

    u32 getFolderLength(const char* path)
    {
        return strrchr(path, '/') + 1 - path;
    }

    /// The part before the extension.
    u32 getBaseLength(const char* fileName)
    {
        const char* extension = strrchr(fileName, '.');
        return extension ? extension - fileName : strlen(fileName);
    }

    bool isMissing(FRESULT result)
    {
        return result == FR_NO_FILE || result == FR_NO_PATH;
    }

    /// Whether the path opens the entry at this place on the card.
    bool isEntryAt(Job& job, const char* path, DWORD dirSector, DWORD dirSectorOffset)
    {
        return f_stat(path, &job.info) == FR_OK && job.info.fdirsect == dirSector &&
            job.info.fdiroffs == dirSectorOffset;
    }

    /// Joins three texts; false when they don't fit in a path.
    bool joinPath(char* path, const char* folder, u32 folderLength, const char* name, u32 nameLength, const char* end)
    {
        if (folderLength + nameLength + strlen(end) + 1 > PATH_LENGTH)
            return false;
        memcpy(path, folder, folderLength);
        memcpy(path + folderLength, name, nameLength);
        strcpy(path + folderLength + nameLength, end);
        return true;
    }

    /// Adds the saves of a game in one folder. The folder is read for them, so that each
    /// one is known by its whole name.
    /// \param subFolder "" for next to the game, or "saves/".
    DsText addSaves(Job& job, const FileOperations::Item& item, const char* newPath, const char* subFolder)
    {
        const char* fileName = item.path + getFolderLength(item.path);
        const char* newFileName = newPath + getFolderLength(newPath);
        u32 baseLength = getBaseLength(fileName);
        char* folder = job.oldPaths[job.fileCount];
        if (!joinPath(folder, item.path, getFolderLength(item.path), subFolder, strlen(subFolder), ""))
            return DsText::ErrorFolderPath;
        // a folder is opened without the slash, except the root of the card
        u32 folderLength = strlen(folder);
        if (folder[folderLength - 2] != ':')
            folder[folderLength - 1] = 0;
        FRESULT result = job.directory.Open(folder);
        if (result != FR_OK)
            return isMissing(result) ? DsText::Done : DsText::ErrorCard;

        while (true)
        {
            result = job.directory.Read(&job.info);
            if (result != FR_OK || job.info.fname[0] == 0)
                break;
            u32 saveBaseLength;
            int slot = ParseSaveFileName(job.info.fname, saveBaseLength);
            if (slot < 0 || (job.info.fattrib & AM_DIR) || saveBaseLength != baseLength ||
                strncasecmp(job.info.fname, fileName, baseLength) != 0 || (slot != 0 && !item.hasSaveSlots))
            {
                continue;
            }
            if (job.fileCount == MAX_FILES)
            {
                result = FR_DENIED;
                break;
            }
            char* oldSave = job.oldPaths[job.fileCount];
            char* newSave = job.newPaths[job.fileCount];
            char newFolder[8];
            strcpy(newFolder, subFolder);
            u32 newFolderLength = getFolderLength(newPath);
            u32 subLength = strlen(subFolder);
            // the extension stays as it is written
            const char* extension = job.info.fname + saveBaseLength;
            if (!joinPath(oldSave, item.path, getFolderLength(item.path), subFolder, subLength, job.info.fname) ||
                newFolderLength + subLength + getBaseLength(newFileName) + strlen(extension) + 1 > PATH_LENGTH)
            {
                job.directory.Close();
                return DsText::ErrorNameTooLong;
            }
            memcpy(newSave, newPath, newFolderLength);
            memcpy(newSave + newFolderLength, newFolder, subLength);
            memcpy(newSave + newFolderLength + subLength, newFileName, getBaseLength(newFileName));
            strcpy(newSave + newFolderLength + subLength + getBaseLength(newFileName), extension);

            DWORD sector = job.info.fdirsect, offset = job.info.fdiroffs;
            if (!isEntryAt(job, oldSave, sector, offset))
            {
                job.directory.Close();
                return DsText::ErrorBadName;
            }
            job.fileCount++;
        }
        job.directory.Close();
        return result == FR_OK ? DsText::Done : DsText::ErrorCard;
    }

    /// Looks for a save that goes by the new name already, left by a game that is gone or of
    /// one that is there. The loader goes by the name alone and would use it.
    /// \param subFolder "" for next to the game, or "saves/".
    DsText checkNoSave(Job& job, const char* newPath, const char* subFolder)
    {
        u32 folderLength = getFolderLength(newPath);
        const char* newFileName = newPath + folderLength;
        u32 baseLength = getBaseLength(newFileName);
        // the paths after the listed files are free to use
        char* path = job.oldPaths[job.fileCount];
        if (!joinPath(path, newPath, folderLength, subFolder, strlen(subFolder), ""))
            return DsText::ErrorFolderPath;
        folderLength = strlen(path);
        if (path[folderLength - 2] != ':')
            path[folderLength - 1] = 0;
        FRESULT result = job.directory.Open(path);
        if (result != FR_OK)
            return isMissing(result) ? DsText::Done : DsText::ErrorCard;
        path[folderLength - 1] = '/';

        DsText error = DsText::Done;
        while (error == DsText::Done)
        {
            result = job.directory.Read(&job.info);
            if (result != FR_OK || job.info.fname[0] == 0)
                break;
            u32 saveBaseLength;
            if (ParseSaveFileName(job.info.fname, saveBaseLength) < 0 || (job.info.fattrib & AM_DIR) ||
                saveBaseLength != baseLength)
            {
                continue;
            }
            char extension[8];
            StringUtil::Copy(extension, job.info.fname + saveBaseLength, sizeof(extension));
            if (folderLength + baseLength + strlen(extension) + 1 > PATH_LENGTH)
            {
                error = DsText::ErrorNameTooLong;
                break;
            }
            // the card decides whether it is the same name, which it does for accents too
            memcpy(path + folderLength, newFileName, baseLength);
            strcpy(path + folderLength + baseLength, extension);
            DWORD sector = job.info.fdirsect, offset = job.info.fdiroffs;
            if (isEntryAt(job, path, sector, offset))
                error = DsText::ErrorSaveTaken;
        }
        job.directory.Close();
        return result == FR_OK ? error : DsText::ErrorCard;
    }

    /// Lists the file and everything that belongs to it.
    DsText listFiles(Job& job, const FileOperations::Item& item, const char* newPath)
    {
        strcpy(job.oldPaths[0], item.path);
        strcpy(job.newPaths[0], newPath);
        job.fileCount = 1;
        if (!isEntryAt(job, item.path, item.dirSector, item.dirSectorOffset))
            return DsText::ErrorGameGone;
        if (item.isFolder || !item.hasSave)
            return DsText::Done;
        DsText result = addSaves(job, item, newPath, "");
        if (result == DsText::Done && item.hasSaveSlots)
            result = addSaves(job, item, newPath, "saves/");
        return result;
    }

    /// "/_pico/covers/user/<file>.bmp" and the like. A picture that can't come along,
    /// because its name gets too long, is no reason to stop.
    void addPicture(Job& job, const char* oldName, const char* newName, const char* folder, const char* extension)
    {
        if (job.fileCount == MAX_FILES)
            return;
        if (!joinPath(job.oldPaths[job.fileCount], folder, strlen(folder), oldName, strlen(oldName), extension) ||
            !joinPath(job.newPaths[job.fileCount], folder, strlen(folder), newName, strlen(newName), extension) ||
            f_stat(job.oldPaths[job.fileCount], &job.info) != FR_OK || (job.info.fattrib & AM_DIR))
        {
            return;
        }
        FRESULT result = f_stat(job.newPaths[job.fileCount], &job.info);
        if (isMissing(result) || strcasecmp(oldName, newName) == 0)
            job.fileCount++;
    }
}

bool FileOperations::IsAllowedName(const char* name, bool isFolder, DsText& error)
{
    // names starting with _ or . are hidden, so the player would lose sight of it, and a
    // folder named saves holds the saves of the games next to it
    if (!ThemeFolderRules::IsSafeName(name, false) || name[0] == '_' || name[0] == ' ' ||
        (isFolder && strcasecmp(name, "saves") == 0))
    {
        error = DsText::ErrorBadName;
        return false;
    }
    return true;
}

DsText FileOperations::Rename(const Item& item, const char* newPath, bool withPictures)
{
    if (strcmp(item.path, newPath) == 0)
        return DsText::Done;
    auto job = std::make_unique<Job>();
    DsText error = listFiles(*job, item, newPath);
    if (error != DsText::Done)
        return error;
    // when only the case of the letters changes, the saves with this name are its own
    if (!item.isFolder && !isEntryAt(*job, newPath, item.dirSector, item.dirSectorOffset))
    {
        if (f_stat(newPath, &job->info) == FR_OK)
            return DsText::ErrorNameTaken;
        error = checkNoSave(*job, newPath, "");
        if (error == DsText::Done)
            error = checkNoSave(*job, newPath, "saves/");
        if (error != DsText::Done)
            return error;
    }
    if (withPictures)
    {
        const char* oldName = item.path + getFolderLength(item.path);
        const char* newName = newPath + getFolderLength(newPath);
        addPicture(*job, oldName, newName, "/_pico/covers/user/", ".bmp");
        addPicture(*job, oldName, newName, "/_pico/icons/user/", ".bmp");
        addPicture(*job, oldName, newName, "/_pico/banners/user/", ".bnr");
        addPicture(*job, oldName, newName, "/_pico/cheats/", ".bin");
    }

    // all the new names have to be free before anything changes
    bool needsSavesFolder = false;
    for (u32 i = 0; i < job->fileCount; i++)
    {
        FRESULT result = f_stat(job->newPaths[i], &job->info);
        if (result == FR_OK)
        {
            // only the case of the letters changes: it is the same file
            DWORD sector = job->info.fdirsect, offset = job->info.fdiroffs;
            if (!isEntryAt(*job, job->oldPaths[i], sector, offset))
                return DsText::ErrorNameTaken;
        }
        else if (!isMissing(result))
        {
            return result == FR_INVALID_NAME ? DsText::ErrorBadName : DsText::ErrorCard;
        }
        needsSavesFolder |= result == FR_NO_PATH && i != 0;
    }
    if (needsSavesFolder)
    {
        // "<new folder>/saves"; checked to fit when the save's path was made
        const auto folder = std::make_unique<char[]>(PATH_LENGTH);
        u32 length = getFolderLength(newPath);
        memcpy(folder.get(), newPath, length);
        strcpy(folder.get() + length, "saves");
        FRESULT result = f_mkdir(folder.get());
        if (result != FR_OK && result != FR_EXIST)
            return DsText::ErrorCard;
    }

    for (u32 i = 0; i < job->fileCount; i++)
    {
        FRESULT result = f_rename(job->oldPaths[i], job->newPaths[i]);
        if (result == FR_OK)
            continue;
        LOG_ERROR("Couldn't rename %s (%d)\n", job->oldPaths[i], result);
        // back to how it was, the last one first
        bool restored = true;
        while (i-- != 0)
            restored &= f_rename(job->newPaths[i], job->oldPaths[i]) == FR_OK;
        if (!restored)
            return DsText::ErrorPartly;
        return result == FR_EXIST ? DsText::ErrorNameTaken : DsText::ErrorCard;
    }
    return DsText::Done;
}

DsText FileOperations::Delete(const Item& item, bool withCheats)
{
    auto job = std::make_unique<Job>();
    DsText error = listFiles(*job, item, item.path);
    if (error != DsText::Done)
        return error;
    // the game goes first: when that fails, its saves are all still there
    for (u32 i = 0; i < job->fileCount; i++)
    {
        FRESULT result = f_unlink(job->oldPaths[i]);
        if (result == FR_OK)
            continue;
        LOG_ERROR("Couldn't delete %s (%d)\n", job->oldPaths[i], result);
        if (i != 0)
            return DsText::ErrorPartly;
        return item.isFolder && result == FR_DENIED ? DsText::ErrorNotEmpty : DsText::ErrorCard;
    }
    // the choice of cheats is of no use to anyone now, and leaving it does no harm
    const char* name = item.path + getFolderLength(item.path);
    if (withCheats && joinPath(job->oldPaths[0], "/_pico/cheats/", 14, name, strlen(name), ".bin"))
        f_unlink(job->oldPaths[0]);
    return DsText::Done;
}

DsText FileOperations::DeleteSave(const Item& item, u32 slot)
{
    auto job = std::make_unique<Job>();
    DsText error = listFiles(*job, item, item.path);
    if (error != DsText::Done)
        return error;
    bool isAnyDeleted = false;
    // the first one is the game itself
    for (u32 i = 1; i < job->fileCount; i++)
    {
        const char* path = job->oldPaths[i];
        u32 baseLength;
        if (ParseSaveFileName(path + getFolderLength(path), baseLength) != (int)slot)
            continue;
        FRESULT result = f_unlink(path);
        if (result != FR_OK)
        {
            LOG_ERROR("Couldn't delete %s (%d)\n", path, result);
            return isAnyDeleted ? DsText::ErrorPartly : DsText::ErrorCard;
        }
        isAnyDeleted = true;
    }
    return DsText::Done;
}

DsText FileOperations::CreateFolder(const char* path)
{
    FRESULT result = f_mkdir(path);
    if (result == FR_OK)
        return DsText::Done;
    if (result == FR_EXIST)
        return DsText::ErrorNameTaken;
    return result == FR_INVALID_NAME ? DsText::ErrorBadName : DsText::ErrorCard;
}
