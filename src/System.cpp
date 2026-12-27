#include "System.h"
#include <vector>
#include <windows.h>

void System::setHdr(bool on)
{
    if (on == m_hdr)
        return;
    static std::vector<DISPLAYCONFIG_PATH_TARGET_INFO> changed;  // displays to switch back; the others were already on
    auto set = [](const DISPLAYCONFIG_PATH_TARGET_INFO &target, bool enable) {
        DISPLAYCONFIG_SET_ADVANCED_COLOR_STATE state = {};
        state.header = { DISPLAYCONFIG_DEVICE_INFO_SET_ADVANCED_COLOR_STATE, sizeof state, target.adapterId, target.id };
        state.enableAdvancedColor = enable;
        const bool ok = DisplayConfigSetDeviceInfo(&state.header) == ERROR_SUCCESS;
        if (!ok)
            qWarning("HDR could not be switched");
        return ok;
    };
    if (!on) {
        for (const auto &target : changed)
            set(target, false);
        changed.clear();
        m_hdr = false;
        return;
    }
    UINT32 paths = 0, modes = 0;
    if (GetDisplayConfigBufferSizes(QDC_ONLY_ACTIVE_PATHS, &paths, &modes) != ERROR_SUCCESS)
        return;
    std::vector<DISPLAYCONFIG_PATH_INFO> path(paths);
    std::vector<DISPLAYCONFIG_MODE_INFO> mode(modes);
    if (QueryDisplayConfig(QDC_ONLY_ACTIVE_PATHS, &paths, path.data(), &modes, mode.data(), nullptr) != ERROR_SUCCESS)
        return;
    for (UINT32 i = 0; i < paths; ++i) {
        const auto &target = path[i].targetInfo;
        DISPLAYCONFIG_GET_ADVANCED_COLOR_INFO info = {};
        info.header = { DISPLAYCONFIG_DEVICE_INFO_GET_ADVANCED_COLOR_INFO, sizeof info, target.adapterId, target.id };
        if (DisplayConfigGetDeviceInfo(&info.header) == ERROR_SUCCESS && info.advancedColorSupported && !info.advancedColorEnabled && set(target, true)) {
            changed.push_back(target);
            m_hdr = true;
        }
    }
}
