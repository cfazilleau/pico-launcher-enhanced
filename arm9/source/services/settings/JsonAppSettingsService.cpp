#include "common.h"
#include "JsonAppSettingsService.h"

JsonAppSettingsService::JsonAppSettingsService(const char* filePath)
    : _filePath(filePath)
{
    Reload();
}

void JsonAppSettingsService::Reload()
{
    _appSettings = AppSettings();
    if (!_serializer.Deserialize(&_appSettings, _filePath))
        Save();
}
