#include "common.h"
#include <string.h>
#include "core/StringUtil.h"
#include "fat/ff.h"
#include "romBrowser/FileInfo.h"
#include "romBrowser/FileType/BmpFileCover.h"
#include "romBrowser/FileType/Nds/NdsFileType.h"
#include "romBrowser/FileType/Nds/NdsInternalFileInfo.h"
#include "TileCache.h"

extern FATFS gFatFs;

/// The game code alone, which is all the covers are looked up with.
class GameCodeInfo : public InternalFileInfo
{
public:
    explicit GameCodeInfo(const char* gameCode)
        : _gameCode(gameCode) { }

    const char* GetGameCode() const override { return _gameCode[0] ? _gameCode : nullptr; }

private:
    const char* _gameCode;
};

TileCache::TileCache(TaskQueueBase* ioTaskQueue, const IFileTypeProvider* fileTypes)
    : _ioTaskQueue(ioTaskQueue), _fileTypes(fileTypes)
{
    _tiles = std::make_unique<GameTile[]>(TILE_COUNT);
    for (u32 i = 0; i < TILE_COUNT; i++)
        _tiles[i].path[0] = 0;
}

TileCache::~TileCache()
{
    Clear();
}

void TileCache::Clear()
{
    for (u32 i = 0; i < TILE_COUNT; i++)
    {
        // a task writes into the tile, so it has to be done first
        if (_tiles[i].task.IsValid())
        {
            _tiles[i].task.Wait();
            _tiles[i].task.Dispose();
            _tiles[i].task = QueueTask<void>();
        }
        _tiles[i].path[0] = 0;
    }
}

const GameTile* TileCache::Get(const GameLibrary& library, u32 index)
{
    const char* path = library.GetPath(index);
    GameTile* oldest = nullptr;
    u32 pending = 0;
    for (u32 i = 0; i < TILE_COUNT; i++)
    {
        GameTile& tile = _tiles[i];
        if (tile.path[0] != 0 && strcmp(tile.path, path) == 0)
        {
            tile.lastUsed = ++_useCounter;
            return tile.isReady ? &tile : nullptr;
        }
        if (tile.path[0] != 0 && !tile.isReady)
            pending++;
        else if (!oldest || tile.path[0] == 0 || (oldest->path[0] != 0 && tile.lastUsed < oldest->lastUsed))
            oldest = &tile;
    }
    if (pending >= MAX_PENDING || !oldest)
        return nullptr;

    const LibraryEntry& entry = library.GetEntry(index);
    StringUtil::Copy(oldest->path, path, sizeof(oldest->path));
    oldest->fileRef = entry.fileRef;
    oldest->hasFileRef = entry.hasFileRef;
    oldest->lastUsed = ++_useCounter;
    oldest->isReady = false;
    if (oldest->task.IsValid())
        oldest->task.Dispose();
    oldest->task = _ioTaskQueue->Enqueue([this, oldest] (const vu8& cancelRequested)
    {
        Read(*oldest);
        return TaskResult<void>::Completed();
    });
    return nullptr;
}

bool TileCache::FindFile(const char* path, FastFileRef& fileRef)
{
    const auto info = std::make_unique<FILINFO>();
    if (f_stat(path, info.get()) != FR_OK || (info->fattrib & AM_DIR))
        return false;
    // the folder is only asked for its card
    const auto folder = std::make_unique<DIR>();
    folder->obj.fs = &gFatFs;
    fileRef = FastFileRef(folder.get(), info.get());
    return true;
}

void TileCache::Read(GameTile& tile)
{
    if (!_banners)
    {
        _banners = std::make_unique<BannerRepository>();
        _banners->Initialize();
        _icons = std::make_unique<IconRepository>();
        _icons->Initialize();
    }

    const char* fileName = strrchr(tile.path, '/') + 1;
    memset(tile.lines, 0, sizeof(tile.lines));
    memset(tile.gameCode, 0, sizeof(tile.gameCode));
    tile.hasIcon = false;
    tile.hasTitle = false;
    StringUtil::Copy(tile.lines[0], fileName, GameTile::LINE_LENGTH);
    char* extension = strrchr(tile.lines[0], '.');
    if (extension)
        *extension = 0;

    if (tile.hasFileRef || FindFile(tile.path, tile.fileRef))
    {
        const FileType* fileType = _fileTypes->GetFileType(fileName);
        std::unique_ptr<const InternalFileInfo> info(fileType->CreateInternalFileInfo(tile.fileRef));
        if (info && info->GetGameCode())
            StringUtil::Copy(tile.gameCode, info->GetGameCode(), sizeof(tile.gameCode));
        const char* gameCode = tile.gameCode[0] ? tile.gameCode : nullptr;

        const FileInfo fileInfo(fileName, fileType, tile.fileRef, 0);
        // a banner of the player's own goes before the game's
        std::unique_ptr<const InternalFileInfo> customBanner(_banners->GetBannerForFile(fileInfo, gameCode));
        const NdsBannerInternalFileInfo* bannerInfo = nullptr;
        // both are banner infos by how they are made
        if (customBanner)
            bannerInfo = static_cast<const NdsBannerInternalFileInfo*>(customBanner.get());
        else if (info && fileType == &NdsFileType::sInstance)
            bannerInfo = static_cast<const NdsBannerInternalFileInfo*>(info.get());
        if (bannerInfo && bannerInfo->HasBanner())
        {
            memcpy(tile.icon, bannerInfo->GetBanner().iconGfx, sizeof(tile.icon));
            memcpy(tile.palette, bannerInfo->GetBanner().iconPltt, sizeof(tile.palette));
            tile.hasIcon = true;
            SetTitle(tile, bannerInfo->GetBanner());
        }
        if (!customBanner)
        {
            auto icon = _icons->GetIconForFile(fileInfo, gameCode);
            if (icon)
            {
                memcpy(tile.icon, icon->GetGfx(), sizeof(tile.icon));
                memcpy(tile.palette, icon->GetPltt(), sizeof(tile.palette));
                tile.hasIcon = true;
            }
        }
    }
    tile.isReady = true;
}

void TileCache::SetTitle(GameTile& tile, const nds_banner_t& banner)
{
    const char16_t* title = banner.title[_french ? NDS_BANNER_TITLE_LANGUAGE_FRENCH : NDS_BANNER_TITLE_LANGUAGE_ENGLISH];
    for (int i = 0; title[0] == 0 && i <= NDS_BANNER_TITLE_LANGUAGE_SPANISH; i++)
        title = banner.title[(NDS_BANNER_TITLE_LANGUAGE_ENGLISH + i) % (NDS_BANNER_TITLE_LANGUAGE_SPANISH + 1)];
    if (title[0] == 0)
        return;

    tile.hasTitle = true;
    memset(tile.lines, 0, sizeof(tile.lines));
    u32 line = 0;
    u32 length = 0;
    for (u32 i = 0; i < 128 && title[i] != 0; i++)
    {
        u32 letter = title[i];
        if (letter == '\r')
            continue;
        if (letter == '\n')
        {
            if (length == 0)
                continue;
            if (++line == 3)
                break;
            length = 0;
            continue;
        }
        if (length + 4 > GameTile::LINE_LENGTH)
            continue;
        char* text = &tile.lines[line][length];
        if (letter < 0x80)
        {
            text[0] = letter;
            length += 1;
        }
        else if (letter < 0x800)
        {
            text[0] = 0xC0 | (letter >> 6);
            text[1] = 0x80 | (letter & 0x3F);
            length += 2;
        }
        else
        {
            text[0] = 0xE0 | (letter >> 12);
            text[1] = 0x80 | ((letter >> 6) & 0x3F);
            text[2] = 0x80 | (letter & 0x3F);
            length += 3;
        }
    }
}

bool TileCache::ReadCover(const char* path, const FastFileRef& fileRef, const char* gameCode, u8* cover, u16* palette)
{
    if (!_covers)
    {
        _covers = std::make_unique<CoverRepository>();
        _covers->Initialize();
    }
    const char* fileName = strrchr(path, '/') + 1;
    const FileInfo fileInfo(fileName, _fileTypes->GetFileType(fileName), fileRef, 0);
    const GameCodeInfo codeInfo(gameCode);
    std::unique_ptr<FileCover> fileCover(_covers->GetCoverForFile(fileInfo, &codeInfo));
    if (!fileCover || !fileCover->IsActualCover())
        return false;
    // only a bitmap from the card is an actual cover
    const BmpFileCover* bitmap = static_cast<const BmpFileCover*>(fileCover.get());
    memcpy(cover, bitmap->GetPixels(), 128 * 96);
    memcpy(palette, bitmap->GetPalette(), 256 * sizeof(u16));
    return true;
}
