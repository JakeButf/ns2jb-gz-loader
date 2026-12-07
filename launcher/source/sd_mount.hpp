// SPDX-License-Identifier: GPL-2.0-only
#pragma once
#include <kaihen.h>
#include <switch.h>
#include <cstdio>

namespace sd_mount {
inline char error_text[112] = "Could not mount the SD card.";

inline bool ensure(Service* hen) {
    if (fsdevGetDeviceFileSystem("sdmc")) return true;
    Result hen_rc = MAKERESULT(Module_Libnx, LibnxError_NotFound);
    if (hen && serviceIsActive(hen)) {
        Handle root = INVALID_HANDLE;
        hen_rc = henGetLoaderRoot(hen, &root);
        if (R_SUCCEEDED(hen_rc)) {
            Service loader = {};
            serviceCreate(&loader, root);
            loader.own_handle = false;
            FsFileSystem sd = {};
            hen_rc = serviceDispatch(&loader, 18,
                .out_num_objects = 1,
                .out_objects = &sd.s);
            svcCloseHandle(root);
            if (R_SUCCEEDED(hen_rc)) {
                if (fsdevMountDevice("sdmc", sd) >= 0) return true;
                hen_rc = fsdevGetLastResult();
            }
        }
    }
    const Result native_rc = fsdevMountSdmc();
    if (R_SUCCEEDED(native_rc)) return true;
    std::snprintf(error_text, sizeof(error_text),
                  "Could not mount SD (kaiHEN 0x%08x, system 0x%08x).",
                  static_cast<unsigned>(hen_rc), static_cast<unsigned>(native_rc));
    return false;
}

inline const char* error() { return error_text; }
} // namespace sd_mount
