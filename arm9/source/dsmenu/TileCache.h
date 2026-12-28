#pragma once
#include <memory>
#include "core/task/TaskQueue.h"
#include "fat/FastFileRef.h"
#include "romBrowser/BannerRepository.h"
#include "romBrowser/IconRepository.h"
#include "romBrowser/CoverRepository.h"
#include "romBrowser/FileType/IFileTypeProvider.h"
#include "romBrowser/FileType/Nds/ndsBanner.h"
#include "GameLibrary.h"

/// @brief What the tile of a game shows, read from the game itself.
struct GameTile
{
    static constexpr u32 LINE_LENGTH = 96;

    u8 icon[512] alignas(32);
    u16 palette[16];
    /// @brief The title as UTF-8, one line each, the maker last. The file name when
    ///        there is no title.
    char lines[3][LINE_LENGTH];
    bool hasIcon;
    bool hasTitle;
    char gameCode[5];

    char path[256];
    FastFileRef fileRef;
    bool hasFileRef;
    u32 lastUsed;
    volatile bool isReady;
    QueueTask<void> task;
};

/// @brief Keeps the icons and titles of the last games shown, so that scrolling back
///        and forth reads nothing from the card.
class TileCache
{
public:
    TileCache(TaskQueueBase* ioTaskQueue, const IFileTypeProvider* fileTypes);
    ~TileCache();

    /// @brief The tile of a game, or nullptr when it is still being read. Reading
    ///        starts here when it hadn't.
    const GameTile* Get(const GameLibrary& library, u32 index);
    /// @brief Reads everything again, for another language or after files changed.
    void Clear();
    void SetFrench(bool french) { _french = french; }

    /// @brief Reads the cover of a game, for the top screen. Only on the io thread.
    /// @param cover 128x96, the rows from the bottom up.
    /// @param palette 256 colors.
    /// @return \c false when the game has no cover.
    bool ReadCover(const char* path, const FastFileRef& fileRef, const char* gameCode, u8* cover, u16* palette);

    /// @brief Finds the start of a file by its path. Only on the io thread.
    static bool FindFile(const char* path, FastFileRef& fileRef);

private:
    static constexpr u32 TILE_COUNT = 24;
    /// The io queue holds 32 tasks and doesn't check, and the rows wanted now are
    /// worth more than those the player scrolled past.
    static constexpr u32 MAX_PENDING = 6;

    TaskQueueBase* _ioTaskQueue;
    const IFileTypeProvider* _fileTypes;
    std::unique_ptr<GameTile[]> _tiles;
    u32 _useCounter = 0;
    bool _french = false;

    // made and used on the io thread
    std::unique_ptr<BannerRepository> _banners;
    std::unique_ptr<IconRepository> _icons;
    std::unique_ptr<CoverRepository> _covers;

    void Read(GameTile& tile);
    void SetTitle(GameTile& tile, const nds_banner_t& banner);
};
